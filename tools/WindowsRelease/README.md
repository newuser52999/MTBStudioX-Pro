# Windows editor release

Run **Windows Qt editor** in GitHub Actions on the `main` branch, or use
`gh workflow run windows-qt-editor.yml --ref main`. To exercise the release
on another branch, pass `-f release_candidate=true`. Only a main run labels
the bundle as main. No upload to a distribution site is involved.

The final **MTBStudioX-Unified-Windows-x64** artifact contains a ZIP and a
SHA-256 file. Download the artifact and expand the outer Actions archive.
Use `Get-FileHash *.zip -Algorithm SHA256` in that folder and compare with
the text file before extracting the inner ZIP. The manifest identifies the
source commit, Actions run and four payload hashes. A checksum detects
corruption. It does not sign the installer.

The native regression build runs on the same commit. The runtime distributed
inside the editor comes from the editor build, with its matching build number.
The release waits for the installed editor tests, the full native test suite,
the A/V check, four Cinema exports, and four setup and uninstall checks.
The setup tests deliberately reject a software renderer as a hardware pass.

## A/V coverage

To reproduce from the repository root with CMake, Python 3 and FFmpeg plus
ffprobe in the same folder, allow 3 GiB of temporary space.

```powershell
cmake -S WindowsNext -B av -A x64 -DBUILD_TESTING=OFF -DMTB_BUILD_AV_PROBE=ON
cmake --build av --config Release --target mtb_av_soak
python tools/WindowsRelease/verify_sync.py --probe av/Release/mtb_av_soak.exe --ffmpeg "path/to/media/ffmpeg.exe" --output sync-windows.json
python -B tools/WindowsRelease/test_release.py
```

The verifier only accepts `--output sync-windows.json`. It replaces that file
in the current working directory after verification succeeds. Move the report
afterward if you want to keep it elsewhere.

The accelerated check uses the existing one-second test asset. It trims AAC
padding before repeating the audio and constructs a constant-rate video with
[FFmpeg setts](https://ffmpeg.org/ffmpeg-bitstream-filters.html#setts).
Every 10 fps packet must have its exact expected timestamp. Each second's
first green frame is compared to the first mixed audio sample over the test
threshold. The allowed marker offset is 48 samples at 48 kHz (1 ms).
The test checks 30 pause and resume points. On Windows it also checks
Media Foundation frame colours and timestamps at those positions.

The live Windows player uses submitted audio frames minus
[queued frames](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-getcurrentpadding)
and converts the absolute count to milliseconds before subtracting successive
positions. The timer takes over on device loss. A
[stream reset](https://learn.microsoft.com/en-us/windows/win32/api/audioclient/nf-audioclient-iaudioclient-reset)
discards the previous queue on transport changes. The audio service regression
test models a 100 ppm clock difference at 44.1, 48, 96 and 192 kHz.

Physical output still requires a separate uninterrupted run. With low speaker
volume, compare the marker and red-to-green change on the same display and
audio device at the start, each hour and the end. Record the device names,
offsets and whether an endpoint changed or playback stalled. A recording of
the display and speakers together can distinguish a constant delay from drift.
Skip flashing-colour tests if photosensitive.

## Radeon 890M verification

On the Windows PC, close the editor and run the unsigned
`MTBStudioX-Cinema-GPU-Setup.exe` from the extracted bundle. This installs
or checks the per-user editor. It runs four renders and decodes the MP4s.
Choose **Open results** and review `GPU-report.zip` before sharing it.
It contains text reports. No upload is needed for a local check.

```powershell
$version = (Get-Content .\manifest.json -Raw | ConvertFrom-Json).version
python tools/WindowsRelease/verify_gpu.py "path/to/GPU-report.zip" --version $version
```

Run the Python command from the source checkout with the version from the
bundle. It cross-checks logs, not hardware attestation. A 890M renderer can
produce a valid film with CPU encoding. Only `h264_amf` identifies AMD AMF
encoding. Expect 216 unique frames each at 1080p, 1440p and 4K, then 24 at
8K, all at 24 fps. This short 8K check cannot establish sustained throughput.
