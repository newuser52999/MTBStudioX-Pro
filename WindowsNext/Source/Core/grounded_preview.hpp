#pragma once
#include "sprite_character_set.hpp"

namespace mtb::sprites {
// A diagnostic rig driven by the current sprite clock. The imported sheet
// supplies timing only. It contains no 3D bone rotations or terrain data.
bool append_grounded_preview(const SpriteBinding& binding,double width,double height,
                             std::uint64_t texture,VertexBatch& batch);
}
