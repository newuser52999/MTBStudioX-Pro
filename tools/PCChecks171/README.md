# Build 171 Windows verification

Use the original [application source](https://github.com/newuser52999/MTBStudioX-Pro/commit/13f1d1c3b4dfe06d72e3f5c8ea3dae3a9ec64478)
and [Windows installer](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51611315082)
when reproducing these checks. This branch holds the test harness.
The native application in the PC kit has the same bytes as the original.

## What ran on hosted Windows

| Check | Result |
| --- | --- |
| [Original regression suite](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51603567422) | 306 of 306 passed, including both speech tests |
| [Launcher](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51682595903) | Setup and all four resolution jobs passed with software rendering. The runner had no sound device. |
| [Installation lifecycle](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51686276146) | 15 of 15 passed. Repaired a missing shader. The project and speech WAV survived repair, upgrade and uninstall. |
| [Paced timeline](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51685954395) | 45 minutes, 27,000 indexed frames and 2,700 markers. The offset stayed at 3 samples at 48 kHz. All 30 Media Foundation seeks passed. |
| [Project comparison](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51687974469) | Original split video had 14 blank samples out of 73. Continuous video had 0 out of 73. |

The installation script changes a disposable Windows profile and uses
the actual uninstallers. Keep it on GitHub-hosted runners. The paced
test uses a logical 10 ms cursor and an offline mixer. Of 270,000 waits,
83,398 ran at least 10 ms late. The longest delay was 56.699 ms.
The timing data cannot establish physical audio or screen latency.

## Movie Studio reproduction

Open the extracted Cinema/Cinema.mtbx from each project in the comparison
artifact. Select Movie Studio, then Stop and Play. The video contains
a wide shot, a close-up at 3 seconds and a final shot at 5 seconds.
The WAV cues use the repository's timeline_sound.mp4 fixture. The MP4
alone is silent. Use the continuous project with the original editor.

The split version uses adjacent clips from the same MP4. MoviePicture
cleared the displayed picture and re-opened the source on each new clip
ID. The [separate fix](https://github.com/newuser52999/MTBStudioX-Pro/commit/44df2684882a6e9ea4b495155f9f28fa744d13de)
changes the video continuity predicate in media_timeline_video_sync.hpp,
the decoder lifetime in movie_picture.cpp and the existing
media_timeline_video_sync_test.cpp. It preserves resets on seeks,
discontinuous source times and file changes. It is based on d89b375
and is outside the build 171 installer.

The [Windows comparison and regression run](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51688738059)
checked both original project ZIP hashes. There were no blank samples
in 71 observations of the split project or 70 of the continuous one.
Both editor self-tests and all 306 regression tests passed. The
[smoke suite](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51688666715)
passed 180 tests. The suites overlap. The
[WindowsNext build](https://github.com/newuser52999/MTBStudioX-Pro/actions/runs/51688666803)
also passed.

## Handoff

For integration, review the single application commit on
`codex/movie-preview-continuity`. The comparison workflow is isolated
on `codex/check-movie-preview` and depends on retained Actions artifacts.
The test scripts and workflow files on this branch are specific to 171.

Hardware acceptance is still open. Run the PC launcher on the target
Windows desktop, inspect the OpenGL renderer for all four resolutions
and listen to Test audio. Review the local PC-report.zip before sharing.
Use the project separately to check both cuts by sight and ear.
