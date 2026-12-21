# Selective avatar source reuse — 21 Dec 2026 Perth

© 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.

## Scope and source review

Base: `claude-physics-development` at `5e958fceb0591ec49180c485e113de1f3e6fb81f`.
Also inspected complete trees of main `4ad00d56b3b1fd27bcfd1a59c64bf75666444a2e`,
codex/windows-integrated `ac29402fc8f2a5c092c55ddd17db0beb33529528`,
work/four-engine-completion `60904d705c24c9dbe3b264d6c4890170bb99d8be`
and graphics-reconcile `222f1417d3f96eb9b3ab9132f20471efd2e58f85`.
No avatar/identicon/portrait-named path or Mulberry32 path was found in these
trees. The existing deterministic CharacterModel generator is not replaced;
existing sprite/rendering, asset catalog and media thumbnail paths stay.
Issue #14 and open PR/branch searches reviewed (no avatar-specific PR/branch
returned); not proof of absence across all local/unpublished archives.
Previous Humanoit/HairDeck work makes another character generator inappropriate.

| Project | Decision |
|---|---|
| [DiceBear](https://github.com/dicebear/dicebear/tree/f99b2328c24cf514e0a08f3f372a1ec658509095) | Adapt only its small unsigned Mulberry32 step; original MTB badge geometry/colors. Do not import style artworks, JS framework, SVG conversion, API, or CLI. Style licenses are separate. |
| [Humanoit](https://github.com/azakhary/humanoit/blob/main/LICENSES.md) | MIT original code only; later inspect specific missing geometry algorithms against prior character/HairDeck/MTBX work. Assets and model rights separate, SAFE-Hair noncommercial restriction. No source or assets from Humanoit copied here. |
| [MB-Lab](https://github.com/animate1978/MB-Lab/blob/master/license.txt) | Archived; its license file identifies GPLv3 code and AGPLv3 database/base models. Do not copy into closed-source distribution. Independent mathematical ideas can be reviewed separately. |
| [AI Character Studio](https://github.com/SamurAIGPT/ai-character-studio) | Identified from screenshot as probable matching project. README uses Next.js, MuAPI, Stripe, OAuth, database. Not appropriate for local-first free inference. No code copied; root LICENSE fetch returned 404. |
| [PCGen](https://github.com/PCGen/pcgen/blob/master/LICENSE) | LGPL 2.1 code; rule datasets need their own review. No Java runtime, licensed RPG rules, or code imported. Independent rules and stat calculations could be considered only after SIM MAKE gap audit. |

## Exact adaptation provenance

- DiceBear commit `f99b2328c24cf514e0a08f3f372a1ec658509095`.
- `src/go/core/internal/prng/mulberry32.go` Git blob
  `d1b1c56a4f45cbf0b7744088fc8533633986d67d`.
- `src/js/core/src/Prng/Mulberry32.ts` Git blob
  `1fb9c7a13965ca8846bfc4d447614d04bcef8f32`.
- `src/go/core/LICENSE` Git blob
  `34df6f49bd82b8f71e3df1789bb0ea1520cf408c`. Full notice retained in
  `Source/ThirdParty/DICEBEAR_MIT.txt`. Both upstream implementations credit
  Tommy Ettinger's C reference; maintain that attribution.
- Existing `rgba_image.hpp` blob `a6f1b793076278fab0e1f355f3584bf28f4effdb`
  and `image_budget.hpp` blob `8bd60f5e9ea8b760ec084fc35418dbcb285cb1b2`
  recovered and verified byte-for-byte with Git hash-object. The adapter
  reuses RgbaImage and image_bytes; no duplicate image type.

## API and integration

`mtb::character::character_badge_bytes(size)` validates supported resolution
(16–128 pixels inclusive, multiple of eight) and calculates incremental
output bytes (maximum 65,536). Caller must reserve this incremental staging
allowance with the existing shared UMA owner, alongside any old live image.
`mtb::character::make_character_badge(stable_id, size, admitted_bytes, output)`
uses an existing nonzero asset ID, not a display name; generates the same
locally rendered symmetric geometric mark and colors for that ID and
resolution. It is a fallback for a missing portrait, not a human portrait
generator; do not replace imported faces or sprite previews. Collisions are
possible, so never infer identity, security or equality from badge pixels.
Refuses bad dimensions, zero ID and insufficient allowance without altering
prior output; allocation failure returns false. No GPU allocation, network,
cache, files, new dependencies, or changes to serialization/version 9.
The helper does not itself reserve/release UMA or account for renderer
uploads; integrating owner does that separately. Existing generation seed
behavior is unchanged. The local source is usable across AMD, Intel and
other CPU targets by design; AMD hardware execution not yet performed.

Claude: existing registered `character_generation_test` now contains the badge
regressions and all previous generation checks (NDEBUG-safe). No CMake or CI
change required. Only call this for missing character portrait/thumbnail, retain shared
reservation through image lifetime and account for any renderer upload.
Include DiceBear MIT notice in end-user distribution. UI and Windows
integration are not part of this PR. Existing image/sprite renderer can
consume the returned RGBA buffer. No protected path modified.

## Actual verification

GCC 14.2 from exact base dependency headers, Linux host:
- Strict C++20 Release/NDEBUG: 329,105 checks, 0 failures.
- Strict C++17 debug: 329,105 checks, 0 failures (legacy portability).
- Strict C++20 ASan/UBSan: 329,105 checks, 0 failures, leak detection disabled;
  no independent LSan claim.
- Existing generation and image-budget tests passed separately before combining.
  All 36 prior generation checks preserved and active even under NDEBUG in the
  combined registered test. Initial PR fast build rejected unregistered
  character_badge_test.cpp (run 50712964113); combined into existing target
  rather than modify protected CMake/CI. Full Windows recheck pending.
- Reference values: Node ran pinned TypeScript after removal of only type
  annotations and export declaration; five seeds, three output words each
  matched in C++.
- Malformed sizes including UINT_MAX, zero ID, one byte short reservation,
  transactional failure, all supported dimensions, row-major buffer,
  opacity, border, symmetry, cell replication, repeatability, high ID word
  and maximum ID, variety on 256 IDs tested.

Reproduction from repository root:
```sh
g++ -std=c++20 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/character_generation_test.cpp -o badge_test
./badge_test
g++ -std=c++17 -O0 -g -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/character_generation_test.cpp -o badge_debug
./badge_debug
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/character_generation_test.cpp -o badge_san
ASAN_OPTIONS=detect_leaks=0 ./badge_san
```

SHA-256:
- character_badge.hpp: ecb147d276f4f6609dfff0593676964235346f26b04476dd4bbd44832052862e
- character_generation_test.cpp: 080948a761294b885a0cb701424294e1ec776a4358e6c4c5300928761c2c6b2c
- DICEBEAR_MIT.txt: e337900e7ad5e9d1dd79d57897fa5c21043c10d8c9cbfe40e652a3269740f5cf

Base CI showed completed successful WindowsNext fast build and Windows smoke
runs; these are baseline only. Full CTest, MSVC, UI, AMD hardware, runtime
reservation wiring, installer/export are pending. No merge requested.
