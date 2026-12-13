# Run the Windows builds on your own PC

GitHub-hosted Windows runners use paid Actions minutes. The three Windows
workflows now run on a self-hosted runner by default, which costs nothing.

## Install once (Windows 10/11 x64)

1. Install Visual Studio 2022 Community or Build Tools with the
   "Desktop development with C++" workload (includes the Windows SDK).
2. Install Git, CMake 3.21 or newer, and PowerShell 7 (`pwsh`):
   `winget install Git.Git Kitware.CMake Microsoft.PowerShell`
3. On GitHub open the repository, then Settings > Actions > Runners >
   New self-hosted runner > Windows x64, and run the commands it shows in
   PowerShell, in a short folder such as `C:\actions-runner`.
   Accept the default labels. Answer Y to "run as service" so it starts with
   Windows.
4. The runner shows as Idle on that page. Push a commit or re-run a workflow.

The PC must be on and online for jobs to run; queued jobs wait for it.

## Switch back to GitHub's machines

Settings > Secrets and variables > Actions > Variables: add
`WINDOWS_RUNNER` = `windows-latest`. Delete it to use your PC again.
