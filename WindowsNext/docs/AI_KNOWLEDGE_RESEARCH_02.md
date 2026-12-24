# AI knowledge research 02
Project V9 — reference only; no imported code or training.
© 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.

## Attention and routing
- ATT-04 Lightning Indexer: score I(t,s)=sum_j w(t,j)*max(0,dot(q(t,j),k(s))); select top-k causal candidates with stable index tie-break. Source: https://modelscope.cn/models/deepseek-ai/DeepSeek-V3.2/resolve/master/assets/paper.pdf . Compare recall against dense attention; measure index scan cost.
- ATT-05 Compressed Sparse Attention: learned gated pooling of historical KV groups, sparse selection, recent raw sliding window. ATT-06 Heavily Compressed Attention: dense attention over heavily pooled history plus recent raw window. Reference: https://github.com/huggingface/transformers/blob/main/docs/source/en/model_doc/deepseek_v4.md . Compression factors 4 and 128 are model-specific examples, not universal defaults. Test causality, overlap, numerical stability and quality loss.
- ATT-07 mHC: constrain residual mixing toward doubly stochastic matrices using alternating row and column normalization of positive weights. Monitor row/column residuals and finite values. Reference: https://github.com/huggingface/transformers/blob/main/src/transformers/models/deepseek_v4/configuration_deepseek_v4.py . Requires compatible architecture and weights; not a drop-in retrofit.
- ATT-08 Multi-layer indexer: investigate overlapping index selection with attention, https://arxiv.org/abs/2611.03768 . Research candidate only; measure quality and latency independently.
- Anticipatory routing remains unresolved: identify exact paper before assigning implementation.

## Local retrieval candidates
- RET-01 https://github.com/nmslib/hnswlib : approximate nearest-neighbor C++ index; compare recall@k against exact cosine search, bound memory and validate persisted index.
- RET-02 https://github.com/ashray-00/sqlite-hybrid-search : reference for embedded keyword/vector retrieval and reciprocal rank fusion. RRF(d)=sum_i 1/(c+rank_i(d)); absent results contribute zero. Compare with keyword-only and vector-only baselines.
- Store canonical records separately from rebuildable indexes; use content hashes, transactional writes, bounded queries and explicit revision provenance.

## Admission gate
All links are research candidates, not approved dependencies. Pin revisions, inspect exact licenses and transitive dependencies, record SHA-256, check model/data rights, recover existing code first. No CUDA dependency, mandatory CPU fallback, shared 32 GB UMA budget. Keep source references separate from executable code and training datasets. No external data transfer without permission. Preserve failure lessons and rollback references. No protected Editor/AppShell/root CMake/CI changes.
No compilation, benchmarking, imported implementation or runtime integration claimed.
