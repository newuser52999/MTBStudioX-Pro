# Stage provider handover — review only

Base: codex/windows-integrated 463f9a0220f52c56347564238ba36834eb5b5bb0. These nine headers are archived from the latest accessible user-pasted revisions, with source filenames in individual commit messages. They are not integrated or compiled. No production source or CMake changes. Do not merge blindly.

Claude owns stage architecture, editor, CMake and CI per PARALLEL_WORK.md. Preserve existing 2D stage generator and reconcile interfaces before adopting these drafts. New first-party code targets C++20, local CPU fallback and optional AMD-friendly compute. Keep MTBX physics distinct from compute backend.

Review outstanding: water configure must reject invalid settings; vegetation must skip Ice water; climate must reject overlapping input/output spans; registry mask shift must be safe and locking methods must not incorrectly promise noexcept. Verify asset IDs, transforms, cancellation, memory limits and dependencies. Add focused tests and run Windows build before integration.

Only nine of 26 drafted modules are archived in this initial batch. Missing dependencies and remaining drafts must be recovered from their original sources; do not treat this directory as a standalone build. No tests run.
