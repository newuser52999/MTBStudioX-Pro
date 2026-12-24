#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::procgen {
struct Vec3 { double x{0.0}; double y{0.0}; double z{0.0}; };
struct TerrainSettings {
 std::uint32_t samples_x{64};
 std::uint32_t samples_z{64};
 double size_x{100.0};
 double size_z{100.0};
 double base_height{0.0};
 double amplitude{12.0};
 double frequency{0.035};
 std::uint32_t octaves{5};
 double persistence{0.5};
 std::uint64_t seed{1};
};
struct Terrain {
 std::uint32_t samples_x{0};
 std::uint32_t samples_z{0};
 double size_x{0.0};
 double size_z{0.0};
 std::vector<double> heights;
 std::vector<Vec3> normals;
};

struct MeshVertex { Vec3 position{}; Vec3 normal{}; double u{0.0}; double v{0.0}; };
struct Bounds { Vec3 minimum{}; Vec3 maximum{}; };
struct TerrainMesh { std::vector<MeshVertex> vertices; std::vector<std::uint32_t> indices; Bounds bounds{}; };
enum class Error : std::uint8_t {
 None, InvalidDimensions, ResourceLimit, InvalidNumber, InvalidOctaves,
 InvalidPersistence, InvalidCharacter, InvalidScatterBounds, InvalidSpacing
};
struct Status {
 Error error{Error::None};
 std::string detail;
 [[nodiscard]] explicit operator bool() const noexcept { return error==Error::None; }
};
struct MeshResult { Status status{}; TerrainMesh mesh{}; };
[[nodiscard]] MeshResult build_terrain_mesh(const Terrain&);
struct Joint {
 std::string name;
 std::int32_t parent{-1};
 Vec3 bind_position{};
};
struct CharacterRecipe {
 double height{1.8};
 double shoulder_width{0.44};
 double hip_width{0.32};
 double arm_length{0.62};
 double leg_length{0.92};
};
struct CharacterRig {
 std::vector<Joint> joints;
};
struct ScatterSettings {
 std::uint32_t requested_count{100};
 double min_x{0.0};
 double max_x{100.0};
 double min_z{0.0};
 double max_z{100.0};
 double min_spacing{2.0};
 std::uint64_t seed{1};
};
struct Placement { Vec3 position{}; std::uint64_t stable_id{0}; };
enum class Error : std::uint8_t {
 None, InvalidDimensions, ResourceLimit, InvalidNumber, InvalidOctaves,
 InvalidPersistence, InvalidCharacter, InvalidScatterBounds, InvalidSpacing
};
struct Status {
 Error error{Error::None};
 std::string detail;
 [[nodiscard]] explicit operator bool() const noexcept { return error==Error::None; }
};
struct TerrainResult { Status status{}; Terrain terrain{}; };
struct CharacterResult { Status status{}; CharacterRig rig{}; };
struct ScatterResult { Status status{}; std::vector<Placement> placements; };
[[nodiscard]] TerrainResult generate_terrain(const TerrainSettings&);
[[nodiscard]] CharacterResult generate_humanoid_rig(const CharacterRecipe&);
[[nodiscard]] ScatterResult generate_scatter(const ScatterSettings&);
} // namespace mtbx::procgen
