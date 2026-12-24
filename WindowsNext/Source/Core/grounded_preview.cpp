#include "grounded_preview.hpp"
#include "grounded_character.hpp"
#include <numbers>

namespace mtb::sprites {
namespace {
struct Point { double x,y; };

// Expand each projected bone to two triangles in the sprite pipeline.
void segment(Point a,Point b,double thickness,double width,double height,VertexBatch& batch) {
 const double dx=b.x-a.x,dy=b.y-a.y;
 const double length=std::hypot(dx,dy);
 if(length<0.01) return;
 const double nx=-dy*thickness/(2*length),ny=dx*thickness/(2*length);
 const auto vertex=[&](Point p,double side) {
  return Vertex{static_cast<float>(2*(p.x+side*nx)/width-1),
                static_cast<float>(1-2*(p.y+side*ny)/height),0.5f,0.5f};
 };
 const auto l=vertex(a,1),r=vertex(a,-1),s=vertex(b,-1),t=vertex(b,1);
 batch.vertices.insert(batch.vertices.end(),{l,r,s,l,s,t});
}
}

bool append_grounded_preview(const SpriteBinding& binding,double width,double height,
                             std::uint64_t texture,VertexBatch& batch) {
 namespace pose=mtbx::character;
 if(!binding.atlas||!binding.atlas->valid()||!texture||!std::isfinite(width)||
    !std::isfinite(height)||width<64||height<64||batch.vertices.size()>599600U) return false;
 std::uint64_t duration=0;
 for(const auto& frame:binding.atlas->frames)
  if(frame.facing==binding.facing) duration+=frame.duration_ms;
 if(!duration) return false;
 const double phase=2*std::numbers::pi*static_cast<double>(binding.time_ms%duration)/
                    static_cast<double>(duration);
 // A squat on a slight slope makes the difference between the two knees
 // visible. Sampling absolute time also supports pause, reverse seeks and loops.
 static const mtbx::procgen::Terrain slope{2,2,2,2,{0,0.16,0,0.16},{}};
 static const auto rig=mtbx::procgen::generate_humanoid_rig({});
 if(!rig.status) return false;
 std::vector<pose::JointLocalRotation> rotations(rig.rig.joints.size());
 pose::SkeletonRootMotion motion;
 motion.translation={1,0.05-0.10*(1-std::cos(phase)),1};
 motion.yaw_degrees=35;
 mtb::characters::Skeleton skeleton;
 if(!mtb::characters::grounded_character_pose({},rotations,motion,slope,{},skeleton)) return false;

 const double scale=std::min(width*0.22,height*0.43);
 const double cx=width-1.15*scale,base=height*0.5+0.94*scale;
 const auto project=[&](mtbx::procgen::Vec3 p) {
  return Point{cx+(p.x-1)*scale,base-p.y*scale};
 };
 const auto first=static_cast<std::uint32_t>(batch.vertices.size());
 segment(project({0,0,1}),project({2,0.16,1}),2,width,height,batch);
 std::vector<pose::WorldJointTransform> world;
 world.reserve(skeleton.size());
 for(const auto& bone:skeleton.bones()){
  const auto t=bone.translation;
  const auto q=bone.rotation;
  pose::WorldJointTransform joint{{t.x,t.y,t.z},{q.x,q.y,q.z,q.w}};
  if(bone.parent>=0) {
   const auto& parent=world[static_cast<std::size_t>(bone.parent)];
   joint.position=pose::ik_add_scaled(parent.position,pose::rotate(parent.rotation,joint.position),1);
   joint.rotation=pose::normalized(pose::multiply(parent.rotation,joint.rotation));
   if(bone.parent!=0)
    segment(project(parent.position),project(joint.position),
            std::clamp(scale*0.022,1.0,5.0),width,height,batch);
  }
  world.push_back(joint);
 }
 batch.ranges.push_back({texture,first,static_cast<std::uint32_t>(batch.vertices.size())-first});
 return true;
}
} // namespace mtb::sprites
