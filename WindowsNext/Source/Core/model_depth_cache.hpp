#pragma once
#include <optional>

namespace mtb::model {
struct Camera {
 float yaw=30,pitch=15,distance=2.6f,panX=0,panY=0;
 float floor=-.5f,keyX=-.55f;
 bool metal=false,shadow=true;
 bool ao=true,skin=false;
 float exposure=0; // stops
 float environmentYaw=0;
 unsigned skinMaterial=0; // zero applies the preview to the whole mesh
 bool profile=false;
 bool contact=false;
 float scattering=0; // red diffusion length, in normalized model units
 bool dof=false;
 float focusOffset=-.16f,fStop=1.4f;
 bool diffuseSkin()const{return skin&&scattering>0;}
 bool needsDepth()const{return ao||(contact&&shadow)||diffuseSkin()||dof;}
 bool operator==(const Camera&)const=default;
};

// Exact dependencies of the two depth projections. The light projection is
// independent of the view size and pitch. Neither projection uses materials.
struct DepthPasses {
 bool shadow=false,camera=false;
 bool operator==(const DepthPasses&)const=default;
};
class DepthCache {
 struct Light {
  float yaw,keyX;
  bool operator==(const Light&)const=default;
 };
 struct View {
  float yaw,pitch,distance,x,y;
  bool operator==(const View&)const=default;
 };
 std::optional<Light> shadow_;
 std::optional<View> camera_;
 static Light light(const Camera& c){return {c.yaw,c.keyX};}
 static View view(const Camera& c){return {c.yaw,c.pitch,c.distance,c.panX,c.panY};}
public:
 void invalidate(){shadow_.reset();camera_.reset();}
 void resize(){camera_.reset();}
 DepthPasses required(const Camera& c)const{
  return {c.shadow&&shadow_!=light(c),c.needsDepth()&&camera_!=view(c)};
 }
 // Commit only passes actually submitted and completed. Disabled effects may
 // still have a valid map from a different camera or light.
 void complete(const Camera& c,DepthPasses drawn){
  if(drawn.shadow)shadow_=light(c);
  if(drawn.camera)camera_=view(c);
 }
};
}
