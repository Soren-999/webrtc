# Merging multiopus into the unified Opus encoder/decoder

This branch (`PLAN-multiopus`, `main..HEAD`) folds the separate multi-channel
("multiopus") Opus code path into the single-stream `AudioEncoderOpus` /
`AudioDecoderOpus` classes, so there is one set of config types and one dispatch
point for both mono/stereo Opus and 5.1/7.1 surround Opus. The `MultiChannel`
classes survive only as thin backward-compatible shims.

## Goal

Historically WebRTC carried two parallel Opus stacks:

- `AudioEncoderOpus` / `AudioDecoderOpus` for single-stream "opus".
- `AudioEncoderMultiChannelOpus` / `AudioDecoderMultiChannelOpus` for
  multi-stream "multiopus" surround, with their own config structs, BUILD
  targets, factory registrations, and SDP parsing.

The two stacks duplicated config validation, factory wiring, and SDP-to-config
plumbing. The goal of this branch is to collapse them into a single code path
while preserving the existing public API and the "advertise opus, accept (but
don't advertise) multiopus" SDP semantics.

## Approach (staged, one concern per commit)

The work is split into commits that build on each other, ordered so each is a
small, reviewable step. Commits 1-4 are the behavior-preserving merge; commit 5
builds on the unified structure to add a new feature.

### 1. `fcfd74f49b` make `AudioEncoderMultiChannelOpusImpl` helpers public

Pure refactor / prep step. Promotes `SdpToConfig`, `QueryAudioEncoder(Config&)`,
and `MakeAudioEncoder` on `AudioEncoderMultiChannelOpusImpl` from private (with
a `friend` grant) to public, mirroring the decoder impl, which already exposed
its equivalents. This lets the merged class call these helpers directly in a
later commit. No behavior change.

### 2. `70e2ecbd20` unify the config types

Widens `AudioDecoderOpusConfig` / `AudioEncoderOpusConfig` into supersets that
also describe surround formats, gaining `num_streams`, `coupled_streams`, and
`channel_mapping`. The old `AudioDecoderMultiChannelOpusConfig` /
`AudioEncoderMultiChannelOpusConfig` become `using` aliases of the unified
types.

- An **empty `channel_mapping`** means single-stream; `IsOk()` then applies the
  single-stream validation rules.
- A **non-empty `channel_mapping`** selects the surround validation rules
  previously held in the separate multi-channel structs.
- `bitrate_bps` becomes `optional<int>` for the multi-channel impl (matching
  single-stream), and `num_channels` becomes `optional<int>` for the
  multi-channel decoder impl; both impls dereference accordingly.
- `AudioEncoderMultiChannelOpusConfig::IsOk` moves into the unified
  `audio_encoder_opus_config.cc`; the now-empty
  `audio_encoder_multi_channel_opus_config.cc` is deleted and dropped from
  `BUILD.gn`.

No behavior change. SDP parsing still enters through the wrapper classes and
routes to the same impl helpers.

### 3. `150f13633c` merge the SdpToConfig/Make dispatch

Moves the SDP-to-config and encoder/decoder construction logic for both stacks
into the merged `AudioEncoderOpus` / `AudioDecoderOpus`:

- `SdpToConfig` keys off the mime name, routing "opus" to the single-stream
  parser and "multiopus" to the multi-channel parser.
- `MakeAudioDecoder` / `MakeAudioEncoder` / `QueryAudioEncoder` dispatch on
  `channel_mapping.empty()` to pick the right impl.
- `AppendSupportedDecoders/Encoders` on the merged classes still advertise only
  mono/stereo "opus", preserving the "multiopus decodable/encodable but not
  advertised" behavior.

`AudioEncoderMultiChannelOpus` / `AudioDecoderMultiChannelOpus` shrink to thin
backward-compat wrappers that forward to the merged classes. They keep their own
`AppendSupportedDecoders/Encoders` (which advertise 5.1/7.1 "multiopus") and the
legacy non-`Environment` `MakeAudio*` overloads so existing call sites and
external consumers compile unchanged. BUILD-wise, the `audio_*_opus` targets
pick up `webrtc_multiopus` and `absl/strings`; the `audio_*_multiopus` targets
become thin shims depending on the merged targets.

### 4. `39264ba62b` drop redundant factory registrations

Now that the merged classes route both "opus" and "multiopus" SDP entries
internally, registering the `NotAdvertised<AudioDecoderMultiChannelOpus>` /
`NotAdvertised<AudioEncoderMultiChannelOpus>` wrappers alongside the unified
classes would just duplicate the SdpToConfig/AppendSupported calls. These
duplicate registrations are removed from `CreateOpusAudio{De,En}coderFactory`
and `CreateBuiltinAudio{De,En}coderFactory`.

The "advertise opus, accept multiopus but don't advertise" semantics is
preserved by the merged classes' own `AppendSupportedDecoders/Encoders`
(mono/stereo only) plus their `SdpToConfig`, which still parses multiopus
formats.

### 5. `ce3183337a` advertise and accept surround as opus/48000/6 and /8

First feature built on the merged structure. Exposes multi-stream surround Opus
under the standard "opus" mime name with 6 (5.1) and 8 (7.1) channels, in
addition to the existing "multiopus" spelling, which stays unchanged.

A plain "opus/48000/6" or "opus/48000/8" format carries no explicit num_streams
/ coupled_streams / channel_mapping fmtp parameters, so a new
`AsMultiStreamOpus` helper fills in the standard Opus channel mapping family 1
layout (RFC 7845 5.1.1) from the channel count and reuses the existing
multi-stream parser by renaming the format to "multiopus":

- 6ch (5.1): num_streams=4, coupled_streams=2, channel_mapping=0,4,1,2,3,5
- 8ch (7.1): num_streams=5, coupled_streams=3, channel_mapping=0,6,1,2,3,4,5,7

Any of those parameters already present on the incoming format is preserved, so
a caller can still pin an explicit layout. `AudioDecoderOpus::SdpToConfig` and
`AudioEncoderOpus::SdpToConfig` gain the surround branch, and both
`AppendSupported{De,En}coders` advertise opus/48000/6 and /8 in the default
offer. Construction needed no change because it already dispatches on a
non-empty `channel_mapping`. This is exactly the kind of additive feature the
merge in commits 1-4 was meant to make cheap: the surround config shape,
validation, and impl dispatch already existed; only the SDP entry points needed
widening.

No field trial gates this; surround Opus is offered by default.

**Known issue, deliberately left unfixed.** Advertising the two surround formats
consumes dynamic payload types 96 and 97, which the video codecs previously
used, so the default video payload types shift in every offer (e.g. VP8 96 ->
127, its RTX 97 -> 124). That renumbers the golden snapshots in
`pc/peer_connection_stability_integrationtest.cc`
(`BasicOfferAnswerPayloadTypesStable` plus the `FactorySignature` codec lists)
for all five build configurations. Only two configs (`kWebRtcTipOfTree` and
`kWebRtcTipOfTreeWithPayloadTypeRedesign`) can be regenerated locally;
`MoreConfigs1` / `Android` / `GoogleInternal` need their respective trybots.
That test is therefore not updated in the commit and must be regenerated across
all configs before landing. The other affected snapshot tests (api factory
templates, builtin encoder factory) are updated and pass locally. If the
wire-level video-PT renumbering turns out to be undesirable, dropping the two
`AppendSupported` additions reverts to an accept-but-not-advertised variant
(symmetric with how "multiopus" behaves today) with no PT churn.

## Out-of-tree counterpart

The equivalent registration in Chromium's
`third_party/blink/renderer/platform/peerconnection/audio_codec_factory.cc` is
not part of this branch; it ships in `multiopus-chrome.patch` alongside commit
4\.

## Net effect

Of the merge (commits 1-4):

- One config type per direction (encoder/decoder), distinguishing single-stream
  from surround by whether `channel_mapping` is empty.
- One dispatch point for SDP parsing and impl construction.
- `MultiChannel*` classes reduced to compatibility shims; their config structs
  are `using` aliases.
- Diffstat: roughly 258 insertions and 322 deletions across 20 files, a net
  reduction, with no intended behavior change for either single-stream or
  surround callers.

Of the feature (commit 5):

- Surround Opus is negotiable and advertised under the standard opus/48000/6 and
  opus/48000/8 names, not just "multiopus".
- The single merged SDP entry point per direction meant the feature was a
  localized `SdpToConfig` / `AppendSupported` change rather than a new parallel
  code path.
- One follow-up outstanding: regenerate the
  `peer_connection_stability_integrationtest` golden payload-type snapshots
  across all build configs (see commit 5 above).
