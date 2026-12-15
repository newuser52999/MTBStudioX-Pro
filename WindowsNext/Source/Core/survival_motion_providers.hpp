#pragma once
#include "survival_collision.hpp"
#include <functional>
#include <array>
#include <utility>
#include <cmath>
#include <vector>
namespace mtb::survival {
enum class PhysicsProvider { SceneFallback, MTBX1, MTBX2, MTBX3, PhysX };
class MotionProviders {
 using Solver=std::function<bool(const ControlPolicy&,const CameraPolicy&,const ControlInput&,double,CharacterPose&,double,double,const std::vector<mtb::scene2d::Bounds>&)>;
 std::array<Solver,5> solvers_{};
 PhysicsProvider selected_=PhysicsProvider::SceneFallback;
 static bool valid(PhysicsProvider p){return static_cast<unsigned>(p)<5;}
public:
 MotionProviders(){solvers_[0]=advance_with_collision;}
 bool add(PhysicsProvider p,Solver solver){\n  if(!valid(p)||p==PhysicsProvider::SceneFallback||!solver||p==selected_)return false;\n  auto& slot=solvers_[static_cast<unsigned>(p)];\n  if(slot)return false; // Provider registration is single-assignment; use an explicit replacement API if ever required.\n  slot=std::move(solver);\n  return true;\n }
 bool select(PhysicsProvider p){if(!valid(p)||!solvers_[static_cast<unsigned>(p)])return false;selected_=p;return true;}
 PhysicsProvider selected()const{return selected_;}
 bool advance(const ControlPolicy& c,const CameraPolicy& camera,const ControlInput& input,double dt,CharacterPose& pose,double w,double h,const std::vector<mtb::scene2d::Bounds>& solids)const{
 if(!std::isfinite(dt)||dt<0||dt>0.25||w<=0||h<=0||!mtb::scene2d::Bounds{pose.x,pose.y,w,h}.valid())return false;
 for(const auto& solid:solids)if(!solid.valid())return false;
 auto next=pose;
 try{if(!solvers_[static_cast<unsigned>(selected_)](c,camera,input,dt,next,w,h,solids))return false;}catch(...){return false;}
 if(!std::isfinite(next.x)||!std::isfinite(next.y)||!std::isfinite(next.heading)||!std::isfinite(next.camera_yaw)||!std::isfinite(next.camera_pitch))return false;
 if(!mtb::scene2d::Bounds{next.x,next.y,w,h}.valid())return false;
 pose=next;return true;
 }
};
}
