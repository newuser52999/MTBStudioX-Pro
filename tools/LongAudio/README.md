# MTBStudioX Pro • Audio and video import

The Windows editor includes **Import MP4 with audio**, **Sync external WAV to video** and **Append long recording**. These save the editor project before processing its audio. The MP4 command adds the video to that saved project first. Cancelling audio processing stops the new audio copy and leaves the saved video in place.

Alternatively use the standalone Windows x64 helper with the streaming build on
`codex/windows-integrated`. It creates a new project and a WAV beside
your original. Existing audio stays in the mix. Use the original project
for another attempt to avoid doubling a soundtrack.

1. Save and close the project. For video sync, first use **Import MP4**
   in the editor and save. Keep the video and all other assets in place.
2. Run **MTB-LongAudio.exe**. Choose the saved `.mtbx`.
3. Choose a mode using the two questions below.
4. Confirm the new copy. Large recordings need free space and can take
   several minutes to process.
5. Open **project name - Audio number.mtbx**. Keep the new
   **MTB-Recording-number.wav** beside it. Both projects share the
   original assets.

| Use the last video? | Use its own audio? | Result |
| --- | --- | --- |
| Yes | Yes | Extract the first supported MP4 audio stream into a WAV. |
| Yes | No | Choose a full-length WAV with the same time origin as the video. |
| No | — | Append a WAV after all existing clips. |

The last video is the last video by timeline start, with track and clip ID
breaking ties. Both sync modes honor its timeline position, source trim
and end. A shorter recording ends early. For a trimmed movie, supply the
full original audio. No automatic time stretching is performed.

## Windows requirements

The helper is unsigned. It needs Media Foundation, including the Media
Feature Pack on Windows N. Extraction supports a first audio track that
Windows can decode to mono or stereo 16-bit PCM. It requires an unchanged
MP4 imported with the editor, up to 128 MiB. If the movie is silent or
unsupported, choose the external WAV mode. No existing files are overwritten.

PowerShell examples

    .\MTB-LongAudio.exe --soundtrack "C:\Projects\Demo.mtbx"
    .\MTB-LongAudio.exe --align "C:\Projects\Demo.mtbx" "D:\Take.wav"
    .\MTB-LongAudio.exe "C:\Projects\Demo.mtbx" "D:\Take.wav"

Success prints the new path and returns 0. Import errors return 1 and
invalid arguments return 2. Check free space, write access, project
limits and input formats if the import fails.

## Limits and playback

* WAV input supports mono or stereo RIFF WAV at 8 to 192 kHz, PCM
  8/16/24/32-bit or finite 32-bit float. Standard RIFF size limits apply.
  No RF64 or compressed WAV. The timeline must fit 24 hours.
* During playback, each active WAV clip has a queue of 16,384 to 65,536
  frames. Hashing on open or save still takes time.
* The standalone helper works outside the editor. The original picture-only
  MP4 command remains available. Use the dedicated long recording control
  instead of the general asset picker for large WAV files.

## Build from source

From the repository root in an x64 Visual Studio developer command prompt

    cl /std:c++17 /EHsc /O2 /DUNICODE /D_UNICODE /DNOMINMAX tools\LongAudio\import.cpp /Fe:MTB-LongAudio.exe comdlg32.lib user32.lib ole32.lib windowscodecs.lib uuid.lib mfplat.lib mfreadwrite.lib mfuuid.lib

The Windows hybrid_asset_pipeline_test covers extraction, alignment,
reopening and mixed audio. The media_timeline_video_sync_test checks
audio impulses against decoded color changes.

## Interrupted jobs and space

The standalone importer and editor use the same space checks and publication
steps. The helper reports insufficient space in its dialog or on standard
error and returns 1. A recording import never replaces a project or WAV
with the same output name. If the helper stops during publication, use
[the Windows editor recovery steps](../../WindowsNext/docs/PROJECT_RECOVERY.md#if-recording-import-stops-unexpectedly).
