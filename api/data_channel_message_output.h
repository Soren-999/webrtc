/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_DATA_CHANNEL_MESSAGE_OUTPUT_H_
#define API_DATA_CHANNEL_MESSAGE_OUTPUT_H_

#include <cstdint>
#include <string>
#include <vector>

namespace webrtc {

// NOTE: This class is still under development and may change without notice.
class DataChannelEventObserver {
 public:
  virtual ~DataChannelEventObserver() = default;

  class Message {
   public:
    enum class Direction { kSend, kReceive };
    enum class DataType { kString, kBinary };

    int64_t unix_timestamp() const { return unix_timestamp_; }
    void set_unix_timestamp(int64_t timestamp) { unix_timestamp_ = timestamp; }

    int datachannel_id() const { return datachannel_id_; }
    void set_datachannel_id(int id) { datachannel_id_ = id; }

    const std::string& label() const { return label_; }
    void set_label(const std::string& l) { label_ = l; }

    Direction direction() const { return direction_; }
    void set_direction(Direction dir) { direction_ = dir; }

    DataType data_type() const { return data_type_; }
    void set_data_type(DataType type) { data_type_ = type; }

    const std::vector<uint8_t>& data() const { return data_; }
    void set_data(const std::vector<uint8_t>& d) { data_ = d; }

   private:
    int64_t unix_timestamp_;
    int datachannel_id_;
    std::string label_;
    Direction direction_;
    DataType data_type_;
    std::vector<uint8_t> data_;
  };

  virtual void OnMessage(const Message& message) = 0;
};

}  // namespace webrtc

#endif  // API_DATA_CHANNEL_MESSAGE_OUTPUT_H_
