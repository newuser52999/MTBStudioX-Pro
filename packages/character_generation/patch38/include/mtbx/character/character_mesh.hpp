#pragma once
#include "mtbx/procgen/generation.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::character {
// The generated foot is an ellipsoid centered at the foot joint.
inline constexpr double foot_radius_ratio=0.12;
struct SkinInfluence {
 std::array<std::uint16_t,4> joints{};
 std::array<double,4> weights{};
};
struct CharacterVertex {
 procgen::Vec3 position{};
 procgen::Vec3 normal{};
 double u{0.0};
 double v{0.0};
 SkinInfluence skin{};
};
struct CharacterMesh {
 std::vector<CharacterVertex> vertices;
 std::vector<std::uint32_t> indices;
 procgen::Bounds bounds{};
 std::uint32_t joint_count{0};
};
enum class MeshDefect : std::uint8_t {
 EmptyMesh, InvalidIndexCount, IndexOutOfRange, NonFinitePosition,
 NonFiniteNormal, InvalidNormalLength, InvalidUv, InvalidBounds,
 InvalidSkinWeights, DegenerateTriangle, InwardFacingTriangle
};
struct MeshDiagnostic {
 MeshDefect defect{MeshDefect::EmptyMesh};
 std::string detail;
};
struct MeshSettings {
 std::uint32_t latitude_rings{8};
 std::uint32_t longitude_segments{12};
 std::uint32_t max_vertices{200000};
};
enum class Error : std::uint8_t {
 None, InvalidRecipe, InvalidSkeleton, InvalidResolution, ResourceLimit,
 NonFiniteGeometry, IndexOverflow
};
struct Status {
 Error error{Error::None};
 std::string detail;
 [[nodiscard]] explicit operator bool() const noexcept { return error==Error::None; }
};
struct Result {
 Status status{};
 CharacterMesh mesh{};
};
// Bind a point without requiring a representable mesh around every joint.
[[nodiscard]] bool compute_skin_weights(procgen::Vec3 point,const procgen::CharacterRig&,
 SkinInfluence& output) noexcept;
[[nodiscard]] Result generate_humanoid_mesh(const procgen::CharacterRecipe&,
 const procgen::CharacterRig&,const MeshSettings& = {});
[[nodiscard]] bool validate_skin_weights(const CharacterMesh&) noexcept;
[[nodiscard]] bool validate_character_mesh(const CharacterMesh&) noexcept;
[[nodiscard]] std::vector<MeshDiagnostic> inspect_character_mesh(const CharacterMesh&);
struct MeshRepairResult {
 bool success{false};
 CharacterMesh repaired_mesh{};
 std::string detail;
};
// Conservative repair: rebuild normals from valid triangle winding. All other
// vertex attributes and topology are preserved; failure returns no modified mesh.
[[nodiscard]] MeshRepairResult rebuild_vertex_normals(const CharacterMesh&);
// Rebuild four-influence skinning from the supplied, validated bind-pose rig.
// The original mesh is never modified; all non-skin vertex data is preserved.
[[nodiscard]] MeshRepairResult rebuild_skin_weights(
    const CharacterMesh&, const procgen::CharacterRig&);
} // namespace mtbx::character
