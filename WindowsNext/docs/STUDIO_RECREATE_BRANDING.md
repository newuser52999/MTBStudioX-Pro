# Studio ReCreate — public branding handoff

Owner approved 2026-12-16. Deadline for handoff: Friday 18 December 2026 00:30 Australia/Perth.

- Display title: **Studio ReCreate** (case and spacing exact).
- Existing `mtb::clone`, `Clone*` types, paths `CloneMode` and `NewClone`, project formats, permissions and test target names stay unchanged.
- Use `mtb::clone::studio_display_name_wide` from `Source/Core/clone_display_name.hpp` in Win32 labels and `studio_display_name` for narrow text. The source is ASCII and constants are null-terminated. Do not use display strings as persistent keys, folder names or command identifiers.
- Claude: connect the title wherever the feature is exposed in the Windows UI, then review menus, dialogs, tooltips, status messages, help and release notes. Do not introduce a new duplicate studio or change native IDs. Inspection of `Source/AppShell/main.cpp` at base found internal clone timeline identifiers but no literal public `Clone Mode` label; no UI file was modified. Existing PR #38/#40 remain reconciliation work, not merge-ready.
- Update public documentation/installer labels when integrating; retain existing user projects and required notices. Renaming is not permission to reproduce third-party assets.

## Verification
Base `8bef4be60fa5b62b5ca8005b7ea527ae9e95ca3e`. Exact source snapshots of `clone_workspace.hpp` and `clone_folder_layout.hpp` were obtained from GitHub at that revision. Extended the existing `clone_workspace_test.cpp` with compile-time branding assertions for narrow and wide strings and runtime compatibility assertions for legacy directory names. GCC 14.2.0 Linux: compiled and ran with exit 0 in C++17 and C++20 using `-O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`; all existing workspace tests ran with assertions enabled. Windows/MSVC, CMake/CTest and visible UI verification remain pending. No changes to AppShell, Editor, CMake, CI, packaging, or main.
