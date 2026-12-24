#pragma once
#include "mtbx/creative/pipeline_contract.hpp"
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::studio {
enum class Studio : std::uint8_t { Game, Asset3D, Animation, Movie, Simulation };
enum class GameProfile : std::uint8_t {
 None, AAARacing, SurvivalHorror, PlatformerMetroidvania,
 BeatEmUpFighting, SimMake, AAAFPS
};
enum class AssetKind : std::uint8_t {
 Mesh, Character, Skeleton, AnimationClip, Material, Texture,
 Terrain, Stage, Collision, Navigation, Audio, Video, Vfx, Shader, Prefab
};
struct SharedAsset {
 creative::ArtifactProvenance provenance;
 AssetKind kind{AssetKind::Mesh};
 std::string content_hash;
 std::string storage_uri;
 std::vector<Studio> permitted_studios;
 std::vector<GameProfile> permitted_profiles;
 std::uint64_t estimated_memory_bytes{0};
};
struct Assignment {
 std::string asset_id;
 Studio target_studio{Studio::Game};
 GameProfile target_profile{GameProfile::None};
};
enum class Error : std::uint8_t {
 None, InvalidArtifact, MissingHash, MissingStorage, InvalidKind,
 StudioNotPermitted, ProfileNotPermitted, InvalidTarget, DuplicateAsset,
 MissingAsset, MemoryBudgetExceeded
};
struct Result {
 Error error{Error::None};
 std::string detail;
 [[nodiscard]] explicit operator bool() const noexcept { return error==Error::None; }
};
class SharedAssetRegistry {
public:
 [[nodiscard]] Result publish(const SharedAsset&);
 [[nodiscard]] Result assign(const Assignment&,std::uint64_t memory_budget_bytes) const;
 [[nodiscard]] const SharedAsset* find(const std::string& asset_id) const noexcept;
 [[nodiscard]] std::size_t size() const noexcept { return assets_.size(); }
private:
 std::vector<SharedAsset> assets_;
};
[[nodiscard]] bool valid_studio(Studio) noexcept;
[[nodiscard]] bool valid_profile(GameProfile) noexcept;
[[nodiscard]] bool valid_asset_kind(AssetKind) noexcept;
} // namespace mtbx::studio
