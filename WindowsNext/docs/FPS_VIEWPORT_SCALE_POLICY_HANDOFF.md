# FPS viewport scale policy — Google draft reconciliation

Base: codex/fps-split-screen-roster-20261216 at 1f15fa1d52f524c942828fba25afb1e71492e0f3.
Provenance: user-supplied Google FPS session/controller drafts requested per-player adaptive resolution; their SessionRules and ViewportRect conflict with existing roster definitions. Added a separate compatible policy, not a replacement roster.

The frame-thread policy consumes existing LocalViewportLayout and actual host-supplied per-view GPU timing and budget samples. Uses bounded EMA, configurable scale limits and step, hysteresis and consecutive raw + smoothed threshold samples. A single spike does not trigger a delayed scale change. Retains player-ID-based history for active players across viewport layout changes; removed/disconnected views lose history. Bad configuration and missing, malformed, duplicate or non-finite samples fail without changing plan or history. Host must reset on project/session switch and supply non-overlapping budget shares; apply scales to render targets, not HUD coordinates.

## Executed tests
GCC 14.2.0 Linux:
- Existing fps_split_screen_roster_test: exit 0.
- New fps_viewport_scale_policy_test: exit 0 using strict C++20 warnings as errors.
- Extended single-spike case initially exposed delayed throttling from EMA; fixed by requiring both raw and smoothed thresholds for the streak; expanded test exit 0.
- AddressSanitizer + UndefinedBehaviorSanitizer: exit 0 with leak checking disabled (environment limitation).

From repository root:
```sh
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_split_screen_roster_test.cpp -o /tmp/mtb-fps-roster
/tmp/mtb-fps-roster
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_viewport_scale_policy_test.cpp -o /tmp/mtb-fps-scale
/tmp/mtb-fps-scale
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_viewport_scale_policy_test.cpp -o /tmp/mtb-fps-scale-san
ASAN_OPTIONS=detect_leaks=0 /tmp/mtb-fps-scale-san
```

No actual GPU timestamps, AMD hardware acceleration, networking, production renderer wiring, Windows compilation, or full build verified. This policy is optional and requires renderer integration by the responsible owner. No AppShell, Editor, CMake, CI, packaging or licence edits. Do not merge automatically.
