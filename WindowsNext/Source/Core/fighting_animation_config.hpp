#pragma once
#include "fighting_sprite_assets.hpp"
#include "plain_count.hpp"
#include <istream>
#include <ostream>
#include <string>
namespace mtb::fighting {
using AnimationConfig=std::array<std::array<AnimationRange,4>,2>;
inline bool valid_animation_config(const AnimationConfig& config){
 for(const auto& team:config)for(const auto& range:team)if(!range.count||range.first>=16384||range.count>16384-range.first)return false;
 return true;
}
inline bool save_animation_config(std::ostream& out,const AnimationConfig& config){
 if(!valid_animation_config(config))return false;
 out<<"MTB_FIGHTER_ANIM_1\n";
 for(const auto& team:config)for(const auto& range:team)out<<range.first<<' '<<range.count<<'\n';
 return bool(out);
}
inline bool load_animation_config(std::istream& in,AnimationConfig& config){
 std::string magic;if(!(in>>magic)||magic!="MTB_FIGHTER_ANIM_1")return false;
 AnimationConfig next{};
 for(auto& team:next)for(auto& range:team)if(!mtb::text::read_plain_count(in,range.first)||!mtb::text::read_plain_count(in,range.count))return false;
 in>>std::ws;if(!in.eof()||!valid_animation_config(next))return false;
 config=next;return true;
}
}
