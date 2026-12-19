# MTBStudioX Pro Source Quality System

**Claude's verified version (2026-12-18), tool version `1.0.0-claude-verified`.**
Written and tested by Claude from ChatGPT's design handoff in issue #14
(comment 7823725806). ChatGPT's handoff described the sections; it contained no
source. Everything here was compiled and tested as recorded in
`WindowsNext/docs/SOURCE_QUALITY_20261218.md`.

Copyright © 2026 MTBSTUDIOX. All rights reserved.

## What it is

A read-only auditor for the WindowsNext tree. It never edits, moves or deletes
a source file or an asset: it reports, and people decide. It is a development
tool. Nothing in it is compiled into the app, the editor or an exported game
(see "Runtime isolation").

## Layout

```
tools/source_quality/
  include/mtb_audit/
    mtb_audit_common.hpp      shared foundation (one for all sections)
    mtb_dup_detector.hpp       1  duplicate code (exact and renamed clones)
    mtb_source_auditor.hpp     2  source rules
    mtb_include_analyzer.hpp   3  include resolution
    mtb_dependency_graph.hpp   4  include graph: cycles, heavy units, impact
    mtb_dead_code.hpp          5  unreferenced headers and functions (advisory)
    mtb_symbol_conflicts.hpp   6  conflicting types, macros, enum aliases, registry keys
    mtb_asset_duplicates.hpp   7  byte-identical assets
    mtb_build_performance.hpp  8  Ninja build log: critical path, slow tasks, regressions
    mtb_audit_dashboard.hpp    9  runs all sections in parallel; JSON, CSV, HTML, Markdown
    mtb_audit_system.hpp          umbrella header
  mtb_source_audit.cpp           command-line tool
  tests/mtb_source_quality_test.cpp
  SourceQuality.cmake            build wiring and runtime-isolation guard
  check_runtime_isolation.cmake  scans a built binary for tool code
```

The shared foundation holds the lexer (comments, strings, raw strings, digit
separators, line continuations), scope tracking, saturating counters and
checked arithmetic, the bounded findings list, cancellation and the report
types. Hashing uses the engine's own `Source/Core/mtb_fnv1a.hpp`; there is no
second FNV in the tool.

## Running it

```
cmake --build build --target mtb_source_audit
build/mtb_source_audit --root WindowsNext --out audit-report ^
  --reference WindowsNext/CMakeLists.txt --reference WindowsNext/Source/Editor/CMakeLists.txt ^
  --build-dir build --commit <sha>
```

Options: `--include-dir DIR` (repeatable; replaces the defaults
`Source/Core Source/AppShell Source Tests tools/source_quality/include`),
`--reference FILE` (build scripts and workflows that name files),
`--asset-root DIR`, `--build-dir DIR`, `--baseline-log FILE` (an earlier
`.ninja_log` for regression checks), `--budget-seconds N` (default 600),
`--no-assets`, `--fail-on error|warning`.

Exit codes: 0 ran; 1 findings at the `--fail-on` level; 2 usage or I/O error.
The report is written as `report.json`, `report.csv`, `report.html` and
`report.md`.

CTest runs it on the real tree on every test run (`mtb_source_quality_engine_audit`)
and writes the report to `<build>/source-quality-report`.

## How findings are graded

* **Error**: almost certainly wrong (an unconditional include that resolves
  nowhere).
* **Warning**: a real hazard worth fixing (a type with two different
  definitions; `std::min(` after `<windows.h>` without `NOMINMAX`).
* **Advisory**: a candidate for a person to review. All dead-code findings are
  advisory: the scanner has no whole-program, compiler-backed view, so it must
  never be the reason code is deleted.
* **Info**: measurements (slow build steps, heavy headers).

Vendored code (any `ThirdParty`, `third_party`, `vendor` or `external` folder)
is scanned so includes resolve, but style, duplicate, dead-code and symbol
findings are not raised against it: it is maintained upstream.

## Limits, stated plainly

* Text analysis, not a compiler: macros are not expanded and templates are not
  instantiated. Conditional code (`#if`) is analysed on every branch, and a type
  defined behind `#if` is reported as a platform alternative, not a conflict.
* Which program links which file is not known, so a type conflict between two
  headers is a Warning ("a program that includes or links both is ill-formed")
  rather than proof of a broken build.
* Dead-function detection protects entry points, constructors, virtual and
  override functions, operators, exported and Qt slot functions, handler-named
  functions and names used in strings or build files. What remains is a list to
  check, not a list to delete.

## Runtime isolation

* `SourceQuality.cmake` fails the configure step if `mtbstudiox_pro` or
  `mtbstudiox_editor` compiles, includes or links anything from this folder.
* `mtb_source_quality_runtime_isolation_<target>` scans the built binary for the
  tool's marker strings (`MTBStudioX Source Quality System`,
  `1.0.0-claude-verified`, `mtb::audit`). It reports Skipped in builds that do not
  build that target.
* The option `MTB_BUILD_SOURCE_QUALITY` (default: on when `BUILD_TESTING` is on)
  turns the tool and its tests off entirely.
