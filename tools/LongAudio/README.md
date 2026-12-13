# Add a long WAV to MTBStudioX Pro

Use the Windows x64 helper with the streaming build of MTBStudioX Pro on
`codex/windows-integrated`. Its purpose is to bring recordings larger than
the existing asset picker accepts into the timeline.

1. Save your project and close it. Keep a backup. Leave existing assets in place.
2. Run **MTB-LongAudio.exe**, choose the saved `.mtbx`, then choose a WAV.
3. Confirm the copy. Allow disk space for another copy of the WAV and wait
   while it is checked. A slow drive can take several minutes.
4. Open the new **project name - Audio number.mtbx** in the streaming build.
   The recording starts at the previous end of the timeline on track 1.
   Seek there and play. Keep the new **MTB-Recording-number.wav** alongside
   the new project. The two project files share the original assets.

The helper is unsigned. The command-line equivalent in PowerShell is

    .\MTB-LongAudio.exe "C:\Projects\Demo.mtbx" "D:\Recordings\Take.wav"

Success prints the new path and returns 0. A failed import returns 1 and
invalid arguments return 2. No existing project or WAV is overwritten.
The new project uses this build's current save format, including when the
original was an older project. A failed import can occur if the destination
is read-only, space runs out, a path is too long, the project has reached
its asset or clip limit, or the recording is invalid.

## Scope

* Mono or stereo RIFF WAV at 8 to 192 kHz, PCM 8/16/24/32-bit or finite
  32-bit float. Standard RIFF size limits apply. No RF64 or compressed WAV.
  Total timeline length must fit 24 hours.
* Validation and copying scan the file in blocks. During playback, each
  active WAV clip has its own 16,384 to 65,536 frame queue and read cursor. Long
  recordings can still take time to hash when opening or saving projects.
* This helper appends a timeline clip. Sound-event banks, compressed formats,
  and the built-in asset picker retain their existing limits.

## Build from source

From the repository root in an x64 Visual Studio developer command prompt

    cl /std:c++17 /EHsc /O2 /DUNICODE /D_UNICODE /DNOMINMAX tools\LongAudio\import.cpp /Fe:MTB-LongAudio.exe comdlg32.lib user32.lib ole32.lib windowscodecs.lib uuid.lib

The Windows hybrid_asset_pipeline_test exercises the importer, reopens a
new copy, seeks into the appended clip and verifies the mixed sample.
