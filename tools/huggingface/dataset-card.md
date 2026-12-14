---
license: other
license_name: mtbstudiox-all-rights-reserved
pretty_name: MTBStudioX Pro builds
tags:
- windows
- game-engine
- builds
---

# MTBStudioX Pro builds

Verified Windows builds of **MTBStudioX Pro**, published automatically from
the GitHub repository
[newuser52999/MTBStudioX-Pro](https://github.com/newuser52999/MTBStudioX-Pro)
(the source of truth). A build is published only after the full Windows
regression suite passed on GitHub's `windows-latest` runner.

## Layout

| Path | What it holds |
| --- | --- |
| `builds/<branch>/v<version>-<commit>/` | One verified build. Never overwritten. |
| `latest/<branch>/` | A copy of that branch's newest verified build. |

`<branch>` is the development branch with `/` replaced by `-`, for example
`claude-physics-development` (Claude) or `codex-windows-integrated` (ChatGPT).
The version is `YYYY.M.D.<run number>`, which only ever goes up, and it is
stamped into the executable (Properties > Details).

Each build folder contains:

- `MTBStudioX-Pro-<version>-x64.zip`: the application. Extract it and keep
  `resize_rgba.cso` beside `MTBStudioX Pro.exe`. Needs Windows 10 or 11
  (64-bit) and a DirectX 12 GPU; the Visual C++ runtime is built in.
- `MTBStudioX-Pro-<version>-symbols.zip`: the matching PDB, for reading crash
  dumps from `%LOCALAPPDATA%\MTBStudioX Pro\crashes`.
- `source.zip`: the source at that commit.
- `REPORT.md`: version, branch, commit, time, test counts, changes since the
  previous build, and file checksums.
- `manifest.json`: the same facts for tools, including each file's size and
  SHA-256. Read file names from here rather than guessing them.
- `CHANGES.txt`, `ctest-results.xml`, `ctest-log.txt`, `docs/`.

Hardware checks (speakers, file pickers, game pads, video timing) are not
covered by the automated run; see `docs/BUILD_CHECKLIST.md` in a build folder.

Copyright 2026 MTBSTUDIOX. All rights reserved.
