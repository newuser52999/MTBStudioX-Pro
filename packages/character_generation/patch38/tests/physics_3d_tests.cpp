#include "mtbx/character/physics_3d.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <algorithm>
#include <iostream>
#include <limits>

namespace {
using namespace mtbx::character;
using Vec=mtbx::procgen::Vec3;
#define CHECK(expr) do { if(!(expr)) { std::cerr<<__LINE__<<" "<<#expr<<"\n"; return false; } } while(false)
bool near(double x,double y) { return std::abs(x-y)<1e-6; }
bool near(Vec a,Vec b) { return ik_length(ik_sub(a,b))<1e-6; }

bool collision() {
 std::vector<Solid3D> world{{1,{0,-.5,0},{10,.5,10}},
                            {2,{1,1,0},{.001,3,6}},{3,{0,1,3},{5,2,.001}}};
 CharacterBody body{{0,0,0},{300,0,60}};
 Contacts3D result;
 CHECK(advance_character_3d(world,body,result));
 CHECK(body.support==1&&result.wall&&near(body.feet,{.659,0,1}));
 CHECK(near(body.velocity,{0,0,60}));
 body.velocity={200,0,200};
 CHECK(advance_character_3d(world,body,result));
 CHECK(near(body.feet,{.659,0,2.659})&&near(body.velocity,{}));
 // Pass outside the rounded corner of a post, inside its expanded AABB.
 body={{-.32,0,-1},{0,0,46}};
 world[1]={2,{.5,1,.5},{.5,2,.5}};
 CHECK(advance_character_3d(world,body,result)&&!result.wall);
 CHECK(near(body.feet.z,-1+46*physics_step));
 world[1]={2,{0,3,0},{3,.01,3}};
 body.velocity={0,180,0};
 CHECK(advance_character_3d(world,body,result)&&result.ceiling);
 CHECK(near(body.feet.y,2.99-body.height)&&near(body.velocity.y,0));
 world[1]={2,{0,1,1},{5,2,.01},quaternion_from_euler_degrees(0,45,0)};
 body={{0,0,0},{0,0,120}};
 CHECK(advance_character_3d(world,body,result)&&result.wall);
 CHECK(body.feet.x<-.5&&body.feet.z>1&&near(body.velocity.x,-60));
 // True simultaneous diagonal sweep, with the obstacle off both axis paths.
 world={{3,{2,1,2},{.01,2,.01}}};
 body={{0,0,0},{300,0,300}};
 CHECK(advance_character_3d(world,body,result)&&result.wall);
 CHECK(body.feet.x<2&&near(body.feet.z,body.feet.x));
 return true;
}
bool slope() {
 const std::array<Solid3D,1> ramp{{{1,{0,0,0},{10,.1,10},quaternion_from_euler_degrees(0,0,20)}}};
 CharacterBody body{{0,1,0}};
 Contacts3D hit;
 for(int i=0;i<60;++i) CHECK(advance_character_3d(ramp,body,hit));
 CHECK(body.support==1&&hit.ground_normal.x<-.3);
 const Vec start=body.feet;
 for(int sign:{-1,1}) for(int i=0;i<30;++i) {
  body.velocity.x=sign*3;
  CHECK(advance_character_3d(ramp,body,hit)&&body.support==1);
  CHECK(near(ik_dot(hit.ground_normal,ik_sub(body.feet,start)),0));
 }
 CHECK(near(body.feet,start));
 return true;
}
bool ride() {
 std::vector<Solid3D> world{{7,{0,-.2,0},{1,.2,1}}};
 auto& lift=world.front();
 CharacterBody body{{0,1,0}};
 Contacts3D result;
 for(int i=0;i<60;++i) CHECK(advance_character_3d(world,body,result));
 CHECK(body.support==7);
 for(int i=0;i<180;++i) {
  lift.displacement={.01,i<90?.02:-.02,-.04};
  CHECK(advance_character_3d(world,body,result)&&body.support==7);
  lift.center=ik_add_scaled(lift.center,lift.displacement,1);
  CHECK(near(body.feet,ik_add_scaled(lift.center,{0,.2,0},1)));
 }
 const auto rider=body;
 body.velocity.y=4;
 CHECK(advance_character_3d(world,body,result)&&!body.support&&near(body.feet.x,rider.feet.x));
 body=rider;
 CHECK(advance_character_3d({},body,result)&&!body.support&&body.velocity.y<0);
 body=rider;
 lift.displacement={0,.5,0};
 world.push_back({8,{body.feet.x,2.3,body.feet.z},{1,.1,1}});
 result.first_hit=48;
 CHECK(!advance_character_3d(world,body,result));
 CHECK(near(body.feet,rider.feet)&&result.first_hit==48);
 // A side impact from a moving wall must push a stationary character.
 body={};
 world={{1,{-2,1,0},{.1,2,1},{},{4,0,0}}};
 CHECK(advance_character_3d(world,body,result)&&result.wall&&near(body.feet.x,2.44));
 world.push_back(world[0]);
 CHECK(!advance_character_3d(world,body,result));
 world.pop_back();
 world[0].rotation.w=std::numeric_limits<double>::quiet_NaN();
 CHECK(!advance_character_3d(world,body,result));
 return true;
}
bool gait() {
 const auto rig=mtbx::procgen::generate_humanoid_rig({}).rig;
 CharacterBody body{{-2,4,8},{},.34,2.08,2};
 LocomotionFrame a,b;
 CHECK(sample_body_gait(rig,body,Gait::Walk,90,0,a));
 body.feet.x+=a.forward_speed*.1;
 CHECK(sample_body_gait(rig,body,Gait::Walk,90,.1,b));
 CHECK(a.feet[0].planted&&b.feet[0].planted&&near(a.feet[0].sole,b.feet[0].sole));
 CHECK(near(a.feet[0].sole.y,4.02));
 return true;
}
}
int main() { return collision()&&slope()&&ride()&&gait()?0:1; }
