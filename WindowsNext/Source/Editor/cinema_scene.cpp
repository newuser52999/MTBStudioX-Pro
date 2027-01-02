#include "cinema_scene.hpp"
#include "cinema_materials.hpp"
#include "cinema_portrait.hpp"
#include "character_style.hpp"
#include "mtbx/character/locomotion.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace mtb::editor::cinema {
using V=QVector3D;

QSize Recipe::size()const{
 static constexpr std::array<QSize,6> sizes{{
  {640,360},{1280,720},{1920,1080},{2560,1440},{3840,2160},{7680,4320}
 }};
 return quality>=0&&quality<int(sizes.size())?sizes[quality]:QSize{};
}
bool Recipe::validate(){
 cuts.clear();frames=0;
 if(studio())portrait=false;
 if(name.trimmed().isEmpty()||name.size()>128||shots.size()>512||
    palette<0||palette>=palettes.size()||gait<0||gait>=gaits.size()||
    quality<0||quality>=qualities.size()||!(height>=1.2&&height<=2.4&&build>=.85&&build<=1.2&&
    legs>=.46&&legs<=.54&&speed>=.5&&speed<=1.5))return false;
 for(const auto& entry:shots.split(',')){
  const auto pair=entry.trimmed().split(':');
  if(pair.size()!=2||cuts.size()>=32)return false;
  const int move=int(moves.indexOf(pair[0].trimmed()));
  bool ok=false;
  const int n=pair[1].toInt(&ok);
  if(move<0||!ok||n<2||n>720-frames)return false;
  cuts.push_back({move,frames,n});frames+=n;
 }
 return frames>0;
}
QJsonObject Recipe::settings()const{
 return {{"palette",palettes.at(palette)},{"gait",gaits.at(gait)},{"quality",qualities.at(quality)},
         {"showFace",portrait},{"speed",speed},{"shots",shots}};
}
Recipe Recipe::from(const character::CharacterModel& model,const QJsonObject& o){
 Recipe r;
 r.model=model;
 r.name=QString::fromStdWString(model.name());
 r.height=model.body(character::Body::Height);
 r.build=.85+.35*model.body(character::Body::Shoulders);
 r.legs=.46+.08*model.body(character::Body::Legs);
 r.portrait=o.value("showFace").toBool();
 r.faceWidth=.93f+.14f*float(model.face(character::Face::Width));
 r.faceHeight=.95f+.10f*float(model.face(character::Face::Height));
 r.jaw=.18f*float(model.face(character::Face::Jawline)-.5);
 r.hair=model.part_shown(character::Part::Hair);
 const auto color=model.hair_colour();
 r.hairTint=QVector3D(color.r,color.g,color.b)/255.f;
 r.hairTint*=r.hairTint;
 r.palette=int(palettes.indexOf(o.value("palette").toString("ember")));
 r.gait=int(gaits.indexOf(o.value("gait").toString("journey")));
 r.quality=int(qualities.indexOf(o.value("quality").toString("hd")));
 r.speed=o.value("speed").toDouble(.85);
 r.shots=o.value("shots").toString(r.shots);
 return r;
}

namespace {
V vec(mtbx::procgen::Vec3 p){return {float(p.x),float(p.y),float(p.z)};}
V linear(unsigned rgb){
 auto channel=[](unsigned n){float s=(n&255)/255.f;return s<=.04045f?s/12.92f:std::pow((s+.055f)/1.055f,2.4f);};
 return {channel(rgb>>16),channel(rgb>>8),channel(rgb)};
}
constexpr unsigned seal=0x151d24,dark=0x34424b,metal=0xadb6b9,glass=0x815020,brass=0xe0a24a;
void fit_suit(Scene& scene){
 constexpr unsigned colors[][3]={{0xd94a18,0xe8e4d9,0x65f4ff},{0xe3e7e3,0x405875,0xf7ad50},{0x217373,0xf5b542,0x90faff}};
 const auto& [primary,trim,light]=colors[scene.recipe.palette];
 auto finish=[&](unsigned c){
  if(c==seal)return Finish::Rubber;
  if(c==dark)return Finish::Fabric;
  if(c==metal)return Finish::Alloy;
  if(c==glass)return Finish::Visor;
  if(c==light)return Finish::Lamp;
  if(c==brass)return Finish::Brass;
  return Finish::Enamel;
 };
 const float s=scene.scale;
 auto bind=[&](int j){return scene.joints[j].bind/s;};
 const float wide=bind(10).x()/.252f,hip=bind(18).x();
 // Superellipsoids in bind space. A single pole at either end avoids
 // degenerate caps. Transform analytic normals by the inverse scale.
 auto shell=[&](int joint,V offset,V size,unsigned color,float power=.65f,int detail=1,QQuaternion rotation={}){
  const int rings=detail==0?5:10*detail,sides=detail==0?8:16*detail;
  const auto material=std::size_t(finish(color));
  const V tint=linear(color);
  const auto base=quint32(scene.vertices.size());
  auto point=[&](V v){
   auto raised=[&](float e){
    auto f=[e](float x){return std::abs(x)<1e-6f?0.f:std::copysign(std::pow(std::abs(x),e),x);};
    return V(f(v.x()),f(v.y()),f(v.z()));
   };
   const V pos=bind(joint)+offset+rotation.rotatedVector(raised(power)*size);
   const V norm=rotation.rotatedVector(raised(2-power)/size).normalized();
   scene.vertices.push_back({pos*s,norm,tint,float(joint),float(material),surfaces[material].roughness});
  };
  point({0,-1,0});
  for(int i=1;i<rings;++i){
   const float a=(float(i)/rings-.5f)*std::numbers::pi_v<float>;
   for(int j=0;j<sides;++j){
    const float b=2*std::numbers::pi_v<float>*j/sides;
    point({std::cos(a)*std::cos(b),std::sin(a),std::cos(a)*std::sin(b)});
   }
  }
  const auto last=quint32(scene.vertices.size());
  point({0,1,0});
  auto tri=[&](quint32 a,quint32 b,quint32 c){scene.indices.insert(scene.indices.end(),{a,b,c});};
  for(int i=0;i<rings-1;++i)for(int j=0;j<sides;++j){
   const auto a=base+1+i*sides+j,b=base+1+i*sides+(j+1)%sides;
   if(!i)tri(base,a,b);
   if(i==rings-2)tri(a,last,b);
   else{tri(a,a+sides,b);tri(b,a+sides,b+sides);}
  }
 };
 auto segment=[&](int a,int b,float start,float end,float radius,unsigned color,float power=.55f){
  const V delta=bind(b)-bind(a);
  const auto rot=QQuaternion::rotationTo({0,1,0},delta.normalized());
  shell(a,delta*((start+end)*.5f),{radius,delta.length()*(end-start)*.5f,radius},color,power,a==6||a==10?2:1,rot);
 };
 // Reinforced webbing, fasteners and cables ride the joint at their base.
 auto strut=[&](int j,V a,V b,float radius,unsigned color){
  const auto d=b-a;
  shell(j,(a+b)*.5f,{radius,d.length()*.54f,radius},color,.48f,0,
        QQuaternion::rotationTo({0,1,0},d.normalized()));
 };
 auto plate=[&](int j,V at,V radius,unsigned color){
  shell(j,at,radius,color,.35f,1);
 };
 const float waist=hip+.052f;
 shell(1,{0,.003f,0},{waist,.121f,.113f},dark);
 segment(1,2,.04f,1.04f,.132f*wide,dark);
 for(int i=0;i<5;++i)
  shell(1,{0,.128f+.032f*i,0},{waist*.89f,.033f,.116f},i==0?metal:seal,.54f);
 plate(1,{0,.099f,0},{waist+.012f,.042f,.132f},seal);
 plate(1,{0,.10f,.13f},{.054f,.034f,.012f},metal);
 plate(1,{0,.10f,.139f},{.034f,.021f,.007f},seal);
 plate(1,{0,.10f,.146f},{.016f,.004f,.002f},brass);
 // Pressure jacket and the life-support pack.
 shell(3,{0,-.113f,0},{.198f*wide,.204f,.128f},primary,.68f,2);
 shell(3,{0,-.022f,0},{.209f*wide,.094f,.135f},trim,.72f,2);
 plate(3,{0,-.105f,-.163f},{.169f*wide,.256f,.09f},seal);
 plate(3,{0,-.065f,-.204f},{.16f*wide,.23f,.071f},trim);
 plate(3,{0,-.081f,-.271f},{.132f*wide,.18f,.012f},dark);
 for(int k=0;k<10;++k)plate(3,{0,k*.022f-.189f,-.284f},{.105f*wide,.005f,.006f},metal);
 // Chest radio with a recessed lens, guard rails and physical switches.
 plate(3,{0,-.138f,.131f},{.091f,.067f,.019f},seal);
 plate(3,{0,-.138f,.149f},{.084f,.059f,.009f},metal);
 plate(3,{0,-.138f,.158f},{.079f,.055f,.006f},seal);
 plate(3,{0,-.114f,.165f},{.066f,.02f,.003f},dark);
 for(int i=0;i<11;++i)plate(3,{-.052f+.0102f*i,-.113f,.169f},{.003f,.008f,.001f},i<8?light:seal);
 for(int i=0;i<4;++i)plate(3,{-.049f+i*.032f,-.163f,.164f},{.011f,.009f,.006f},i==0?brass:metal);
 if(scene.recipe.portrait){
  shell(4,{0,-.058f,0},{.155f,.021f,.142f},metal,.66f,2);
  shell(4,{0,-.018f,0},{.136f,.065f,.118f},seal,.76f,2);
  for(int k=0;k<5;++k){
   const float angle=k%2?11.f:-9.f;
   shell(4,{0,-.037f+k*.019f,0},{.144f-.006f*k,.037f,.136f-.008f*k},
         dark,.77f,2,QQuaternion::fromEulerAngles(7,0,angle));
  }
 }else{
  // Neck seal and interlocking titanium collar.
  shell(4,{0,.043f,0},{.109f,.12f,.101f},dark,.7f);
  for(int i=0;i<4;++i)
   shell(4,{0,-.048f+i*.018f,0},{.165f-i*.004f,.018f,.16f-i*.004f},i%2?metal:seal,.65f,2);
  for(int k=0;k<3;++k)
   shell(4,{0,.025f+.014f*k,0},{.115f,.009f,.11f},seal,.66f,2);
  // Pressure helmet with a stepped bezel, inner gasket, crown and visor.
  shell(5,{0,-.035f,-.012f},{.159f,.166f,.167f},trim,.93f,3);
  // Sweep the same aperture for the bezel, seal and curved solar coating.
  // The shared rims avoid nearly coincident surfaces at grazing angles.
  auto lens=[&](unsigned color,float inner,float outer,float back,float front,float bow,int steps){
   constexpr int sides=80;
   const auto id=std::size_t(finish(color));
   auto vertex=[&](V p,V n){
    scene.vertices.push_back({(bind(5)+V(0,-.033f,0)+p)*s,n.normalized(),linear(color),
                              5.f,float(id),surfaces[id].roughness});
   };
   auto previous=quint32(scene.vertices.size());
   const bool cap=inner==0;
   if(cap)vertex({0,0,back},{0,0,1});
   for(int i=cap?1:0;i<=steps;++i){
    const float t=float(i)/steps,r=inner+(outer-inner)*t;
    const float z=back+(front-back)*t+bow*t*(1-t);
    const float slope=(back-front+bow*(2*t-1))/(outer-inner);
    const auto ring=quint32(scene.vertices.size());
    for(int j=0;j<sides;++j){
     const float a=2*std::numbers::pi_v<float>*j/sides;
     const float x=std::cos(a),y=std::sin(a);
     // Rounded rectangle defined by |x|^2.5 + |y|^2.5 = 1.
     auto power=[](float v,float e){return std::copysign(std::pow(std::abs(v),e),v);};
     vertex({.164f*r*power(x,.8f),.128f*r*power(y,.8f),z},
            {slope*power(x,1.2f)/.164f,slope*power(y,1.2f)/.128f,1});
    }
    if(i)for(int j=0;j<sides;++j){
     const int k=(j+1)%sides;
     auto& ix=scene.indices;
     if(cap&&i==1)ix.insert(ix.end(),{previous,ring+j,ring+k});
     else ix.insert(ix.end(),{previous+j,ring+j,ring+k,previous+j,ring+k,previous+k});
    }
    previous=ring;
   }
  };
  lens(glass,0,.886f,.214f,.136f,.078f,22);
  lens(seal,.886f,.92f,.136f,.128f,.006f,4);
  lens(metal,.92f,.963f,.128f,.12f,.01f,5);
  lens(seal,.963f,1,.12f,.079f,.016f,6);
  lens(metal,1,1.015f,.079f,.02f,.018f,5);
  // Rear housing closes the gap to the ceramic helmet.
  shell(5,{0,-.033f,.014f},{.166f,.13f,.131f},seal,.8f,3);
  plate(5,{0,.097f,.043f},{.057f,.016f,.06f},seal);
  plate(5,{0,.103f,.061f},{.048f,.013f,.056f},metal);
  plate(5,{0,.102f,.117f},{.027f,.005f,.003f},light);
  for(float z:{-.123f,-.138f,-.153f})
   plate(5,{0,-.029f,z},{.076f,.004f,.028f},dark);
 }
 for(int side:{0,1}){
  const float sign=side?1.f:-1.f;
  if(!scene.recipe.portrait){
   // Concentric headset with a captive ring and eight socket screws.
   auto disc=[&](float x,float radius,unsigned color){
    shell(5,{x*sign,-.04f,-.018f},{.012f,radius,radius},color,.96f,2);
   };
   disc(.154f,.081f,seal);disc(.164f,.076f,metal);disc(.173f,.068f,primary);
   disc(.182f,.052f,seal);disc(.190f,.039f,metal);disc(.198f,.03f,dark);
   for(int i=0;i<8;++i){
    float a=i*std::numbers::pi_v<float>*.25f;
    shell(5,{sign*.181f,-.04f+.059f*std::sin(a),-.018f+.059f*std::cos(a)},
          {.003f,.004f,.004f},seal,.85f,0);
   }
   for(int i=-1;i<=1;++i)plate(5,{sign*.21f,-.04f+i*.01f,-.018f},{.002f,.002f,.013f},i==0?light:metal);
  }
  // Adjustable harness, oxygen lines and utility pockets.
  float x=sign*wide;
  plate(3,{x*.135f,-.107f,.113f},{.026f,.19f,.016f},dark);
  plate(3,{x*.135f,-.039f,.132f},{.032f,.029f,.006f},metal);
  plate(3,{x*.135f,-.039f,.139f},{.021f,.017f,.004f},seal);
  plate(3,{x*.135f,-.039f,.144f},{.022f,.004f,.002f},brass);
  plate(3,{x*.135f,.061f,.049f},{.027f,.017f,.075f},dark);
  for(int k=0;k<5;++k)plate(3,{x*.135f,-.086f-.021f*k,.13f},{.019f,.002f,.002f},seal);
  plate(1,{sign*waist,.053f,.044f},{.042f,.083f,.069f},dark);
  plate(1,{sign*(waist+.015f),.077f,.044f},{.036f,.031f,.072f},seal);
  plate(1,{sign*(waist+.051f),.066f,.044f},{.004f,.014f,.016f},metal);
  auto hose=[&](float u){
   return V(x*(.083f+.137f*u),-.204f-.076f*std::sin(u*3.14159f),.145f-.239f*u*u);
  };
  for(int k=0;k<18;++k)
   strut(3,hose(k/18.f),hose((k+1)/18.f),.012f,k==1||k==16?brass:seal);
  shell(3,{x*.168f,-.022f,-.179f},{.041f,.16f,.052f},metal,.62f);
  for(float y:{.06f,.09f})shell(3,{x*.168f,y,-.179f},{.044f,.009f,.054f},seal,.74f);
  const int shoulder=6+side*4,elbow=shoulder+1,wrist=elbow+1,hand=wrist+1;
  const int thigh=14+side*4,knee=thigh+1,ankle=knee+1,foot=ankle+1;
  shell(shoulder,{},{.081f,.084f,.081f},seal,.9f,2);
  segment(shoulder,elbow,-.06f,1.03f,.076f,primary,.76f);
  segment(shoulder,elbow,-.28f,.32f,.096f,trim,.78f);
  // Recessed circular mission badge on the outside of each pauldron.
  const auto down=(bind(elbow)-bind(shoulder)).normalized();
  const V outward(-sign*down.y(),sign*down.x(),0);
  auto badge=[&](float depth,float radius,unsigned color){
   shell(shoulder,outward*depth+down*.006f,{radius,.006f,radius},color,.57f,2,
         QQuaternion::rotationTo({0,1,0},outward));
  };
  badge(.092f,.053f,seal);badge(.096f,.046f,metal);badge(.099f,.039f,dark);
  for(int k=-1;k<=1;++k){
   const V p=outward*.105f+down*(.005f+.01f*std::abs(k))+V(0,0,.014f*k);
   strut(shoulder,p-down*.012f,p+down*.012f,.004f,k==0?brass:trim);
  }
  segment(shoulder,elbow,.19f,.29f,.094f,seal);
  segment(shoulder,elbow,.36f,.43f,.077f,metal);
  segment(shoulder,elbow,.69f,.97f,.071f,dark);
  shell(elbow,{},{.067f,.067f,.074f},seal);
  segment(elbow,wrist,.03f,.93f,.068f,trim,.69f);
  segment(elbow,wrist,.56f,.76f,.07f,primary);
  segment(elbow,wrist,.8f,1.06f,.064f,dark);
  segment(elbow,wrist,.86f,.96f,.068f,metal);
  segment(wrist,hand,-.13f,.96f,.053f,seal);
  shell(hand,{0,.017f,0},{.049f,.059f,.061f},dark,.76f);
  for(int f=0;f<4;++f){
   const float z=.043f-f*.028f;
   const float len=f==3?.055f:f==1?.082f:.071f;
   const int knuckle=25+side*15+f*3;
   // Glove segments are authored in bind space around the finger joints.
   const V a=bind(hand)+V(0,-.009f,z),b=a+V(.027f*sign,-len*.65f,0);
   const V c=b+V(-.007f*sign,-len*.34f,.004f),d=c+V(-.026f*sign,-.012f,.002f);
   auto finger=[&](int j,V from,V to){strut(j,from-bind(j),to-bind(j),.014f,seal);};
   finger(knuckle,a,b);finger(knuckle+1,b,c);finger(knuckle+2,c,d);
   shell(knuckle,b-bind(knuckle),{.016f,.016f,.014f},dark,.8f,0);
  }
  strut(hand,{0,.044f,.038f},{-.026f*sign,-.006f,.08f},.023f,dark);
  strut(hand,{-.026f*sign,-.006f,.08f},{-.036f*sign,-.051f,.072f},.018f,seal);
  // Padded thigh, double knee guard, articulated gaiter and tread.
  segment(thigh,knee,-.14f,1.04f,.094f*wide,dark,.8f);
  segment(thigh,knee,.14f,.68f,.097f*wide,primary,.65f);
  segment(thigh,knee,.24f,.32f,.098f*wide,seal);
  plate(thigh,{.083f*x,-.201f,.005f},{.031f,.062f,.063f},dark);
  plate(thigh,{.103f*x,-.184f,.005f},{.019f,.025f,.064f},metal);
  shell(knee,{0,0,.012f},{.079f*wide,.089f,.089f},seal);
  shell(knee,{0,.003f,.076f},{.073f*wide,.074f,.041f},trim,.65f);
  plate(knee,{0,.005f,.112f},{.037f,.014f,.006f},dark);
  segment(knee,ankle,.11f,.92f,.078f*wide,primary,.78f);
  segment(knee,ankle,.30f,.38f,.079f*wide,trim);
  segment(knee,ankle,.69f,1.15f,.076f*wide,seal);
  for(int k=0;k<4;++k)segment(knee,ankle,.69f+k*.055f,.735f+k*.055f,.078f*wide,k==0?metal:dark);
  const float boot=std::min(1.f,bind(thigh).y()/.918f);
  shell(foot,{0,0,.047f*boot},{.083f*wide,.087f,.148f*boot},dark,.5f);
  plate(foot,{0,0,.151f*boot},{.079f*wide,.053f,.048f*boot},seal);
  plate(foot,{0,.024f-bind(thigh).y()*.12f,.047f*boot},{.085f*wide,.024f,.154f*boot},seal);
  for(int i=0;i<7;++i)plate(foot,{0,.036f-bind(thigh).y()*.12f,(-.078f+.041f*i)*boot},{.086f*wide,.012f,.012f},dark);
 }

}
}

bool Scene::build(Recipe input){
 using namespace mtbx::character;
 if(!input.validate())return false;
 outfit.clear();
 const double h=input.height;
 const auto& m=input.model;
 const double hip=input.studio()?.115+.048*m.body(character::Body::Hips):.14*input.build;
 const double reach=input.studio()?.255+.07*style::amount(input.appearance,"reach"):.29;
 const bool human=input.studio()&&input.appearance.value("human").toBool(true);
 const double width=human?.238:.28;
 const auto result=mtbx::procgen::generate_humanoid_rig({h,h*width*input.build,h*hip,h*reach,h*input.legs});
 if(!result.status||result.rig.joints.size()!=52)return false;
 *this=Scene{};
 recipe=input;scale=float(h/1.8);
 for(const auto& j:result.rig.joints)joints.push_back({QString::fromStdString(j.name),j.parent,vec(j.bind_position)});
 const mtbx::procgen::Terrain ground{2,2,16,192,{0,0,0,0},{}};
 LocomotionSettings settings{};
 settings.gait=input.gait==1?Gait::Walk:input.gait==2?Gait::Run:Gait::Idle;
 settings.start_x=settings.start_z=4;
 settings.playback_rate=input.speed;
 settings.contact.sole_clearance=0;
 if(input.studio()){
  const style::Build cut(m,input.appearance);
  const float shoulder=joints[10].bind.x()/scale;
  const float extent=std::max(cut.chest,cut.waist)+.84f*cut.arm;
  // At mid-chest, the relaxed arm already slopes out nine degrees.
  const float angle=std::atan2(extent-shoulder,.155f)*180.f/std::numbers::pi_v<float>;
  armClearance=std::clamp(angle-9.f,0.f,30.f);
  settings.arm_clearance_degrees=armClearance;
 }
 constexpr std::array<GaitSegment,7> journey{{
  {Gait::Idle,2},{Gait::Walk,2},{Gait::Walk,2},{Gait::Run,2},
  {Gait::Run,4},{Gait::Walk,2},{Gait::Idle,2}
 }};
 LocomotionTrack track{};
 if(input.gait==3)track.segments=journey;
 poses.resize(input.frames+1);
 for(int i=0;i<=input.frames;++i){
  LocomotionFrame frame;
  if(!sample_locomotion(result.rig,ground,settings,track,double(i)/fps,frame))return false;
  for(size_t j=0;j<joints.size();++j){
   const auto& t=frame.pose.world[j];
   const auto& q=t.rotation;
   poses[i][j]={vec({t.position.x-4,t.position.y,t.position.z-4}),
                QQuaternion(float(q.w),float(q.x),float(q.y),float(q.z)).normalized()};
  }
 }
 if(input.studio()){
  fit_character(*this);
  // Keep Studio's vertex colors and two-joint weights independent of
  // the explorer's optional textured face and eyelid morph target.
  constexpr auto id=std::size_t(Finish::Studio);
  for(auto& v:vertices){
   v.material=float(id);
   v.roughness=surfaces[id].roughness;
  }
  return !vertices.empty()&&!indices.empty();
 }
 fit_suit(*this);
 return !recipe.portrait||fit_portrait(*this);
}

float Scene::blink(int frame)const{
 // Scrubbing, preview and export sample the same five-frame blink.
 const int phase=frame%187;
 const int distance=std::min(std::abs(phase-36),std::abs(phase-99));
 return distance==0?1.f:distance==1?.58f:distance==2?.14f:0.f;
}

QMatrix4x4 Scene::camera(int frame,V& eye)const{
 // Azimuth, distance, camera height, focus height, field of view and lead.
 static constexpr float paths[4][2][6]={
  {{-114,7.4f,.58f,1.26f,31,1.6f},{-96,5.3f,.92f,1.07f,31,.94f}},
  {{-48,1.48f,1.39f,1.55f,35,.105f},{-14,1.24f,1.6f,1.65f,34,.066f}},
  {{-87,3.95f,.58f,1.04f,39,.52f},{-36,4.4f,.77f,1.06f,37,.34f}},
  {{-50,3.71f,1.09f,1.05f,42,.32f},{-118,7.9f,.55f,1.42f,32,1.8f}}
 };
 const auto& shot=*std::find_if(recipe.cuts.begin(),recipe.cuts.end(),[frame](auto c){return frame<c.start+c.count;});
 const float u=float(frame-shot.start)/(shot.count-1);
 static constexpr float closeup[2][6]={
  {-33,1.15f,1.64f,1.636f,34,.047f},{-7,.79f,1.73f,1.694f,33,.058f}
 };
 const auto& path=recipe.portrait&&shot.move==1?closeup:paths[shot.move];
 auto blend=[&](int i){return std::lerp(path[0][i],path[1][i],u*u*u*(10+u*(-15+6*u)));};
 const float a=blend(0)*std::numbers::pi_v<float>/180;
 V travel(0,0,poses[frame][0].position.z());
 if(recipe.portrait&&shot.move==1)
  travel.setY(.8f*(poses[frame][5].position.y()-1.72f*scale));
 eye=travel+V(std::sin(a)*blend(1),blend(2),std::cos(a)*blend(1))*scale;
 QMatrix4x4 vp;
 vp.perspective(blend(4),16.f/9,.025f,100);
 vp.lookAt(eye,travel+V(0,blend(3),blend(5))*scale,{0,1,0});
 return vp;
}
}
