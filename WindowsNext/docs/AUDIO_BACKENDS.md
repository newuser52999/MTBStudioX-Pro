# Audio backend integration policy

## Built-in audio path
The core audio layer remains lightweight and owns its PCM/WAV decoding, mixer,
streaming buffers, device abstraction, and deterministic tests. Codec capability
reporting must reflect decoders actually compiled and registered; do not advertise
FLAC, Vorbis, MP3, or AAC merely because a playback framework can decode them.

## Optional libVLC playback provider
VideoLAN VLC is a useful optional provider for broad media playback, network
streams, and container/codec coverage. Its embeddable engine is libVLC and is
licensed LGPL-2.1-or-later according to the upstream VLC README; the VLC
application itself is GPL-2.0-or-later. Platform dependencies may impose
additional license obligations.

Integration rules:
- Keep libVLC optional and separately selectable; never make it a mandatory
  dependency of MTBStudioX Pro or the built-in audio runtime.
- Prefer a separately packaged/shared libVLC provider with its matching plugins
  and runtime files. Do not statically link it into proprietary application
  binaries without a license review.
- Preserve the native mixer/device path for low-latency game audio. Route
  general media playback and unsupported formats through libVLC only when the
  user enables the provider and the runtime is present.
- Detect provider availability at runtime and fall back cleanly when absent.
- Record the exact libVLC version, plugin bundle, platform, and license notices
  in build/package metadata. Ship required LGPL notices and offer corresponding
  relinking/replacement rights and materials as required by the selected version
  and distribution model.
- Do not add VLC codec names to the built-in codec registry until corresponding
  native decoders are actually integrated and tested.

Upstream: https://github.com/videolan/vlc

## Audio asset import
The built-in importer in `Source/Core/audio_asset_importer.hpp` accepts supported
WAV assets, decodes them through the native WAV decoder, and records sample rate,
channel count, frame count, duration, source name, PCM/Float32 encoding, and a
stable FNV-1a 64-bit content identifier. The identifier is for repeatable asset
identity and cache lookup only; it is not cryptographic and must not be used for
security decisions. Import is bounded by a caller-provided decoded-sample limit.
Unsupported formats are reported explicitly rather than silently routed to a
different decoder. FLAC, Vorbis, MP3, and AAC remain unavailable in the native
registry until their decoders are integrated and tested.

## Optional libVLC provider wiring
The media provider router in `Source/Core/media_playback_router.hpp` keeps
general media playback provider selection separate from the low-latency game
audio backend. Native playback remains the default. libVLC can be selected only
when its provider is compiled and initialized; when enabled, failed or unavailable
libVLC playback can fall back to the native provider if the project leaves fallback
enabled.

The concrete adapter in `Source/Core/libvlc_playback_provider.hpp` is compiled
only when `MTB_ENABLE_LIBVLC` is defined. Configure with
`-DMTB_ENABLE_LIBVLC=ON` and provide the matching libVLC development headers
and import library. Package the matching libVLC shared runtime and VLC plugin
directory with the application; verify plugin discovery on each target platform.
The default remains OFF, so standard Windows builds do not acquire a VLC
dependency. The adapter is for general media files/URIs, not the real-time
`AudioBackend` used by gameplay mixing.

## Native FLAC and Ogg Vorbis decoders
The WindowsNext native codec path now vendors `dr_flac` and `stb_vorbis`
under `Source/ThirdParty`, with upstream license notices retained in
`AUDIO_CODEC_LICENSES.txt`. The bounded decoder adapter exposes FLAC and Ogg
Vorbis as native codecs and routes their decoded float PCM through the common
audio asset importer. Decoder input is held in memory, output is limited by the
importer's sample cap, channel layouts are validated, and non-finite samples
are rejected. MP3 and AAC remain explicitly unsupported; libVLC remains an
optional general-media provider and is not used for real-time game mixing.
