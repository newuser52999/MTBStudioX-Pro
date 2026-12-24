# Compact-first Hybrid Intelligence — research candidates
Project V9; C++20 new code; CPU mandatory; Vulkan/HIP optional; zero CUDA. Preserve all studios, ReCreate/ReEdit and gameplay profiles. Recover existing interfaces first. No production implementation claimed.

Route native algorithms, cache and local retrieval first in Hybrid mode; then small specialist, quantized 0.5–1.5B, 3–4B, 7–8B, and optional larger models subject to measured quality and UMA admission. Preserve independent Native and Local AI modes. External access requires explicit approval. Validate outputs with task-specific tests, not model confidence alone.

Candidates: INT4/INT8, operator fusion, mmap, bounded memory pools, prefix cache, speculative decoding, quantized KV, sliding windows. Research only: sparse attention, distillation, structured pruning, MoE, early exit, state-space models. Measure cold/warm latency, peak committed UMA, tokens/s, quality, disk size and concurrent render frame time. Reject regressions; retain compact lessons and rollback metadata. Model weight size is not runtime footprint.

Knowledge: existing BM25/cosine/RRF; evaluate SQLite FTS5, HNSW only if corpus scale warrants, SHA256 exact dedup, MinHash candidates, Zstandard archives, incremental content-addressed indexing. Preserve provenance and license. No automatic chat ingestion or training without approval.

Whole product: shared algorithms, lazy modules, optional model packs, incremental builds/compiler cache, PGO/LTO, SIMD dispatch, SoA, shared job scheduler and UMA ledger. No protected build/GUI edits. Proposed 32 GiB budget: OS 5, engine 3, graphics 8, AI 8, physics 2, knowledge 1, reserve 5; dynamic admission, not measured. Avoid double counting shared allocations.

Sources reviewed: https://rocm.blogs.amd.com/artificial-intelligence/language-models-locally/README.html ; https://onnxruntime.ai/docs/performance/model-optimizations/quantization.html ; https://github.com/ggml-org/llama.cpp/blob/master/docs/build.md ; https://sqlite.org/fts5.html . Other candidates require source/license and hardware validation before adoption. No external code imported, no tests executed in this research pass.
