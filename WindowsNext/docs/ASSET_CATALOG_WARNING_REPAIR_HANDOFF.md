# Asset catalog compiler warning repair — 2026-12-16

Owner-supplied Claude Free patch for sim_make_asset_catalog.hpp.
Reconciled against PR #66 head 096e1d240ecf897b25490fc341ff8984a8e1ce3c.
Original catalog blob b7b62fa8c248191bebc0429b6b89c63fb77a1b80 matches
Claude's patch base. Two identical single-line sequences in
AssetCatalog::remove and AudioBindingCatalog::remove were split across
three lines. Non-whitespace content verified identical. No behavior change.

Fifteen input source files were fetched and independently checked using
their Git blob hashes. The already-tested C++17/C++20 VoiceLinePlayer repair
on #66 was retained rather than overwritten by the owner's alternative
C++17-compatible Claude patch.

## Actual local test record

GCC 14.2.0 Linux: before change, strict C++20 builds of all three existing
test suites failed with the two catalog misleading-indentation diagnostics.
After change, all three tests compiled with zero diagnostics and exited 0
under both C++17 and C++20 in Release-style configuration.

    for standard in c++17 c++20; do
      for name in sim_make_asset_catalog sim_make_asset_browser voice_line_player; do
        g++ -std=$standard -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/${name}_test.cpp -o /tmp/mtb_catalog_test && /tmp/mtb_catalog_test || exit 1
      done
    done

No warning exemptions were used for the final runs. Native Windows/MSVC,
full CMake/CTest, and target hardware tests not executed. Keep draft
until coordinated review and Windows smoke verification. No AppShell,
Editor, CMake, CI, installer, or main edits.
