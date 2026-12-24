# MTBStudioX Pro video

Extract the Windows package to a writable folder. Run **Setup-Video.cmd** once to download FFmpeg with WinGet, or place a trusted static Windows x64 build of ffmpeg.exe beside MTBStudioX Pro.exe. FFmpeg is a separate dependency. The app never downloads software or uploads recordings. The setup helper uses the Gyan.FFmpeg package and checks for libx264. Optional software codecs use libx265 and libsvtav1.

## Record the DirectX preview

1. Open the scene panel in the native Windows editor and start preview playback. Keep the window visible. Confirm app sound is playing through the selected output.
2. Select **Video → Record preview and app audio → 60 FPS** or **120 FPS** and choose a new MP4 name. The Video menu displays REC and the target rate. Experimental 240 FPS requires very fast hardware.
3. Choose **Video → Stop recording and save**. Wait for confirmation. Minimizing the app or hiding the scene ends capture. Cancel discards the temporary output.

Recording uses the native preview buffer (initially 580 × 240, SDR). Other windows, microphone input and system audio are excluded. App audio uses the first two output channels, aligned to the recording clock at 48 kHz. No submitted audio means a silent video. No additional motion is synthesized. A slow renderer repeats frames to preserve normal speed and reports the count at completion. If the encoder falls more than three seconds behind, capture fails. Try a hardware encoder or a lower rate. Allow space for intermediate video, raw audio (about 23 MB/minute) and the final MP4.

## Export

- **Video → YouTube 60 FPS** converts an existing SDR movie to a fast-start H.264 MP4 with AAC if audio is present. A 120 FPS source plays at normal speed with half as many frames. Upload the resulting file separately.
- **Export video file** supports 60, 120 and experimental 240 FPS. Half-speed and quarter-speed choices slow both picture and sound to 60 FPS. Raising the rate of a slower source duplicates frames.
- **Render numbered images offline** accepts a contiguous sequence such as scene0001.png, scene0002.png and an optional audio file starting at frame zero. Each image is one frame. Audio is padded or trimmed to the video. Use this path when live capture cannot keep up. Export preserves source size with padding for odd dimensions. This is file and sequence export, not direct project timeline rendering.
- Choose **Codec** and **Encoder** before starting. Hardware support depends on the FFmpeg build, driver, GPU, resolution and rate. AMD AMF, NVIDIA NVENC and Intel Quick Sync are selectable. Try software H.264 if hardware encoding fails.
- **10-bit HDR export** accepts already mastered BT.2020 PQ sources with HEVC or AV1. It sets PQ color signaling, without generating HDR detail or mastering metadata. Use an SDR source for YouTube mode. The DX12 preview itself is 8-bit.

The selected destination must be a new file. Errors may leave a diagnostic log in the destination directory. No files are overwritten.

## Verification

Build the video_output_test target with CMake. With ffmpeg and ffprobe on PATH, run
`python Tests/video_roundtrip.py path/to/video_output_test` from WindowsNext. This exercises the actual encoder arguments on synthetic pixels and silence. It does not exercise Windows capture devices. For Windows verification, record moving content and an app sound at 60 and 120 FPS. Check the repeated-frame counts, play back the files, compare sound alignment near the start and end, and verify each installed hardware encoder separately.
