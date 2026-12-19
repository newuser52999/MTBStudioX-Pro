# Phase 3 timeline recovery — 2026-12-17

Base: PR #81, commit 7eab41b8c64ff02d99716fa9d0c4eeef72c64b64.
Owner provided Claude's earlier MediaTimeline and CloneSourceImporter C++17 repair in chat. Recovered equivalent syntax/compatibility edits here, with a compact boundary test derived from the supplied test. No changes to validation policy. CMake focused list registers both importer tests and removes the repeated project_asset_removal token.

New repairs: undo returns the immediately preceding 1500 ms state after history.clear (which only clears history); clipboard clear does not clear selection, so test checks both independently; command dispatcher intentionally clears selection on undo/redo, so test checks duplication rejection until the pasted clips are reselected. No change to these production controllers. Left-edge source in-point advances when trimming and retreats when extending, with checked arithmetic; extension before source zero is rejected without changing the clip. Right-edge extension holds start/source fixed. New tests verify those semantics.

Local input: 23 files fetched from pinned GitHub commit, each blob hash matched. This is a focused source snapshot, not a complete checkout. See verification.txt and unified patch.

Remaining: full CMake registration audit, clone std::span consumers and C++20 target propagation, Kokoro codec linking, waveform and other runtime failures, Windows-only builds and CI. No claims about whole-suite pass count, GPU or production release. Existing warning debt remains. No main edits, no merge.
