#include "mtbx/character/creature_rig.hpp"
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
 std::cout<<"creature_rig_tests: 8 checks passed\n"; return 0;
}
