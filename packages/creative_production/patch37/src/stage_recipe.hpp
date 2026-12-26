#pragma once
#include "mtbx/production/stage_builder.hpp"
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <limits>
#include <string_view>

namespace mtbx::production::detail {
// Canonical layout for our generated GLBs only. Fixed-width hex avoids
// rounding binary64 parameters and 64-bit seeds in JSON consumers.
static_assert(sizeof(double)==8 && std::numeric_limits<double>::is_iec559);
inline constexpr std::string_view glb_start=R"({"asset":{"version":"2.0")";
inline constexpr std::string_view recipe_key=R"(,"extras":{"mtbxRecipeV1":")";
using RecipeWords=std::array<std::uint64_t,17>;
inline RecipeWords recipe_words(const StageBuildSettings& s) noexcept {
 const auto bits=[](double v){ return std::bit_cast<std::uint64_t>(v); };
 const auto& t=s.terrain;
 const auto& p=s.scatter;
 return {t.samples_x,t.samples_z,bits(t.size_x),bits(t.size_z),bits(t.base_height),
  bits(t.amplitude),bits(t.frequency),t.octaves,bits(t.persistence),t.seed,
  p.requested_count,bits(p.min_x),bits(p.max_x),bits(p.min_z),bits(p.max_z),
  bits(p.min_spacing),p.seed};
}

inline bool read_recipe(std::string_view json,StageBuildSettings& s) {
 if(!json.starts_with(glb_start)) return false;
 json.remove_prefix(glb_start.size());
 if(!json.starts_with(recipe_key)) return false;
 json.remove_prefix(recipe_key.size());
 RecipeWords words{};
 for(auto& w:words) {
  if(json.size()<16U) return false;
  const auto end=json.data()+16;
  const auto parsed=std::from_chars(json.data(),end,w,16);
  if(parsed.ec!=std::errc{}||parsed.ptr!=end) return false;
  json.remove_prefix(16);
 }
 if(!json.starts_with(R"("}},"scene":)")) return false;
 for(const auto index:{0U,1U,7U,10U})
  if(words[index]>std::numeric_limits<std::uint32_t>::max()) return false;
 const auto real=[&](std::size_t i){ return std::bit_cast<double>(words[i]); };
 for(const auto index:{2U,3U,4U,5U,6U,8U,11U,12U,13U,14U,15U})
  if(!std::isfinite(real(index))) return false;
 s.terrain={static_cast<std::uint32_t>(words[0]),static_cast<std::uint32_t>(words[1]),
  real(2),real(3),real(4),real(5),real(6),static_cast<std::uint32_t>(words[7]),
  real(8),words[9]};
 s.scatter={static_cast<std::uint32_t>(words[10]),real(11),real(12),real(13),
  real(14),real(15),words[16]};
 return true;
}
} // namespace mtbx::production::detail
