# Bundled media tools

`ffmpeg.exe` and `ffprobe.exe` are built here from pinned sources: CPU codecs
(x264, x265 8/10-bit, libaom, native decoders), AMD AMF, Intel Quick Sync,
D3D11VA/DXVA2 and Media Foundation. No NVIDIA or CUDA code.

## Why this replaced the Gyan "essentials" ZIP
That general-purpose build was configured with `--enable-cuda-llvm
--enable-ffnvcodec --enable-nvdec --enable-nvenc` and loads `nvcuda.dll`,
`nvcuvid.dll` and `nvEncodeAPI64.dll` when present. These are compile-time
choices inside the two programs, so no packaging filter can remove them.

## Build (Ubuntu 24.04 or WSL)
    sudo apt-get install mingw-w64 cmake nasm make pkg-config git zip
    tools/ffmpeg/build_ffmpeg.sh --out <folder>
`sources.lock` pins every commit. For a machine without internet, copy a
populated source folder and add `--sources <folder> --offline`.

## Package offline (Windows)
    cmake -S WindowsNext -B build-next -A x64 -DMTB_FFMPEG_ARCHIVE=C:/path/mtbstudiox-ffmpeg-9.1-amf-cpu-win64.zip
    cmake --build build-next --config Release
CMake accepts only the SHA-256 in `WindowsNext/Source/Editor/ffmpeg_pin.cmake`.
After a rebuild that gives a different hash (another toolchain version), update
the pin in a reviewed commit.

## Verify
    pwsh tools/ffmpeg/Verify-MediaTools.ps1 -Media build-next/Release/media -Run
    pwsh tools/ffmpeg/Verify-MediaTools.ps1 -Media <app>/media -App <app> -Run -RequireAmf   # on the 890M
    pwsh tools/ffmpeg/Test-VerifyMediaTools.ps1          # PowerShell 7
    python tools/ffmpeg/test_bundle_ffmpeg.py
    python tools/ffmpeg/test_media_inputs.py --ffmpeg <app>/media/ffmpeg.exe --reference <any full ffmpeg>
    python tools/WindowsRelease/test_release.py

## Not included (the old ZIP had them; the app does not call them)
Encoders: MP3, Opus and Vorbis libraries, Theora, Xvid, VPx, WebP, Speex, GSM,
AMR. Filters: libass subtitles, drawtext, zscale, vidstab, VMAF, rubberband.
Inputs: AviSynth, VapourSynth, tracker and game music, DASH, network protocols.
Also: D3D12VA decode and encode (this toolchain lacks the headers; D3D11VA and
DXVA2 remain), iconv text conversion, and bzip2/LZMA-compressed TIFF or Matroska.
Decoding MP3, Opus, Vorbis, VP8, VP9 and WebP stills uses FFmpeg's own decoders.

## Licences and redistribution
The combined programs are GPL version 3. Texts ship in `media/LICENSE` and
`media/licenses/`; `media/README.txt` lists commits and configuration. Whoever
passes these programs on must offer the matching source (the checkouts listed in
`sources.lock` plus this script). H.264, HEVC and AAC can also carry patent royalties that these
licences do not cover. This is not legal advice.

## Hosting
`url` in `ffmpeg_pin.cmake` is empty because nothing has been uploaded. Until it
is set (or CI passes `MTB_FFMPEG_ARCHIVE`), any build of the application
without a local archive stops with an explanation. That includes GitHub CI.

## Rollback
Revert the commit, or restore `bundle_ffmpeg.cmake`, the CMake description and
the notices from the previous commit, remove `ffmpeg_pin.cmake`, and delete
`codec-cache` in the build folder. The release check rejects the old NVIDIA
build, so a rolled-back package cannot pass release assembly.
