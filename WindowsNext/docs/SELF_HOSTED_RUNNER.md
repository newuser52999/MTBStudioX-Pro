# Run the Windows builds on your own PC

Only for a private repository. GitHub-hosted Windows runners are free for
public repositories but use paid Actions minutes for private ones. The
workflows default to `windows-latest`; to use your PC, set the repository
variable `WINDOWS_RUNNER` to `self-hosted`. Never do this while the
repository is public: pull requests from strangers would run on your PC.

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
4. The runner shows as Idle on that page. Add the repository variable
   `WINDOWS_RUNNER` = `self-hosted` (Settings > Secrets and variables >
   Actions > Variables), then push a commit or re-run a workflow.

The PC must be on and online for jobs to run; queued jobs wait for it.

## Switch back to GitHub's machines

Settings > Secrets and variables > Actions > Variables: delete
`WINDOWS_RUNNER`.
