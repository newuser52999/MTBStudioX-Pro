#include "grounded_character.hpp"
#include "grounded_preview.hpp"
#include "hybrid_project_persistence.hpp"
#include "mtbx/production/stage_builder.hpp"
#include <sstream>

using namespace mtbx;

// Independently reconstruct the persisted world positions from local bones.
static bool planted(const mtb::characters::Skeleton& skeleton,const procgen::Terrain& terrain) {
 std::vector<character::WorldJointTransform> world;
 int feet=0;
 for(const auto& bone:skeleton.bones()) {
  const auto t=bone.translation;
  const auto q=bone.rotation;
  character::WorldJointTransform joint{{t.x,t.y,t.z},{q.x,q.y,q.z,q.w}};
  if(bone.parent>=0) {
   const auto& parent=world.at(static_cast<std::size_t>(bone.parent));
   joint.position=character::ik_add_scaled(parent.position,
    character::rotate(parent.rotation,joint.position),1.0);
   joint.rotation=character::normalized(character::multiply(parent.rotation,joint.rotation));
  }
  world.push_back(joint);
  if(bone.name=="left_foot"||bone.name=="right_foot") {
   character::TerrainSurfaceSample contact;
   if(!character::place_foot_on_terrain(terrain,joint.position.x,joint.position.z,{},contact)||
      std::abs(contact.position.y-joint.position.y)>1.0e-5) return false;
   ++feet;
  }
 }
 return feet==2;
}

int main() {
 production::StageBuildSettings settings;
 settings.stage_id="rehearsal";
 settings.terrain.amplitude=0;
 auto stage=production::prepare_stage(settings);
 if(!stage.status) return 1;
 auto& terrain=stage.bundle.terrain;
 procgen::CharacterRecipe recipe;
 const auto generated=procgen::generate_humanoid_rig(recipe);
 if(!generated.status) return 2;
 std::vector<character::JointLocalRotation> frame(generated.rig.joints.size());
 character::SkeletonRootMotion motion;
 motion.translation={5,0,5};
 mtb::characters::Skeleton pose;
 if(!mtb::characters::grounded_character_pose(recipe,frame,motion,terrain,{},pose)||
    !planted(pose,terrain)) return 3;

 using namespace mtb::sim_make;
 HybridProjectSession session;
 ProjectSetup setup;
 setup.project_name="Grounded character";
 setup.engine=EngineId::Fighting;
 mtb::sprites::Atlas atlas{16,16,1,{{0,0,16,16,100,0}}};
 mtb::sprites::CharacterAnimation actor;
 actor.binding.id=42;
 actor.binding.atlas=&atlas;
 actor.playback.play();
 if(!session.create(setup)||!session.add_character_animation(actor)||
    !session.set_character_skeleton(42,pose.bones())) return 4;

 // Move across a slope with an animated hand and a turned root.
 for(std::size_t i=0;i<terrain.heights.size();++i)
  terrain.heights[i]=0.01*static_cast<double>(i%terrain.samples_x);
 motion.translation.x=6;
 motion.yaw_degrees=30;
 if(!character::bind_hand_pose(generated.rig,character::HandSide::Left,
    character::make_hand_pose(character::HandPosePreset::Grip),frame)) return 5;
 if(!mtb::characters::grounded_character_pose(recipe,frame,motion,terrain,{},pose)||
    !session.apply_character_pose(42,pose.bones())||!planted(pose,terrain)) return 6;
 std::stringstream stream;
 HybridProjectSession reopened;
 if(!save_project(stream,session)||!load_project(stream,reopened)) return 7;
 const auto* saved=reopened.character_skeleton(42);
 if(!saved||!planted(*saved,terrain)||!reopened.stored_character_animations().count(42)) return 8;
 motion.translation={0.05,0,5};
 if(mtb::characters::grounded_character_pose(recipe,frame,motion,terrain,{},pose)||
    pose.bones().front().translation.x!=6) return 9;
 motion.translation={5,4,5};
 if(mtb::characters::grounded_character_pose(recipe,frame,motion,terrain,{},pose)||
    !planted(pose,terrain)) return 10;
 // The actual viewport uses these same vertices when F8 is held.
 actor.animations.idle=&atlas;
 std::vector<mtb::sprites::CharacterAnimation> actors{actor};
 mtb::sprites::VertexBatch batch;
 const auto draw=[&] {
  batch={};
  return mtb::sprites::append_grounded_preview(actors.front().binding,640,480,99,batch)
   &&batch.ranges.size()==1&&batch.ranges.front().count==batch.vertices.size()
   &&batch.vertices.size()>60;
 };
 if(!draw()) return 11;
 const auto start=batch.vertices;
 const auto same=[&] {
  return std::equal(start.begin(),start.end(),batch.vertices.begin(),batch.vertices.end(),
   [](const auto& a,const auto& b){return a.x==b.x&&a.y==b.y;});
 };
 if(!mtb::sprites::update_characters(actors,50)||!draw()||same()) return 12;
 actors.front().playback.pause();
 if(!mtb::sprites::update_characters(actors,50)||!draw()||same()) return 13;
 actors.front().playback.play();
 if(!mtb::sprites::update_characters(actors,50)||!draw()||!same()) return 14;
 if(!actors.front().playback.seek(50,100)||!mtb::sprites::update_characters(actors,0)||
    !draw()||same()) return 15;
 const auto size=batch.vertices.size();
 if(mtb::sprites::append_grounded_preview({},640,480,99,batch)||
    batch.vertices.size()!=size) return 16;
 return 0;
}
