#include "../Source/Editor/character_runtime.hpp"
#include <QApplication>
#include <QDir>
#include <QComboBox>
#include <QSlider>
#include <QTimer>
#include <iostream>

#include "mtbx/character/two_bone_ik.hpp"
#include <QFile>
#include <cstring>

namespace {
using namespace mtb::editor;
namespace rt=mtbx::character;
using Scene=CharacterSession::Scene;
using Vec=LiveMesh::Vec;

// The fixture has a reversed palette, nonidentity inverse binds, interleaved
// normalized weights, and a mesh node preceding the root of its skeleton.
bool reader_checks(const std::shared_ptr<GlbMesh>& mesh){
 QFile file(MTB_SAMPLE_PATH);
 if(!file.open(QIODevice::ReadOnly))return false;
 const auto source=file.readAll();
 std::uint32_t json=0;
 std::memcpy(&json,source.constData()+12,4);
 const auto binary=qsizetype(28+json);
 const auto first=binary+22*64;
 if(first+20>source.size())return false;
 const auto refuses=[](QByteArray bytes,qsizetype at,QByteArray replacement){
  bytes.replace(at,replacement.size(),replacement);
  GlbMesh bad;
  return !read_glb_mesh(bytes,bad)&&bad.empty();
 };
 if(!refuses(source,first+12,QByteArray(1,char(255)))||
    !refuses(source,first+16,QByteArray(4,0))||
    !refuses(source,binary,QByteArray(64,0))||
    !refuses(source,binary,QByteArray::fromHex("0000c07f")))return false;
 const auto cycle=source.indexOf("\"children\":[1]");
 if(cycle<0||!refuses(source,cycle+12,"0"))return false;
 if(mesh->skin.size()!=mesh->positions.size()||mesh->primitives!=6)return false;
 if(std::abs(mesh->min.y())>1.e-5||std::abs(mesh->max.y()-1.8)>1.e-5)return false;
 CharacterSession session;
 LiveMesh surface;
 if(!session.configure({}))return false;
 auto unrigged=std::make_shared<GlbMesh>();
 if(!read_glb_mesh(make_box_glb(),*unrigged)||!surface.bind(unrigged,session))return false;
 std::vector<Vec> points;
 if(!surface.deform(session.pose(),points)||points.size()!=8)return false;
 auto unknown=std::make_shared<GlbMesh>(*mesh);
 for(auto& node:unknown->nodes)node.name="unknown";
 if(surface.bind(unknown,session)||surface.source()||surface.deform(session.pose(),points))return false;
 // A second naming convention must produce the same binding. Strip the
 // authored weights as a separate test of automatic T-pose fitting.
 auto other=std::make_shared<GlbMesh>(*mesh);
 other->nodes[1].name="mixamorig:Hips";
 other->nodes[6].name="mixamorig:LeftArm";
 other->nodes[7].name="mixamorig:LeftForeArm";
 other->nodes[14].name="mixamorig:LeftUpLeg";
 other->nodes[15].name="mixamorig:LeftLeg";
 if(!surface.bind(other,session)||!surface.deform(session.pose(),points))return false;
 auto alternate=points;
 if(!surface.bind(mesh,session)||!surface.deform(session.pose(),points))return false;
 for(std::size_t i=0;i<points.size();++i)
  if(rt::ik_length(rt::ik_sub(points[i],alternate[i]))>1.e-6)return false;
 auto automatic=std::make_shared<GlbMesh>(*mesh);
 automatic->skin.clear();
 LiveMesh fitted;
 if(!fitted.bind(automatic,session)||!fitted.deform(session.pose(),alternate))return false;
 const auto idle=alternate;
 auto flex=session.pose();
 flex.world[15].position.x+=.3;
 if(!fitted.deform(flex,alternate))return false;
 bool bent=false,stationary=false;
 for(std::size_t i=0;i<alternate.size();++i){
  const double move=alternate[i].x-idle[i].x;
  bent|=move>.15;
  stationary|=move==0;
 }
 if(!bent||!stationary)return false;
 // Moving only one parent must produce a proportional displacement, not
 // a rigid jump to the dominant joint.
 auto pose=session.pose();
 for(std::size_t i=0;i<mesh->skin.size();++i){
  const auto& skin=mesh->skin[i];
  if(skin.weights[0]<.1f||skin.weights[0]>.9f)continue;
  const double initial=points[i].x;
  pose.world[skin.nodes[0]].position.x+=.5;
  return surface.deform(pose,points)&&std::abs(points[i].x-initial-.5*skin.weights[0])<1.e-6;
 }
 return false;
}

bool height_sweep(const std::shared_ptr<GlbMesh>& mesh){
 std::vector<Vec> points;
 std::array<std::vector<std::size_t>,2> palms;
 std::array<std::size_t,2> soles{mesh->positions.size(),mesh->positions.size()};
 for(std::size_t i=0;i<mesh->positions.size();++i){
  const auto& p=mesh->positions[i];
  if(std::abs(std::abs(p.x())-.88)<1.e-6)palms[p.x()>0?1:0].push_back(i);
  if(std::abs(p.y())<1.e-6&&std::abs(p.z()-.049)<1.e-6)soles[p.x()>0?1:0]=i;
 }
 for(auto i:soles)if(i==mesh->positions.size())return false;
 for(int mm=1200;mm<=3200;++mm){
  const double h=mm*.001;
  mtb::character::CharacterModel model;
  CharacterSession session;
  LiveMesh surface;
  const auto frame=[&]{return surface.deform(session.pose(),points)&&points.size()==mesh->positions.size();};
  if(!model.set_body(mtb::character::Body::Height,h)||!session.configure(model)||
     !surface.bind(mesh,session)||!frame())return false;
  double bottom=1.e9,top=-1.e9;
  for(auto p:points){bottom=std::min(bottom,p.y);top=std::max(top,p.y);}
  if(std::abs(session.body().height-h)>1.e-7||std::abs(top-bottom-h)>1.e-4){
   std::cerr<<"Incorrect standing span "<<top-bottom<<" at "<<h<<'\n';return false;
  }
  const auto start=points.front();
  if(!session.step({})||!frame()||session.body().support!=2||
     std::abs(points.front().x-start.x-session.body().feet.x)>1.e-6)return false;
  if(!session.step({0,1,true,true})||session.body().support||!frame())return false;
  if(!session.step({0,0,false,false,true})||!session.ragdoll()||!frame())return false;
  for(auto scene:{Scene::Uphill,Scene::Rolling}){
   if(!session.reset(scene)||!session.seek(189)||!frame())return false;
   int contacts=0;
   for(std::size_t side=0;side<2;++side){
    const auto& foot=session.animation().feet[side];
    if(!foot.planted)continue;
    ++contacts;
    const auto gap=rt::ik_dot(rt::ik_sub(points[soles[side]],foot.sole),foot.ground.normal);
    if(std::abs(gap)>1.e-5){std::cerr<<"Sole gap "<<gap<<" at "<<h<<'\n';return false;}
   }
   if(!contacts)return false;
  }
  if(!session.reset(Scene::Climb)||!session.seek(62)||!frame())return false;
  for(std::size_t side=0;side<2;++side){
   if(session.climb().hands[side]!=rt::Support::Ledge||palms[side].size()!=12)return false;
   Vec center{};
   for(auto i:palms[side])center=rt::ik_add_scaled(center,points[i],1./12);
   const auto target=session.pose().world[9+4*side].position;
   if(rt::ik_length(rt::ik_sub(center,target))>1.e-5)return false;
  }
 }
 std::cout<<"Imported mesh passed all 2001 heights from 1.200 to 3.200 m\n";
 return true;
}
}

int main(int argc,char** argv){
 QApplication app(argc,argv);
 mtb::editor::CharacterRuntime preview;
 preview.resize(840,640);preview.show();
 auto mesh=std::make_shared<mtb::editor::GlbMesh>();
 QString error;
 if(!mtb::editor::read_glb_mesh_file(MTB_SAMPLE_PATH,*mesh,&error)||mesh->skin.empty()){
  std::cerr<<error.toStdString();return 10;
 }
 if(!reader_checks(mesh)){std::cerr<<"GLB reader or skin blend failed\n";return 11;}
 if(!height_sweep(mesh)){std::cerr<<"Imported height sweep failed\n";return 12;}
 preview.set_mesh(mesh,"Trail");
 for(double h:{1.2,1.7,2.,2.4,3.2}){
  mtb::character::CharacterModel m;
  if(!m.set_body(mtb::character::Body::Height,h))return 4;
  // Exercise the whole clip between the frames sampled by the GUI checks.
  using Session=mtb::editor::CharacterSession;
  using Scene=Session::Scene;
  Session session;
  if(session.step({})||!session.configure(m))return 5;
  mtb::editor::LiveMesh surface;
  if(!surface.bind(mesh,session))return 13;
  std::vector<Vec> points;
  const auto deform=[&]{return surface.deform(session.pose(),points);};
  bool wall=false;
  for(int tick=0;tick<250;++tick){
   if(!session.step({0,1,true})||!deform())return 6;
   wall|=session.contacts().wall;
  }
  if(!wall||session.body().feet.z>4.6*session.scale())return 7;
  if(!session.reset(Scene::Live))return 14;
  for(int tick=0;tick<540;++tick){
   Session::Input input;
   input.impact=tick==0;
   input.recover=session.state()==rt::RagdollState::Resting;
   if(!session.step(input)||!deform())return 15;
   if(!session.ragdoll())break;
  }
  if(session.ragdoll()||!session.body().support||session.body().height!=h)return 16;
  for(auto scene:{Scene::Rolling,Scene::Uphill,Scene::Level,Scene::Climb}){
   if(!session.reset(scene))return 8;
   for(int tick=1;tick<=session.duration();++tick){
    if(!session.step({})||session.tick()!=tick||!deform()){
     std::cerr<<h<<" m, scene "<<int(scene)<<", frame "<<tick<<'\n';
     return 9;
    }
   }
  }
  preview.configure(m);app.processEvents();
  QString report;
  if(!preview.self_test(report)){std::cerr<<h<<" m\n"<<report.toStdString();return 1;}
 }
 if(argc>1){
  const QDir out(QString::fromLocal8Bit(argv[1]));
  auto* scene=preview.findChildren<QComboBox*>().first();
  auto* seek=preview.findChild<QSlider*>();
  for(int i=0;i<5;++i){
   scene->setCurrentIndex(i);
   if(i)seek->setValue(i==4?62:189);
   preview.grab().save(out.filePath(QString("scene%1.png").arg(i)));
  }
 }
 auto* scene=preview.findChildren<QComboBox*>().first();
 scene->setCurrentIndex(2);
 QTimer::singleShot(200,&preview,[&]{
  auto* seek=preview.findChild<QSlider*>();
  if(seek->value()==0){app.exit(2);return;}
  preview.hide();const int stopped=seek->value();
  QTimer::singleShot(80,&preview,[&,stopped,seek]{app.exit(seek->value()==stopped?0:3);});
 });
 app.setQuitOnLastWindowClosed(false);
 return app.exec();
}
