# LSR render graph (CPU scheduling core)

File: `Source/Core/lsr_render_graph.hpp`. Test: `Tests/lsr_render_graph_test.cpp`.

## Algorithm
1. Read-after-write edges record who produces each input.
2. Reverse walk culls passes: live(p) = side_effect(p) or writes_imported(p) or p produces an input of a live pass.
3. A write or a state change is exclusive: it depends on the last owner and every reader since.
4. A fence wait is emitted only when it is newer than the newest one that queue already waited on.
5. Transient resources share a block only if every user of one happens-before every user of the other. Pass-index intervals are not enough with async compute.

Cost: the reachability table is O(N^2) memory and up to O(N^3) time for N live passes. Intended for tens to a few hundred passes; not yet timed.

## DX12 adapter
`Source/Core/dx12_render_graph.hpp` creates placed transient textures and heaps, records the planned
barriers, submits to direct and compute queues and waits on fences. Test: `Tests/dx12_render_graph_test.cpp`.
Commit c1a9bda passed Windows CI (MSVC, WARP, D3D12 debug layer on, 0 errors), smoke 320/320.

## Not done
- Not wired into the application.
- No AMD hardware run. No GPU timing and no performance claim.
- Adapter: textures only (buffers are refused), no multisampling, and frames do not overlap.
- One write replaces the whole resource; no subresource tracking; no split barriers.
- Greedy first-fit aliasing is not guaranteed to use the least memory.

## Lesson for the MTB Hybrid AI knowledge library (not yet ingested)
The first random-graph test missed a removed ordering edge before the end-of-frame
restore barrier. Deliberately breaking each safety step exposed the gap; the test
now checks that every trailing barrier follows all earlier users.
