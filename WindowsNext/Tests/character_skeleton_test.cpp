#include "../Source/Core/character_skeleton.hpp"
#include <limits>
int main(){
 using namespace mtb::characters;
 Skeleton skeleton;
 std::vector<Bone> bones{
  {"root",-1,{0,0,0},{0,0,0,1},{1,1,1}},
  {"spine",0,{0,1,0},{0,0,0,1},{1,1,1}},
  {"head",1,{0,1,0},{0,0,0,1},{1,1,1}},
  {"left_arm",1,{-1,0.5f,0},{0,0,0,1},{1,1,1}}
 };
 if(!skeleton.assign(bones)||!skeleton.valid()||skeleton.size()!=4)return 1;
 if(!skeleton.valid_skin({{0,1,2,3}})||skeleton.valid_skin({{0,2,2}})||skeleton.valid_skin({{0,4}}))return 2;
 auto pose=bones;pose[1].translation.y=1.25f;
 if(!skeleton.apply_local_pose(pose)||skeleton.bones()[1].translation.y!=1.25f)return 3;
 auto bad_pose=pose;bad_pose[1].parent=3;
 if(skeleton.apply_local_pose(bad_pose)||skeleton.bones()[1].parent!=0)return 4;
 auto bad=bones;bad[1].parent=2;
 if(skeleton.assign(bad)||skeleton.size()!=4||skeleton.bones()[1].parent!=0)return 5;
 bad=bones;bad[2].name="spine";
 if(skeleton.assign(bad))return 6;
 bad=bones;bad[0].rotation={0,0,0,0};
 if(skeleton.assign(bad))return 7;
 bad=bones;bad[0].scale.x=0;
 if(skeleton.assign(bad))return 8;
 bad=bones;bad[0].translation.x=std::numeric_limits<float>::quiet_NaN();
 if(skeleton.assign(bad))return 9;
 std::vector<Bone> too_many(1025);
 if(skeleton.assign(too_many))return 10;
 return 0;
}
