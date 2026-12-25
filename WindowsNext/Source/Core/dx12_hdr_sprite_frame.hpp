#pragma once
// Sprites through the HDR scene frame: the sprite batch is drawn into the
// linear RGBA16F scene target (Core/dx12_hdr_scene_frame.hpp) with a sprite
// pipeline built for that format, which decodes the sRGB texels to linear
// light, and the existing encode pass writes HDR10 PQ into a 10-bit output.
// No second encoder, no second sprite renderer.
//
// Everything (pipeline format, batch, textures, output) is checked before the
// first command is recorded, so a refused frame records nothing; a viewport
// frame that is refused is not executed and the viewport stays usable.
//
// Not wired into the app: the preview still starts the 8-bit chain. Switching
// the swap chain's colour space to PQ stays with hdr::apply_color_space and
// the decision of hdr_display_policy.hpp. WARP and CI verify the arithmetic
// and the state flow, not AMD hardware or an HDR display.
#include "dx12_hdr_scene_frame.hpp"
#include "dx12_sprite_draw.hpp"
#include "dx12_viewport.hpp"

#include <vector>

namespace mtb::sprites {

inline bool hdr_sprite_pipeline(const Dx12SpritePipeline& pipeline) {
    return pipeline.state && pipeline.linear_output && pipeline.format == hdr::Dx12HdrSceneFrame::kSceneFormat;
}

// One frame into `output` (in RENDER_TARGET, R10G10B10A2_UNORM, the scene
// frame's size). An empty batch draws only the cleared background.
inline bool record_sprites_hdr(ID3D12GraphicsCommandList* list, const hdr::Dx12HdrSceneFrame& scene,
                               ID3D12Resource* output, D3D12_CPU_DESCRIPTOR_HANDLE output_rtv,
                               const hdr::OutputSettings& settings, const Dx12SpritePipeline& pipeline,
                               const Dx12SpriteBuffer& buffer, const VertexBatch& batch,
                               const Dx12SpriteTextures& textures, const std::vector<TextureSlot>& slots, bool scale_scene = false) {
    if (!list || !scene.ready() || !hdr_sprite_pipeline(pipeline)) return false;
    const bool draw = !batch.vertices.empty();
    std::vector<D3D12_GPU_DESCRIPTOR_HANDLE> handles;
    if (draw && !sprite_handles(pipeline, buffer, batch, textures, slots, handles)) return false;
    return scene.record(list, output, output_rtv, settings,
                        [&](ID3D12GraphicsCommandList* l, D3D12_CPU_DESCRIPTOR_HANDLE) {
                            return !draw || record_sprites(l, pipeline, buffer, batch, textures, slots);
                        }, scale_scene);
}

// A 10-bit Dx12Viewport frame through the scene frame. The scene frame must
// have the back buffer's size (resize both after the viewport waits idle).
inline bool present_sprites_hdr(Dx12Viewport& viewport, Dx12Device& device, const hdr::Dx12HdrSceneFrame& scene,
                                const hdr::OutputSettings& settings, const Dx12SpritePipeline& pipeline,
                                const Dx12SpriteBuffer& buffer, const VertexBatch& batch,
                                const Dx12SpriteTextures& textures, const std::vector<TextureSlot>& slots,
                                bool monitor = true, bool scale_scene = false) {
    if (!viewport.frame_ready() || viewport.format() != hdr::Dx12HdrEncodePass::kOutputFormat || !scene.ready() ||
        !hdr_sprite_pipeline(pipeline) || !hdr::valid(settings))
        return false;
    if (auto* back = viewport.back_buffer()) {
        const auto d = back->GetDesc();
        if (!scale_scene && (d.Width != scene.width() || d.Height != scene.height())) return false;
    }
    std::vector<D3D12_GPU_DESCRIPTOR_HANDLE> handles;
    if (!batch.vertices.empty() && !sprite_handles(pipeline, buffer, batch, textures, slots, handles)) return false;
    return viewport.clear_frame(device, monitor, [&](ID3D12GraphicsCommandList* list) {
        return record_sprites_hdr(list, scene, viewport.back_buffer(), viewport.back_buffer_rtv(), settings, pipeline,
                                  buffer, batch, textures, slots, scale_scene);
    });
}

} // namespace mtb::sprites
