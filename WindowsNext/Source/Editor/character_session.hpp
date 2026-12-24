#pragma once
#include "../Core/character_model.hpp"
#include "mtbx/character/climbing.hpp"
#include "mtbx/character/ragdoll.hpp"

namespace mtb::editor {

// A disposable simulation. The document owns the character parameters,
// never the preview clock, physics bodies or camera.
class CharacterSession {
public:
 enum class Scene { Live, Rolling, Uphill, Level, Climb };
 struct Input {
  double x{},z{};
  bool run{},jump{},impact{},recover{};
 };
 bool configure(const character::CharacterModel&);
 bool reset(Scene);
 bool step(Input,const mtbx::character::CharacterPose* impact_pose=nullptr);
 bool seek(int tick);
 const mtbx::character::CharacterPose& pose() const;
 const mtbx::character::LocomotionFrame& animation() const {return frame_;}
 const mtbx::character::ClimbFrame& climb() const {return climb_;}
 const mtbx::character::CharacterBody& body() const {return body_;}
 const mtbx::character::Contacts3D& contacts() const {return contacts_;}
 const mtbx::procgen::Terrain& terrain() const {return terrain_;}
 const mtbx::procgen::CharacterRig& rig() const {return rig_;}
 const auto& solids() const {return solids_;}
 auto state() const {return rag_.state();}
 bool ragdoll() const {return state()!=mtbx::character::RagdollState::Inactive;}
 double scale() const {return recipe_.height/1.8;}
 Scene scene() const {return scene_;}
 unsigned revision() const {return revision_;}
 int tick() const {return tick_;}
 int duration() const {return scene_==Scene::Live?0:scene_==Scene::Climb?120:480;}
private:
 Scene scene_{Scene::Live};
 mtbx::procgen::CharacterRecipe recipe_;
 mtbx::procgen::CharacterRig rig_;
 mtbx::procgen::Terrain terrain_;
 std::vector<mtbx::character::Solid3D> solids_;
 mtbx::character::CharacterBody body_;
 mtbx::character::Contacts3D contacts_;
 mtbx::character::Ragdoll rag_;
 mtbx::character::LocomotionFrame frame_;
 mtbx::character::ClimbFrame climb_;
 double yaw_{},stride_time_{};
 unsigned revision_{};
 int tick_{};
};
}
