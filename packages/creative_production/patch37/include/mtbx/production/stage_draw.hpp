#pragma once
#include "mtbx/production/stage_glb.hpp"
#include <array>
#include <span>

namespace mtbx::production {
enum class StagePreviewMode { Exact, RecoverCompactMarkers };

struct StageDrawMarker {
 std::uint64_t stable_id;
 float x,y,z;
};

// Prepare once on a worker. Keep the shared packet through the last CPU
// upload read. The views reference the verified GLB's BIN chunk directly.
// Float32 position, normal, UV at byte offsets 0,12,24. Triangle indices
// are unsigned 32-bit. Both views use GLB little-endian storage.
struct StageDrawPacket {
 StageDrawPacket()=default;
 StageDrawPacket(const StageDrawPacket&)=delete;
 StageDrawPacket& operator=(const StageDrawPacket&)=delete;
 static constexpr std::size_t vertex_stride=32U;
 static constexpr std::size_t index_stride=4U;
 std::shared_ptr<const std::vector<unsigned char>> backing;
 std::span<const unsigned char> vertices,indices;
 std::array<float,3> minimum{},maximum{};
 std::uint32_t samples_x{},samples_z{};
 std::vector<StageDrawMarker> markers;
 // Only the explicit compact preview path can correct legacy marker Y.
 std::size_t corrected_heights{};
};
struct StageDrawResult {
 Status status;
 std::shared_ptr<const StageDrawPacket> packet;
};

// Use the corresponding overload for a canonical preview or editable export.
// Neither overload accepts an arbitrary external mesh. The host retains
// responsibility for delivery to the graphics API and device memory.
[[nodiscard]] StageDrawResult prepare_stage_draw(const StageBundle&,const StagedGlb&,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager>);
[[nodiscard]] StageDrawResult prepare_stage_draw(const EditableStage&,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager>);

// A trusted stored V9E export can be previewed without the original bundle
// or terrain regeneration. Supply immutable bytes from reopen_stage_glb.
// The preview budget covers the existing GLB plus additional marker storage.
// No approval or editing privileges are inferred from this structural check.
[[nodiscard]] StageDrawResult prepare_saved_stage_draw(const StagedGlb&,
 const creative::Budget&,std::shared_ptr<mtb::memory::MtbUmaMemoryManager>,
 StagePreviewMode=StagePreviewMode::Exact);
} // namespace mtbx::production
