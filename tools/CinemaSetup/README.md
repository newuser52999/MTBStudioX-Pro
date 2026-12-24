# One-click Cinema setup for Windows x64

Download **MTBStudioX-Cinema-GPU-Setup-x64** from a successful **Windows Qt editor** workflow run. Extract the ZIP, close any open editor windows and double-click **MTBStudioX-Cinema-GPU-Setup.exe**. Use your normal account on the local Windows desktop. Allow at least 2 GB of free space. The executable is unsigned.

The launcher installs or upgrades the per-user editor, native runtime, Qt, C++ runtime, FFmpeg and ffprobe. It adds Start menu entries and registers .mtbx files. It verifies the embedded installer and checks each packaged file against the matching portable build. A second launch reuses a verified installation. A newer or unidentified registered version stops setup. Remove the editor through Windows Settings → Apps.

## Reading results

Each resolution runs independently. A pass requires a recognized hardware OpenGL renderer, project and timeline checks, a playable H.264 export, the expected resolution and duration, and a full decode with distinct frames. Each film uses 24 fps. Full HD, QHD and 4K each run for nine seconds. The three-shot 8K sample lasts one second. This short test does not measure sustained performance.

**Play** opens a verified film. **Open results** opens the local folder containing projects, movies, Results.txt and GPU-report.zip. The ZIP contains only text reports. Review the driver information and error messages before sharing. No results are uploaded. Each run writes a new folder under `%LOCALAPPDATA%\MTBStudioX\GPU-Test-*`, which you can remove separately.

The OpenGL line identifies the scene renderer. CPU (libx264) means the CPU encoded the video. The GPU can still render the scene. If the driver check fails, install the manufacturer's current desktop OpenGL 3.3 driver. On hybrid systems, select the high-performance GPU for `MTBStudioX Editor.exe` in Windows Graphics settings. Windows N may also need the Media Feature Pack.

## Building and testing

Use the installer and expanded portable folder produced by the **same trusted Windows Qt editor build**. In PowerShell from the repository root, with the two inputs under dist, run

```powershell
$installer = Get-ChildItem dist -Filter 'MTBStudioX-Pro-Editor-*-x64-setup.exe'
./tools/CinemaSetup/Build.ps1 -Installer $installer.FullName -App 'dist/MTBStudioX Pro Editor' -Output 'dist/MTBStudioX-Cinema-GPU-Setup.exe'
```

The launcher accepts `--unattended` with an optional single resolution of `1080p`, `1440p`, `4k` or `8k`. The editor still requires a desktop. Exit code 0 means all requested GPU checks passed, 1 means a failed or stopped test and 2 means a setup or argument error.

The hosted Windows tests launch the normal GUI on a clean machine, check all four missing-driver messages, close the window, then rerun the installed editor via the launcher with a checksum-verified software OpenGL driver. They require a valid film and a failed hardware check. The software driver is restricted to the test machine. Physical GPU verification requires a separate run on a GPU-equipped Windows PC.
