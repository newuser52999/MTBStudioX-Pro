# FFmpeg AMD/CPU repair — integration status

## Scope
This branch is based on PR #329 head `d790f2a58580aab76e61ebe6199ba713ea5fca39`.
It replaces the general-purpose Gyan FFmpeg archive pin with the verified
MTBStudioX FFmpeg 9.1 Windows x64 archive:
`mtbstudiox-ffmpeg-9.1-amf-cpu-win64.zip`.

Pinned SHA-256:
`47713a2624080b8a0326a32e2b83c194ad3911ad745b86e779b954841d9ff6e3`.

## Changes in this branch
- CMake bundler accepts only the pinned archive hash, supports offline cache or
  `MTB_FFMPEG_ARCHIVE`, rejects incomplete packages and removes stale extraction.
- Copies FFmpeg, ffprobe, README and all licence files.
- Adds pinned source commit list and the cross-build script for FFmpeg 9.1,
  x264, x265, libaom, AMD AMF headers, Intel libvpl and zlib.
- Adds a Windows media package verifier and offline CMake bundling tests.
- Removes NVIDIA NVENC from the native video menu and Cinema candidate list.
- Old persisted `Encoder::Nvidia` settings now select CPU software encoding,
  preserving enum compatibility while avoiding a dead NVENC choice.
- Disables the old Setup-Video WinGet download of general-purpose Gyan FFmpeg.

## Verified evidence from uploaded archives
- ZIP SHA-256 matches the repository pin.
- ZIP integrity check passed; 18 entries; required executables and licence files present.
- Both executables are Windows x64 PE files.
- Static import inspection found Windows system DLLs only.
- No NVIDIA/CUDA DLL names or configure markers found in either executable.
- FFmpeg and ffprobe SHA-256:
  - ffmpeg.exe: `30b6c11b3376aea7dbabe393f75f9794c531f2f235e9ef114ec876b749332e59`
  - ffprobe.exe: `362af2ddbd0d81932519d93520f4163f1a37edf108a08f4507adb78883eb7503`
- Actual CMake bundler copied both executables and all licence files successfully.
- Uploaded patch's CMake test suite: 10/10 passed.
- Existing video-output tests were extended to confirm a legacy NVIDIA encoder setting becomes CPU H.264.

## Not yet verified
- Windows execution of ffmpeg.exe/ffprobe.exe.
- Windows MSVC application Release build after this branch's AppShell changes.
- Actual Radeon 890M AMF hardware encode/decode.
- Actual Windows PowerShell verifier run.
- End-to-end CPU fallback if a live-recording AMF encoder fails after frames have already been streamed. File/sequence exports and old persisted NVIDIA selections use CPU fallback; live mid-stream replay would require spooling raw frames.
- CI download: `url` in `ffmpeg_pin.cmake` intentionally remains empty until the owner hosts the exact ZIP and corresponding source. Local builds must pass `-DMTB_FFMPEG_ARCHIVE=<path>`.

## Licensing and distribution
The combined FFmpeg programs are GPLv3; x264/x265 are GPLv2+ and libaom
includes its BSD licence and patent grant. The source archive and build script
must be offered with distributed binaries. H.264, HEVC and AAC patent
obligations are separate from software licences. This is an engineering
record, not legal advice.

## Safety and integration boundaries
No main-branch edits, no merges, no model weights, and no user learning data.
This branch does not change Clone Mode. The archive URL is not guessed or
invented. Do not publish a release until the owner-hosted source/binary offer,
Windows runtime tests and Radeon AMF checks are complete.

## Radeon 890M runtime results — 2026-12-26

User-provided Windows runtime evidence:
- Radeon 890M Graphics, driver 32.0.32031.5009.
- FFmpeg 9.1 and ffprobe start successfully; the packaged executables expose AMF, libvpl, libx264, libx265 and libaom-av1 encoders and contain no NVIDIA/CUDA markers.
- CPU H.264 test: PASS.
- AMD AMF H.264 1280x720, 30 fps, 3-second MP4: PASS; ffprobe reported h264, 1280x720.
- AMD AMF AV1 1280x720, 30 fps, 3-second MP4: PASS; ffprobe reported av1, 1280x720.
- AMD AMF HEVC Main / 8-bit NV12 1280x720, 30 fps: PASS; ffprobe reported hevc, 1280x720, yuv420p.
- AMD AMF HEVC Main10 / P010 10-bit: FAILED to initialise (AMF error 4). Do not claim hardware 10-bit HEVC support on this machine yet. Keep a CPU 10-bit HEVC route available.
- Earlier AMF H.264 probe using default parameters failed once with AMF error 5; a subsequent real-file H.264 encode succeeded. This indicates the simple verifier probe's configuration is not a reliable capability gate by itself.
- AV1 and HEVC outputs were checked with ffprobe, so these are actual encoded files rather than encoder-list detection only.

Current device matrix: H.264 AMF PASS; HEVC Main AMF PASS; AV1 AMF PASS; HEVC Main10 AMF NOT VERIFIED / currently failing; CPU H.264 PASS. HEVC Main10 diagnosis is still open and must not block the working CPU fallback or the confirmed hardware codecs.
