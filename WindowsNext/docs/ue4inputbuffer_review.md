# UE4InputBuffer reference review (2026-12-12)

Source: https://github.com/Isatin/UE4InputBuffer

- License: MIT, Copyright (c) 2017 Isatin (repository LICENSE); original source headers credit Isaac Hsu.
- Unreal Engine 4 plugin with a buffered player controller, input history, and command assets that match sequences of input events.
- Command asset entries provide required/ignored events, optional exact matching, held-input min/max duration, per-step min/max intervals and command time limits. The plugin is UE4-specific and is **not** a standalone controller runtime.
- Existing MTBStudioX Pro fighting scene and team elimination modules did not contain a deterministic input-command history. Their responsibilities remain separate.

## MTB implementation

- `WindowsNext/Source/Core/fighting_input_buffer.hpp`: new independent C++17 fixed-frame input history with bounded capacity; command step masks, exact matching, holds, age and gap limits.
- `WindowsNext/Source/Core/fighting_input_router.hpp`: new original adapter that routes per-team, per-active-fighter input history through `TeamElimination` without copying histories between team slots.
- `WindowsNext/Tests/fighting_input_buffer_test.cpp`, `fighting_input_router_test.cpp`: basic sequence, expiry, gap, hold, invalid command, capacity, team isolation and elimination checks.
- `WindowsNext/CMakeLists.txt`: registers both tests.

No UE4 code, assets, binary plugin, Blueprint definitions, or third-party dependencies imported. All input APIs use user/project-assigned bitmasks. **Not yet connected to Windows raw input, universal controller mapping, playable combat or the character editor;** no runtime claims until that integration and tests are performed.

## Further wiring

Implement an explicit input event adapter for keyboard/gamepad, one-shot consumption/priority for overlapping commands, reproducible capture/playback fixtures, input recorder UI and fighting game state reactions. Keep controller device mapping separate from input-command semantics.
