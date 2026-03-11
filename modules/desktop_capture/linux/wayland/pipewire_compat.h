/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

/*
 *  Portions of this file are derived from PipeWire
 *  (https://gitlab.freedesktop.org/pipewire/pipewire)
 *  Used under the MIT license.
 */

#ifndef MODULES_DESKTOP_CAPTURE_LINUX_WAYLAND_PIPEWIRE_COMPAT_H_
#define MODULES_DESKTOP_CAPTURE_LINUX_WAYLAND_PIPEWIRE_COMPAT_H_

// This file contains code derived from PipeWire which uses raw pointer
// arithmetic that triggers -Wunsafe-buffer-usage.
#pragma allow_unsafe_buffers

#include <pipewire/version.h>

#if !PW_CHECK_VERSION(0, 3, 29)
#define SPA_POD_PROP_FLAG_MANDATORY (1u << 3)
#endif
#if !PW_CHECK_VERSION(0, 3, 33)
#define SPA_POD_PROP_FLAG_DONT_FIXATE (1u << 4)
#endif

#if PW_CHECK_VERSION(1, 6, 0)
#include <pipewire/capabilities.h>
#include <spa/param/dict-utils.h>
#include <spa/param/format.h>
#include <spa/param/param-types.h>
#include <spa/param/peer-utils.h>
#else
#include <spa/param/format.h>
#include <spa/pod/builder.h>
#include <spa/pod/iter.h>
#include <spa/pod/parser.h>
#include <spa/utils/dict.h>

#define SPA_PARAM_Capability 19
#define SPA_PARAM_PeerCapability 20

#define PW_CAPABILITY_DEVICE_ID_NEGOTIATION "pipewire.device-id-negotiation"
#define PW_CAPABILITY_DEVICE_IDS "pipewire.device-ids"
#define PW_CAPABILITY_DEVICE_ID "pipewire.device-id"
#define SPA_FORMAT_VIDEO_deviceId 0x20015

#define SPA_TYPE_OBJECT_PeerParam 0x4000E
#define SPA_TYPE_OBJECT_ParamDict 0x4000F

// Compatibility structures and functions for PipeWire < 1.6.0
// Copied from PipeWire source

// properties for SPA_TYPE_OBJECT_PeerParam
enum spa_peer_param {
  SPA_PEER_PARAM_START,  // id of peer as key, SPA_TYPE_Pod as value
  SPA_PEER_PARAM_END = 0xfffffffe,
};

struct spa_peer_param_info {
  uint32_t peer_id;
  const struct spa_pod* param;
};

// properties for SPA_TYPE_OBJECT_ParamDict
enum spa_param_dict {
  SPA_PARAM_DICT_START,
  // Struct(Int: n_items, (String: key, String: value)*)
  SPA_PARAM_DICT_info,
};

struct spa_param_dict_info {
  const struct spa_pod* info;
};

static inline int spa_peer_param_parse(const struct spa_pod* param,
                                       struct spa_peer_param_info* info,
                                       size_t size,
                                       void** state) {
  int res;
  const struct spa_pod_object* obj =
      reinterpret_cast<const struct spa_pod_object*>(param);
  const struct spa_pod_prop *first, *start, *cur;

  if ((res = spa_pod_parse_object(param, SPA_TYPE_OBJECT_PeerParam, NULL)) < 0)
    return res;

  first = spa_pod_prop_first(&obj->body);
  start = *state ? spa_pod_prop_next((struct spa_pod_prop*)*state) : first;

  res = 0;
  for (cur = start; spa_pod_prop_is_inside(&obj->body, obj->pod.size, cur);
       cur = spa_pod_prop_next(cur)) {
    info->peer_id = cur->key;
    info->param = &cur->value;
    *state = const_cast<void*>(reinterpret_cast<const void*>(cur));
    return 1;
  }
  return 0;
}

static inline int spa_param_dict_parse(const struct spa_pod* dict,
                                       struct spa_param_dict_info* info,
                                       size_t size) {
  memset(info, 0, size);
  return spa_pod_parse_object(dict, SPA_TYPE_OBJECT_ParamDict, NULL,
                              SPA_PARAM_DICT_info,
                              SPA_POD_PodStruct(&info->info));
}

static inline int spa_param_dict_info_parse(
    const struct spa_param_dict_info* info,
    size_t size,
    struct spa_dict* dict,
    struct spa_dict_item* items) {
  struct spa_pod_parser prs;
  uint32_t n, n_items;
  const char *key, *value;
  struct spa_pod_frame f[1];

  spa_pod_parser_pod(&prs, info->info);
  if (spa_pod_parser_push_struct(&prs, &f[0]) < 0 ||
      spa_pod_parser_get_int(&prs, reinterpret_cast<int32_t*>(&n_items)) < 0)
    return -EINVAL;

  if (items == NULL) {
    dict->n_items = n_items;
    return 0;
  }
  n_items = SPA_MIN(dict->n_items, n_items);

  for (n = 0; n < n_items; n++) {
    if (spa_pod_parser_get(&prs, SPA_POD_String(&key), SPA_POD_String(&value),
                           NULL) < 0)
      break;
    if (key == NULL || value == NULL)
      return -EINVAL;
    items[n].key = key;
    items[n].value = value;
  }
  dict->items = items;
  spa_pod_parser_pop(&prs, &f[0]);
  return 0;
}

static inline struct spa_pod* spa_param_dict_build_dict(
    struct spa_pod_builder* builder,
    uint32_t id,
    struct spa_dict* dict) {
  struct spa_pod_frame f[2];
  uint32_t i, n_items;

  spa_pod_builder_push_object(builder, &f[0], SPA_TYPE_OBJECT_ParamDict, id);

  n_items = dict ? dict->n_items : 0;

  spa_pod_builder_prop(builder, SPA_PARAM_DICT_info,
                       SPA_POD_PROP_FLAG_HINT_DICT);
  spa_pod_builder_push_struct(builder, &f[1]);
  spa_pod_builder_int(builder, n_items);
  for (i = 0; i < n_items; i++) {
    spa_pod_builder_string(builder, dict->items[i].key);
    spa_pod_builder_string(builder, dict->items[i].value);
  }
  spa_pod_builder_pop(builder, &f[1]);

  return reinterpret_cast<struct spa_pod*>(spa_pod_builder_pop(builder, &f[0]));
}
#endif

#endif  // MODULES_DESKTOP_CAPTURE_LINUX_WAYLAND_PIPEWIRE_COMPAT_H_
