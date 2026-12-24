#include "cinema_scene.hpp"
#include "character_style.hpp"
#include <cmath>
#include <numbers>

namespace mtb::editor::cinema {
namespace {
using namespace character;
using V=QVector3D;
using C=QColor;
constexpr float tau=std::numbers::pi_v<float>*2;
V linear(C color){
 auto channel=[](float s){return s<=.04045f?s/12.92f:std::pow((s+.055f)/1.055f,2.4f);};
 return {channel(color.redF()),channel(color.greenF()),channel(color.blueF())};
}
struct Ring {float y,x,z,shift=0;};
// Generate smooth closed surfaces in the same bind coordinates as the
// locomotion rig. Rings share vertices around the seam and end in single poles.
struct Tailor {
 Scene& scene;
 const CharacterModel& m;
 const QJsonObject& o;
 C paint(style::Dye d)const{return style::color(m,o,d);}
 float body(Body b)const{return float(m.body(b));}
 float face(Face f)const{return float(m.face(f));}
 float morph(Morph f)const{return float(m.morph(f));}
 V joint(int j)const{return scene.joints[j].bind/scene.scale;}

 template<class Surface>
 void surface(int bone,int rows,int sides,C color,Surface point){
  const auto first=quint32(scene.vertices.size());
  const auto rgb=linear(color);
  auto vertex=[&](int i,int j){
   scene.vertices.push_back({point(i,j*tau/sides)*scene.scale,{},rgb,float(bone),0,0});
  };
  vertex(0,0);
  for(int i=1;i<rows;++i)for(int j=0;j<sides;++j)vertex(i,j);
  const auto last=quint32(scene.vertices.size());
  vertex(rows,0);
  auto tri=[&](quint32 a,quint32 b,quint32 c){
   auto& v=scene.vertices;
   const auto n=V::crossProduct(v[b].position-v[a].position,v[c].position-v[a].position);
   v[a].normal+=n;v[b].normal+=n;v[c].normal+=n;
   scene.indices.insert(scene.indices.end(),{a,b,c});
  };
  for(int i=0;i<rows-1;++i)for(int j=0;j<sides;++j){
   const auto a=first+1+i*sides+j,b=first+1+i*sides+(j+1)%sides;
   if(!i)tri(first,b,a);
   if(i==rows-2)tri(a,b,last);
   else{tri(a,b,a+sides);tri(b,b+sides,a+sides);}
  }
  for(auto i=first;i<=last;++i){
   auto& n=scene.vertices[i].normal;
   const float length=n.length();
   if(length>0)n/=length;else n={0,1,0};
  }
 }
 void profile(int bone,V center,C color,std::initializer_list<Ring> rings){
  surface(bone,int(rings.size())-1,40,color,[&](int i,float a){
   const auto& r=rings.begin()[i];
   return center+V(std::sin(a)*r.x,r.y,r.shift+std::cos(a)*r.z);
  });
 }
 void oval(int bone,V center,V radii,C color,float tilt=0,int detail=1){
  const float cs=std::cos(tilt),sn=std::sin(tilt);
  surface(bone,8*detail,14*detail,color,[&](int i,float a){
   const float lat=(float(i)/(8*detail)-.5f)*tau*.5f;
   const float x=std::cos(lat)*std::sin(a)*radii.x(),y=std::sin(lat)*radii.y();
   return center+V(x*cs-y*sn,x*sn+y*cs,std::cos(lat)*std::cos(a)*radii.z());
  });
 }
 void sleeve(int j,int next,float start,float end,float upper,float lower,C color){
  const V delta=joint(next)-joint(j);
  const auto rot=QQuaternion::rotationTo({0,1,0},delta.normalized());
  surface(j,5,20,color,[&](int i,float a){
   const float t=std::clamp((i-1)/3.f,0.f,1.f);
   const float r=(i==0||i==5)?0.f:std::lerp(upper,lower,t)*(i==2?1.05f:1.f);
   return joint(j)+delta*std::lerp(start,end,t)+rot.rotatedVector({std::sin(a)*r,0,std::cos(a)*r});
  });
 }
 void portrait(){
  const C skin=paint(style::skin),hair=paint(style::hairBase),iris=paint(style::eyes);
  const C lip=paint(style::lips),ink(36,26,37),gold=paint(style::trim);
  const auto accessories=style::index(m,Slot::Accessories,style::extras);
  const float w=.108f+.044f*face(Face::Width),h=.139f+.035f*face(Face::Height),d=.123f;
  const float jaw=w*(.55f+.34f*face(Face::Jawline)),chin=.91f+face(Face::Chin)*.14f;
  const float cheek=w*(.89f+.12f*face(Face::Cheekbones));
  const V c=joint(5)+V(0,-.066f,.006f);
  profile(5,c,skin,{{-h*chin,0,0,.041f},{-.91f*h,.31f*jaw,.056f,.038f},
   {-.72f*h,.86f*jaw,.085f,.021f},{-.49f*h,jaw,.103f,.013f},
   {-.24f*h,cheek,.117f,.004f},{0,w,.123f},{.32f*h,w,.121f},
   {.64f*h,w*.9f,.107f},{.86f*h,w*.65f,.078f},{h,0,0}});
  const float gap=w*(.295f+.215f*face(Face::EyeSpacing));
  const float eye=w*(.164f+.105f*face(Face::EyeSize));
  const float browRaise=.014f*(morph(Morph::BrowUp)-morph(Morph::BrowDown));
  for(float s:{-1.f,1.f}){
   const auto ear=c+V(s*w*.99f,-.023f,0);
   oval(5,ear,{.023f,.034f,.019f},skin);
   oval(5,ear+V(s*.005f,0,.013f),{.012f,.021f,.008f},skin.darker(124));
   const V e=c+V(s*gap,-.006f,d*std::sqrt(1-gap*gap/(w*w))-.002f);
   const float open=1-morph(s<0?Morph::BlinkLeft:Morph::BlinkRight);
   const float lid=eye*.72f*open;
   if(open>.08f&&m.part_shown(Part::Eyes)){
    oval(5,e,{eye,lid,.013f},C(255,248,229),0,2);
    oval(5,e+V(0,0,.010f),{eye*.59f,lid*.97f,.007f},iris,0,2);
    oval(5,e+V(0,0,.015f),{eye*.34f,lid*.69f,.0045f},ink);
    oval(5,e+V(-eye*.16f,lid*.41f,.019f),{.0034f,.0034f*open,.002f},C(255,255,248));
   }
   if(m.part_shown(Part::Eyelashes))oval(5,e+V(0,lid*.94f,.007f),{eye*1.05f,.0024f,.004f},ink,.07f*s);
   if(m.part_shown(Part::Eyebrows)){
    const float tilt=.4f*(style::amount(o,"browTilt")-.5f);
    oval(5,e+V(0,h*.225f+browRaise,.003f),{eye*1.1f,.003f+.006f*style::amount(o,"brow"),.006f},hair.darker(155),s*tilt);
   }
   if(accessories&1){
    for(int i=0;i<24;++i){
     const float a=tau*i/24;
     oval(5,c+V(s*gap+.044f*std::cos(a),-.006f+.036f*std::sin(a),.142f),{.007f,.0026f,.0028f},ink,a+tau*.25f);
    }
   }
  }
  if(accessories&1)oval(5,c+V(0,0,.142f),{.025f,.0026f,.003f},ink);
  const float nose=.011f+.011f*face(Face::NoseSize);
  oval(5,c+V(0,-.022f,.119f),{nose*.62f,.018f+.023f*face(Face::NoseLength),.012f},skin);
  oval(5,c+V(0,-h*(.21f+.11f*face(Face::NoseLength)),.127f),{nose,.011f,nose*.82f},skin.darker(104));
  const float mouth=w*(.19f+.21f*face(Face::MouthSize)),thickness=.003f+.007f*face(Face::LipThickness);
  const float smile=.016f*(morph(Morph::Smile)-morph(Morph::Frown));
  const float opening=.017f*morph(Morph::MouthOpen);
  const V center=c+V(0,-.53f*h,.114f);
  if(opening>.001f)oval(5,center,{mouth,opening,.008f},ink);
  for(int k=-7;k<=7;++k){
   const float t=k/7.f,arc=1-t*t;
   for(float side:{-1.f,1.f})
    oval(5,center+V(mouth*t,smile*t*t+side*(opening*arc+.42f*thickness),.006f-.009f*t*t),
         {mouth*.16f,thickness*(.27f+.56f*arc),.004f},side>0?lip.darker(115):lip);
  }
  if(style::amount(o,"freckles",0)>.01f){
   for(int s:{-1,1})for(int i=0;i<10;++i){
    const float x=.31f+.043f*i,y=-.25f-.037f*((i*7)%4);
    oval(5,c+V(s*x*cheek,h*y,.005f+.117f*std::sqrt(1-x*x)),{.002f,.0018f,.002f},skin.darker(100+int(60*style::amount(o,"freckles"))));
   }
  }
  const int cut=style::index(m,Slot::Hair,style::hair);
  if(cut==6||!m.part_shown(Part::Hair))return;
  const float volume=cut==5?.004f:.012f+.037f*style::amount(o,"volume");
  const float length=style::amount(o,"length");
  const C streak=paint(style::highlight);
  // A higher hairline at the forehead leaves the eyes and brows exposed.
  surface(5,16,44,hair,[&](int i,float a){
   const float back=(1-std::cos(a))*.5f;
   const float base=.42f-(cut==1?1.78f+length*.76f:1.03f)*back;
   const float t=std::max(0.f,(i-1)/15.f);
   const float r=i?std::sqrt(1-t*t)*(.94f+.07f*back):0.f;
   return c+V(std::sin(a)*(w+volume)*r,h*base+(h*(1-base)+volume)*std::sin(t*tau*.25f),
              std::cos(a)*(d+volume)*r-.009f);
  });
  if(cut==5)return;
  if(cut==2){
   for(int i=0;i<24;++i){
    const float a=i*tau/24,r=.033f+volume*.50f+.005f*(i%3);
    oval(5,c+V(std::sin(a)*w,.047f+.063f*std::cos(a)-length*.046f*(1-std::cos(a)),std::cos(a)*d),{r,r,r},i%5?hair:streak.darker(125));
   }
   for(int i=0;i<14;++i){
    const float a=i*tau/14, r=.039f+volume*.45f+.004f*(i%3);
    oval(5,c+V(std::sin(a)*w*.77f,h*.83f+.01f*(i%2),std::cos(a)*d*.76f),{r,r,r},hair.lighter(100+6*(i%3)));
   }
   oval(5,c+V(0,h*.81f,-.016f),{w+volume,.064f+volume,d+volume},hair,0,2);
  }else{
   for(float s:{-1.f,1.f}){
    const float drop=cut==1?.106f+length*.104f:.047f+length*.048f;
    oval(5,c+V(s*(w+volume*.25f),.086f-drop,.025f),{.025f+volume*.34f,drop,.077f},hair,.05f*s,2);
    oval(5,c+V(s*(w+.005f),.086f-drop,.096f),{.006f,drop*.73f,.008f},streak,.05f*s);
   }
   for(int i=0;i<6;++i){
    const float t=i/5.f;
    oval(5,c+V(w*(t*1.15f-.78f),h*(.58f+.24f*t),d*(.55f+.21f*t)),
         {.036f,.049f+volume*.52f,.043f},i==3?streak:hair,-.87f,2);
   }
  }
  if(cut==3||cut==4){
   const auto tie=c+V(0,h*(cut==4?1.f:.62f),cut==4?-.029f:-.128f);
   oval(5,tie,{.061f,.035f,.053f},gold);
   if(cut==4)oval(5,tie+V(0,.05f,0),{.069f+volume,.069f+length*.04f,.083f},hair,0,2);
   else for(int i=0;i<7;++i){
    const float t=i/6.f;
    oval(5,tie+V(.027f*std::sin(t*5),-.015f-(.1f+length*.29f)*t,-.069f-.063f*t),
         {.067f-.028f*t,.073f,.064f-.027f*t},i==5?streak:hair);
   }
  }
 }
 void outfit(){
  const C skin=paint(style::skin),shirt=paint(style::top),pants=paint(style::bottom);
  const C accent=paint(style::trim),footwear=paint(style::shoe);
  const int top=style::index(m,Slot::Upper,style::tops),lower=style::index(m,Slot::Lower,style::bottoms);
  const int shoe=style::index(m,Slot::Shoes,style::shoes);
  const float fit=.94f+.17f*style::amount(o,"fit");
  const float bulk=.74f+.18f*body(Body::Mass)+.15f*body(Body::OverallSize)+.13f*body(Body::Fat)+.12f*body(Body::Muscle);
  const float chest=(.141f+.084f*body(Body::Chest))*fit*bulk;
  const float waist=(.113f+.088f*body(Body::Waist))*fit*bulk;
  const float shoulder=joint(10).x(),hip=joint(18).x(),drop=joint(3).y()-joint(1).y();
  const float thigh=hip*(.54f+.38f*body(Body::Thighs))*(.88f+.14f*bulk);
  const float calf=(.045f+.045f*body(Body::Calves))*bulk;
  const float arm=(.049f+.046f*body(Body::Arms))*bulk;
  const float seat=hip+thigh;
  oval(1,joint(1),{seat,.129f,.127f},pants,0,2);
  const V base=joint(3);
  const float hem=-drop+.047f;
  profile(3,base,shirt,{{hem,0,0},{hem,seat*.98f,.139f},{hem+.055f,seat*.95f,.142f},
      {hem*.58f,waist,.12f},{-.156f,chest,.142f,.012f},{-.068f,chest*1.06f,.145f,.008f},
      {.008f,shoulder,.115f},{.049f,shoulder*.78f,.093f},{.071f,.079f,.074f},{.074f,0,0}});
  oval(4,joint(4),{.064f,.121f,.064f},skin);
  if(top==0||top==3){
   // The centre seam follows the front profile, including the waist inset.
   profile(3,base,accent,{{hem,0,0,.139f},{hem,.007f,.004f,.139f},{hem+.055f,.007f,.004f,.142f},
    {hem*.58f,.007f,.004f,.12f},{-.156f,.007f,.004f,.154f},{-.068f,.007f,.004f,.153f},
    {.008f,.007f,.004f,.115f},{.049f,.007f,.004f,.093f},{.071f,0,0,.074f}});
   oval(3,base+V(.087f,-.078f,.137f),{.033f,.028f,.009f},accent);
  }
  const auto scarf=style::index(m,Slot::Accessories,style::extras)&2;
  oval(3,base+V(0,.066f,0),{.117f,scarf?.058f:.019f,.105f},scarf?accent:shirt.darker(130),0,2);
  if(scarf)oval(3,base+V(-.086f,-.029f,.145f),{.046f,.133f,.018f},accent,.32f);
  for(int side:{0,1}){
   const int a=6+side*4,t=14+side*4;
   const float sign=side?1.f:-1.f;
   const C sleeveColor=top==3?skin:shirt;
   oval(a,joint(a),{arm*1.19f,arm*1.09f,arm*1.18f},sleeveColor,0,2);
   sleeve(a,a+1,0,1.01f,arm*1.03f,arm*.76f,sleeveColor);
   if(top==1){
    sleeve(a,a+1,.51f,1.01f,arm*.99f,arm*.8f,skin);
    sleeve(a,a+1,.48f,.56f,arm*1.04f,arm*1.04f,accent);
   }
   const bool longSleeve=top==0||top==2;
   const C fore=longSleeve?shirt:skin;
   oval(a+1,joint(a+1),{arm*.8f,arm*.82f,arm*.82f},fore);
   sleeve(a+1,a+2,-.04f,1.03f,arm*.8f,arm*.59f,fore);
   if(longSleeve)sleeve(a+1,a+2,.84f,1.05f,arm*.68f,arm*.65f,accent);
   sleeve(a+2,a+3,-.04f,.76f,arm*.51f,.048f,skin);
   oval(a+3,joint(a+3),{.048f,.083f,.04f},skin,sign*.74f);
   oval(a+3,joint(a+3)+V(-sign*.026f,-.002f,.036f),{.022f,.04f,.022f},skin,sign*.33f);
   const C leg=lower==1?skin:pants;
   sleeve(t,t+1,-.06f,1.f,thigh,calf*.91f,leg);
   if(lower==1){
    sleeve(t,t+1,-.07f,.63f,thigh*1.04f,thigh*.99f,pants);
    sleeve(t,t+1,.57f,.64f,thigh*1.02f,thigh*1.01f,accent);
   }
   if(lower==2)oval(t,joint(t)+V(sign*thigh*.83f,-.24f,.027f),{.037f,.084f,.069f},pants.lighter(125));
   oval(t+1,joint(t+1),{calf*.91f,calf*.95f,calf*.94f},leg);
   sleeve(t+1,t+2,0,1,calf,calf*.68f,leg);
   const float boot=shoe==1?.43f:shoe==2?.76f:.92f;
   sleeve(t+1,t+2,boot,1.15f,calf*1.11f,.069f,footwear);
   sleeve(t+1,t+2,boot,boot+.068f,calf*1.16f,calf*1.16f,accent);
   const V foot=joint(t+3)+V(0,.062f,.046f);
   oval(t+3,foot,{.088f,.059f,.158f},footwear,0,2);
   oval(t+3,foot+V(0,-.04f,0),{.092f,.022f,.162f},accent,0,2);
  }
 }
};
}
void fit_character(Scene& scene){
 Tailor design{scene,scene.recipe.model,scene.recipe.appearance};
 design.outfit();
 design.portrait();
}
}
