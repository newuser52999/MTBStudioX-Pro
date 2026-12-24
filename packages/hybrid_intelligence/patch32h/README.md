# MTB Hybrid Intelligence Learning Workbench (Patch 32H)

This package connects the existing bounded TXT preview, explicit approval,
persistent knowledge snapshot and knowledge-quality components into one
offline-first command-line workflow.

## Build

From the repository root:

```sh
cmake -S packages/hybrid_intelligence/patch32h -B build/hi-learning -DCMAKE_BUILD_TYPE=Release
cmake --build build/hi-learning --parallel
ctest --test-dir build/hi-learning --output-on-failure
```

On Windows with a multi-configuration generator:

```powershell
cmake -S packages/hybrid_intelligence/patch32h -B build/hi-learning
cmake --build build/hi-learning --config Release
ctest --test-dir build/hi-learning -C Release --output-on-failure
```

## Start collecting knowledge

Preview a TXT file and approve each section separately:

```sh
build/hi-learning/mtb_hi_learn import \
  data/mtb_knowledge.mtbhik \
  a-star-notes-2026-12-24 \
  user-supplied:algorithm-notes.txt \
  algorithm-notes.txt
```

Each section is:
- Parsed with UTF-8, document, line and section limits.
- Presented for individual user approval.
- Stored as **Unverified** knowledge with source/evidence references.
- Never compiled or executed by the import workflow.

Search and inspect the saved library:

```sh
build/hi-learning/mtb_hi_learn search data/mtb_knowledge.mtbhik "A star admissible heuristic"
build/hi-learning/mtb_hi_learn stats data/mtb_knowledge.mtbhik
```

## What "learning" means in this milestone

This is operational **knowledge acquisition, persistence and retrieval**. It lets the user
start supplying algorithm notes, formulas, source references and failure lessons now,
without waiting for Qwen or DeepSeek connectivity.

It does NOT train Gemma/Qwen/DeepSeek model weights. It does NOT execute imported code.
It does NOT automatically mark knowledge verified, approve licences, or promote algorithms.

Qwen and DeepSeek API/local adapters are a separate provider integration milestone. Their
responses should enter this same reviewed intake path with explicit provenance and approval.
Native C++ experiments and sandbox execution remain separately gated by Patch 32F/32G.

## Persistence

The snapshot is a local file chosen by the user. Back it up with normal project backups.
FNV-1a in the snapshot format detects accidental corruption; it is not cryptographic
authentication. Concurrent writers to one snapshot path must be serialized.
