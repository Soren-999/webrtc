/*
 *  Copyright 2022 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/desktop_capture/linux/wayland/screencast_stream_utils.h"

#include <libdrm/drm_fourcc.h>
#include <pipewire/pipewire.h>
#include <spa/param/format.h>
#include <spa/param/param.h>
#include <spa/param/video/format.h>
#include <spa/pod/builder.h>
#include <spa/pod/iter.h>
#include <spa/pod/pod.h>
#include <spa/pod/vararg.h>
#include <spa/utils/json.h>
#include <spa/utils/type.h>
#include <sys/sysmacros.h>

#include <cstdint>
#include <optional>
#include <tuple>
#include <vector>

#include "absl/strings/string_view.h"
#include "modules/desktop_capture/linux/wayland/egl_dmabuf.h"
#include "modules/desktop_capture/linux/wayland/pipewire_compat.h"
#include "rtc_base/logging.h"
#include "rtc_base/string_encode.h"
#include "rtc_base/string_to_number.h"

namespace webrtc {

constexpr uint32_t kSupportedPixelFormats[] = {
    SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBA, SPA_VIDEO_FORMAT_BGRx,
    SPA_VIDEO_FORMAT_RGBx};

PipeWireVersion PipeWireVersion::Parse(const absl::string_view& version) {
  std::vector<absl::string_view> parsed_version = split(version, '.');

  if (parsed_version.size() != 3) {
    return {};
  }

  std::optional<int> major = StringToNumber<int>(parsed_version.at(0));
  std::optional<int> minor = StringToNumber<int>(parsed_version.at(1));
  std::optional<int> micro = StringToNumber<int>(parsed_version.at(2));

  // Return invalid version if we failed to parse it
  if (!major || !minor || !micro) {
    return {};
  }

  return {.major = major.value(),
          .minor = minor.value(),
          .micro = micro.value(),
          .full_version = std::string(version)};
}

bool PipeWireVersion::operator>=(const PipeWireVersion& other) {
  if (!major && !minor && !micro) {
    return false;
  }

  return std::tie(major, minor, micro) >=
         std::tie(other.major, other.minor, other.micro);
}

bool PipeWireVersion::operator<=(const PipeWireVersion& other) {
  if (!major && !minor && !micro) {
    return false;
  }

  return std::tie(major, minor, micro) <=
         std::tie(other.major, other.minor, other.micro);
}

absl::string_view PipeWireVersion::ToStringView() const {
  return full_version;
}

void BuildBaseFormatParams(spa_pod_builder* builder,
                           uint32_t format,
                           const struct spa_rectangle* resolution,
                           const struct spa_fraction* frame_rate) {
  spa_pod_builder_add(builder, SPA_FORMAT_mediaType,
                      SPA_POD_Id(SPA_MEDIA_TYPE_video), 0);
  spa_pod_builder_add(builder, SPA_FORMAT_mediaSubtype,
                      SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), 0);
  spa_pod_builder_add(builder, SPA_FORMAT_VIDEO_format, SPA_POD_Id(format), 0);

  if (resolution) {
    spa_pod_builder_add(builder, SPA_FORMAT_VIDEO_size,
                        SPA_POD_Rectangle(resolution), 0);
  } else {
    spa_rectangle pw_min_screen_bounds = spa_rectangle{.width = 1, .height = 1};
    spa_rectangle pw_max_screen_bounds =
        spa_rectangle{.width = UINT32_MAX, .height = UINT32_MAX};
    spa_pod_builder_add(builder, SPA_FORMAT_VIDEO_size,
                        SPA_POD_CHOICE_RANGE_Rectangle(&pw_min_screen_bounds,
                                                       &pw_min_screen_bounds,
                                                       &pw_max_screen_bounds),
                        0);
  }
  if (frame_rate) {
    static const spa_fraction pw_min_frame_rate =
        spa_fraction{.num = 0, .denom = 1};
    spa_pod_builder_add(builder, SPA_FORMAT_VIDEO_framerate,
                        SPA_POD_CHOICE_RANGE_Fraction(
                            frame_rate, &pw_min_frame_rate, frame_rate),
                        0);
    spa_pod_builder_add(builder, SPA_FORMAT_VIDEO_maxFramerate,
                        SPA_POD_CHOICE_RANGE_Fraction(
                            frame_rate, &pw_min_frame_rate, frame_rate),
                        0);
  }
}

static spa_pod* BuildCapabilityParam(spa_pod_builder* builder) {
  const struct spa_dict_item items[] = {
      {PW_CAPABILITY_DEVICE_ID_NEGOTIATION, "true"},
  };
  struct spa_dict dict = SPA_DICT_INIT(items, 1);
  return spa_param_dict_build_dict(builder, SPA_PARAM_Capability, &dict);
}

void BuildBaseFormat(spa_pod_builder* builder,
                     const struct spa_rectangle* resolution,
                     const struct spa_fraction* frame_rate,
                     std::vector<const spa_pod*>& params) {
  for (uint32_t format : kSupportedPixelFormats) {
    struct spa_pod_frame frame;
    spa_pod_builder_push_object(builder, &frame, SPA_TYPE_OBJECT_Format,
                                SPA_PARAM_EnumFormat);
    BuildBaseFormatParams(builder, format, resolution, frame_rate);
    params.push_back(
        static_cast<spa_pod*>(spa_pod_builder_pop(builder, &frame)));
  }

  params.push_back(BuildCapabilityParam(builder));
}

void BuildFullFormat(spa_pod_builder* builder,
                     EglDrmDevice* render_device,
                     const struct spa_rectangle* resolution,
                     const struct spa_fraction* frame_rate,
                     bool device_negotiation_supported,
                     std::vector<const spa_pod*>& params) {
  for (uint32_t format : kSupportedPixelFormats) {
    bool need_fallback_format = false;
    struct spa_pod_frame frame;
    spa_pod_builder_push_object(builder, &frame, SPA_TYPE_OBJECT_Format,
                                SPA_PARAM_EnumFormat);
    BuildBaseFormatParams(builder, format, resolution, frame_rate);
    if (render_device) {
      if (device_negotiation_supported) {
        dev_t device_id = render_device->GetDeviceId();
        if (device_id != DEVICE_ID_INVALID) {
          spa_pod_builder_prop(builder, SPA_FORMAT_VIDEO_deviceId,
                               SPA_POD_PROP_FLAG_MANDATORY);
          spa_pod_builder_bytes(builder, &device_id, sizeof(device_id));
        }
      }

      auto modifiers = render_device->QueryDmaBufModifiers(format);
      if (modifiers.size()) {
        if (modifiers.size() == 1 && modifiers[0] == DRM_FORMAT_MOD_INVALID) {
          spa_pod_builder_prop(builder, SPA_FORMAT_VIDEO_modifier,
                               SPA_POD_PROP_FLAG_MANDATORY);
          spa_pod_builder_long(builder, modifiers[0]);
        } else {
          struct spa_pod_frame modifier_frame;
          spa_pod_builder_prop(
              builder, SPA_FORMAT_VIDEO_modifier,
              SPA_POD_PROP_FLAG_MANDATORY | SPA_POD_PROP_FLAG_DONT_FIXATE);
          spa_pod_builder_push_choice(builder, &modifier_frame, SPA_CHOICE_Enum,
                                      0);

          // Add the first modifier twice as the very first value is the
          // default option
          spa_pod_builder_long(builder, modifiers[0]);
          // Add modifiers from the array
          for (int64_t val : modifiers) {
            spa_pod_builder_long(builder, val);
          }
          spa_pod_builder_pop(builder, &modifier_frame);
        }

        need_fallback_format = true;
      }
    }

    params.push_back(
        static_cast<spa_pod*>(spa_pod_builder_pop(builder, &frame)));

    if (need_fallback_format) {
      spa_pod_builder_push_object(builder, &frame, SPA_TYPE_OBJECT_Format,
                                  SPA_PARAM_EnumFormat);
      BuildBaseFormatParams(builder, format, resolution, frame_rate);
      params.push_back(
          static_cast<spa_pod*>(spa_pod_builder_pop(builder, &frame)));
    }
  }
}

void ParseDeviceIdsFromJson(const char* json_string,
                            std::vector<dev_t>& device_ids) {
  struct spa_json it;
  int len;
  const char* value;
  struct spa_json obj;
  struct spa_json arr;

  spa_json_init(&it, json_string, strlen(json_string));
  if ((len = spa_json_next(&it, &value)) <= 0) {
    RTC_LOG(LS_ERROR) << "Invalid device IDs JSON value";
    return;
  }
  if (!spa_json_is_object(value, len)) {
    RTC_LOG(LS_ERROR) << "Device IDs not an object";
    return;
  }

  spa_json_enter(&it, &obj);
  while ((len = spa_json_next(&obj, &value)) > 0) {
    // Each iteration reads a key then its value.
    if ((len = spa_json_next(&obj, &value)) <= 0) {
      break;
    }

    if (!spa_json_is_array(value, len)) {
      RTC_LOG(LS_ERROR) << "available-devices is not an array";
      return;
    }

    spa_json_enter(&obj, &arr);
    while ((len = spa_json_next(&arr, &value)) > 0) {
      if (!spa_json_is_string(value, len)) {
        RTC_LOG(LS_ERROR) << "Device ID not a string";
        return;
      }

      std::vector<char> string_buf(len + 1);
      if (spa_json_parse_string(value, len, string_buf.data()) <= 0) {
        RTC_LOG(LS_ERROR) << "Invalid device ID string";
        return;
      }

      char dev_buf[sizeof(dev_t)];
      if (hex_decode(ArrayView<char>(dev_buf, sizeof(dev_t)),
                     string_buf.data()) != sizeof(dev_t)) {
        RTC_LOG(LS_ERROR) << "Invalid hex-encoded device ID";
        return;
      }

      dev_t device_id;
      memcpy(&device_id, dev_buf, sizeof(dev_t));

      RTC_LOG(LS_INFO) << "Discovered device ID " << major(device_id) << ":"
                       << minor(device_id);
      device_ids.push_back(device_id);
    }
  }
}

dev_t FindDeviceIdFromFormat(const struct spa_pod* format) {
  const struct spa_pod_prop* device_prop;
  const void* bytes;
  uint32_t size;

  device_prop = spa_pod_find_prop(format, nullptr, SPA_FORMAT_VIDEO_deviceId);
  if (device_prop == nullptr) {
    return DEVICE_ID_INVALID;
  }

  if (spa_pod_parse_object(format, SPA_TYPE_OBJECT_Format, nullptr,
                           SPA_FORMAT_VIDEO_deviceId,
                           SPA_POD_OPT_Bytes(&bytes, &size)) < 0) {
    return DEVICE_ID_INVALID;
  }

  if (size != sizeof(dev_t)) {
    return DEVICE_ID_INVALID;
  }

  return *static_cast<const dev_t*>(bytes);
}

}  // namespace webrtc
