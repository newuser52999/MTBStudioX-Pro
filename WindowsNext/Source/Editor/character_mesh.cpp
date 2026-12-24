#include "cinema_scene.hpp"
#include "character_style.hpp"
#include <cmath>
#include <numbers>
#include <tuple>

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
 C paint(style::Dye d)const{
  const C base=style::color(m,o,d);
  if(!d.roots&&QLatin1StringView(d.key)!="skin")return base;
  // Two-dimensional pigment ramp, evaluated once per material. Bake into
  // vertex colours so the preview, shader and standalone GLB agree.
  const float density=style::amount(o,d.roots?"hairDensity":"melanin");
  const float red=style::amount(o,d.roots?"copper":"redness",0);
  const C pale=d.roots?C(239,213,159):C(255,231,211);
  const C dark=d.roots?C(21,16,22):C(59,30,23);
  const C warm=d.roots?C(197,76,24):C(222,86,73);
  const C end=density<.5f?pale:dark;
  const float pigment=std::abs(2*density-1);
  auto channel=[&](int a,int b,int c){
   const float plain=std::lerp(float(a),float(b),pigment);
   return int(std::lround(std::lerp(plain,float(c),red*(d.roots?.68f:.31f)*(1-.55f*density))));
  };
  return {channel(base.red(),end.red(),warm.red()),channel(base.green(),end.green(),warm.green()),
          channel(base.blue(),end.blue(),warm.blue())};
 }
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
 // Sweep a tapered, elliptical cross section over a facial contour or seam.
 // The local frame follows the tangent, even on a turned temple or a curl.
 template<class Curve>
 void detail(int bone,C color,int steps,Curve sample){
  struct Frame {V p,across,out;};
  std::vector<Frame> frames;
  for(int i=0;i<=steps;++i){
   auto [p,width,depth]=sample(float(i)/steps);
   const V tangent=(std::get<0>(sample(float(std::min(i+1,steps))/steps))-
                    std::get<0>(sample(float(std::max(i-1,0))/steps))).normalized();
   const V axis=std::abs(tangent.z())>.97f?V(0,1,0):V(0,0,1);
   const V side=V::crossProduct(tangent,axis).normalized();
   frames.push_back({p,side*width,V::crossProduct(side,tangent)*depth});
  }
  surface(bone,steps,10,color,[&](int i,float a){
   const auto& f=frames[i];
   if(!i||i==steps)return f.p;
   return f.p+std::sin(a)*f.across+std::cos(a)*f.out;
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
  const Ring skull[]={{-h*chin,0,0,.041f},{-.885f*h,.46f*jaw,.059f,.038f},
   {-.72f*h,.86f*jaw,.085f,.021f},{-.49f*h,jaw,.103f,.013f},
   {-.24f*h,cheek,.117f,.004f},{0,w,.123f},{.32f*h,w,.121f},
   {.64f*h,w*.9f,.107f},{.86f*h,w*.65f,.078f},{h,0,0}};
  const float gap=w*(.295f+.215f*face(Face::EyeSpacing));
  const float eye=w*(.164f+.105f*face(Face::EyeSize));
  const float browRaise=.014f*(morph(Morph::BrowUp)-morph(Morph::BrowDown));
  const float blush=style::amount(o,"blush",.25f);
  const V rouge=linear(C(195,54,64));
  const auto start=scene.vertices.size();
  // Cubic interpolation keeps the cheek, jaw and temples smooth in profile.
  auto head=[&](float level,float a){
   const int j=std::min(8,int(level));
   const float t=level-j;
   auto spline=[&](float Ring::*member){
    const float p=skull[std::max(j-1,0)].*member,q=skull[j].*member;
    const float r=skull[j+1].*member,s=skull[std::min(9,j+2)].*member;
    return q+.5f*t*(r-p+t*(2*p-5*q+4*r-s+t*(3*(q-r)+s-p)));
   };
   return c+V(std::sin(a)*spline(&Ring::x),spline(&Ring::y),
              std::cos(a)*spline(&Ring::z)+spline(&Ring::shift));
  };
  surface(5,45,72,skin,[&](int i,float a){return head(i*.2f,a);});
  for(size_t i=start;i<scene.vertices.size();++i){
   auto& v=scene.vertices[i];
   const V p=v.position/scene.scale-c;
   if(p.z()<.04f)continue;
   auto sq=[](float x){return x*x;};
   const float tint=blush*.62f*std::exp(-sq((std::abs(p.x())/w-.55f)*3.8f)-sq((p.y()/h+.25f)*6));
   v.color=v.color*(1-tint)+rouge*tint;
  }
  const float lens=std::min(.045f,gap*.93f);
  const float eyeTilt=(style::amount(o,"eyeTilt")-.5f)*.014f;
  for(float s:{-1.f,1.f}){
   const auto ear=c+V(s*w*.99f,-.023f,0);
   oval(5,ear,{.023f,.034f,.019f},skin);
   oval(5,ear+V(s*.005f,0,.013f),{.012f,.021f,.008f},skin.darker(124));
   const float open=1-morph(s<0?Morph::BlinkLeft:Morph::BlinkRight);
   const float lid=eye*.73f*open;
   // Both rims follow the surface of the head. Eye whites and pupils share
   // the same tapered aperture, so a blink never leaves a floating pupil.
   auto rim=[&](float t,float y,float z){
    const float x=gap+eye*t;
    return c+V(s*x,-.006f+eyeTilt*t+y,d*std::sqrt(1-x*x/(w*w))+z);
   };
   auto aperture=[&](float t){
    return std::sqrt(std::max(0.f,1-t*t))*(1-.24f*t*t);
   };
   if(open>.035f&&m.part_shown(Part::Eyes)){
    const auto first=scene.vertices.size();
    surface(5,30,40,C(255,248,237),[&](int i,float a){
     const float t=(i-15)/15.f,r=aperture(t);
     return rim(s*t,-lid*r*std::sin(a),.001f+.009f*r*std::cos(a));
    });
    const float radius=.46f+.21f*style::amount(o,"irisSize");
    const V pigment=linear(iris),black=linear(ink);
    for(auto i=first;i<scene.vertices.size();++i){
     auto& v=scene.vertices[i];
     const auto p=v.position/scene.scale-c;
     const float x=(s*p.x()-gap)/eye,y=(p.y()+.006f-eyeTilt*x)/lid;
     const float r=std::sqrt(x*x+.51f*y*y)/radius;
     if(r<1.08f){
      const float rays=1.f+.11f*std::cos(17*std::atan2(y,x));
      const float band=std::clamp(std::min(r-.46f,.99f-r)*9.f,0.f,1.f);
      const V eyeColor=black*(1-band)+pigment*(rays*(1.07f-.63f*y)*band);
      const float white=std::clamp((r-.97f)*9.f,0.f,1.f);
      v.color=eyeColor*(1-white)+v.color*white;
     }
     // A bright iris can exceed glTF's normalized COLOR_0 range after
     // shading. Keep the hue by scaling all three channels together.
     v.color*=1-.34f*std::max(y,0.f);
     v.color/=std::max({1.f,v.color.x(),v.color.y(),v.color.z()});
    }
    oval(5,rim(-s*.18f,.35f*lid,.0105f),{eye*.12f,eye*.12f*open,.0018f},C(255,255,255));
    oval(5,rim(s*.22f,-.38f*lid,.0105f),{eye*.06f,eye*.06f*open,.0013f},C(193,241,255));
   }
   if(m.part_shown(Part::Eyelashes)){
    for(float side:{-1.f,1.f}){
     if(side<0&&open<.04f)continue;
     detail(5,side<0?skin.darker(153):ink,32,[&](float u){
      const float t=2*u-1;
      const float wing=side>0?.004f*std::pow(u,10.f):0.f;
      const float thick=side<0?.001f:.0016f+.0014f*u;
      return std::tuple{rim(t,side*lid*aperture(t)+wing,.002f)+V(s*wing,0,0),thick,.002f};
     });
    }
   }
   if(m.part_shown(Part::Eyebrows)){
    const float tilt=.4f*(style::amount(o,"browTilt")-.5f);
    detail(5,hair.darker(140),26,[&](float u){
     const float t=2*u-1;
     const float y=h*.205f+browRaise+.008f*(1-t*t)+t*eye*tilt;
     const float width=(.003f+.005f*style::amount(o,"brow"))*std::sqrt(1-u);
     return std::tuple{rim(1.09f*t,y,.001f),width,.003f};
    });
   }
   if(accessories&1){
    detail(5,ink,56,[&](float t){
     // Overlap the tapered ends at the hinge for a continuous frame.
     const float a=(t*1.05f-.025f)*tau;
     return std::tuple{c+V(s*(gap+lens*std::cos(a)),-.006f+lens*.84f*std::sin(a),.143f),.0024f,.003f};
    });
    detail(5,ink,16,[&](float t){
     return std::tuple{c+V(s*std::lerp(gap+lens,w+.018f,std::min(1.f,t*5)),.002f,.143f-.156f*t*t),.003f,.003f};
    });
   }
  }
  if(accessories&1)oval(5,c+V(0,0,.143f),{gap-lens+.004f,.0026f,.003f},ink);
  const float nose=.011f+.011f*face(Face::NoseSize);
  const float tip=-h*(.21f+.11f*face(Face::NoseLength));
  profile(5,c,skin,{{tip-.01f,0,0,.119f},{tip-.007f,nose*.86f,.009f,.124f},
    {tip,nose,nose*.73f,.127f},{tip+.009f,nose*.71f,.011f,.123f},
    {.002f,nose*.53f,.008f,.119f},{.014f,0,0,.116f}});
  for(float s:{-1.f,1.f})
   oval(5,c+V(s*nose*.52f,tip-.005f,.132f),{.0032f,.0016f,.002f},skin.darker(160));
  const float mouth=w*(.19f+.21f*face(Face::MouthSize)),thickness=.003f+.007f*face(Face::LipThickness);
  const float smile=.016f*(morph(Morph::Smile)-morph(Morph::Frown));
  const float opening=.017f*morph(Morph::MouthOpen);
  const V center=c+V(0,-.53f*h,.115f);
  for(float side:{0.f,-1.f,1.f}){
   detail(5,side==0?ink:side>0?lip.darker(115):lip,36,[&](float u){
    const float t=2*u-1,arc=1-t*t;
    const float bow=side>0?.002f*std::sin(std::abs(t)*6)*arc:0;
    const float width=side==0?.001f+opening*arc:thickness*(side>0?.56f:.71f)*std::sqrt(arc);
    return std::tuple{center+V(mouth*t,smile*t*t+side*(opening*arc+.8f*width)+bow,
      (side==0?.004f:.005f)-.012f*t*t),width,.004f*std::sqrt(arc)};
   });
  }
  if(style::amount(o,"freckles",0)>.01f){
   for(int s:{-1,1})for(int i=0;i<10;++i){
    const float x=.31f+.043f*i,y=-.29f+.055f*std::cos(2.2f*i+.72f*s);
    oval(5,c+V(s*x*cheek,h*y,.005f+.117f*std::sqrt(1-x*x)),{.002f,.0018f,.002f},skin.darker(100+int(60*style::amount(o,"freckles"))));
   }
  }
  const int cut=style::index(m,Slot::Hair,style::hair);
  if(cut==6||!m.part_shown(Part::Hair))return;
  const float volume=cut==5?.004f:.012f+.037f*style::amount(o,"volume");
  const float length=style::amount(o,"length");
  const auto dye=paint(style::highlight);
  const float mix=style::amount(o,"streak",.36f);
  auto tint=[&](int a,int b){return int(std::lerp(float(a),float(b),mix));};
  const C streak(tint(hair.red(),dye.red()),tint(hair.green(),dye.green()),tint(hair.blue(),dye.blue()));
  // Offset the same skull spline used by the skin so the scalp cannot
  // poke through a close cut when face height and width change independently.
  surface(5,28,72,hair,[&](int i,float a){
   if(!i)return c;
   const float back=(1-std::cos(a))*.5f;
   const float t=(i-1)/27.f;
   const float level=std::lerp(6.38f-3.1f*back,9.f,t);
   const V p=head(level,a)-c;
   const float tail=cut==1?back*(.17f+length*.135f)*std::pow(1-t,3.f):0;
   return c+p+p.normalized()*volume+V(0,-tail,-tail*.14f);
  });
  if(cut==5)return;
  if(cut==2){
   for(int i=0;i<24;++i){
    const float a=i*tau/24,r=.033f+volume*.50f+.005f*(i%3);
    const auto curl=c+V(std::sin(a)*w,.05f+.063f*std::cos(a)-length*.046f*(1-std::cos(a)),std::cos(a)*d);
    const V forward(std::sin(a),0,std::cos(a)),along(std::cos(a),0,-std::sin(a));
    oval(5,curl,{r,r,r},hair.lighter(100+7*(i%4)));
    detail(5,i%3?hair.lighter(124):streak,20,[&](float t){
     const float turn=t*5.6f+i;
     return std::tuple{curl+forward*(r*.88f)+along*(r*.42f*std::cos(turn))+
        V(0,r*.54f*std::sin(turn),0),.0045f,.006f};
    });
   }
   for(int i=0;i<14;++i){
    const float a=i*tau/14, r=.039f+volume*.45f+.004f*(i%3);
    oval(5,c+V(std::sin(a)*w*.77f,h*.83f+.01f*(i%2),std::cos(a)*d*.76f),{r,r,r},hair.lighter(100+6*(i%3)));
   }
   oval(5,c+V(0,h*.81f,-.016f),{w+volume,.064f+volume,d+volume},hair,0,2);
  }else{
   for(float s:{-1.f,1.f}){
    const float drop=cut==1?.106f+length*.104f:.054f+length*.048f;
    oval(5,c+V(s*(w+volume*.25f),.086f-drop,.025f),{.025f+volume*.34f,drop,.077f},hair,.05f*s,2);
    oval(5,c+V(s*(w+.005f),.086f-drop,.096f),{.006f,drop*.73f,.008f},streak,.05f*s);
   }
   // Overlapping tapered locks sweep from the crown to the temple.
   for(int i=0;i<10;++i){
    const float k=i/9.f;
    auto path=[&](float t){
     const float x=std::lerp(.27f+.16f*k,-1.04f+1.62f*k,t)-.17f*std::sin(t*3.14f);
     const float y=h*(1.f-(.77f-.35f*k)*t)+volume*(1-t);
     const float z=(d+volume)*std::sin(.42f+1.33f*t)*std::sqrt(std::max(.05f,1-x*x));
     return c+V(w*x,y,z);
    };
    detail(5,hair.lighter(100+8*(i%3)),24,[&](float t){
     const float r=std::sqrt(std::max(0.f,t*(1-t)));
     return std::tuple{path(t),.057f*r,.048f*r};
    });
    detail(5,i%3?hair.lighter(139):streak,20,[&](float t){
     return std::tuple{path(t)+V(0,0,.023f*std::sin(t*3.14f)),.0034f,.003f};
    });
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
  const auto [chest,waist,arm,bulk]=style::Build(m,o);
  const float shoulder=joint(10).x(),hip=joint(18).x(),drop=joint(3).y()-joint(1).y();
  const float thigh=hip*(.54f+.38f*body(Body::Thighs))*(.88f+.14f*bulk);
  const float calf=(.045f+.045f*body(Body::Calves))*bulk;
  const float seat=hip+thigh;
  oval(1,joint(1),{seat,.129f,.127f},pants,0,2);
  const V base=joint(3);
  const float hem=-drop+.047f;
  profile(3,base,shirt,{{hem,0,0},{hem,seat*.98f,.139f},{hem+.055f,seat*.95f,.142f},
      {hem*.58f,waist,.12f},{-.156f,chest,.142f,.012f},{-.068f,chest*1.06f,.145f,.008f},
      {-.018f,shoulder,.124f,.003f},{.016f,shoulder,.112f},
      {.049f,shoulder*.78f,.093f},{.071f,.079f,.074f},{.074f,0,0}});
  const float stripe=.034f*style::amount(o,"stripe",.22f);
  if(stripe>.0002f){
   // A contrasting band tracks the shoulder yoke even on a narrow chest.
   const float upper=std::lerp(chest*1.06f,shoulder,stripe/.05f);
   const float lowerWidth=std::lerp(chest*1.06f,chest,stripe/.088f);
   profile(3,base,accent,{{-.068f-stripe,0,0},{-.068f-stripe,lowerWidth+.002f,.147f,.008f},
    {-.068f,chest*1.06f+.002f,.147f,.008f},{-.068f+stripe,upper+.002f,.147f-stripe*.39f,.008f},
    {-.068f+stripe,0,0}});
  }
  oval(4,joint(4),{.064f,.121f,.064f},skin);
  if(top==0||top==3){
   // The centre seam follows the front profile, including the waist inset.
   profile(3,base,accent,{{hem,0,0,.139f},{hem,.007f,.004f,.139f},{hem+.055f,.007f,.004f,.142f},
    {hem*.58f,.007f,.004f,.12f},{-.156f,.007f,.004f,.154f},{-.068f,.007f,.004f,.153f},
    {.008f,.007f,.004f,.115f},{.049f,.007f,.004f,.093f},{.071f,0,0,.074f}});
   const float badgeX=chest*.47f;
   oval(3,base+V(badgeX,-.119f,.142f),{.029f,.027f,.009f},accent);
   oval(3,base+V(badgeX,-.119f,.146f),{.021f,.019f,.008f},shirt);
   oval(3,base+V(badgeX,-.119f,.151f),{.006f,.016f,.005f},accent,-.59f);
  }
  const auto scarf=style::index(m,Slot::Accessories,style::extras)&2;
  oval(3,base+V(0,.066f,0),{.117f,scarf?.058f:.019f,.105f},scarf?accent:shirt.darker(130),0,2);
  if(scarf){
   detail(3,accent,28,[&](float t){
    const float y=std::lerp(.096f,-.18f,t);
    const float z=.076f+.081f*std::sin(std::min(1.f,t*1.65f)*tau*.25f);
    return std::tuple{base+V(-.043f-chest*.26f*t,y,z),.032f+.008f*std::sin(t*5),.016f};
   });
  }
  for(int side:{0,1}){
   const int a=6+side*4,t=14+side*4;
   const float sign=side?1.f:-1.f;
   const C sleeveColor=top==3?skin:shirt;
   oval(a,joint(a),{arm*1.08f,arm*.97f,arm*1.08f},sleeveColor,0,2);
   if(top==1)sleeve(a,a+1,0,.55f,arm*1.05f,arm,shirt);
   else sleeve(a,a+1,0,1.01f,arm*1.05f,arm*.76f,sleeveColor);
   if(top!=3&&stripe>.0002f){
    const float span=stripe/(joint(a+1)-joint(a)).length();
    sleeve(a,a+1,.28f-span,.28f+span,arm*1.07f,arm*1.05f,accent);
   }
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
   oval(a+3,joint(a+3),{.067f,.039f,.061f},skin);
   oval(a+3,joint(a+3)+V(-sign*.026f,-.002f,.049f),{.022f,.04f,.022f},skin,sign*.33f);
   for(int finger=0;finger<4;++finger){
    const int baseFinger=25+side*15+finger*3;
    const V knuckle=joint(baseFinger);
    const float radius=finger==3?.013f:.015f;
    const float len=finger==3?.65f:finger==1?1.f:.89f;
    for(int segment=0;segment<3;++segment){
     const V v=knuckle+(joint(baseFinger+segment)-knuckle)*len;
     oval(baseFinger+segment,v+V(0,-.003f*segment*segment,0),
         {.027f*len,radius,radius},skin,-sign*.15f*segment);
    }
   }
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
 // Both ends of a seam use the same bind-space weight field. The GLB,
 // lit pass and shadow pass all consume these two normalized influences.
 const auto smooth=[](float t){
  t=std::clamp(t,0.f,1.f);
  return t*t*(3-2*t);
 };
 for(auto& v:scene.vertices){
  const int j=int(v.joint);
  const V p=v.position/scene.scale;
  if(j==3){
   const float above=p.y()-design.joint(1).y();
   v.blend=1-smooth((above-.04f)/.29f);
   v.secondary=1;
  }else if(j>=6&&j<22&&(j-6)%4<2){
   const int upper=j-(j-6)%4;
   const V hinge=design.joint(upper+1);
   const V axis=(hinge-design.joint(upper)).normalized();
   const float span=upper<14?.083f:.104f;
   const float weight=smooth(.5f+.5f*V::dotProduct(p-hinge,axis)/span);
   v.secondary=float(j==upper?upper+1:upper);
   v.blend=j==upper?weight:1-weight;
  }
  if(v.blend==0)v.secondary=0;
  if(v.blend==1){v.joint=v.secondary;v.secondary=v.blend=0;}
 }
 design.portrait();
}
}
