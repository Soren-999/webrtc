/*
 *  Copyright 2017 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "pc/jsep_transport_controller.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "absl/algorithm/container.h"
#include "absl/strings/string_view.h"
#include "api/async_dns_resolver.h"
#include "api/candidate.h"
#include "api/dtls_transport_interface.h"
#include "api/environment/environment.h"
#include "api/ice_transport_interface.h"
#include "api/jsep.h"
#include "api/local_network_access_permission.h"
#include "api/make_ref_counted.h"
#include "api/peer_connection_interface.h"
#include "api/rtc_error.h"
#include "api/rtp_parameters.h"
#include "api/scoped_refptr.h"
#include "api/sequence_checker.h"
#include "api/task_queue/pending_task_safety_flag.h"
#include "api/task_queue/task_queue_base.h"
#include "api/transport/data_channel_transport_interface.h"
#include "api/transport/ecn_marking.h"
#include "api/transport/enums.h"
#include "api/units/timestamp.h"
#include "call/payload_type.h"
#include "call/payload_type_picker.h"
#include "media/base/codec.h"
#include "media/sctp/sctp_transport_internal.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "p2p/base/ice_transport_internal.h"
#include "p2p/base/p2p_constants.h"
#include "p2p/base/packet_transport_internal.h"
#include "p2p/base/port.h"
#include "p2p/base/port_allocator.h"
#include "p2p/base/transport_description.h"
#include "p2p/base/transport_info.h"
#include "p2p/dtls/dtls_transport.h"
#include "p2p/dtls/dtls_transport_internal.h"
#include "pc/dtls_srtp_transport.h"
#include "pc/dtls_transport.h"
#include "pc/jsep_transport.h"
#include "pc/jsep_transport_collection.h"
#include "pc/rtp_transport.h"
#include "pc/rtp_transport_internal.h"
#include "pc/sctp_transport.h"
#include "pc/session_description.h"
#include "pc/transport_stats.h"
#include "rtc_base/checks.h"
#include "rtc_base/containers/flat_map.h"
#include "rtc_base/copy_on_write_buffer.h"
#include "rtc_base/logging.h"
#include "rtc_base/rtc_certificate.h"
#include "rtc_base/ssl_certificate.h"
#include "rtc_base/ssl_stream_adapter.h"
#include "rtc_base/thread.h"
#include "rtc_base/thread_annotations.h"
#include "rtc_base/trace_event.h"

namespace webrtc {

namespace {

JsepTransportDescription CreateJsepTransportDescription(
    const ContentInfo& content_info,
    const TransportInfo& transport_info,
    const std::vector<int>& encrypted_extension_ids,
    int rtp_abs_sendtime_extn_id) {
  TRACE_EVENT0("webrtc",
               "JsepTransportController::CreateJsepTransportDescription");
  const MediaContentDescription* content_desc =
      content_info.media_description();
  RTC_DCHECK(content_desc);
  bool rtcp_mux_enabled = content_info.type == MediaProtocolType::kSctp
                              ? true
                              : content_desc->rtcp_mux();

  return JsepTransportDescription(rtcp_mux_enabled, encrypted_extension_ids,
                                  rtp_abs_sendtime_extn_id,
                                  transport_info.description);
}

}  // namespace

struct JsepTransportController::TransportPlan {
  std::vector<const ContentInfo*> transports_to_create;
  flat_map<std::string, std::string> bundle_mappings;
  std::vector<std::string> transports_to_remove;
  std::vector<const ContentInfo*> active_contents;
  flat_map<std::string, std::vector<int>> encrypted_header_extension_ids;
};

JsepTransportController::JsepTransportController(
    const Environment& env,
    TaskQueueBase* signaling_thread,
    Thread* network_thread,
    PortAllocator* port_allocator,
    AsyncDnsResolverFactoryInterface* async_dns_resolver_factory,
    LocalNetworkAccessPermissionFactoryInterface* lna_permission_factory,
    PayloadTypePicker& payload_type_picker,
    Config config)
    : env_(env),
      signaling_thread_(signaling_thread),
      network_thread_(network_thread),
      port_allocator_(port_allocator),
      async_dns_resolver_factory_(async_dns_resolver_factory),
      lna_permission_factory_(lna_permission_factory),
      transports_(
          [this](absl::string_view mid, JsepTransport* transport) {
            return OnTransportChanged(mid, transport);
          },
          [this]() {
            network_thread_->PostTask(SafeTask(network_safety_flag_, [this] {
              RTC_DCHECK_RUN_ON(network_thread_);
              UpdateAggregateStates_n();
            }));
          },
          [this](std::unique_ptr<JsepTransport> transport) {
            RTC_LOG(LS_INFO)
                << "Transport destruction callback for " << transport->name()
                << " on thread " << Thread::Current();
            JsepTransport* ptr = transport.release();
            network_thread_->BlockingCall([this, ptr] {
              RTC_DCHECK_RUN_ON(network_thread_);
              RTC_LOG(LS_INFO) << "Destroying transport " << ptr->name()
                               << " on network thread " << Thread::Current();
              std::unique_ptr<JsepTransport> t(ptr);
              auto it =
                  std::remove(transports_n_.begin(), transports_n_.end(), ptr);
              transports_n_.erase(it, transports_n_.end());
              auto it2 = std::remove(active_transports_n_.begin(),
                                     active_transports_n_.end(), ptr);
              active_transports_n_.erase(it2, active_transports_n_.end());
              for (auto it3 = mid_to_transport_n_.begin();
                   it3 != mid_to_transport_n_.end();) {
                if (it3->second == ptr) {
                  it3 = mid_to_transport_n_.erase(it3);
                } else {
                  ++it3;
                }
              }
            });
          }),
      config_(std::move(config)),
      bundles_(config_.bundle_policy),
      payload_type_picker_(payload_type_picker) {
  RTC_DCHECK(signaling_thread_);
  RTC_DCHECK(network_thread_);
  // The `transport_observer` is assumed to be non-null.
  RTC_DCHECK(config_.transport_observer);
  RTC_DCHECK(config_.rtcp_handler);
  RTC_DCHECK(config_.ice_transport_factory);
  RTC_DCHECK(config_.on_dtls_handshake_error);
  RTC_DCHECK(config_.signal_ice_candidates_gathered);
  RTC_DCHECK(config_.signal_ice_connection_state);
  RTC_DCHECK(config_.signal_connection_state);
  RTC_DCHECK(config_.signal_standardized_ice_connection_state);
  RTC_DCHECK(config_.signal_ice_gathering_state);
  RTC_DCHECK(config_.signal_ice_candidate_error);
  RTC_DCHECK(config_.signal_ice_candidates_removed);
  RTC_DCHECK(config_.signal_ice_candidate_pair_changed);
}

JsepTransportController::~JsepTransportController() {
  signaling_thread_->PostTask([flag = safety_flag_] { flag->SetNotAlive(); });
  network_safety_flag_->SetNotAlive();
  // Channel destructors may try to send packets, so this needs to happen on
  // the network thread.
  RTC_DCHECK_RUN_ON(network_thread_);
  transports_.Detach();
  DestroyAllJsepTransports();
}

RTCError JsepTransportController::SetLocalDescription(
    SdpType type,
    const SessionDescription* local_desc,
    const SessionDescription* remote_desc) {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  RTC_DCHECK(local_desc);
  TRACE_EVENT0("webrtc", "JsepTransportController::SetLocalDescription");

  flat_map<const ContentGroup*, std::vector<int>>
      merged_encrypted_extension_ids;
  TransportPlan transport_plan;
  RTCError error =
      PreApplyDescription(true, type, local_desc, remote_desc,
                          merged_encrypted_extension_ids, transport_plan);
  if (!error.ok()) {
    return error;
  }

  if (ice_role_ == ICEROLE_CONTROLLING) {
    const IceRole role =
        (type == SdpType::kOffer) ? ICEROLE_CONTROLLING : ICEROLE_CONTROLLED;
    SetIceRole(role);
  }

  error = ApplyDescription(true, type, local_desc, remote_desc, transport_plan);

  if (error.ok() && type == SdpType::kAnswer) {
    bundles_.Commit();
  }
  return error;
}

RTCError JsepTransportController::SetRemoteDescription(
    SdpType type,
    const SessionDescription* local_desc,
    const SessionDescription* remote_desc) {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  RTC_DCHECK(remote_desc);
  TRACE_EVENT0("webrtc", "JsepTransportController::SetRemoteDescription");

  flat_map<const ContentGroup*, std::vector<int>>
      merged_encrypted_extension_ids;
  TransportPlan transport_plan;
  RTCError error =
      PreApplyDescription(false, type, local_desc, remote_desc,
                          merged_encrypted_extension_ids, transport_plan);
  if (!error.ok()) {
    return error;
  }

  error =
      ApplyDescription(false, type, local_desc, remote_desc, transport_plan);

  if (error.ok() && type == SdpType::kAnswer) {
    bundles_.Commit();
  }
  return error;
}

RtpTransportInternal* JsepTransportController::GetRtpTransport(
    absl::string_view mid) const {
  if (network_thread_->IsCurrent()) {
    RTC_DCHECK_RUN_ON(network_thread_);
    auto it = mid_to_transport_n_.find(std::string(mid));
    return it == mid_to_transport_n_.end() ? nullptr
                                           : it->second->rtp_transport();
  }
  RTC_DCHECK_RUN_ON(signaling_thread_);
  auto jsep_transport = GetJsepTransportForMid(mid);
  if (!jsep_transport) {
    return nullptr;
  }
  return jsep_transport->rtp_transport();
}

DataChannelTransportInterface* JsepTransportController::GetDataChannelTransport(
    const std::string& mid) const {
  if (network_thread_->IsCurrent()) {
    RTC_DCHECK_RUN_ON(network_thread_);
    auto it = mid_to_transport_n_.find(mid);
    return it == mid_to_transport_n_.end()
               ? nullptr
               : it->second->data_channel_transport();
  }
  RTC_DCHECK_RUN_ON(signaling_thread_);
  auto jsep_transport = GetJsepTransportForMid(mid);
  if (!jsep_transport) {
    return nullptr;
  }
  return jsep_transport->data_channel_transport();
}

DtlsTransportInternal* JsepTransportController::GetDtlsTransport(
    const std::string& mid) {
  if (network_thread_->IsCurrent()) {
    RTC_DCHECK_RUN_ON(network_thread_);
    auto it = mid_to_transport_n_.find(mid);
    return it == mid_to_transport_n_.end() ? nullptr
                                           : it->second->rtp_dtls_transport();
  }
  RTC_DCHECK_RUN_ON(signaling_thread_);
  auto jsep_transport = GetJsepTransportForMid(mid);
  if (!jsep_transport) {
    return nullptr;
  }
  return jsep_transport->rtp_dtls_transport();
}

scoped_refptr<DtlsTransport> JsepTransportController::LookupDtlsTransportByMid(
    const std::string& mid) {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  auto jsep_transport = GetJsepTransportForMid(mid);
  if (!jsep_transport) {
    return nullptr;
  }
  return jsep_transport->RtpDtlsTransport();
}

scoped_refptr<SctpTransport> JsepTransportController::GetSctpTransport(
    const std::string& mid) const {
  if (network_thread_->IsCurrent()) {
    RTC_DCHECK_RUN_ON(network_thread_);
    auto it = mid_to_transport_n_.find(mid);
    if (it == mid_to_transport_n_.end()) {
      return nullptr;
    }
    return it->second->SctpTransport();
  }
  RTC_DCHECK_RUN_ON(signaling_thread_);
  auto jsep_transport = GetJsepTransportForMid(mid);
  if (!jsep_transport) {
    return nullptr;
  }
  return jsep_transport->SctpTransport();
}

void JsepTransportController::SetIceConfig(const IceConfig& config) {
  ice_config_ = config;
  if (network_thread_->IsCurrent()) {
    for (auto& dtls : GetDtlsTransports()) {
      dtls->ice_transport()->SetIceConfig(config);
    }
    return;
  }
  network_thread_->BlockingCall([&, config] {
    RTC_DCHECK_RUN_ON(network_thread_);
    for (auto& dtls : GetDtlsTransports()) {
      dtls->ice_transport()->SetIceConfig(config);
    }
  });
}

void JsepTransportController::SetNeedsIceRestartFlag()
    RTC_NO_THREAD_SAFETY_ANALYSIS {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  transports_.ForEachTransport(
      [](JsepTransport& t) { t.SetNeedsIceRestartFlag(); });
}

bool JsepTransportController::NeedsIceRestart(
    const std::string& transport_name) const {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  const JsepTransport* transport = GetJsepTransportByName(transport_name);
  if (!transport) {
    return false;
  }
  return transport->needs_ice_restart();
}

std::optional<SSLRole> JsepTransportController::GetDtlsRole(
    const std::string& mid) const {
  if (network_thread_->IsCurrent()) {
    RTC_DCHECK_RUN_ON(network_thread_);
    auto it = mid_to_transport_n_.find(mid);
    if (it == mid_to_transport_n_.end()) {
      return std::nullopt;
    }
    DtlsTransportInternal* dtls = it->second->rtp_dtls_transport();
    SSLRole role;
    if (dtls && dtls->GetDtlsRole(&role)) {
      return role;
    }
    return std::nullopt;
  }

  RTC_DCHECK_RUN_ON(signaling_thread_);
  return network_thread_->BlockingCall([&] { return GetDtlsRole(mid); });
}

RTCErrorOr<PayloadType> JsepTransportController::SuggestPayloadType(
    absl::string_view mid,
    const Codec& codec) {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  JsepTransport* transport = GetJsepTransportForMid(mid);
  // Because SDP processing runs on the signal thread and Call processing
  // runs on the worker thread, we allow cross thread invocation until we
  // can clean up the thread work.
  return network_thread_->BlockingCall([&] {
    RTC_DCHECK_RUN_ON(network_thread_);
    return SuggestPayloadType_n(transport, codec);
  });
}

RTCErrorOr<PayloadType> JsepTransportController::SuggestPayloadType_n(
    JsepTransport* transport,
    const Codec& codec) {
  if (!transport) {
    // If there is no transport, there are no exclusions.
    return payload_type_picker_.SuggestMapping(codec, nullptr);
  }

  RTCErrorOr<PayloadType> local_result =
      transport->local_payload_types().LookupPayloadType(codec);
  if (local_result.ok()) {
    return local_result;
  }

  RTCErrorOr<PayloadType> remote_result =
      transport->remote_payload_types().LookupPayloadType(codec);
  if (remote_result.ok()) {
    // Try to use the remote payload type.
    RTCErrorOr<Codec> local_codec =
        transport->local_payload_types().LookupCodec(remote_result.value());
    if (local_codec.ok()) {
      // Already in use, possibly for something else.
      // Fall through to SuggestMapping.
      RTC_LOG(LS_WARNING) << "Ignoring remote suggestion of PT "
                          << static_cast<int>(remote_result.value()) << " for "
                          << codec << "; already in use";
    } else {
      // Tell the local payload type registry that we've taken this
      RTC_DCHECK(local_codec.error().type() == RTCErrorType::INVALID_PARAMETER);
      transport->local_payload_types().AddMapping(remote_result.value(), codec);
      return remote_result;
    }
  }
  return payload_type_picker_.SuggestMapping(codec,
                                             &transport->local_payload_types());
}

RTCError JsepTransportController::AddLocalMapping(absl::string_view mid,
                                                  PayloadType payload_type,
                                                  const Codec& codec) {
  std::string mid_str(mid);
  auto action = [this, mid_str, payload_type, codec]() -> RTCError {
    RTC_DCHECK_RUN_ON(network_thread_);
    auto it = mid_to_transport_n_.find(mid_str);
    if (it == mid_to_transport_n_.end()) {
      return RTCError(RTCErrorType::INVALID_PARAMETER,
                      "AddLocalMapping: no transport for mid");
    }
    return it->second->local_payload_types().AddMapping(payload_type, codec);
  };

  if (network_thread_->IsCurrent()) {
    return action();
  }
  return network_thread_->BlockingCall(action);
}

bool JsepTransportController::SetLocalCertificate(
    const scoped_refptr<RTCCertificate>& certificate) {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  if (certificate_ || !certificate) {
    return false;
  }
  certificate_ = certificate;

  transports_.ForEachTransport(
      [&](JsepTransport& t) { t.SetLocalCertificate(certificate_); });

  return network_thread_->BlockingCall([&] {
    RTC_DCHECK_RUN_ON(network_thread_);
    for (auto& dtls : GetDtlsTransports()) {
      bool set_cert_success = dtls->SetLocalCertificate(certificate_);
      RTC_DCHECK(set_cert_success);
    }
    return true;
  });
}

scoped_refptr<RTCCertificate> JsepTransportController::GetLocalCertificate(
    const std::string& transport_name) const {
  if (network_thread_->IsCurrent()) {
    RTC_DCHECK_RUN_ON(network_thread_);
    for (auto* t : active_transports_n_) {
      if (t->name() == transport_name) {
        return t->GetLocalCertificate();
      }
    }
    return nullptr;
  }
  RTC_DCHECK_RUN_ON(signaling_thread_);

  const JsepTransport* t = GetJsepTransportByName(transport_name);
  if (!t) {
    return nullptr;
  }
  return t->GetLocalCertificate();
}

std::unique_ptr<SSLCertChain> JsepTransportController::GetRemoteSSLCertChain(
    const std::string& transport_name) const {
  if (network_thread_->IsCurrent()) {
    RTC_DCHECK_RUN_ON(network_thread_);
    for (auto* t : active_transports_n_) {
      if (t->name() == transport_name) {
        auto dtls = t->rtp_dtls_transport();
        if (dtls) {
          return dtls->GetRemoteSSLCertChain();
        }
        return nullptr;
      }
    }
    return nullptr;
  }
  RTC_DCHECK_RUN_ON(signaling_thread_);

  auto jsep_transport = GetJsepTransportByName(transport_name);
  if (!jsep_transport) {
    return nullptr;
  }

  return network_thread_->BlockingCall([&] {
    RTC_DCHECK_RUN_ON(network_thread_);
    auto dtls = jsep_transport->rtp_dtls_transport();
    if (!dtls) {
      return std::unique_ptr<SSLCertChain>(nullptr);
    }
    return dtls->GetRemoteSSLCertChain();
  });
}

void JsepTransportController::MaybeStartGathering() {
  network_thread_->BlockingCall([&] {
    RTC_DCHECK_RUN_ON(network_thread_);
    MaybeStartGathering_n();
  });
}

void JsepTransportController::MaybeStartGathering_n() {
  RTC_DCHECK_RUN_ON(network_thread_);
  for (auto& dtls : GetDtlsTransports()) {
    dtls->ice_transport()->MaybeStartGathering();
  }
}

RTCError JsepTransportController::AddRemoteCandidates(
    const std::string& transport_name,
    const Candidates& candidates) RTC_NO_THREAD_SAFETY_ANALYSIS {
  if (network_thread_->IsCurrent()) {
    RTC_DCHECK_RUN_ON(network_thread_);
    RTC_DCHECK(VerifyCandidates(candidates).ok());
    for (auto* t : active_transports_n_) {
      if (t->name() == transport_name) {
        return t->AddRemoteCandidates(candidates);
      }
    }
    RTC_LOG(LS_WARNING) << "Not adding candidate because the JsepTransport "
                           "doesn't exist. Ignore it.";
    return RTCError::OK();
  }

  RTC_DCHECK_RUN_ON(signaling_thread_);
  RTC_DCHECK(VerifyCandidates(candidates).ok());
  auto jsep_transport = GetJsepTransportByName(transport_name);
  if (!jsep_transport) {
    RTC_LOG(LS_WARNING) << "Not adding candidate because the JsepTransport "
                           "doesn't exist. Ignore it.";
    return RTCError::OK();
  }
  return network_thread_->BlockingCall([&] {
    RTC_DCHECK_RUN_ON(network_thread_);
    return jsep_transport->AddRemoteCandidates(candidates);
  });
}

bool JsepTransportController::RemoveRemoteCandidate(const IceCandidate* c)
    RTC_NO_THREAD_SAFETY_ANALYSIS {
  std::string mid = c->sdp_mid();
  if (!VerifyCandidate(c->candidate()).ok() || mid.empty()) {
    RTC_LOG(LS_ERROR) << "Candidate invalid or missing sdp_mid: "
                      << c->candidate().ToSensitiveString();
    return false;
  }

  if (network_thread_->IsCurrent()) {
    RTC_DCHECK_RUN_ON(network_thread_);
    auto it = mid_to_transport_n_.find(mid);
    if (it == mid_to_transport_n_.end()) {
      RTC_LOG(LS_WARNING) << "No Transport for mid=" << mid;
      return false;
    }
    auto* jsep_transport = it->second;
    DtlsTransportInternal* dtls =
        c->candidate().component() == ICE_CANDIDATE_COMPONENT_RTP
            ? jsep_transport->rtp_dtls_transport()
            : jsep_transport->rtcp_dtls_transport();
    if (dtls) {
      dtls->ice_transport()->RemoveRemoteCandidate(c->candidate());
    }
    return true;
  }

  RTC_DCHECK_RUN_ON(signaling_thread_);
  JsepTransport* jsep_transport = GetJsepTransportForMid(mid);
  if (!jsep_transport) {
    RTC_LOG(LS_WARNING) << "No Transport for mid=" << mid;
    return false;
  }
  return network_thread_->BlockingCall([&] {
    RTC_DCHECK_RUN_ON(network_thread_);
    DtlsTransportInternal* dtls =
        c->candidate().component() == ICE_CANDIDATE_COMPONENT_RTP
            ? jsep_transport->rtp_dtls_transport()
            : jsep_transport->rtcp_dtls_transport();
    if (dtls) {
      dtls->ice_transport()->RemoveRemoteCandidate(c->candidate());
    }
    return true;
  });
}

bool JsepTransportController::GetStats(absl::string_view transport_name,
                                       TransportStats* stats) const {
  if (network_thread_->IsCurrent()) {
    RTC_DCHECK_RUN_ON(network_thread_);
    for (auto* t : active_transports_n_) {
      if (t->name() == transport_name) {
        return t->GetStats(stats);
      }
    }
    return false;
  }

  RTC_DCHECK_RUN_ON(signaling_thread_);

  const JsepTransport* transport = GetJsepTransportByName(transport_name);
  if (!transport) {
    return false;
  }
  return network_thread_->BlockingCall([&] {
    RTC_DCHECK_RUN_ON(network_thread_);
    return transport->GetStats(stats);
  });
}

RTCError JsepTransportController::RollbackTransports() {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  bundles_.Rollback();
  auto result = transports_.RollbackTransports();
  if (!result.first) {
    LOG_AND_RETURN_ERROR(RTCErrorType::INTERNAL_ERROR,
                         "Failed to roll back transport state.");
  }

  std::vector<JsepTransport*> active_transports;
  transports_.ForEachActiveTransport(
      [&](JsepTransport& t) { active_transports.push_back(&t); });
  std::vector<JsepTransport*> all_transports;
  transports_.ForEachTransport(
      [&](JsepTransport& t) { all_transports.push_back(&t); });

  auto mid_to_transport = transports_.GetMidToTransportMap();

  network_thread_->BlockingCall([&] {
    RTC_DCHECK_RUN_ON(network_thread_);
    active_transports_n_ = active_transports;
    transports_n_ = all_transports;
    mid_to_transport_n_ = mid_to_transport;
    UpdateAggregateStates_n();
  });

  // Destruction on network thread. Can be async.
  if (!result.second.empty()) {
    network_thread_->BlockingCall([&] {
      RTC_DCHECK_RUN_ON(network_thread_);
      result.second.clear();
    });
  }
  return RTCError::OK();
}

scoped_refptr<IceTransportInterface>
JsepTransportController::CreateIceTransport(const std::string& transport_name,
                                            bool rtcp) {
  int component =
      rtcp ? ICE_CANDIDATE_COMPONENT_RTCP : ICE_CANDIDATE_COMPONENT_RTP;

  IceTransportInit init(env_);
  init.set_port_allocator(port_allocator_);
  init.set_async_dns_resolver_factory(async_dns_resolver_factory_);
  init.set_lna_permission_factory(lna_permission_factory_);
  scoped_refptr<IceTransportInterface> transport =
      config_.ice_transport_factory->CreateIceTransport(
          transport_name, component, std::move(init));

  // Ideally all of the below should be done as part of construction. That way
  // construction could happen on one thread and then safely be used on another
  // without there being an inherent race in the interface.
  IceTransportInternal* internal = transport->internal();

  internal->AddGatheringStateCallback(this,
                                      [this](IceTransportInternal* transport) {
                                        RTC_DCHECK_RUN_ON(network_thread_);
                                        OnTransportGatheringState_n(transport);
                                      });
  internal->SubscribeCandidateGathered(
      [this](IceTransportInternal* transport, const Candidate& candidate) {
        RTC_DCHECK_RUN_ON(network_thread_);
        OnTransportCandidateGathered_n(transport, candidate);
      });
  internal->SetCandidateErrorCallback(
      [this](IceTransportInternal* transport,
             const IceCandidateErrorEvent& error) {
        RTC_DCHECK_RUN_ON(network_thread_);
        OnTransportCandidateError_n(transport, error);
      });
  internal->SetCandidatesRemovedCallback(
      [this](IceTransportInternal* transport, const Candidates& candidates) {
        RTC_DCHECK_RUN_ON(network_thread_);
        OnTransportCandidatesRemoved_n(transport, candidates);
      });
  internal->SubscribeRoleConflict([this](IceTransportInternal* transport) {
    RTC_DCHECK_RUN_ON(network_thread_);
    OnTransportRoleConflict_n(transport);
  });
  internal->SubscribeIceTransportStateChanged(
      [this](IceTransportInternal* transport) {
        RTC_DCHECK_RUN_ON(network_thread_);
        OnTransportStateChanged_n(transport);
      });
  internal->SetCandidatePairChangeCallback(
      [this](const CandidatePairChangeEvent& event) {
        RTC_DCHECK_RUN_ON(network_thread_);
        OnTransportCandidatePairChanged_n(event);
      });

  internal->SetIceRole(ice_role_);
  internal->SetIceConfig(ice_config_);

  return transport;
}

std::unique_ptr<DtlsTransportInternal>
JsepTransportController::CreateDtlsTransport(const ContentInfo& content_info,
                                             bool rtcp) {
  RTC_DCHECK_RUN_ON(network_thread_);

  scoped_refptr<IceTransportInterface> ice =
      CreateIceTransport(content_info.mid(), rtcp);
  std::unique_ptr<DtlsTransportInternal> dtls =
      config_.dtls_transport_factory
          ? config_.dtls_transport_factory->CreateDtlsTransport(
                std::move(ice), config_.crypto_options, config_.ssl_max_version)
          : std::make_unique<DtlsTransportInternalImpl>(
                env_, std::move(ice), config_.crypto_options,
                config_.ssl_max_version);

  // Ideally all of the below should be done as part of construction. That way
  // construction could happen on one thread and then safely be used on another
  // without there being an inherent race in the interface.
  if (certificate_) {
    bool set_cert_success = dtls->SetLocalCertificate(certificate_);
    RTC_DCHECK(set_cert_success);
  }

  // Connect to signals offered by the DTLS and ICE transport.
  dtls->SubscribeWritableState(this,
                               [this](PacketTransportInternal* transport) {
                                 RTC_DCHECK_RUN_ON(network_thread_);
                                 OnTransportWritableState_n(transport);
                               });
  dtls->SubscribeReceivingState([this](PacketTransportInternal* transport) {
    RTC_DCHECK_RUN_ON(network_thread_);
    OnTransportReceivingState_n(transport);
  });
  dtls->SubscribeDtlsHandshakeError(
      [this](SSLHandshakeError error) { OnDtlsHandshakeError(error); });
  return dtls;
}

std::unique_ptr<RtpTransport>
JsepTransportController::CreateUnencryptedRtpTransport(
    const std::string& transport_name,
    std::unique_ptr<PacketTransportInternal> rtp_packet_transport,
    std::unique_ptr<PacketTransportInternal> rtcp_packet_transport) {
  RTC_DCHECK_RUN_ON(network_thread_);
  auto unencrypted_rtp_transport = std::make_unique<RtpTransport>(
      rtcp_packet_transport == nullptr, env_.field_trials());
  unencrypted_rtp_transport->SetRtpPacketTransportOwned(
      std::move(rtp_packet_transport));
  if (rtcp_packet_transport) {
    unencrypted_rtp_transport->SetRtcpPacketTransportOwned(
        std::move(rtcp_packet_transport));
  }
  return unencrypted_rtp_transport;
}

std::unique_ptr<DtlsSrtpTransport>
JsepTransportController::CreateDtlsSrtpTransport(
    const std::string& transport_name,
    std::unique_ptr<DtlsTransportInternal> rtp_dtls_transport,
    std::unique_ptr<DtlsTransportInternal> rtcp_dtls_transport) {
  RTC_DCHECK_RUN_ON(network_thread_);
  auto dtls_srtp_transport = std::make_unique<DtlsSrtpTransport>(
      rtcp_dtls_transport == nullptr, env_.field_trials());
  if (config_.enable_external_auth) {
    dtls_srtp_transport->EnableExternalAuth();
  }

  dtls_srtp_transport->SetDtlsTransportsOwned(std::move(rtp_dtls_transport),
                                              std::move(rtcp_dtls_transport));
  // Capturing this in the callback because JsepTransportController will always
  // outlive the DtlsSrtpTransport.
  dtls_srtp_transport->SetOnDtlsStateChange([this]() {
    RTC_DCHECK_RUN_ON(this->network_thread_);
    this->UpdateAggregateStates_n();
  });
  return dtls_srtp_transport;
}

std::unique_ptr<RtpTransport> JsepTransportController::CreateRtpTransport(
    const std::string& transport_name,
    std::unique_ptr<DtlsTransportInternal> rtp_dtls_transport,
    std::unique_ptr<DtlsTransportInternal> rtcp_dtls_transport) {
  RTC_DCHECK_RUN_ON(network_thread_);
  std::unique_ptr<RtpTransport> rtp_transport;
  if (config_.disable_encryption) {
    RTC_LOG(LS_INFO)
        << "Creating UnencryptedRtpTransport, because encryption is disabled.";
    rtp_transport = CreateUnencryptedRtpTransport(
        transport_name, std::move(rtp_dtls_transport),
        std::move(rtcp_dtls_transport));
  } else {
    RTC_LOG(LS_INFO) << "Creating DtlsSrtpTransport.";
    rtp_transport =
        CreateDtlsSrtpTransport(transport_name, std::move(rtp_dtls_transport),
                                std::move(rtcp_dtls_transport));
  }

  rtp_transport->SubscribeRtcpPacketReceived(
      this, [this](CopyOnWriteBuffer packet,
                   std::optional<Timestamp> arrival_time, EcnMarking ecn) {
        RTC_DCHECK_RUN_ON(network_thread_);
        OnRtcpPacketReceived_n(std::move(packet), arrival_time, ecn);
      });
  rtp_transport->SetUnDemuxableRtpPacketReceivedHandler(
      [this](RtpPacketReceived& packet) {
        RTC_DCHECK_RUN_ON(network_thread_);
        OnUnDemuxableRtpPacketReceived_n(packet);
      });
  return rtp_transport;
}

std::vector<DtlsTransportInternal*>
JsepTransportController::GetDtlsTransports() {
  RTC_DCHECK_RUN_ON(network_thread_);
  std::vector<DtlsTransportInternal*> dtls_transports;
  for (auto* t : transports_n_) {
    if (t->rtp_dtls_transport()) {
      dtls_transports.push_back(t->rtp_dtls_transport());
    }
    if (t->rtcp_dtls_transport()) {
      dtls_transports.push_back(t->rtcp_dtls_transport());
    }
  }
  return dtls_transports;
}

std::vector<DtlsTransportInternal*>
JsepTransportController::GetActiveDtlsTransports() {
  RTC_DCHECK_RUN_ON(network_thread_);
  std::vector<DtlsTransportInternal*> dtls_transports;
  for (auto* t : active_transports_n_) {
    if (t->rtp_dtls_transport()) {
      dtls_transports.push_back(t->rtp_dtls_transport());
    }
    if (t->rtcp_dtls_transport()) {
      dtls_transports.push_back(t->rtcp_dtls_transport());
    }
  }
  return dtls_transports;
}

void JsepTransportController::CalculateTransportPlan(
    const SessionDescription* description,
    const flat_map<const ContentGroup*, std::vector<int>>&
        merged_encrypted_extension_ids,
    TransportPlan& plan) {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  for (const ContentInfo& content_info : description->contents()) {
    if (content_info.rejected) {
      UpdateBundlesForRejection(content_info, plan.transports_to_remove);
      continue;
    }

    if (bundles_.IsFirstMidInGroup(content_info.mid())) {
      plan.transports_to_create.push_back(&content_info);
      plan.active_contents.push_back(&content_info);
    } else {
      const ContentGroup* group = bundles_.LookupGroupByMid(content_info.mid());
      if (group && group->FirstContentName()) {
        plan.bundle_mappings[content_info.mid()] = *group->FirstContentName();
      }
    }

    const ContentGroup* group = bundles_.LookupGroupByMid(content_info.mid());
    bool is_follower = group && group->FirstContentName() &&
                       content_info.mid() != *group->FirstContentName();

    if (!is_follower) {
      if (group && content_info.mid() == *group->FirstContentName()) {
        auto it = merged_encrypted_extension_ids.find(group);
        if (it != merged_encrypted_extension_ids.end()) {
          plan.encrypted_header_extension_ids[content_info.mid()] = it->second;
        }
      } else {
        plan.encrypted_header_extension_ids[content_info.mid()] =
            GetEncryptedHeaderExtensionIds(content_info);
      }
    }
  }
}

RTCError JsepTransportController::PreApplyDescription(
    bool local,
    SdpType type,
    const SessionDescription* local_desc,
    const SessionDescription* remote_desc,
    flat_map<const ContentGroup*, std::vector<int>>&
        merged_encrypted_extension_ids,
    TransportPlan& transport_plan) {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  RTCError error =
      ValidateAndMaybeUpdateBundleGroups(local, type, local_desc, remote_desc);
  if (!error.ok()) {
    return error;
  }

  const SessionDescription* description = local ? local_desc : remote_desc;

  if (!bundles_.bundle_groups().empty()) {
    merged_encrypted_extension_ids =
        MergeEncryptedHeaderExtensionIdsForBundles(description);
  }

  CalculateTransportPlan(description, merged_encrypted_extension_ids,
                         transport_plan);

  return RTCError::OK();
}

void JsepTransportController::SetIceRole(IceRole ice_role) {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  ice_role_ = ice_role;
  network_thread_->BlockingCall([&] {
    RTC_DCHECK_RUN_ON(network_thread_);
    SetIceRole_n(ice_role);
  });
}

RTCError JsepTransportController::ApplyDescription(
    bool local,
    SdpType type,
    const SessionDescription* local_desc,
    const SessionDescription* remote_desc,
    const TransportPlan& transport_plan) {
  TRACE_EVENT0("webrtc", "JsepTransportController::ApplyDescription");

  const SessionDescription* description = local ? local_desc : remote_desc;
  RTC_DCHECK(description);

  for (const auto& mid : transport_plan.transports_to_remove) {
    auto destroyed = transports_.RemoveTransportForMid(mid);
    if (destroyed) {
      network_thread_->BlockingCall([&] {
        RTC_DCHECK_RUN_ON(network_thread_);
        destroyed = nullptr;
      });
    }
  }

  RTCError error;
  for (const ContentInfo* content_info : transport_plan.transports_to_create) {
    error = MaybeCreateJsepTransport(*content_info);
    if (!error.ok()) {
      return error;
    }
  }

  // Sync active and all transports to network thread before configuration.

  {
    std::vector<JsepTransport*> active_transports;

    transports_.ForEachActiveTransport(
        [&](JsepTransport& t) { active_transports.push_back(&t); });

    std::vector<JsepTransport*> all_transports;

    transports_.ForEachTransport(
        [&](JsepTransport& t) { all_transports.push_back(&t); });

    auto mid_to_transport = transports_.GetMidToTransportMap();

    network_thread_->BlockingCall([&] {
      RTC_DCHECK_RUN_ON(network_thread_);
      active_transports_n_ = active_transports;
      transports_n_ = all_transports;
      mid_to_transport_n_ = mid_to_transport;
      UpdateAggregateStates_n();
    });
  }

  RTC_DCHECK(description->contents().size() ==
             description->transport_infos().size());
  for (size_t i = 0; i < description->contents().size(); ++i) {
    const ContentInfo& content_info = description->contents()[i];
    const TransportInfo& transport_info = description->transport_infos()[i];

    if (content_info.rejected) {
      continue;
    }

    auto it = transport_plan.bundle_mappings.find(content_info.mid());
    if (it != transport_plan.bundle_mappings.end()) {
      JsepTransport* leader_transport = GetJsepTransportByName(it->second);
      if (!leader_transport) {
        return RTCError(RTCErrorType::INVALID_PARAMETER,
                        "Failed to find leader transport");
      }
      if (!transports_.SetTransportForMid(content_info.mid(),
                                          leader_transport)) {
        return RTCError(RTCErrorType::INVALID_PARAMETER,
                        "Failed to process the bundled m= section with "
                        "mid='" +
                            content_info.mid() + "'.");
      }
      continue;
    }

    error = ValidateContent(content_info);
    if (!error.ok()) {
      return error;
    }

    std::vector<int> extension_ids;
    auto ext_it =
        transport_plan.encrypted_header_extension_ids.find(content_info.mid());
    if (ext_it != transport_plan.encrypted_header_extension_ids.end()) {
      extension_ids = ext_it->second;
    }

    int rtp_abs_sendtime_extn_id =
        GetRtpAbsSendTimeHeaderExtensionId(content_info);

    JsepTransport* transport = GetJsepTransportForMid(content_info.mid());
    if (!transport) {
      LOG_AND_RETURN_ERROR(
          RTCErrorType::INVALID_PARAMETER,
          "Could not find transport for m= section with mid='" +
              content_info.mid() + "'");
    }

    SetIceRole(DetermineIceRole(transport, transport_info, type, local));

    JsepTransportDescription jsep_description = CreateJsepTransportDescription(
        content_info, transport_info, extension_ids, rtp_abs_sendtime_extn_id);

    if (local) {
      error = network_thread_->BlockingCall([&] {
        return transport->SetLocalJsepTransportDescription(jsep_description,
                                                           type);
      });
    } else {
      error = network_thread_->BlockingCall([&] {
        return transport->SetRemoteJsepTransportDescription(jsep_description,
                                                            type);
      });
    }

    if (!error.ok()) {
      LOG_AND_RETURN_ERROR(
          RTCErrorType::INVALID_PARAMETER,
          "Failed to apply the description for m= section with mid='" +
              content_info.mid() + "': " + error.message());
    }
    error = network_thread_->BlockingCall([&] {
      return transport->RecordPayloadTypes(local, type, content_info);
    });
    if (!error.ok()) {
      RTC_LOG(LS_ERROR) << "RecordPayloadTypes failed: "
                        << ToString(error.type()) << " - " << error.message();
      return error;
    }
  }
  if (type == SdpType::kAnswer) {
    auto destroyed = transports_.CommitTransports();
    if (!destroyed.empty()) {
      network_thread_->BlockingCall([&] {
        RTC_DCHECK_RUN_ON(network_thread_);
        destroyed.clear();
      });
    }
  }

  // Sync again.
  {
    std::vector<JsepTransport*> active_transports;
    transports_.ForEachActiveTransport(
        [&](JsepTransport& t) { active_transports.push_back(&t); });
    std::vector<JsepTransport*> all_transports;
    transports_.ForEachTransport(
        [&](JsepTransport& t) { all_transports.push_back(&t); });

    auto mid_to_transport = transports_.GetMidToTransportMap();

    network_thread_->BlockingCall([&] {
      RTC_DCHECK_RUN_ON(network_thread_);
      active_transports_n_ = active_transports;
      transports_n_ = all_transports;
      mid_to_transport_n_ = mid_to_transport;
      UpdateAggregateStates_n();
    });
  }
  return RTCError::OK();
}

RTCError JsepTransportController::ValidateAndMaybeUpdateBundleGroups(
    bool local,
    SdpType type,
    const SessionDescription* local_desc,
    const SessionDescription* remote_desc) {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  const SessionDescription* description = local ? local_desc : remote_desc;

  RTC_DCHECK(description);

  std::vector<const ContentGroup*> new_bundle_groups =
      description->GetGroupsByName(GROUP_TYPE_BUNDLE);
  // Verify `new_bundle_groups`.
  std::map<std::string, const ContentGroup*> new_bundle_groups_by_mid;
  for (const ContentGroup* new_bundle_group : new_bundle_groups) {
    for (const std::string& content_name : new_bundle_group->content_names()) {
      // The BUNDLE group must not contain a MID that is a member of a different
      // BUNDLE group, or that contains the same MID multiple times.
      if (new_bundle_groups_by_mid.find(content_name) !=
          new_bundle_groups_by_mid.end()) {
        return RTCError(RTCErrorType::INVALID_PARAMETER,
                        "A BUNDLE group contains a MID='" + content_name +
                            "' that is already in a BUNDLE group.");
      }
      new_bundle_groups_by_mid.insert(
          std::make_pair(content_name, new_bundle_group));
      // The BUNDLE group must not contain a MID that no m= section has.
      if (!description->GetContentByName(content_name)) {
        return RTCError(RTCErrorType::INVALID_PARAMETER,
                        "A BUNDLE group contains a MID='" + content_name +
                            "' matching no m= section.");
      }
    }
  }

  if (type == SdpType::kOffer) {
    // For an offer, we need to verify that there is not a conflicting mapping
    // between existing and new bundle groups. For example, if the existing
    // groups are [[1,2],[3,4]] and new are [[1,3],[2,4]] or [[1,2,3,4]], or
    // vice versa. Switching things around like this requires a separate offer
    // that removes the relevant sections from their group, as per RFC 8843,
    // section 7.5.2.
    std::map<const ContentGroup*, const ContentGroup*>
        new_bundle_groups_by_existing_bundle_groups;
    std::map<const ContentGroup*, const ContentGroup*>
        existing_bundle_groups_by_new_bundle_groups;
    for (const ContentGroup* new_bundle_group : new_bundle_groups) {
      for (const std::string& mid : new_bundle_group->content_names()) {
        ContentGroup* existing_bundle_group = bundles_.LookupGroupByMid(mid);
        if (!existing_bundle_group) {
          continue;
        }
        auto it = new_bundle_groups_by_existing_bundle_groups.find(
            existing_bundle_group);
        if (it != new_bundle_groups_by_existing_bundle_groups.end() &&
            it->second != new_bundle_group) {
          return RTCError(RTCErrorType::INVALID_PARAMETER,
                          "MID " + mid + " in the offer has changed group.");
        }
        new_bundle_groups_by_existing_bundle_groups.insert(
            std::make_pair(existing_bundle_group, new_bundle_group));
        it = existing_bundle_groups_by_new_bundle_groups.find(new_bundle_group);
        if (it != existing_bundle_groups_by_new_bundle_groups.end() &&
            it->second != existing_bundle_group) {
          return RTCError(RTCErrorType::INVALID_PARAMETER,
                          "MID " + mid + " in the offer has changed group.");
        }
        existing_bundle_groups_by_new_bundle_groups.insert(
            std::make_pair(new_bundle_group, existing_bundle_group));
      }
    }
  } else if (type == SdpType::kAnswer) {
    if ((local && remote_desc) || (!local && local_desc)) {
      std::vector<const ContentGroup*> offered_bundle_groups =
          local ? remote_desc->GetGroupsByName(GROUP_TYPE_BUNDLE)
                : local_desc->GetGroupsByName(GROUP_TYPE_BUNDLE);

      std::map<std::string, const ContentGroup*> offered_bundle_groups_by_mid;
      for (const ContentGroup* offered_bundle_group : offered_bundle_groups) {
        for (const std::string& content_name :
             offered_bundle_group->content_names()) {
          offered_bundle_groups_by_mid[content_name] = offered_bundle_group;
        }
      }

      std::map<const ContentGroup*, const ContentGroup*>
          new_bundle_groups_by_offered_bundle_groups;
      for (const ContentGroup* new_bundle_group : new_bundle_groups) {
        if (!new_bundle_group->FirstContentName()) {
          // Empty groups could be a subset of any group.
          continue;
        }
        // The group in the answer (new_bundle_group) must have a corresponding
        // group in the offer (original_group), because the answer groups may
        // only be subsets of the offer groups.
        auto it = offered_bundle_groups_by_mid.find(
            *new_bundle_group->FirstContentName());
        if (it == offered_bundle_groups_by_mid.end()) {
          return RTCError(RTCErrorType::INVALID_PARAMETER,
                          "A BUNDLE group was added in the answer that did not "
                          "exist in the offer.");
        }
        const ContentGroup* offered_bundle_group = it->second;
        if (new_bundle_groups_by_offered_bundle_groups.find(
                offered_bundle_group) !=
            new_bundle_groups_by_offered_bundle_groups.end()) {
          return RTCError(RTCErrorType::INVALID_PARAMETER,
                          "A MID in the answer has changed group.");
        }
        new_bundle_groups_by_offered_bundle_groups.insert(
            std::make_pair(offered_bundle_group, new_bundle_group));
        for (const std::string& content_name :
             new_bundle_group->content_names()) {
          it = offered_bundle_groups_by_mid.find(content_name);
          // The BUNDLE group in answer should be a subset of offered group.
          if (it == offered_bundle_groups_by_mid.end() ||
              it->second != offered_bundle_group) {
            return RTCError(RTCErrorType::INVALID_PARAMETER,
                            "A BUNDLE group in answer contains a MID='" +
                                content_name +
                                "' that was not in the offered group.");
          }
        }
      }

      for (const auto& bundle_group : bundles_.bundle_groups()) {
        for (const std::string& content_name : bundle_group->content_names()) {
          // An answer that removes m= sections from pre-negotiated BUNDLE group
          // without rejecting it, is invalid.
          auto it = new_bundle_groups_by_mid.find(content_name);
          if (it == new_bundle_groups_by_mid.end()) {
            auto* content_info = description->GetContentByName(content_name);
            if (!content_info || !content_info->rejected) {
              return RTCError(RTCErrorType::INVALID_PARAMETER,
                              "Answer cannot remove m= section with mid='" +
                                  content_name +
                                  "' from already-established BUNDLE group.");
            }
          }
        }
      }
    }
  }

  if (config_.bundle_policy ==
          PeerConnectionInterface::kBundlePolicyMaxBundle &&
      !description->HasGroup(GROUP_TYPE_BUNDLE) &&
      description->contents().size() > 1) {
    return RTCError(RTCErrorType::INVALID_PARAMETER,
                    "max-bundle is used but no bundle group found.");
  }

  bundles_.Update(description, type);

  for (const auto& bundle_group : bundles_.bundle_groups()) {
    if (!bundle_group->FirstContentName())
      continue;

    // The first MID in a BUNDLE group is BUNDLE-tagged.
    auto bundled_content =
        description->GetContentByName(*bundle_group->FirstContentName());
    if (!bundled_content) {
      return RTCError(
          RTCErrorType::INVALID_PARAMETER,
          "An m= section associated with the BUNDLE-tag doesn't exist.");
    }

    // If the `bundled_content` is rejected, other contents in the bundle group
    // must also be rejected.
    if (bundled_content->rejected) {
      for (const auto& content_name : bundle_group->content_names()) {
        auto other_content = description->GetContentByName(content_name);
        if (!other_content->rejected) {
          return RTCError(RTCErrorType::INVALID_PARAMETER,
                          "The m= section with mid='" + content_name +
                              "' should be rejected.");
        }
      }
    }
  }
  return RTCError::OK();
}

RTCError JsepTransportController::ValidateContent(
    const ContentInfo& content_info) {
  if (config_.rtcp_mux_policy ==
          PeerConnectionInterface::kRtcpMuxPolicyRequire &&
      content_info.type == MediaProtocolType::kRtp &&
      !content_info.bundle_only &&
      !content_info.media_description()->rtcp_mux()) {
    return RTCError(RTCErrorType::INVALID_PARAMETER,
                    "The m= section with mid='" + content_info.mid() +
                        "' is invalid. RTCP-MUX is not "
                        "enabled when it is required.");
  }
  return RTCError::OK();
}

void JsepTransportController::UpdateBundlesForRejection(
    const ContentInfo& content_info,
    std::vector<std::string>& transports_to_remove) {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  // If the content is rejected, let the
  // BaseChannel/SctpTransport change the RtpTransport/DtlsTransport first,
  // then destroy the JsepTransport.
  ContentGroup* bundle_group = bundles_.LookupGroupByMid(content_info.mid());
  if (bundle_group && !bundle_group->content_names().empty() &&
      content_info.mid() == *bundle_group->FirstContentName()) {
    // Rejecting a BUNDLE group's first mid means we are rejecting the entire
    // group.
    for (const auto& content_name : bundle_group->content_names()) {
      transports_to_remove.push_back(content_name);
    }
    // Delete the BUNDLE group.
    bundles_.DeleteGroup(bundle_group);
  } else {
    transports_to_remove.push_back(content_info.mid());
    if (bundle_group) {
      // Remove the rejected content from the `bundle_group`.
      bundles_.DeleteMid(bundle_group, content_info.mid());
    }
  }
}

std::vector<int> JsepTransportController::GetEncryptedHeaderExtensionIds(
    const ContentInfo& content_info) {
  const MediaContentDescription* content_desc =
      content_info.media_description();

  if (!config_.crypto_options.srtp.enable_encrypted_rtp_header_extensions) {
    return std::vector<int>();
  }

  std::vector<int> encrypted_header_extension_ids;
  for (const auto& extension : content_desc->rtp_header_extensions()) {
    if (!extension.encrypt) {
      continue;
    }
    if (!absl::c_linear_search(encrypted_header_extension_ids, extension.id)) {
      encrypted_header_extension_ids.push_back(extension.id);
    }
  }
  return encrypted_header_extension_ids;
}

flat_map<const ContentGroup*, std::vector<int>>
JsepTransportController::MergeEncryptedHeaderExtensionIdsForBundles(
    const SessionDescription* description) {
  RTC_DCHECK_RUN_ON(signaling_thread_);
  flat_map<const ContentGroup*, std::vector<int>> merged_extension_ids;
  // Union the encrypted header IDs in the group when bundle is enabled.
  for (const ContentInfo& content_info : description->contents()) {
    auto group = bundles_.LookupGroupByMid(content_info.mid());
    if (!group)
      continue;
    // Get or create list of IDs for the BUNDLE group.
    std::vector<int>& merged_ids = merged_extension_ids[group];
    // Add IDs not already in the list.
    std::vector<int> extension_ids =
        GetEncryptedHeaderExtensionIds(content_info);
    for (int id : extension_ids) {
      if (!absl::c_linear_search(merged_ids, id)) {
        merged_ids.push_back(id);
      }
    }
  }
  return merged_extension_ids;
}

int JsepTransportController::GetRtpAbsSendTimeHeaderExtensionId(
    const ContentInfo& content_info) {
  if (!config_.enable_external_auth) {
    return -1;
  }

  const MediaContentDescription* content_desc =
      content_info.media_description();

  const RtpExtension* send_time_extension =
      RtpExtension::FindHeaderExtensionByUri(
          content_desc->rtp_header_extensions(), RtpExtension::kAbsSendTimeUri,
          config_.crypto_options.srtp.enable_encrypted_rtp_header_extensions
              ? RtpExtension::kPreferEncryptedExtension
              : RtpExtension::kDiscardEncryptedExtension);
  return send_time_extension ? send_time_extension->id : -1;
}

const JsepTransport* JsepTransportController::GetJsepTransportForMid(
    const std::string& mid) const {
  return transports_.GetTransportForMid(mid);
}

JsepTransport* JsepTransportController::GetJsepTransportForMid(
    const std::string& mid) {
  return transports_.GetTransportForMid(mid);
}
const JsepTransport* JsepTransportController::GetJsepTransportForMid(
    absl::string_view mid) const {
  return transports_.GetTransportForMid(mid);
}

JsepTransport* JsepTransportController::GetJsepTransportForMid(
    absl::string_view mid) {
  return transports_.GetTransportForMid(mid);
}

const JsepTransport* JsepTransportController::GetJsepTransportByName(
    absl::string_view transport_name) const {
  return transports_.GetTransportByName(transport_name);
}

JsepTransport* JsepTransportController::GetJsepTransportByName(
    absl::string_view transport_name) {
  return transports_.GetTransportByName(transport_name);
}

std::unique_ptr<JsepTransport> JsepTransportController::CreateJsepTransport(

    const ContentInfo& content_info) {
  RTC_DCHECK_RUN_ON(signaling_thread_);

  return network_thread_->BlockingCall([&] {
    RTC_DCHECK_RUN_ON(network_thread_);

    std::unique_ptr<DtlsTransportInternal> rtp_dtls_transport =

        CreateDtlsTransport(content_info, /*rtcp=*/false);

    DtlsTransportInternal* rtp_dtls_transport_ptr = rtp_dtls_transport.get();

    std::unique_ptr<DtlsTransportInternal> rtcp_dtls_transport;

    if (config_.rtcp_mux_policy !=

            PeerConnectionInterface::kRtcpMuxPolicyRequire &&

        content_info.type == MediaProtocolType::kRtp) {
      rtcp_dtls_transport = CreateDtlsTransport(content_info, /*rtcp=*/true);
    }

    std::unique_ptr<RtpTransport> rtp_transport = CreateRtpTransport(

        content_info.mid(), std::move(rtp_dtls_transport),

        std::move(rtcp_dtls_transport));

    std::unique_ptr<SctpTransportInternal> sctp_transport;

    if (config_.sctp_factory) {
      sctp_transport = config_.sctp_factory->CreateSctpTransport(

          env_, rtp_dtls_transport_ptr);
    }

    scoped_refptr<DtlsTransport> dtls_transport =

        make_ref_counted<DtlsTransport>(rtp_dtls_transport_ptr);

    auto jsep_transport = std::make_unique<JsepTransport>(
        certificate_, std::move(rtp_transport), std::move(dtls_transport),
        std::move(sctp_transport),
        [this]() {
          network_thread_->PostTask(SafeTask(network_safety_flag_, [this] {
            RTC_DCHECK_RUN_ON(network_thread_);
            UpdateAggregateStates_n();
          }));
        },
        payload_type_picker_, network_thread_);
    return jsep_transport;
  });
}

RTCError JsepTransportController::MaybeCreateJsepTransport(
    const ContentInfo& content_info) {
  JsepTransport* transport = GetJsepTransportByName(content_info.mid());
  if (transport) {
    return RTCError::OK();
  }

  std::unique_ptr<JsepTransport> jsep_transport =
      CreateJsepTransport(content_info);

  // Object hierarchy for objects injected into JsepTransport:
  //
  //  rtp_transport
  //    -> dtls_srtp_transport / unencrypted_rtp_transport
  //      -> rtp_dtls_transport
  //        -> ice->internal()  <- ownership
  //      -> rtcp_dtls_transport
  //        -> ice->internal() <- ownership (rtcp_ice)
  //    -> sctp_transport
  //      -> rtp_dtls_transport <- raw pointer.
  //  dtls_transport (reference counted)
  //    -> rtp_dtls_transport <- raw pointer.
  //
  // TODO(tommi): At this point `jsep_transport` has been constructed
  // and initialized with callbacks subscribed to. Write and call
  // a new method, e.g. jsep_transport->InitializationDone().
  // At that point, all the transport objects should detach any sequence
  // checkers and be ready for use on a different TQ.
  //
  // Since there are still raw pointers handed to some of the transports,
  // and since `dtls_transport` is reference counted, teardown then needs
  // to be explicit as it currently is in ~JsepTransport() where Clear() is
  // called.

  transports_.RegisterTransport(std::move(jsep_transport));
  return RTCError::OK();
}

void JsepTransportController::DestroyAllJsepTransports() {
  auto transports = transports_.ExtractAllTransports();
  if (network_thread_->IsCurrent()) {
    transports.clear();
  } else {
    network_thread_->BlockingCall([&] {
      RTC_DCHECK_RUN_ON(network_thread_);
      transports.clear();
    });
  }
}

void JsepTransportController::SetIceRole_n(IceRole ice_role) {
  ice_role_ = ice_role;
  auto dtls_transports = GetDtlsTransports();
  for (auto& dtls : dtls_transports) {
    dtls->ice_transport()->SetIceRole(ice_role_);
  }
}

IceRole JsepTransportController::DetermineIceRole(
    JsepTransport* jsep_transport,
    const TransportInfo& transport_info,
    SdpType type,
    bool local) {
  IceRole ice_role = ice_role_;
  auto tdesc = transport_info.description;
  if (local) {
    // The initial offer side may use ICE Lite, in which case, per RFC5245
    // Section 5.1.1, the answer side should take the controlling role if it is
    // in the full ICE mode.
    //
    // When both sides use ICE Lite, the initial offer side must take the
    // controlling role, and this is the default logic implemented in
    // SetLocalDescription in JsepTransportController.
    if (jsep_transport->remote_description() &&
        jsep_transport->remote_description()->transport_desc.ice_mode ==
            ICEMODE_LITE &&
        ice_role_ == ICEROLE_CONTROLLED && tdesc.ice_mode == ICEMODE_FULL) {
      ice_role = ICEROLE_CONTROLLING;
    }
  } else {
    // If our role is ICEROLE_CONTROLLED and the remote endpoint
    // supports only ice_lite, this local endpoint should take the CONTROLLING
    // role.
    // TODO(deadbeef): This is a session-level attribute, so it really shouldn't
    // be in a TransportDescription in the first place...
    if (ice_role_ == ICEROLE_CONTROLLED && tdesc.ice_mode == ICEMODE_LITE) {
      ice_role = ICEROLE_CONTROLLING;
    }

    // If we use ICE Lite and the remote endpoint uses the full implementation
    // of ICE, the local endpoint must take the controlled role, and the other
    // side must be the controlling role.
    if (jsep_transport->local_description() &&
        jsep_transport->local_description()->transport_desc.ice_mode ==
            ICEMODE_LITE &&
        ice_role_ == ICEROLE_CONTROLLING && tdesc.ice_mode == ICEMODE_FULL) {
      ice_role = ICEROLE_CONTROLLED;
    }
  }

  return ice_role;
}

void JsepTransportController::OnTransportWritableState_n(
    PacketTransportInternal* transport) {
  RTC_DCHECK_RUN_ON(network_thread_);
  RTC_LOG(LS_INFO) << " Transport " << transport->transport_name()
                   << " writability changed to " << transport->writable()
                   << ".";
  UpdateAggregateStates_n();
}

void JsepTransportController::OnTransportReceivingState_n(
    PacketTransportInternal* transport) {
  RTC_DCHECK_RUN_ON(network_thread_);
  UpdateAggregateStates_n();
}

void JsepTransportController::OnTransportGatheringState_n(
    IceTransportInternal* transport) {
  RTC_DCHECK_RUN_ON(network_thread_);
  UpdateAggregateStates_n();
}

void JsepTransportController::OnTransportCandidateGathered_n(
    IceTransportInternal* transport,
    const Candidate& candidate) {
  RTC_DCHECK_RUN_ON(network_thread_);
  // We should never signal peer-reflexive candidates.
  if (candidate.is_prflx()) {
    RTC_DCHECK_NOTREACHED();
    return;
  }

  config_.signal_ice_candidates_gathered(transport->transport_name(),
                                         std::vector<Candidate>{candidate});
}

void JsepTransportController::OnTransportCandidateError_n(
    IceTransportInternal* transport,
    const IceCandidateErrorEvent& event) {
  RTC_DCHECK_RUN_ON(network_thread_);
  config_.signal_ice_candidate_error(event);
}
void JsepTransportController::OnTransportCandidatesRemoved_n(
    IceTransportInternal* transport,
    const Candidates& candidates) {
  RTC_DCHECK_RUN_ON(network_thread_);
  config_.signal_ice_candidates_removed(transport, candidates);
}
void JsepTransportController::OnTransportCandidatePairChanged_n(
    const CandidatePairChangeEvent& event) {
  RTC_DCHECK(!event.transport_name.empty());
  config_.signal_ice_candidate_pair_changed(event);
}

void JsepTransportController::OnTransportRoleConflict_n(
    IceTransportInternal* transport) {
  RTC_DCHECK_RUN_ON(network_thread_);
  // Note: since the role conflict is handled entirely on the network thread,
  // we don't need to worry about role conflicts occurring on two ports at
  // once. The first one encountered should immediately reverse the role.
  signaling_thread_->PostTask(SafeTask(safety_flag_, [this] {
    RTC_DCHECK_RUN_ON(signaling_thread_);
    IceRole reversed_role = (ice_role_ == ICEROLE_CONTROLLING)
                                ? ICEROLE_CONTROLLED
                                : ICEROLE_CONTROLLING;
    RTC_LOG(LS_INFO) << "Got role conflict; switching to "
                     << (reversed_role == ICEROLE_CONTROLLING ? "controlling"
                                                              : "controlled")
                     << " role.";
    SetIceRole(reversed_role);
  }));
}

void JsepTransportController::OnTransportStateChanged_n(
    IceTransportInternal* transport) {
  RTC_DCHECK_RUN_ON(network_thread_);
  RTC_LOG(LS_INFO) << transport->transport_name() << " Transport "
                   << transport->component()
                   << " state changed. Check if state is complete.";
  UpdateAggregateStates_n();
}

void JsepTransportController::UpdateAggregateStates_n() {
  TRACE_EVENT0("webrtc", "JsepTransportController::UpdateAggregateStates_n");
  RTC_DCHECK_RUN_ON(network_thread_);
  auto dtls_transports = GetActiveDtlsTransports();
  IceConnectionState new_connection_state = kIceConnectionConnecting;
  PeerConnectionInterface::IceConnectionState new_ice_connection_state =
      PeerConnectionInterface::IceConnectionState::kIceConnectionNew;
  PeerConnectionInterface::PeerConnectionState new_combined_state =
      PeerConnectionInterface::PeerConnectionState::kNew;
  IceGatheringState new_gathering_state = kIceGatheringNew;
  bool any_failed = false;
  bool all_connected = !dtls_transports.empty();
  bool all_completed = !dtls_transports.empty();
  bool any_gathering = false;
  bool all_done_gathering = !dtls_transports.empty();

  std::map<IceTransportState, int> ice_state_counts;
  std::map<DtlsTransportState, int> dtls_state_counts;

  for (const auto& dtls : dtls_transports) {
    any_failed = any_failed || dtls->ice_transport()->GetState() ==
                                   IceTransportStateInternal::STATE_FAILED;
    all_connected = all_connected && dtls->writable();
    all_completed =
        all_completed && dtls->writable() &&
        dtls->ice_transport()->GetState() ==
            IceTransportStateInternal::STATE_COMPLETED &&
        dtls->ice_transport()->GetIceRole() == ICEROLE_CONTROLLING &&
        dtls->ice_transport()->gathering_state() == kIceGatheringComplete;
    any_gathering = any_gathering || dtls->ice_transport()->gathering_state() !=
                                         kIceGatheringNew;
    all_done_gathering =
        all_done_gathering &&
        dtls->ice_transport()->gathering_state() == kIceGatheringComplete;

    dtls_state_counts[dtls->dtls_state()]++;
    ice_state_counts[dtls->ice_transport()->GetIceTransportState()]++;
  }

  if (any_failed) {
    new_connection_state = kIceConnectionFailed;
  } else if (all_completed) {
    new_connection_state = kIceConnectionCompleted;
  } else if (all_connected) {
    new_connection_state = kIceConnectionConnected;
  }

  int total_ice_checking = ice_state_counts[IceTransportState::kChecking];
  int total_ice_connected = ice_state_counts[IceTransportState::kConnected];
  int total_ice_completed = ice_state_counts[IceTransportState::kCompleted];
  int total_ice_failed = ice_state_counts[IceTransportState::kFailed];
  int total_ice_disconnected =
      ice_state_counts[IceTransportState::kDisconnected];
  int total_ice_closed = ice_state_counts[IceTransportState::kClosed];
  int total_ice_new = ice_state_counts[IceTransportState::kNew];
  int total_ice = dtls_transports.size();

  if (total_ice_failed > 0) {
    new_ice_connection_state = PeerConnectionInterface::kIceConnectionFailed;
  } else if (total_ice_disconnected > 0) {
    new_ice_connection_state =
        PeerConnectionInterface::kIceConnectionDisconnected;
  } else if (total_ice_new + total_ice_closed == total_ice) {
    new_ice_connection_state = PeerConnectionInterface::kIceConnectionNew;
  } else if (total_ice_new + total_ice_checking > 0) {
    new_ice_connection_state = PeerConnectionInterface::kIceConnectionChecking;
  } else if (total_ice_completed + total_ice_closed == total_ice ||
             all_completed) {
    new_ice_connection_state = PeerConnectionInterface::kIceConnectionCompleted;
  } else if (total_ice_connected + total_ice_completed + total_ice_closed ==
             total_ice) {
    new_ice_connection_state = PeerConnectionInterface::kIceConnectionConnected;
  } else {
    RTC_DCHECK_NOTREACHED();
  }

  int total_connected =
      total_ice_connected + dtls_state_counts[DtlsTransportState::kConnected];
  int total_dtls_connecting =
      dtls_state_counts[DtlsTransportState::kConnecting];
  int total_failed =
      total_ice_failed + dtls_state_counts[DtlsTransportState::kFailed];
  int total_closed =
      total_ice_closed + dtls_state_counts[DtlsTransportState::kClosed];
  int total_new = total_ice_new + dtls_state_counts[DtlsTransportState::kNew];
  int total_transports = total_ice * 2;

  if (total_failed > 0) {
    new_combined_state = PeerConnectionInterface::PeerConnectionState::kFailed;
  } else if (total_ice_disconnected > 0) {
    new_combined_state =
        PeerConnectionInterface::PeerConnectionState::kDisconnected;
  } else if (total_new + total_closed == total_transports) {
    new_combined_state = PeerConnectionInterface::PeerConnectionState::kNew;
  } else if (total_new + total_dtls_connecting + total_ice_checking > 0) {
    new_combined_state =
        PeerConnectionInterface::PeerConnectionState::kConnecting;
  } else if (total_connected + total_ice_completed + total_closed ==
             total_transports) {
    new_combined_state =
        PeerConnectionInterface::PeerConnectionState::kConnected;
  } else {
    RTC_DCHECK_NOTREACHED();
  }

  if (dtls_transports.empty()) {
    new_gathering_state = kIceGatheringNew;
  } else if (all_done_gathering) {
    new_gathering_state = kIceGatheringComplete;
  } else if (any_gathering) {
    new_gathering_state = kIceGatheringGathering;
  }

  if (ice_connection_state_n_ != new_connection_state) {
    ice_connection_state_n_ = new_connection_state;
    config_.signal_ice_connection_state(new_connection_state);
  }

  if (standardized_ice_connection_state_n_ != new_ice_connection_state) {
    if (standardized_ice_connection_state_n_ ==
            PeerConnectionInterface::kIceConnectionChecking &&
        new_ice_connection_state ==
            PeerConnectionInterface::kIceConnectionCompleted) {
      // Ensure that we never skip over the "connected" state.
      config_.signal_standardized_ice_connection_state(
          PeerConnectionInterface::kIceConnectionConnected);
    }
    standardized_ice_connection_state_n_ = new_ice_connection_state;
    config_.signal_standardized_ice_connection_state(new_ice_connection_state);
  }

  if (combined_connection_state_n_ != new_combined_state) {
    combined_connection_state_n_ = new_combined_state;
    config_.signal_connection_state(new_combined_state);
  }

  if (ice_gathering_state_n_ != new_gathering_state) {
    ice_gathering_state_n_ = new_gathering_state;
    config_.signal_ice_gathering_state(new_gathering_state);
  }

  auto update_signaling = [this, new_connection_state, new_ice_connection_state,
                           new_combined_state, new_gathering_state] {
    RTC_DCHECK_RUN_ON(signaling_thread_);
    ice_connection_state_ = new_connection_state;
    standardized_ice_connection_state_ = new_ice_connection_state;
    combined_connection_state_ = new_combined_state;
    ice_gathering_state_ = new_gathering_state;
  };

  if (signaling_thread_->IsCurrent()) {
    update_signaling();
  } else {
    signaling_thread_->PostTask(SafeTask(safety_flag_, update_signaling));
  }
}

void JsepTransportController::OnRtcpPacketReceived_n(
    CopyOnWriteBuffer packet,
    std::optional<Timestamp> arrival_time,
    EcnMarking ecn) {
  RTC_DCHECK(config_.rtcp_handler);
  config_.rtcp_handler(std::move(packet),
                       arrival_time.has_value() ? arrival_time->us() : -1);
}

void JsepTransportController::OnUnDemuxableRtpPacketReceived_n(
    const RtpPacketReceived& packet) {
  RTC_DCHECK(config_.un_demuxable_packet_handler);
  config_.un_demuxable_packet_handler(packet);
}

void JsepTransportController::OnDtlsHandshakeError(SSLHandshakeError error) {
  config_.on_dtls_handshake_error(error);
}

bool JsepTransportController::OnTransportChanged(
    absl::string_view mid,
    JsepTransport* jsep_transport) {
  if (config_.transport_observer) {
    if (network_thread_->IsCurrent()) {
      return config_.transport_observer->OnTransportChanged(
          mid, jsep_transport ? jsep_transport->rtp_transport() : nullptr,
          jsep_transport ? jsep_transport->RtpDtlsTransport() : nullptr,
          jsep_transport ? jsep_transport->data_channel_transport() : nullptr);
    }
    return network_thread_->BlockingCall([&] {
      return config_.transport_observer->OnTransportChanged(
          mid, jsep_transport ? jsep_transport->rtp_transport() : nullptr,
          jsep_transport ? jsep_transport->RtpDtlsTransport() : nullptr,
          jsep_transport ? jsep_transport->data_channel_transport() : nullptr);
    });
  }
  return false;
}

}  // namespace webrtc
