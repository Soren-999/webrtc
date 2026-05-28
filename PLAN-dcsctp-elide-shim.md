# dcsctp SCTP common-header port elision — shim variant

Companion to [`PLAN-dcsctp-elide.md`](PLAN-dcsctp-elide.md), which describes
the in-band negotiated variant living inside dcsctp. This document covers the
alternative implementation: strip/prepend at the DcSctpTransport ↔ DTLS
boundary, with dcsctp untouched.

## Goal

Same as the in-band variant: save 4 bytes per SCTP-over-DTLS packet by
omitting the source/destination port fields from the SCTP common header.

## Approach

dcsctp keeps producing standard RFC 9260 packets with a 12-byte common header
including the port pair. The transport layer (DcSctpTransport in libwebrtc)
strips the first 4 bytes before handing the buffer to DTLS, and on the
receive side prepends 4 reconstructed bytes before handing the buffer to
`socket_->ReceivePacket`. dcsctp's `SctpPacket::Builder` / `Parse` /
state-machine / Capabilities all stay exactly as they are upstream.

The reconstructed bytes are computed from `socket_->options()`:
- bytes 0..1: peer's source port = our `remote_port` (big-endian)
- bytes 2..3: peer's destination port = our `local_port` (big-endian)

For the WebRTC default of 5000/5000 on both sides this is `13 88 13 88`.
Asymmetric port assignments work as long as both peers' `local_port`/`remote_port`
are correctly mirrored — which they already must be for stock SCTP-over-DTLS.

## Why this preserves CRC

dcsctp computes CRC32c over the full 12-byte-header packet and writes it at
offset 8 before handing the buffer to `SendPacketWithStatus`. The shim
removes bytes 0..3 on send and re-inserts byte-identical bytes 0..3 on
receive (same port pair on both ends), so the receiver's dcsctp sees the
exact same byte sequence the sender's dcsctp produced. CRC verifies without
any modification to dcsctp's checksum logic.

This works because — and only because — the port pair both endpoints write
is fully determined by their SDP-negotiated `a=sctp-port` values, which the
shim already has access to via `socket_->options()`.

## Negotiation

**Out of band, via a process-wide field trial** — `WebRTC-DataChannelPortElision`,
default on (`!field_trials.IsDisabled(...)`). Both peers must be built from
a tree with the field trial enabled. There is no per-association advertisement.

This is the principal tradeoff against the in-band variant: there's no
graceful fallback. If only one peer has the shim enabled, the receiver
prepends 4 bytes to a packet that still has its original 4 ports, producing
a 16-byte-header packet that dcsctp parses with bytes 0..3 as ports
(garbage), bytes 4..7 as verification tag (which were actually the peer's
ports), tag mismatches, packet silently dropped. There is no way to detect
this from inside the shim.

For SDP-signaled negotiation a future iteration would add an
`a=sctp-port-elision` (or similar) attribute and gate `port_elision_enabled_`
on offer/answer agreement instead of the field trial. The shim itself
wouldn't change.

## Configuration

| Knob | Where | Default |
| ---- | ----- | ------- |
| `WebRTC-DataChannelPortElision` field trial | `experiments/field_trials.py` | enabled (`!IsDisabled`) |
| `DcSctpTransport::port_elision_enabled_` | constructor-initialized member | follows the field trial |

To disable for a session: `--force-fieldtrials=WebRTC-DataChannelPortElision/Disabled/`.

## Files touched

```
media/sctp/dcsctp_transport.h     (port_elision_enabled_ member)
media/sctp/dcsctp_transport.cc    (constructor init, send strip, receive prepend)
experiments/field_trials.py       (register field trial)
```

Net: ~30 lines added across two files plus a 3-line registry entry. dcsctp
proper is untouched.

## Tests

`out/Default/rtc_media_unittests` passes 991/991 with the field trial default
on. `DcSctpTransportTest.*` passes 9/9.

Caveat: the existing `DcSctpTransportTest` suite uses `MockDcSctpSocket`, so
it exercises the transport plumbing but not the byte-level shim through a
real SCTP socket. The shim's correctness is verified by inspection (the
strip and prepend are byte-symmetric and read from `socket_->options()`
which is the source of truth dcsctp itself uses). For genuine validation
you'd want either:

- a new dcsctp_transport_unittest that wires two real `DcSctpTransport`s
  together via a loopback `FakeDtlsTransport` and asserts message round-trip
  with elision enabled, or
- an end-to-end `PeerConnection` data-channel test that exercises a full
  handshake plus data exchange with the field trial on both ends.

Neither is added in this branch.

## Caveats / open questions

- **SRTP unprotect-RTCP warnings in BUNDLE setups — a latent demuxer bug
  this shim exposes.** When the shim is active end-to-end against a real
  `PeerConnection` with BUNDLE, log lines like

  ```
  [ERROR:third_party/webrtc/pc/srtp_transport.cc:126] Failed to unprotect
  RTCP packet: size=88, type=64
  ```

  appear in the receiver's logs. The data channel keeps working —
  application messages round-trip correctly — but the log spam is real
  and will mask other errors.

  **Root cause.** `DtlsTransportInternalImpl::OnReadPacket`
  (`p2p/dtls/dtls_transport.cc:1021`) delivers DTLS-decrypted application
  data to the same `NotifyPacketReceived` callback that downstream consumers
  subscribe to, tagged as `ReceivedIpPacket::kDtlsDecrypted`. SRTP/SRTCP
  bypass packets are delivered on the same callback tagged
  `kSrtpEncrypted`. `DcSctpTransport::OnTransportReadPacket` correctly
  filters: `if (decryption_info() != kDtlsDecrypted) return;`. But
  `RtpTransport::OnReadPacket` (`pc/rtp_transport.cc:422`) does *not*
  filter on `decryption_info()` at all — it runs the cleartext bytes
  through `InferRtpPacketType` and routes anything matching the
  RTP/RTCP shape onward, including to `SrtpTransport::OnRtcpPacketReceived`.

  `IsRtcpPacket` (`modules/rtp_rtcp/source/rtp_util.cc:44`) accepts a
  packet when `packet[0] >> 6 == 2` and `packet[1] & 0x7F ∈ [64, 96)`.

  Without elision, the first 4 bytes of every post-DTLS SCTP packet are
  `0x13 0x88 0x13 0x88` (5000/5000). `0x13 >> 6 == 0`, so RtpTransport
  always classifies the cleartext as "Unknown" and drops it. With elision
  the first byte is now the high byte of the verification tag — a
  cryptographically random value. Roughly 25% of packets land with V=2,
  and within those ~25% have a "PT" byte in the reserved RTCP range, so
  ~6% of every SCTP data packet gets misclassified, handed to SRTP, and
  fails `UnprotectRtcp` with a noisy log line.

  The in-band variant in [`PLAN-dcsctp-elide.md`](PLAN-dcsctp-elide.md)
  hits the exact same bug for the same reason (the post-DTLS bytes also
  start with the verification tag once elision is active) — it's not
  shim-specific.

  **Fix.** One line in `RtpTransport::OnReadPacket`: reject packets with
  `decryption_info() == ReceivedIpPacket::kDtlsDecrypted` before
  `InferRtpPacketType`. The DTLS transport has already disambiguated
  these from real SRTP traffic; the RTP transport just isn't listening.
  This is a libwebrtc fix, not part of either elision implementation. It
  was simply masked by the default SCTP ports until something started
  presenting random bytes there.

- **No interop fallback.** Asymmetric field-trial config breaks
  catastrophically. The in-band variant in [`PLAN-dcsctp-elide.md`](PLAN-dcsctp-elide.md)
  degrades gracefully because INIT-parameter negotiation determines whether
  to elide. If interop with a non-elision-aware peer matters (a Chrome
  speaking to a Firefox built without this patch), this implementation is
  wrong; the in-band one is what you want.
- **Shim is symmetric and unconditional once enabled.** INIT/COOKIE-* go
  through it just like DATA — no special-casing needed, because dcsctp's
  state machine never sees the elided bytes. (Compare with the in-band
  variant, which has to keep COOKIE-ACK on the full header because of
  receiver-state races.)
- **DTLS restart re-instantiates the socket** (`socket_.reset()` at the
  fingerprint-change path). The shim reads `socket_->options()` at runtime
  on every packet, so it follows port changes automatically — no state
  needed beyond `port_elision_enabled_`.
- **MTU accounting.** dcsctp's `SctpPacket::Builder` reserves `options.mtu`
  bytes for the full 12-byte header. After stripping, the on-wire packet is
  4 bytes under the configured MTU. We could enlarge `options.mtu` by 4 to
  recover that headroom — meaningful only for very latency-sensitive
  application-layer messages that would otherwise be fragmented at the SCTP
  layer. Not done in this branch.
- **No `SctpTransportInformation` exposure.** No way to observe whether
  elision is active for an established connection from JS or external code.
  Adding a bool is trivial if you want it.

## Comparison summary

| | In-band (`PLAN-dcsctp-elide.md`) | Shim (this) |
| --- | --- | --- |
| Lines of diff | ~600 across 13 files | ~30 across 2 files |
| dcsctp modified | yes (Builder/Parse/Capabilities/state cookie/TCB/socket) | no |
| Negotiation | RFC 9653-style INIT chunk parameter | field trial / SDP |
| Graceful fallback to peer without support | yes | no — silent drop |
| Handshake state races | handled explicitly (COOKIE-ACK non-elided) | none |
| Wire bytes saved | 4 per data packet | 4 per packet (incl. handshake) |
| State cookie compatibility | broken (44 → 48 bytes) | unchanged |
| Suitable for IETF draft | yes (in-band negotiation is standard pattern) | requires SDP or out-of-band signaling spec |
| Suitable for controlled-environment prototype | overkill | natural fit |

Pick the in-band branch if you want this to plausibly become a deployable,
interop-safe extension. Pick this branch if you want a minimal patch that
demonstrates the bandwidth win in a controlled deployment where both
endpoints are under your control.
