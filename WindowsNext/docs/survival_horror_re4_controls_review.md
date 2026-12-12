# Survival-horror classic and modern controls reference audit

Reviewed 2026-12-12: https://github.com/MaSieS4Fun/RE4ClassicModernControls

## Source and licensing
- Original repo: Steam RE4 2005 modern-controller mod, not a standalone game engine. The repo's LICENSE is MIT, copyright 2026 TuxLux40. README credits upstream TuxLux40/re4uhd-modern-controls; third_party/ contains additional dependencies that require separate licence review.
- README reports left-stick direct motion, right-stick camera/aim, over-shoulder aiming, aim+shoot, separate melee, hold-to-walk, contextual action, mapping/menu handling.
- The project is an xinput1_3.dll proxy/hook intended for a specific copyrighted game, with game-specific memory/state changes. Do not copy, ship, link or inject that mod, its binaries, hooks or protected game assets into MTBStudioX Pro.

## Existing MTB capabilities
- `survival_camera.hpp` already provides Fixed/Follow/FirstPerson/FreeDebug camera policy and development-only free camera.
- `survival_camera_transition.hpp` already provides smooth yaw/FOV/position camera transitions.
- Fighting input buffering is separate from character motion and device input.

## Independent MTB addition
- `WindowsNext/Source/Core/survival_controls.hpp`: classic tank steering versus modern camera-relative 2-axis motion, deadzone, walk/run preference, aim/look and gated shoot, with finite-input checks.
- `WindowsNext/Tests/survival_controls_test.cpp`: regression tests for both modes, camera-relative rotation, movement normalization, aim gating, walk/run and invalid input.
- `WindowsNext/CMakeLists.txt`: CTest target `survival_controls_test`.

## Unfinished integration
This policy is platform-independent logic only, not an external-game mod. Actual HID/GameInput/XInput-to-action mappings, GUI switching, character movement collision, animation selection, camera collision, context actions, accessibility and user remapping remain future work. The command and camera policies must be integrated with the actual survival horror creator runtime before describing a fully working control system.
