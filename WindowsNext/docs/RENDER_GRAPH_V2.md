# Render graph V2 and LSR renderer adapter

Stacked on PR #315 (render graph) and PR #306 (temporal upscaler). Nothing here is wired into the app.

## Files
- `Source/Core/lsr_render_graph.hpp` — persistent imports, buffer state decay, `final_states`.
- `Source/Core/dx12_render_graph.hpp` — frames in flight (1..8), bounded waits, buffers, timestamps, UMA ledger.
- `Source/Core/lsr_frame_state.hpp` — jitter, projection offset, mip bias, exposure, history-reset reasons.
- `Source/Core/dx12_lsr_renderer.hpp` — `Dx12LsrRenderer`: scene targets, upscaler, output texture.

## API changes from V1
`execute()` returns `RgStatus` and no longer waits for the frame; call `wait_idle()` before reading results
or releasing imported resources. `prepare()` takes `Dx12GraphOptions`.

## Integration (needs the owner of main.cpp and the Windows UI)
    mtb::lsr::Dx12LsrRenderer renderer;
    renderer.start(device, cso.data(), cso.size(), config, outputTexture, mtb::lsr::RgState::Common);
    // each frame
    auto status = renderer.render(graphicsQueue, computeQueue, hdr, cameraCut, exposure,
        [&](ID3D12GraphicsCommandList* list, const mtb::lsr::SceneTargets& t, const mtb::lsr::FrameInfo& f) {
            // add f.projection_x / f.projection_y to the projection, sample with f.mip_bias,
            // write every pixel of t.color, t.depth, t.motion, t.reactive
        });
- `Ok`: the output is queued. `Timeout`: nothing was submitted; retry next frame.
- `DeviceLost`: destroy the renderer's device, create a new device, queues and output, then `start()` again.
- Resize: `wait_idle()`, recreate the output, `start()` again. History resets itself.
- Output and graphics/compute consumers of it must be fenced by the caller.

## Limits
- `exposure` is carried in `FrameInfo` only; the analytical upscaler shader does not read it.
- `hdr` selects the upscaler's HDR path and resets history. No PQ encode, swap chain or HDR10 metadata.
- The UMA ledger counts the graph's transient heaps, not the upscaler's history or imported resources.
  The app feeds the live DXGI budget with `update_platform_snapshot`.
- Changing the upscale sizes rebuilds the renderer. No multisampling, subresource states or copy queue.
- A persistent texture left in a graphics-only state cannot be first used on the compute queue next frame.

## Verification
`ctest -R "render_graph|frame_state|temporal_upscale"` (WARP in CI).
Physical GPU, on the Radeon 890M machine, from the build directory:

    cmake --build . --config Release --target dx12_render_graph_v2_test
    dx12_render_graph_v2_test.exe <path to lsr_temporal_upscale.cso> --hardware > rg_v2_hardware.txt

It prints the adapter, driver version, pass timings and results. Exit 77 means no physical adapter and
proves nothing. Status on physical AMD hardware: **not run**.
