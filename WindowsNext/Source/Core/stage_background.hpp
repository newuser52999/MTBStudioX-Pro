#pragma once
#include "parallax_rig.hpp"
#include "sprite_render_commands.hpp"
namespace mtb::stage {
struct BackgroundLayer {mtb::parallax::Layer transform;std::uint64_t texture=0;std::uint32_t width=0,height=0;};
class Background {
 mtb::parallax::Rig rig_;
 std::vector<BackgroundLayer> layers_;
public:
 bool add(const BackgroundLayer& layer){
 if(!layer.texture||!layer.width||!layer.height||layer.width>16384||layer.height>16384||layers_.size()>=64)return false;
 auto next=rig_;if(!next.add(layer.transform))return false;
 layers_.push_back(layer);rig_=std::move(next);return true;
 }
 bool edit(std::uint64_t id,double depth,double x,double y,bool enabled){
 auto found=std::find_if(layers_.begin(),layers_.end(),[id](const BackgroundLayer& layer){return layer.transform.id==id;});
 if(found==layers_.end()||!rig_.edit(id,depth,x,y,enabled))return false;
 found->transform={id,depth,x,y,enabled};return true;
 }
 bool remove(std::uint64_t id){
 auto found=std::find_if(layers_.begin(),layers_.end(),[id](const BackgroundLayer& layer){return layer.transform.id==id;});
 if(found==layers_.end()||!rig_.remove(id))return false;
 layers_.erase(found);return true;
 }
 std::size_t size()const{return layers_.size();}
 // pivot: screen point kept fixed while zooming (see Rig::project).
 std::vector<mtb::sprites::RenderSprite> commands(mtb::parallax::Position camera,double zoom,mtb::parallax::Position pivot={})const{
 std::vector<mtb::sprites::RenderSprite> out;
 for(auto id:rig_.draw_order())for(const auto& layer:layers_)if(layer.transform.id==id){
 mtb::parallax::Position p;if(!rig_.project(id,camera,zoom,p,pivot))break;
 mtb::sprites::DrawSprite sprite{id,{p.x,p.y,layer.width*zoom,layer.height*zoom},{0,0,layer.width,layer.height,1,0}};
 out.push_back({sprite,layer.texture,0,0,1,1});break;
 }return out;
 }
};
}
