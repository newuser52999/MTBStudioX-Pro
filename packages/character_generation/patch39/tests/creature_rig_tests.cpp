#include "mtbx/character/creature_rig.hpp"
#include <cmath>
#include <iostream>
#include <string>
using namespace mtbx;
int main() {
 for(const auto kind:{character::CreatureKind::Quadruped,character::CreatureKind::Bird,
                      character::CreatureKind::Serpent,character::CreatureKind::Insect}) {
  character::CreatureRecipe recipe{}; recipe.kind=kind;
  const auto a=character::generate_creature_rig(recipe);
  if(!a.status||!character::validate_creature_rig(a.rig)) return 1;
  const auto b=character::generate_creature_rig(recipe);
  if(!b.status||a.rig.joints.size()!=b.rig.joints.size()) return 2;
  for(std::size_t i=0;i<a.rig.joints.size();++i) {
   const auto& x=a.rig.joints[i]; const auto& y=b.rig.joints[i];
   if(x.name!=y.name||x.parent!=y.parent||x.bind_position.x!=y.bind_position.x||
      x.bind_position.y!=y.bind_position.y||x.bind_position.z!=y.bind_position.z) return 3;
  }
 }
 character::CreatureRecipe bad{}; bad.body_length=0.0;
 if(character::generate_creature_rig(bad).status.error!=character::CreatureError::InvalidDimensions) return 4;
 bad=character::CreatureRecipe{}; bad.body_segments=0;
 if(character::generate_creature_rig(bad).status.error!=character::CreatureError::InvalidSegments) return 5;
 bad=character::CreatureRecipe{}; bad.tail_segments=13;
 if(character::generate_creature_rig(bad).status.error!=character::CreatureError::InvalidSegments) return 6;
 bad=character::CreatureRecipe{}; bad.kind=static_cast<character::CreatureKind>(255);
 if(character::generate_creature_rig(bad).status.error!=character::CreatureError::UnsupportedKind) return 7;
 bad=character::CreatureRecipe{}; bad.kind=character::CreatureKind::Insect; bad.appendage_span=2.0;
 const auto insect=character::generate_creature_rig(bad);
 if(!insect.status||insect.rig.joints.size()>128U) return 8;
 const auto has_joint=[](const procgen::CharacterRig& rig,const std::string& name) {
  for(const auto& joint:rig.joints) if(joint.name==name) return true;
  return false;
 };
 character::CreatureRecipe bird_recipe{}; bird_recipe.kind=character::CreatureKind::Bird;
 const auto bird=character::generate_creature_rig(bird_recipe);
 if(!bird.status||!has_joint(bird.rig,"left_wing_root")||
    !has_joint(bird.rig,"left_wing_1")||!has_joint(bird.rig,"left_wing_3")||
    !has_joint(bird.rig,"right_wing_root")||!has_joint(bird.rig,"right_wing_1")||
    !has_joint(bird.rig,"right_wing_3")) return 9;
 if(!has_joint(insect.rig,"left_wing_root")||!has_joint(insect.rig,"left_wing_tip")||
    !has_joint(insect.rig,"right_wing_root")||!has_joint(insect.rig,"right_wing_tip")) return 10;
 if(!character::validate_creature_rig(bird.rig)||!character::validate_creature_rig(insect.rig)) return 11;
 const auto joint_by_name=[](const procgen::CharacterRig& rig,const std::string& name) {
  for(const auto& joint:rig.joints) if(joint.name==name) return &joint;
  return static_cast<const procgen::Joint*>(nullptr);
 };
 const auto separated=[&](const procgen::CharacterRig& rig,const std::string& prefix) {
  const auto* lower=joint_by_name(rig,prefix+"_lower");
  const auto* foot=joint_by_name(rig,prefix+"_foot");
  if(lower==nullptr||foot==nullptr) return false;
  const double dx=lower->bind_position.x-foot->bind_position.x;
  const double dy=lower->bind_position.y-foot->bind_position.y;
  const double dz=lower->bind_position.z-foot->bind_position.z;
  return dx*dx+dy*dy+dz*dz>1.0e-8;
 };
 character::CreatureRecipe quad_recipe{};
 const auto quad=character::generate_creature_rig(quad_recipe);
 if(!quad.status||!separated(quad.rig,"front_left")||
    !separated(quad.rig,"front_right")||!separated(quad.rig,"rear_left")||
    !separated(quad.rig,"rear_right")) return 12;
 if(!separated(bird.rig,"left_leg")||!separated(bird.rig,"right_leg")) return 13;
 const auto foot_faces_forward=[&](const procgen::CharacterRig& rig,const std::string& prefix) {
  const auto* upper=joint_by_name(rig,prefix+"_upper");
  const auto* foot=joint_by_name(rig,prefix+"_foot");
  if(upper==nullptr||foot==nullptr) return false;
  return std::abs((foot->bind_position.x-upper->bind_position.x)-0.12)<1.0e-9&&
         std::abs(foot->bind_position.z-upper->bind_position.z)<1.0e-9;
 };
 if(!foot_faces_forward(quad.rig,"front_left")||
    !foot_faces_forward(quad.rig,"front_right")||
    !foot_faces_forward(quad.rig,"rear_left")||
    !foot_faces_forward(quad.rig,"rear_right")) return 17;
 if(!foot_faces_forward(bird.rig,"left_leg")||
    !foot_faces_forward(bird.rig,"right_leg")) return 18;
 for(const auto* side_name:{"left_leg_0","left_leg_1","left_leg_2",
                            "right_leg_0","right_leg_1","right_leg_2"})
  if(!separated(insect.rig,side_name)) return 14;
 for(int i=0;i<3;++i) {
  const auto suffix=std::to_string(i);
  const auto* left_upper=joint_by_name(insect.rig,"left_leg_"+suffix+"_upper");
  const auto* left_lower=joint_by_name(insect.rig,"left_leg_"+suffix+"_lower");
  const auto* left_foot=joint_by_name(insect.rig,"left_leg_"+suffix+"_foot");
  const auto* right_upper=joint_by_name(insect.rig,"right_leg_"+suffix+"_upper");
  const auto* right_lower=joint_by_name(insect.rig,"right_leg_"+suffix+"_lower");
  const auto* right_foot=joint_by_name(insect.rig,"right_leg_"+suffix+"_foot");
  if(left_upper==nullptr||left_lower==nullptr||left_foot==nullptr||
     right_upper==nullptr||right_lower==nullptr||right_foot==nullptr) return 15;
  const double left_knee=left_lower->bind_position.x-left_upper->bind_position.x;
  const double right_knee=right_lower->bind_position.x-right_upper->bind_position.x;
  const double left_foot_dx=left_foot->bind_position.x-left_lower->bind_position.x;
  const double right_foot_dx=right_foot->bind_position.x-right_lower->bind_position.x;
  if(!(left_knee<0.0&&right_knee>0.0&&left_foot_dx<0.0&&right_foot_dx>0.0)) return 16;
 }
 for(const auto kind:{character::CreatureKind::Quadruped,
                       character::CreatureKind::Bird,character::CreatureKind::Insect}) {
  bad=character::CreatureRecipe{}; bad.kind=kind; bad.leg_length=0.0;
  if(character::generate_creature_rig(bad).status.error!=character::CreatureError::InvalidDimensions) return 19;
  bad.leg_length=0.05;
  if(character::generate_creature_rig(bad).status.error!=character::CreatureError::InvalidDimensions) return 20;
 }
 bad=character::CreatureRecipe{}; bad.kind=character::CreatureKind::Serpent; bad.leg_length=0.0;
 if(!character::generate_creature_rig(bad).status) return 21;
 std::cout<<"creature_rig_tests: 25 checks passed\n"; return 0;
}
