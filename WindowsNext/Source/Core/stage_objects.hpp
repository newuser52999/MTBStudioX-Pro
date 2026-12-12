#pragma once
#include "scene2d.hpp"
namespace mtb::stage {
enum class ObjectKind {Static,Pickup,Destructible,Platform,Door,Hazard};
struct InteractiveObject {
 scene2d::Object visual;
 ObjectKind kind=ObjectKind::Static;
 unsigned health=100;
 bool enabled=true;
};
class InteractiveStage {
 std::vector<InteractiveObject> objects_;
public:
 const InteractiveObject* find(uint64_t id)const{for(const auto& o:objects_)if(o.visual.id==id)return &o;return nullptr;}
 bool add(const InteractiveObject& o){
 if(objects_.size()>=4096||find(o.visual.id)||!o.health||static_cast<unsigned>(o.kind)>static_cast<unsigned>(ObjectKind::Hazard))return false;
 scene2d::Scene validation;if(!validation.add(o.visual)||o.visual.bounds.width<=0||o.visual.bounds.height<=0)return false;
 objects_.push_back(o);return true;
 }
 bool remove(uint64_t id){auto i=std::find_if(objects_.begin(),objects_.end(),[id](const auto& o){return o.visual.id==id;});if(i==objects_.end())return false;objects_.erase(i);return true;}
 bool set_enabled(uint64_t id,bool enabled){for(auto& o:objects_)if(o.visual.id==id){o.enabled=enabled;return true;}return false;}
 bool move(uint64_t id,double x,double y){if(!std::isfinite(x)||!std::isfinite(y))return false;for(auto& o:objects_)if(o.visual.id==id){o.visual.bounds.x=x;o.visual.bounds.y=y;return true;}return false;}
 scene2d::Scene scene()const{scene2d::Scene result;for(const auto& o:objects_)if(o.enabled)result.add(o.visual);return result;}
 std::vector<uint64_t> query(const scene2d::Bounds& bounds,ObjectKind kind)const{std::vector<uint64_t> result;for(const auto& o:objects_)if(o.enabled&&o.kind==kind&&o.visual.bounds.intersects(bounds))result.push_back(o.visual.id);return result;}
 size_t size()const{return objects_.size();}
};
}
