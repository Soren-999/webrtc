# dcsctp SCTP common-header port elision

## Goal

Save 4 bytes per SCTP-over-DTLS packet by omitting the source/destination port
fields from the common header on post-handshake packets. WebRTC uses fixed
ports (5000/5000 by default), DTLS already binds the packet to a single
association, and the verification tag is the actual demux key — so the ports
are dead weight on the data path.

Negotiation pattern is modeled on RFC 9653 (zero-checksum): a new INIT chunk
parameter signals support, and elision becomes active only after both peers
have advertised it.

## Wire format

| Header             | Bytes | Layout                                          |
| ------------------ | ----- | ----------------------------------------------- |
| Standard (RFC 9260) | 12    | src_port(2) \| dst_port(2) \| verif_tag(4) \| crc(4) |
| Elided             | 8     | verif_tag(4) \| crc(4)                          |

CRC32c is still computed over the on-wire bytes; the receiver synthesizes the
omitted ports from `DcSctpOptions::{remote_port, local_port}` before any
upper-layer parsing.

## Negotiation

New parameter `PortElisionAcceptableParameter`, type ID `0x8009` (experimental,
unassigned; in the "skip if unrecognized" range 0x8000–0xBFFF). 4-byte TLV with
no payload. Carried in INIT and INIT-ACK.

`Capabilities::port_elision` is set true iff:
- the local socket has `DcSctpOptions::enable_port_elision = true`, AND
- the peer's INIT/INIT-ACK carried the parameter.

Mismatch: capability stays false, full 12-byte header on every packet — i.e.
identical behavior to a stock dcsctp peer.

## Send-side state machine

`TCB::ShouldElidePorts()` returns `capabilities_.port_elision &&
is_connection_established_()`. `TCB::PacketBuilder()` and the no-arg
`SendBufferedPackets` overload thread that flag into the `SctpPacket::Builder`,
which writes either 8 or 12 bytes of header.

**One explicit exception: COOKIE-ACK.** The responder transitions to
`kEstablished` on COOKIE-ECHO receipt, *before* it sends COOKIE-ACK. If we
followed the rule above, COOKIE-ACK would arrive elided at the initiator —
which is still in `kCookieEchoed` state and would not yet recognize the
elided format. `DcSctpSocket::HandleCookieEcho` therefore constructs a Builder
with `elide_ports=false` directly, instead of going through
`tcb_->PacketBuilder()`.

Subsequent packets bundled into the *same* builder (DATA chunks flushed by
`SendBufferedPackets`) inherit the non-elided format. Additional packets
generated downstream of that call do use `PacketBuilder()` and are elided,
which is fine — by the time the initiator processes them, it has already
processed COOKIE-ACK and is in `kEstablished`.

## Receive-side fallback

A receiver in `kEstablished` with the capability negotiated still has to
handle full-header packets occasionally: retransmitted COOKIE-ECHO from a peer
whose COOKIE-ACK was lost, a peer re-attempting INIT after a restart, etc.
Pure state-gated parsing would silently drop those and deadlock the handshake.

`DcSctpSocket::ReceivePacket` therefore does:

```
if (tcb_ && capabilities.port_elision && state_ == kEstablished):
  try Parse(data, options, elide_ports=true)
if parse failed:
  try Parse(data, options, elide_ports=false)
```

A real elided packet succeeds on the first attempt. A real full-header packet
parsed as elided almost always fails the chunk-TLV length check (the bytes at
the misaligned chunk offset are checksum/verification-tag bytes, essentially
random), and the fallback rescues it. `DebugPrintOutgoing` mirrors the same
two-attempt pattern.

## State-cookie change

`StateCookie::kCookieSize` grew from 44 → 48 bytes to carry
`capabilities_.port_elision` at offset 44 (bytes 45–47 are reserved padding for
4-byte alignment). This breaks cookie-level interop with stock dcsctp peers
even when `enable_port_elision = false` — if interop matters, gate the extra
byte on `enable_port_elision` instead of unconditionally including it.

Handover state (`DcSctpSocketHandoverState::Capabilities`) gained the same
field; `TCB::AddHandoverState` and `DcSctpSocket::RestoreFromState` copy it.

## Configuration

| Knob | Where | Default |
| ---- | ----- | ------- |
| `DcSctpOptions::enable_port_elision` | `net/dcsctp/public/dcsctp_options.h` | `false` |
| `WebRTC-DataChannelPortElision` field trial | `experiments/field_trials.py` | enabled (`!IsDisabled`) |
| `Metrics::uses_port_elision` | `dcsctp_socket.h` | observable post-handshake |

For libwebrtc: `media/sctp/dcsctp_transport.cc::CreateDcSctpOptions` reads the
field trial and sets the dcsctp option. PeerConnections built from this branch
advertise the parameter by default and negotiate up to peers that also
advertise it. To disable: `--force-fieldtrials=WebRTC-DataChannelPortElision/Disabled/`.

## Files touched

```
net/dcsctp/packet/parameter/port_elision_acceptable_parameter.{h,cc,_test.cc}   (new)
net/dcsctp/packet/parameter/BUILD.gn                                            (wire up)
net/dcsctp/packet/sctp_packet.{h,cc}                                            (Builder/Parse flag)
net/dcsctp/socket/capabilities.h                                                (port_elision field)
net/dcsctp/socket/state_cookie.{h,cc}                                           (kCookieSize 44->48)
net/dcsctp/socket/transmission_control_block.{h,cc}                             (gated PacketBuilder, handover)
net/dcsctp/socket/dcsctp_socket.cc                                              (negotiation, receive fallback, COOKIE-ACK)
net/dcsctp/socket/dcsctp_socket_test.cc                                         (7 new tests)
net/dcsctp/public/dcsctp_options.h                                              (enable_port_elision)
net/dcsctp/public/dcsctp_socket.h                                               (uses_port_elision metric)
net/dcsctp/public/dcsctp_handover_state.h                                       (handover capability)
media/sctp/dcsctp_transport.cc                                                  (field trial → option)
experiments/field_trials.py                                                     (register field trial)
```

## Tests

`out/Default/dcsctp_unittests` passes 545/545 including:

- `PortElisionAcceptableParameterTest` — TLV serialize/deserialize, short-buffer rejection, ToString.
- `DcSctpSocketParametrizedTest.PortElisionMetricsAreSet` — parametrized on
  `(a_enable, z_enable) ∈ {false,true}²`, no-handover and with-handover.
- `DcSctpSocketTest.HandshakeChunksUseFullHeaderWithPortElision` — INIT,
  INIT-ACK, COOKIE-ECHO, COOKIE-ACK all parse with the standard 12-byte header.
- `DcSctpSocketTest.DataAfterHandshakeUsesElidedHeader` — post-handshake DATA
  parses only as 8-byte form, peer receives correctly.
- `DcSctpSocketTest.DataAfterHandshakeKeepsFullHeaderWithoutNegotiation` —
  asymmetric enable falls back to standard header.

`out/Default/rtc_media_unittests --gtest_filter='DcSctpTransportTest.*'` passes
9/9 with the default-on field trial.

## Caveats / open questions

- **Type ID `0x8009` is squatted.** Unassigned in the IANA SCTP parameter
  registry at the time of writing. Coordinate with IETF tsvwg before any
  serious deployment.
- **Cookie-size change is unconditional.** Currently 44→48 always, even when
  the feature is off. If interop with stock dcsctp matters, make the extra
  byte conditional on `enable_port_elision`.
- **Receive-side fallback cost.** One extra parse attempt per packet in the
  rare full-header-after-establishment case. Parse is cheap (no CRC on the
  failed attempt — the chunk TLV check rejects first) but worth profiling
  under load.
- **No `SctpTransportInformation` exposure.** `Metrics::uses_port_elision`
  lives on `dcsctp::Metrics` and is not propagated up through the libwebrtc
  `SctpTransport::Information()`. Adding it is straightforward if you want to
  observe negotiation from JS or external code.
- **The first post-handshake packet from the responder can carry COOKIE-ACK
  bundled with DATA chunks**, all of which are non-elided (correct). Any
  *additional* packets generated by the same `SendBufferedPackets` call are
  elided — these can in principle arrive before the bundled COOKIE-ACK due to
  network reordering, in which case the initiator drops them as
  parse-failures. SCTP retransmits handle the loss; no deadlock.

## Alternative considered: layer-above shim

Instead of teaching dcsctp about elision, strip the 4 port bytes in
`DcSctpTransport::SendPacketWithStatus` and prepend them in the receive path
before calling `socket_->ReceivePacket`. dcsctp stays untouched: no new
parameter, no state-cookie change, no Builder/Parse flag, no handshake race.

Properties:

- Simpler implementation (~20 lines vs. this branch).
- Negotiation must move out of band — SDP attribute or shared field trial —
  because both peers strip *unconditionally* once enabled. The in-band
  fallback ("peer didn't advertise → use full header") is gone.
- Asymmetric config breaks catastrophically: one peer strips, the other
  prepends garbage, dcsctp parses garbage ports (it ignores them, but the CRC
  fails because the prepended bytes weren't in the original CRC input).
- INIT/COOKIE-* packets also get elided uniformly — fine, because the receive
  shim restores ports before dcsctp sees the packet at all, so the dcsctp
  state-machine race we handle explicitly here doesn't exist.

For a research prototype controlling both endpoints, the shim is the clear
win. For interop-safe deployment, the in-band approach (this branch) has
value precisely because mismatched peers degrade gracefully.
