#pragma once
#include "mtbx/production/stage_uma.hpp"
namespace mtbx::production {
// CPU staging only. Keep the handle alive until the consumer finishes reading.
// The relative asset path, durable write, approval and GPU allocation belong to the host.
struct StagedGlb {
 Status status;
 std::shared_ptr<const std::vector<unsigned char>> bytes;
};
[[nodiscard]] StagedGlb stage_terrain_glb(const StageBundle&,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager>,std::uint64_t max_output_bytes);
}
