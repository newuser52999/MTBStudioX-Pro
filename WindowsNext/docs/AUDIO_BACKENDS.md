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
