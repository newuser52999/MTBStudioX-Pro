#pragma once
#include "../../../studio_pipeline/game_preview.hpp"
#include "../Core/sprite_character_set.hpp"

namespace mtb::shell {
// Project the live state on a temporary sprite scene. The editor's original bindings,
// project assets and animation clocks remain owned by the normal preview.
struct GamePreviewScene {
    scene2d::Scene scene;
    std::vector<sprites::CharacterAnimation> actors;
    std::vector<sprites::TextureBinding> textures;
    bool build(const preview::Session& game,const sprites::Atlas& player,const sprites::Atlas* rival,
               double width,double height){
        if(!(width>0 && height>0))return false;
        scene={};actors.clear();textures.clear();
        const unsigned count=game.racing()?3:2;
        for(unsigned i=0;i<count;++i){
            const bool alternate=i && rival;
            const auto& atlas=alternate?*rival:player;
            if(atlas.frames.empty())return false;
            double x,y;
            if(game.racing()){
                const auto& car=game.race.cars[i].body;
                x=std::clamp((car.x+10)/(preview::Race::length+10),0.,1.);
                y=std::clamp(.5+car.y/20,0.,1.);
            }else{
                const auto& pose=i?game.nav.npc:game.nav.player;
                x=(pose.x+4)/8;
                y=1-pose.y/16;
            }
            const auto& frame=atlas.frames.front();
            const double factor=std::min(width*.08,height*.18)/std::max(frame.width,frame.height);
            const double w=frame.width*factor,h=frame.height*factor;
            if(!scene.add({i+1,{x*(width-w),y*(height-h),w,h},.5,true,false}))return false;
            sprites::CharacterAnimation actor{};
            actor.binding.id=i+1;
            actor.binding.atlas=&atlas;
            actor.binding.time_ms=game.ticks*1000/120;
            actors.push_back(actor);
            textures.push_back({i+1,alternate?2u:1u,atlas.width,atlas.height});
        }
        return true;
    }
};
} // namespace mtb::shell
