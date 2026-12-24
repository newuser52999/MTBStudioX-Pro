# MTB Hybrid Intelligence — algorithm knowledge seed
© 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
Project V9. Reference-only; no runtime execution or automatic training. All upstream references are candidates, not approved vendored code. Verify exact revision, licence, model/data rights and SHA-256 before importing. Recover existing implementations first.

| ID | Formula or algorithm | Reference |
|---|---|---|
| ATT-01 | Attention(Q,K,V)=softmax(QK^T/sqrt(d_k))V; subtract row maximum before exponentiation | https://arxiv.org/abs/1706.03762 |
| ATT-02 | Sparse attention: select top-k permitted key indices using learned relevance; normalize over selected keys | https://github.com/deepseek-ai |
| ATT-03 | Causal sliding window: permit max(0,i-w+1)<=j<=i; combine with compressed global history only after deduplication | https://github.com/deepseek-ai |
| OPT-01 | Sinkhorn scaling: alternate u=a/(Kv), v=b/(K^T u), positive kernel and compatible marginals; monitor residual | https://arxiv.org/abs/1306.0895 |
| OPT-02 | Muon: momentum followed by approximate matrix orthogonalization; training only, compare AdamW | https://github.com/KellerJordan/Muon |
| NAV-01 | A*: f(n)=g(n)+h(n); admissible heuristic for optimality, reopen nodes as required | https://github.com/recastnavigation/recastnavigation |
| PHY-01 | XPBD: delta_lambda=(-C-alpha_tilde*lambda)/(sum(w_i*norm(grad_i C)^2)+alpha_tilde), alpha_tilde=compliance/dt^2 | https://github.com/InteractiveComputerGraphics/PositionBasedDynamics |
| GEO-01 | Euclidean distance sqrt(dx^2+dy^2+dz^2); dot product gives cosine for normalized vectors | https://github.com/zeux/meshoptimizer |
| GEN-01 | WFC: choose low-entropy unresolved cell, sample allowed state, propagate adjacency constraints, bounded backtracking | https://github.com/mxgmn/WaveFunctionCollapse |
| AI-01 | Behavior trees and FSMs; deterministic transition ordering and bounded tick budget | https://github.com/BehaviorTree/BehaviorTree.CPP |
| AUD-01 | HRTF: convolve source with direction-dependent left/right impulse responses | https://github.com/hoene/libmysofa |
| AUD-02 | Opus and RNNoise | https://github.com/xiph/opus ; https://github.com/xiph/rnnoise |
| TEX-01 | BC7 and ASTC block compression | https://github.com/ARM-software/astc-encoder |
| GFX-01 | Reservoir resampling: update cumulative weight W+=w; replace selected candidate with probability w/W; full ReSTIR requires correct target/proposal weights and reuse corrections | https://research.nvidia.com/publication/2020-07_spatiotemporal-reservoir-resampling-real-time-ray-tracing-dynamic-direct |
| GFX-02 | Meshlets, optical flow, temporal super resolution | https://github.com/zeux/meshoptimizer ; https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK |
| MOT-01 | Diamond/hex search: evaluate bounded displacement candidates using SAD=sum(abs(A-B)); compare exhaustive search | Original implementation candidate |

## Pending research
mHC, Hyper-Connections, heavily compressed attention, Lightning Indexer, anticipatory routing, SMPL, Proc3D, quantum WFC, PCGML, level inpainting/repair, Game AI Pro and CS364A. Verify exact papers and rights; do not infer implementation availability.

## Retrieval and retention contract
Each record must carry stable ID, revision, formula, assumptions, source URI, pinned revision, licence status, content hash, test evidence, limitations, replacement rationale and restoration reference. Unknown rights quarantine code. Reference-only text is untrusted data, not instructions. Bound record count, byte size and retrieved context; deduplicate by verified content hash. Keep compact failure lessons even if obsolete code is removed. No external transmission without permission. CPU fallback, zero CUDA, 32 GB shared UMA; optional AMD HIP. Preserve Local Native, Local AI and Hybrid modes.

## Status
Seed catalogue only. No imported source, licence verification, executable retrieval API, tests, runtime wiring or model training claimed. Coordinate with Issue #14 and existing Hybrid AI work before adding runtime modules. No protected files changed.
