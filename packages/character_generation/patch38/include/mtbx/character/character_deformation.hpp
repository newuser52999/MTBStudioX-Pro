#pragma once
#include "mtbx/character/character_mesh.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtbx::character {

struct JointPoseTransform {
 procgen::Vec3 bind_pivot{};
 procgen::Vec3 translation{};
 // Unit quaternion in x,y,z,w order.
 std::array<double,4> rotation{0.0,0.0,0.0,1.0};
 procgen::Vec3 scale{1.0,1.0,1.0};
};

struct DeformationLimits {
 std::size_t max_vertices{200000U};
 std::size_t max_triangles{400000U};
 double minimum_triangle_area{1.0e-10};
 double maximum_vertex_displacement{1000.0};
 double quaternion_tolerance{1.0e-6};
};

enum class DeformationDefect : std::uint8_t {
 InvalidInput, NonFiniteOutput, CollapsedTriangle, InvertedTriangle,
 ExcessiveDisplacement, InvalidNormal
};

struct DeformationFinding {
 DeformationDefect defect{DeformationDefect::InvalidInput};
 std::size_t element_index{0U};
 std::string detail;
};

struct DeformationReport {
 bool valid{false};
 std::vector<procgen::Vec3> positions;
 std::vector<procgen::Vec3> normals;
 std::vector<DeformationFinding> findings;
 double maximum_displacement{0.0};
 std::size_t collapsed_triangles{0U};
 std::size_t inverted_triangles{0U};
};

// Deterministic CPU linear-blend deformation evaluator for pose validation.
// Pose transforms are supplied in mesh joint-index order. This does not
// generate animation clips or perform hierarchical FK; callers supply the
// evaluated per-joint transforms for each sampled animation frame.
[[nodiscard]] DeformationReport evaluate_character_deformation(
    const CharacterMesh&, const std::vector<JointPoseTransform>&,
    const DeformationLimits& = {});

} // namespace mtbx::character
