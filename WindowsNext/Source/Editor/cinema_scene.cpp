#include "cinema_scene.hpp"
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
         {"speed",speed},{"shots",shots}};
}
Recipe Recipe::from(const character::CharacterModel& model,const QJsonObject& o){
 Recipe r;
 r.model=model;
 r.name=QString::fromStdWString(model.name());
 r.height=model.body(character::Body::Height);
 r.build=.85+.35*model.body(character::Body::Shoulders);
 r.legs=.46+.08*model.body(character::Body::Legs);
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
constexpr unsigned seal=0x172031,dark=0x303e4b,metal=0x87929a,glass=0x071427;
void fit_suit(Scene& scene){
 constexpr unsigned colors[][3]={{0xff5624,0xffe7bc,0x70faff},{0xe2eee9,0xe9501d,0x82ffff},{0x09999d,0xffb338,0xf0ffff}};
 const auto& [primary,trim,light]=colors[scene.recipe.palette];
 const float s=scene.scale;
 auto bind=[&](int j){return scene.joints[j].bind/s;};
 const float wide=bind(10).x()/.252f,hip=bind(18).x();
 // Superellipsoids in bind space. A single pole at either end avoids
 // degenerate caps. Transform analytic normals by the inverse scale.
 auto shell=[&](int joint,V offset,V size,unsigned color,float power=.65f,int detail=1,QQuaternion rotation={}){
  const int rings=10*detail,sides=16*detail;
  const auto base=quint32(scene.vertices.size());
  auto point=[&](V v){
   auto raised=[&](float e){
    auto f=[e](float x){return std::abs(x)<1e-6f?0.f:std::copysign(std::pow(std::abs(x),e),x);};
    return V(f(v.x()),f(v.y()),f(v.z()));
   };
   const V pos=bind(joint)+offset+rotation.rotatedVector(raised(power)*size);
   const V norm=rotation.rotatedVector(raised(2-power)/size).normalized();
   scene.vertices.push_back({pos*s,norm,linear(color),float(joint),float(color==glass),float(color==light)});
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
  shell(a,delta*((start+end)*.5f),{radius,delta.length()*(end-start)*.5f,radius},color,power,1,rot);
 };
 shell(1,{0,.015f,0},{hip+.084f,.148f,.145f},dark);
 segment(1,2,.07f,.98f,.155f*wide,seal);
 shell(1,{0,.114f,0},{hip+.086f,.047f,.16f},seal,.4f);
 shell(1,{0,.114f,.16f},{.072f,.033f,.017f},metal,.35f);
 shell(3,{0,-.116f,0},{.222f*wide,.205f,.158f},primary,.63f,2);
 shell(3,{0,.012f,0},{.222f*wide,.078f,.161f},trim);
 shell(3,{0,-.123f,.156f},{.11f,.085f,.034f},seal,.33f);
 shell(3,{0,-.108f,.19f},{.078f,.018f,.006f},light,.35f);
 for(float x:{-.052f,0.f,.052f})shell(3,{x,-.158f,.19f},{.017f,.01f,.007f},trim,.4f);
 shell(3,{0,-.07f,-.178f},{.192f*wide,.293f,.106f},dark,.38f);
 shell(3,{0,-.06f,-.26f},{.163f*wide,.25f,.055f},trim,.4f);
 for(float y:{-.22f,-.17f,-.12f})shell(3,{0,y,-.315f},{.113f*wide,.013f,.006f},seal,.4f);
 shell(4,{0,-.025f,0},{.192f,.072f,.187f},seal,.52f);
 shell(4,{0,-.017f,0},{.201f,.029f,.195f},metal,.52f);
 shell(5,{},{.228f,.224f,.217f},trim,.86f,3);
 shell(5,{0,0,.095f},{.226f,.171f,.155f},seal,.77f,3);
 shell(5,{0,0,.11f},{.216f,.153f,.158f},glass,.8f,3);
 for(int side:{0,1}){
  const float sign=side?1.f:-1.f;
  shell(5,{sign*.22f,0,-.016f},{.02f,.102f,.102f},dark,.85f);
  shell(5,{sign*.24f,0,-.016f},{.02f,.082f,.082f},primary,.85f);
  shell(5,{sign*.257f,0,-.016f},{.02f,.044f,.044f},trim,.85f);
  const int shoulder=6+side*4,elbow=shoulder+1,wrist=elbow+1,hand=wrist+1;
  const int thigh=14+side*4,knee=thigh+1,ankle=knee+1,foot=ankle+1;
  shell(shoulder,{},{.111f,.115f,.12f},dark);
  segment(shoulder,elbow,-.1f,.92f,.096f,primary);
  segment(shoulder,elbow,.17f,.35f,.099f,trim);
  shell(elbow,{},{.08f,.083f,.08f},seal);
  segment(elbow,wrist,.08f,1,.084f,primary);
  segment(elbow,wrist,.68f,.92f,.087f,metal);
  segment(wrist,hand,-.26f,.53f,.073f,seal);
  segment(wrist,hand,.32f,1.46f,.078f,dark,.8f);
  shell(hand,{0,.009f,.067f},{.043f,.056f,.04f},seal);
  segment(thigh,knee,-.14f,1.04f,.105f*wide,primary);
  segment(thigh,knee,.66f,.78f,.107f*wide,dark);
  shell(knee,{0,0,.012f},{.098f*wide,.098f,.107f},seal);
  shell(knee,{0,0,.084f},{.085f*wide,.081f,.046f},dark);
  segment(knee,ankle,.11f,.92f,.094f*wide,primary);
  segment(knee,ankle,.32f,.44f,.097f*wide,trim);
  segment(knee,ankle,.7f,1.16f,.098f*wide,seal);
  const float boot=std::min(1.f,bind(thigh).y()/.918f);
  shell(foot,{0,0,.045f*boot},{.099f*wide,.092f,.162f*boot},dark,.5f);
  shell(foot,{0,.021f-bind(thigh).y()*.12f,.045f*boot},{.102f*wide,.021f,.168f*boot},seal,.33f);
 }
}
}

bool Scene::build(Recipe input){
 using namespace mtbx::character;
 if(!input.validate())return false;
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
 if(input.studio())fit_character(*this);else fit_suit(*this);
 return true;
}

QMatrix4x4 Scene::camera(int frame,V& eye)const{
 // Azimuth, distance, camera height, focus height, field of view and lead.
 static constexpr float paths[4][2][6]={
  {{-114,7.4f,.58f,1.26f,31,1.6f},{-96,5.3f,.92f,1.07f,31,.94f}},
  {{-44,1.92f,1.33f,1.54f,37,.16f},{-14,1.58f,1.59f,1.63f,37,.02f}},
  {{-87,3.95f,.58f,1.04f,39,.52f},{-36,4.4f,.77f,1.06f,37,.34f}},
  {{-50,3.71f,1.09f,1.05f,42,.32f},{-118,7.9f,.55f,1.42f,32,1.8f}}
 };
 const auto& shot=*std::find_if(recipe.cuts.begin(),recipe.cuts.end(),[frame](auto c){return frame<c.start+c.count;});
 const float u=float(frame-shot.start)/(shot.count-1);
 const auto& path=paths[shot.move];
 auto blend=[&](int i){return std::lerp(path[0][i],path[1][i],u*u*u*(10+u*(-15+6*u)));};
 const float a=blend(0)*std::numbers::pi_v<float>/180;
 const V travel(0,0,poses[frame][0].position.z());
 eye=travel+V(std::sin(a)*blend(1),blend(2),std::cos(a)*blend(1))*scale;
 QMatrix4x4 vp;
 vp.perspective(blend(4),16.f/9,.025f,100);
 vp.lookAt(eye,travel+V(0,blend(3),blend(5))*scale,{0,1,0});
 return vp;
}
}
