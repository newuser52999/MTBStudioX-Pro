#include "mtbx/character/stage_climbing.hpp"
#include <algorithm>
#include <utility>

namespace mtbx::character {
namespace {
using namespace mtb::stage;
using mtb::scene2d::Bounds;
constexpr double dt=1.0/60;
constexpr double tolerance=1e-8;

bool same(const Bounds& a,const Bounds& b) {
 return std::abs(a.x-b.x)<tolerance&&std::abs(a.y-b.y)<tolerance&&
        a.width==b.width&&a.height==b.height;
}
bool solid_ledge(const InteractiveStage& stage,const InteractiveObject& item) {
 return (item.kind==ObjectKind::Static||item.kind==ObjectKind::Destructible)&&
        PhysicsBridge::blocks(stage,item);
}

// Reserve the approach and the space over the lip. A single thin solid
// anywhere in this corridor invalidates the climb, even between ticks.
bool clear(const InteractiveStage& stage,std::uint64_t id,const Bounds& wall,
           const Bounds& start,double length,int direction) {
 const double floor=start.y+start.height;
 const double edge=direction>0?wall.x:wall.x+wall.width;
 const double center=start.x+start.width*.5;
 const double back=center-direction*.83*length;
 const double far=edge+direction*1.06*length;
 const double height=std::max(start.height,2.35*length);
 const Bounds space{std::min(back,far),wall.y-height,std::abs(far-back),
                    floor-wall.y+height-tolerance};
 if(!space.valid()) return false;
 bool supported=false;
 for(const auto& object:stage.objects()) {
  if(object.visual.id==id||!object.enabled||object.carrier||!object.visual.collidable) continue;
  const auto& box=object.visual.bounds;
  if(!PhysicsBridge::blocks(stage,object)&&object.kind!=ObjectKind::Platform) continue;
  if(std::abs(box.y-floor)<tolerance&&box.x<=start.x+tolerance&&
     box.x+box.width>=start.x+start.width-tolerance) supported=true;
  if(space.intersects(box)) return false;
 }
 return supported;
}

bool synced(const PhysicsBridge& physics,const mtb::platformer::PhysicsCharacter& actor) {
 PhysicsBodyState state;
 return !actor.prepared()&&physics.read_character(actor.body_id(),state)&&
        std::abs(state.x-actor.motion().x)<tolerance&&std::abs(state.y-actor.motion().y)<tolerance;
}
}

bool StageClimb::begin(const procgen::CharacterRig& rig,PhysicsBridge& physics,
 const InteractiveStage& stage,mtb::platformer::PhysicsCharacter& actor,int direction,double lane) {
 if(active()||!actor.motion().grounded||actor.support_platform()!=0||
    !synced(physics,actor)||!std::isfinite(lane)||(direction!=1&&direction!=-1)||
    rig.joints.size()<22) return false;
 const double length=rig.joints[1].bind_position.y;
 const Bounds start=actor.bounds();
 const double center=start.x+start.width*.5,floor=start.y+start.height;
 if(!(length>0)||start.width>.86*length||start.height<2*length) return false;
 const InteractiveObject* found=nullptr;
 double distance=.56*length;
 for(const auto& item:stage.objects()) {
  if(!solid_ledge(stage,item)) continue;
  const auto& b=item.visual.bounds;
  const double gap=direction>0?b.x-center:center-b.x-b.width;
  if(gap<0||gap>distance||b.y>=floor||b.y+b.height<floor-tolerance) continue;
  found=&item;
  distance=gap;
 }
 if(!found) return false;
 const auto& wall=found->visual.bounds;
 const auto id=found->visual.id;
 if(distance+tolerance<start.width*.5||wall.width<.90*length||
    !clear(stage,id,wall,start,length,direction)) return false;
 const ClimbPath path{{lane,-floor,center},direction>0?0.0:180.0,distance,floor-wall.y};
 // An unusual rig can reach the grip but fail later during the transfer.
 // Check every fixed sample before taking control of the physics body.
 ClimbFrame candidate;
 for(unsigned i=ticks;i>0;--i)
  if(!sample_climb(rig,path,static_cast<double>(i)/ticks,candidate)) return false;
 if(!sample_climb(rig,path,0,candidate)||
    !actor.place_kinematic(physics,start.x,start.y,true)) return false;
 tick_=0;
 body_=actor.body_id();
 ledge_=id;
 path_=path;
 start_=start;
 wall_=wall;
 frame_=std::move(candidate);
 contact_={};
 contact_.bounds=start;
 contact_.grounded=true;
 return true;
}

bool StageClimb::advance(const procgen::CharacterRig& rig,PhysicsBridge& physics,
 const InteractiveStage& stage,mtb::platformer::PhysicsCharacter& actor) {
 if(!active()||actor.body_id()!=body_||!synced(physics,actor)||
    !same(actor.bounds(),contact_.bounds)||rig.joints.size()<22) return false;
 const auto* item=stage.find(ledge_);
 const double length=rig.joints[1].bind_position.y;
 const int direction=path_.heading_degrees==0?1:-1;
 if(!item||!solid_ledge(stage,*item)||!same(item->visual.bounds,wall_)||
    !clear(stage,ledge_,wall_,start_,length,direction)) return false;

 const double t=static_cast<double>(tick_+1)/ticks;
 ClimbFrame next;
 if(!sample_climb(rig,path_,t,next)) return false;
 // The standing collision box rises outside the face before crossing it.
 // Limb IK can reach over the edge while the box is still below the lip.
 Bounds desired=start_;
 const double u=std::clamp((t-.31)/.37,0.0,1.0);
 // Keep the far edge outside even when subtraction rounds toward the wall.
 double top=wall_.y-start_.height;
 if(top+start_.height>wall_.y) top=std::nextafter(top,-HUGE_VAL);
 desired.y=std::lerp(start_.y,top,u*u*(3-2*u));
 // The bridge sweeps X first. Finish the vertical sweep one tick earlier.
 if(t>.69) {
  const double v=std::clamp((t-.69)/.26,0.0,1.0);
  desired.x+=direction*(path_.distance+.44*length)*v*v*(3-2*v);
 }
 PhysicsBridge::CharacterResolution hit;
 if(!physics.resolve_character_motion(stage,body_,actor.bounds(),desired,dt,hit)||
    !same(hit.bounds,desired)) return false;
 hit.grounded=t<=.31||tick_+1==ticks;
 if(!actor.place_kinematic(physics,hit.bounds.x,hit.bounds.y,hit.grounded)) return false;
 frame_=std::move(next);
 contact_=std::move(hit);
 ++tick_;
 return true;
}
}
