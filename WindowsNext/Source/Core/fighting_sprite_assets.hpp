#pragma once
#include "sprite_animation_binding.hpp"
#include "sprite_render_commands.hpp"
#include <array>
namespace mtb::fighting {
struct FighterSpriteAsset {
 mtb::sprites::AnimationSet animations{};
 std::uint64_t texture=0;
 unsigned width=0,height=0;
 bool valid()const{
 if(!texture||!width||!height)return false;
 for(auto a:{animations.idle,animations.walk,animations.run,animations.attack})
 if(!a||!a->valid()||a->width!=width||a->height!=height)return false;
 return true;
 }
};
// Select a contiguous range from a source atlas, preserving texture coordinates.
inline bool animation_range(const mtb::sprites::Atlas& source,unsigned first,unsigned count,mtb::sprites::Atlas& out){
 if(!source.valid()||source.facings!=1||!count||first>=source.frames.size()||count>source.frames.size()-first)return false;
 auto next=source;next.frames.assign(source.frames.begin()+first,source.frames.begin()+first+count);
 if(!next.valid())return false;out=std::move(next);return true;
}
inline bool directional_animation_range(const mtb::sprites::Atlas& source,unsigned first,unsigned count,mtb::sprites::Atlas& out){
 if(!source.valid()||!count)return false;
 auto next=source;next.frames.clear();
 for(unsigned facing=0;facing<source.facings;++facing){
 unsigned index=0,added=0;
 for(const auto& frame:source.frames)if(frame.facing==facing){
 if(index>=first&&added<count){next.frames.push_back(frame);++added;}++index;
 }
 if(added!=count)return false;
 }
 if(!next.valid())return false;out=std::move(next);return true;
}
struct AnimationRange {unsigned first=0,count=1;};
class FighterAnimationClips {
 std::array<mtb::sprites::Atlas,4> clips_{};
public:
 bool configure(const mtb::sprites::Atlas& source,const std::array<AnimationRange,4>& ranges){
 std::array<mtb::sprites::Atlas,4> next;
 for(unsigned i=0;i<4;++i)if(!directional_animation_range(source,ranges[i].first,ranges[i].count,next[i]))return false;
 clips_=std::move(next);return true;
 }
 mtb::sprites::AnimationSet animations()const{return {&clips_[0],&clips_[1],&clips_[2],&clips_[3]};}
};
class FighterSpriteAssets {
 std::array<FighterSpriteAsset,2> assets_{};
public:
 bool assign(unsigned team,const FighterSpriteAsset& asset){if(team<1||team>2||!asset.valid())return false;assets_[team-1]=asset;return true;}
 bool bind(unsigned team,mtb::sprites::AnimationSet& animations,mtb::sprites::TextureBinding& texture)const{
 const auto* asset=get(team);if(!asset)return false;
 animations=asset->animations;texture={team,asset->texture,asset->width,asset->height};return true;
 }
 const FighterSpriteAsset* get(unsigned team)const{return team>=1&&team<=2&&assets_[team-1].valid()?&assets_[team-1]:nullptr;}
};
}
