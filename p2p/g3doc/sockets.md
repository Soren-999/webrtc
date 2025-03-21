<!-- go/cmark -->
<!--* freshness: {owner: 'hta' reviewed: '2025-04-01'} *-->

# Packet transport and signals

[`webrtc::PacketTransportInternal`](https://source.chromium.org/chromium/chromium/src/+/main:third_party/webrtc/p2p/base/packet_transport_internal.h;l=33;drc=03b68808694fdc3282f89805dbb36f8bdc7031ff)
is the interface over which the ICE and DTLS transports send and receive packets. The implementations of this are the
* [`IceTransport`](https://source.chromium.org/chromium/chromium/src/+/main:third_party/webrtc/p2p/base/ice_transport_internal.h;l=259;drc=ca7f4fde7513d4a2f9eb727c9c576c050f0af6fb)
* [`DtlsTransport`](https://source.chromium.org/chromium/chromium/src/+/main:third_party/webrtc/p2p/dtls/dtls_transport.h;l=115;drc=ca7f4fde7513d4a2f9eb727c9c576c050f0af6fb)

In WebRTC, the ICE transport ([`P2PTransportChannel`](https://source.chromium.org/chromium/chromium/src/+/main:third_party/webrtc/p2p/base/p2p_transport_channel.h;l=100;drc=03b68808694fdc3282f89805dbb36f8bdc7031ff)
is handling multiple ICE candidate pairs ([`Connection`](https://source.chromium.org/chromium/chromium/src/+/main:third_party/webrtc/p2p/base/connection.h;l=64;drc=b1d704b4371b28e7ebeacc8d1701e5aed964147a)s) and providing a virtual "socket".
The DTLS transport lives on top of the ICE transport and provides encryption and decryption for the SCTP datachannel and supplies the keys for SRTP encryption.

Each PacketTransport implementation has to provide its definition of whether it considers itself [`writable`](https://source.chromium.org/chromium/chromium/src/+/main:third_party/webrtc/p2p/base/packet_transport_internal.h;l=38;drc=03b68808694fdc3282f89805dbb36f8bdc7031ff).
* For the ICE transport being `writable` means having a selected connection that is writable, i.e. has received a STUN binding response to a request it sent.
* For the DTLS transport being `writable` means the DTLS handshake has been completed and DTLS packets can be encrypted and decrypted. Notably this does not imply that the ICE transport is writable.

The packet transport emits two signals which can fire multiple times during the lifetime of a connection.
* [`SignalWritableState`](https://source.chromium.org/chromium/chromium/src/+/main:third_party/webrtc/p2p/base/packet_transport_internal.h;l=70;drc=03b68808694fdc3282f89805dbb36f8bdc7031ff) which is emitted when the writable state, represented by `writable()`, changes.
* [`SignalReadyToSend`](https://source.chromium.org/chromium/chromium/src/+/main:third_party/webrtc/p2p/base/packet_transport_internal.h;l=80;drc=03b68808694fdc3282f89805dbb36f8bdc7031ff) which is emitted when the PacketTransportInternal is ready to send packets.

"Ready to send" is more sensitive than the writable state; a transport may be
writable, but temporarily not able to send packets. For example, the underlying
transport's socket buffer may be full, as indicated by [`SendPacket`](https://source.chromium.org/chromium/chromium/src/+/main:third_party/webrtc/p2p/base/packet_transport_internal.h;l=52;drc=03b68808694fdc3282f89805dbb36f8bdc7031ff)'s return code and/or [`GetError`](https://source.chromium.org/chromium/chromium/src/+/main:third_party/webrtc/p2p/base/packet_transport_internal.h;l=66;drc=03b68808694fdc3282f89805dbb36f8bdc7031ff).

For the DTLS transport this means it can encompass the `writable` state of the underlying ICE transport and know when the consumer can try sending packets.
