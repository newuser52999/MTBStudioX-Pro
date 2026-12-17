# Clone Source Importer — review record — 2026-12-15

## Files
- `WindowsNext/Source/Core/clone_source_importer.hpp`
- `WindowsNext/Tests/clone_source_importer_test.cpp`

## Behavior
- Builds a deterministic import plan from caller-supplied relative paths and file metadata; it does not open files or extract archives.
- Classifies source code, 3D models, stage/images, animation, video, audio, archives, documents and unknown formats.
- Rejects absolute paths, drive-rooted paths, traversal segments, empty/dot path segments and Windows-invalid path characters.
- Rejects duplicate paths case-insensitively and treats slash/backslash as equivalent for duplicate detection.
- Enforces configurable file-count, per-file-size and total-size limits.
- Requires explicit user authorization by default and rejects symbolic links by default.
- Failure is atomic: no partial file list is returned.
- Does not delete or modify original files.

## Regression test source
`clone_source_importer_test.cpp` covers classification, relative path acceptance, traversal and absolute path rejection, invalid path characters, duplicate path detection, authorization, symlink rejection, file-count and byte limits, empty batches, and explicit policy overrides.

## Verification status
The source and test were reviewed against each other, but **no compiler or test execution has yet been performed** for these files. The test is not registered in CMake. Claude owns CMake and CI registration. Do not report this module as compiled or passed until a C++20 compiler run is recorded.

## Scope limitation
This is an import-planning and metadata-validation layer only. Actual filesystem enumeration, archive extraction, file decoding, malware scanning, content hashing, and safe staging into a temporary workspace are separate adapters still required. Archive extraction must enforce path and expansion limits independently; validating archive member paths is mandatory before writing extracted files.
