#include "../Source/Editor/character_runtime.hpp"
#include <QApplication>
#include <QDir>
#include <QComboBox>
#include <QSlider>
#include <QTimer>
#include <iostream>

#include "mtbx/character/two_bone_ik.hpp"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "../Source/Editor/glb_surface.hpp"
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
 if(mesh->skin.size()!=mesh->positions.size()||mesh->primitives!=8)return false;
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

bool asset_checks(const std::shared_ptr<GlbMesh>& mesh){
 if(mesh->textures.size()!=3||mesh->uv.size()!=mesh->positions.size()||
    mesh->clips.size()!=2||mesh->morphs.size()!=2||mesh->clips[0].name!="Wave"||
    mesh->clips[1].name!="Scan"||mesh->clips[0].duration!=3)return false;
 if(mesh->parts.size()!=8||mesh->parts[6].alpha!=GlbAlpha::Blend||!mesh->parts[6].two_sided||
    mesh->parts[6].maps[0]!=2||mesh->parts[1].maps[1]!=1||mesh->parts[1].maps[3]!=1||
    mesh->parts[2].roughness!=.28f||mesh->parts[2].metallic!=.48f||mesh->parts[4].emission[1]!=.51f)return false;
 const auto& texture=mesh->textures.front();
 if(texture.image.width()!=128||texture.sample(.5,.5)!=qRgb(27,44,70))return false;
 auto repeated=texture;repeated.wrap_s=10497;
 if(repeated.sample(-.5,.5)!=texture.sample(.5,.5))return false;
 repeated.wrap_s=33648;
 if(repeated.sample(1.25,.5)!=texture.sample(.75,.5))return false;

 // Times are in seconds. A two-second cubic segment must scale the tangent.
 GlbChannel cubic{0,1,GlbPath::Weights,GlbInterpolation::Cubic,{0,2},{0,0,1,0,1,0}};
 if(std::abs(cubic.sample(1)[0]-.75)>1.e-6)return false;
 GlbChannel antipodal{0,4,GlbPath::Rotation,GlbInterpolation::Linear,{0,2},{0,0,0,1,0,0,0,-1}};
 if(std::abs(antipodal.sample(1)[3])<.999f)return false;
 const auto& wave=mesh->clips[0].channels;
 const auto& scan=mesh->clips[1].channels;
 if(std::abs(wave.back().sample(1.25)[1]-.6)>1.e-6||scan.back().sample(.999)[1]!=.4f||
    scan.back().sample(1)[1]!=1.f||scan.back().sample(10)[1]!=0)return false;

 CharacterSession session;
 LiveMesh surface;
 if(!session.configure({})||!surface.bind(mesh,session))return false;
 LiveMesh::Frame frame;
 LiveMesh::Playback playback{1,1,{}};
 if(!surface.evaluate(session,playback,frame)||std::abs(frame.pose.world[5].scale.x-1.1)>1.e-5||
    std::abs(frame.pose.world[5].position.y-session.pose().world[5].position.y-.03*session.scale())>1.e-5)return false;
 std::vector<Vec> baseline,full,half;
 auto& weights=frame.weights;
 weights={0,0};
 if(!surface.deform(frame.pose,baseline,weights))return false;
 weights={1,1};
 if(!surface.deform(frame.pose,full,weights))return false;
 weights={.5f,.5f};
 if(!surface.deform(frame.pose,half,weights))return false;
 bool changed=false;
 for(std::size_t i=0;i<baseline.size();++i){
  const auto movement=rt::ik_sub(full[i],baseline[i]);
  changed|=rt::ik_length(movement)>.04;
  const auto expected=rt::ik_add_scaled(baseline[i],movement,.5);
  if(rt::ik_length(rt::ik_sub(half[i],expected))>1.e-6)return false;
 }
 if(!changed)return false;
 // Reject malformed channels, image data, UV accessor shape and target size.
 QFile file(MTB_SAMPLE_PATH);
 if(!file.open(QIODevice::ReadOnly))return false;
 const auto bytes=file.readAll();
 for(const auto& [from,to]:std::initializer_list<std::pair<QByteArray,QByteArray>>{
      {"BLEND","OTHER"},{"\"metallicFactor\":1","\"metallicFactor\":2"},{"CUBICSPLINE","BAD_SPLINES"},{"image/png","image/bad"},
      {"\"type\":\"VEC2\"","\"type\":\"VEC3\""},{"\x89PNG","xPNG"}}){
  if(!bytes.contains(from)||from.size()!=to.size())return false;
  auto bad=bytes;bad.replace(from,to);
  GlbMesh rejected;
  if(read_glb_mesh(bad,rejected)||!rejected.empty())return false;
 }
 const auto u32=[](const char* p){std::uint32_t x;std::memcpy(&x,p,4);return x;};
 const auto size=u32(bytes.constData()+12);
 const auto json=QJsonDocument::fromJson(bytes.mid(20,size)).object();
 const auto accessors=json.value("accessors").toArray();
 const auto offset=[&](int view){
  return qsizetype(28+size)+json.value("bufferViews").toArray()[view].toObject().value("byteOffset").toInt();
 };
 const auto rejects=[&](qsizetype start,int length){
  auto bad=bytes;
  bad.replace(start,length,QByteArray(length,0));
  GlbMesh rejected;
  return !read_glb_mesh(bad,rejected)&&rejected.empty();
 };
 const auto sampler=json.value("animations").toArray()[0].toObject().value("samplers").toArray()[0].toObject();
 const auto input=accessors[sampler.value("input").toInt()].toObject();
 if(!rejects(offset(input.value("bufferView").toInt()),8))return false; // duplicate times
 bool sparse=false;
 for(const auto a:accessors){
  const auto target=a.toObject().value("sparse").toObject();
  if(target.isEmpty())continue;
  sparse=true;
  const auto indices=target.value("indices").toObject();
  if(!rejects(offset(indices.value("bufferView").toInt()),4))return false;
 }
 if(!sparse)return false;
 return true;
}

// Rasterize the posed jacket in a small side view. Read back the pixels so
// a missing UV binding cannot pass solely because the vertices moved.
bool textured(const GlbMesh& mesh,const std::vector<Vec>& points,double height){
 const auto project=[&](Vec p){
  return GlbSurface::Screen{32+48*(p.x+.35*p.z)/height,60-52*p.y/height,p.z};
 };
 GlbSurface surface({64,64});
 for(std::size_t i=0;i<mesh.triangles();++i){
  if(mesh.texture_ids[i]<0)continue;
  const auto p=[&](std::size_t k){return project(points[mesh.indices[3*i+k]]);};
  surface.triangle(mesh,i,p(0),p(1),p(2),1);
 }
 QImage image(64,64,QImage::Format_RGB32);
 image.fill(Qt::black);
 QPainter painter(&image);
 if(!surface.present(painter))return false;
 painter.end();
 bool dark=false,orange=false;
 for(int y=0;y<64;++y)for(int x=0;x<64;++x){
  const auto c=image.pixel(x,y);
  dark|=qBlue(c)>qRed(c)&&qBlue(c)>50;
  orange|=qRed(c)>225&&qBlue(c)<70;
 }
 return dark&&orange;
}

bool graphics_enabled(){
#ifdef Q_OS_WIN
 return true;
#else
 return QApplication::platformName()!="offscreen"||!qEnvironmentVariableIsEmpty("DISPLAY");
#endif
}

bool render_checks(CharacterGpu& gpu,const std::shared_ptr<GlbMesh>& mesh,const CharacterSession& session,
                   const std::vector<Vec>& points,int mm){
 CharacterGpu::View view{{128,144},session.pose().world[1].position,{0,0,1},{.28,.96,0},{-.96,.28,0},
                         65/session.scale(),-26,true,true};
 const auto frame=gpu.render(session,mesh,points,view);
 if(frame.isNull()){std::cerr<<"RHI frame unavailable on "<<gpu.backend().toStdString()<<" "<<gpu.adapter().toStdString()<<"\n";return false;}
 int solid=0,hair=0,shadow=0;
 const auto shade=[](QRgb c){return qAlpha(c)>0&&!qRed(c)&&!qBlue(c)&&!qGreen(c);};
 for(int y=0;y<frame.height();++y)for(int x=0;x<frame.width();++x){
  const auto c=frame.pixel(x,y);
  if(shade(c))++shadow;
  else if(qAlpha(c)==255)++solid;
  else if(qAlpha(c)>0&&qRed(c)>qBlue(c))++hair;
 }
 if(solid<900||shadow<10||hair<5){
  std::cerr<<mm<<" mm: body "<<solid<<" shadow "<<shadow<<" hair "<<hair<<'\n';return false;
 }
 if(mm!=1200&&mm!=1800&&mm!=3200)return true;
 std::cout<<mm<<" mm "<<gpu.backend().toStdString()<<" "<<gpu.adapter().toStdString()
          <<": body "<<solid<<" shadow "<<shadow<<" translucent "<<hair<<'\n';
 view.shadows=false;
 const auto flat=gpu.render(session,mesh,points,view);
 view.shadows=true;view.sun_degrees=136;
 const auto sunset=gpu.render(session,mesh,points,view);
 view.shadows=false;view.sun_degrees=-26;
 auto altered=std::make_shared<GlbMesh>(*mesh);
 altered->parts[2].metallic=1;altered->parts[2].roughness=.9f;
 const auto metal=gpu.render(session,altered,points,view);
 auto masked=std::make_shared<GlbMesh>(*mesh);
 masked->parts[6].alpha=GlbAlpha::Mask;
 const auto cut=gpu.render(session,masked,points,view);
 if(flat.isNull()||sunset.isNull()||metal.isNull()||cut.isNull())return false;
 int moved=0,relit=0,changed=0,holes=0,covered=0;
 for(int y=0;y<frame.height();++y)for(int x=0;x<frame.width();++x){
  const auto a=flat.pixel(x,y),b=cut.pixel(x,y),c=sunset.pixel(x,y);
  if(shade(a)||(qAlpha(b)>0&&qAlpha(b)<255))return false;
  moved+=shade(frame.pixel(x,y))!=shade(c);
  relit+=qAlpha(a)==255&&a!=c;
  changed+=a!=metal.pixel(x,y);
  if(qAlpha(a)>0&&qAlpha(a)<255){
   holes+=qAlpha(b)==0;covered+=qAlpha(b)==255;
  }
 }
 if(moved<10||relit<100||changed<30||!holes||!covered){
  std::cerr<<"Shadow/light/material/cutout "<<moved<<" "<<relit<<" "<<changed<<" "<<holes<<" "<<covered<<'\n';
  return false;
 }
 return true;
}

// Exercise the actual device buffers, including the normal pass's final
// vertex layout. Never accept a CPU fallback in a graphics-enabled run.
bool compute_checks(CharacterGpu* gpu,CharacterSession& session,LiveMesh& mesh,int mm,double& worst){
 SecondaryMotion motion;
 LiveMesh::Frame frame;
 const bool extended=mm==1200||mm==1800||mm==3200;
 if(!session.reset(Scene::Rolling)||!session.seek(185))return false;
 for(int i=0;i<=(extended?118:4);++i){
  if(i&&!session.step({}))return false;
  if(!mesh.evaluate(session,{0,1.25+double(i)/60,{}},frame)||!motion.update(session,mesh,frame))return false;
  bool hair=false,cloth=false,roots=false,seam=false;
  for(const auto& p:motion.particles()){
   const double d=rt::ik_length(rt::ik_sub(p.position,p.target))/session.scale();
   if(!std::isfinite(d)||d>.55)return false;
   if(!p.mobility){
    if(d>1.e-9)return false;
    roots|=p.kind==GlbMotion::Hair;seam|=p.kind==GlbMotion::Cloth;
   }else if(d>.001){
    hair|=p.kind==GlbMotion::Hair;cloth|=p.kind==GlbMotion::Cloth;
   }
  }
  if(!roots||!seam||(i==4&&(!hair||!cloth)))return false;
  if(i!=4&&!(extended&&(i==0||i==70||i==118)))continue;
  std::vector<Vec> expected,device;
  if(!mesh.deform(frame.pose,expected,frame.weights))return false;
  motion.apply(expected);
  if(!motion.update(session,mesh,frame))return false;
  for(const auto& p:motion.particles())
   if(rt::ik_length(rt::ik_sub(p.position,expected[p.vertex]))>1.e-10)return false;
  if(!gpu)continue;
  const CharacterGpu::View view{{128,144},session.pose().world[1].position,{0,0,1},{.28,.96,0},{-.96,.28,0},
                               65/session.scale(),-26,true,true};
  const auto image=gpu->render(session,{mesh,frame,motion},view,&device);
  if(image.isNull()||device.size()!=expected.size()){
   std::cerr<<"Missing compute output on "<<gpu->backend().toStdString()<<" "<<gpu->adapter().toStdString()<<"\n";
   return false;
  }
  for(std::size_t v=0;v<expected.size();++v){
   const double error=rt::ik_length(rt::ik_sub(device[v],expected[v]));
   if(!std::isfinite(error)||error>2.e-5){
    std::cerr<<"Vertex "<<v<<" CPU/compute difference "<<error<<" m\n";return false;
   }
   worst=std::max(worst,error);
  }
  if(extended){
   const auto reference=gpu->render(session,mesh.asset(),expected,view);
   if(reference.isNull())return false;
   int differences=0;
   for(int y=0;y<image.height();++y)for(int x=0;x<image.width();++x){
    const auto a=image.pixel(x,y),b=reference.pixel(x,y);
    differences+=std::abs(qRed(a)-qRed(b))+std::abs(qGreen(a)-qGreen(b))+std::abs(qBlue(a)-qBlue(b))>12;
   }
   if(differences>60){std::cerr<<"Device normal or shadow mismatch "<<differences<<" pixels\n";return false;}
  }
 }
 // Rewind and discontinuous seeks must not retain future momentum.
 if(!session.seek(3)||!mesh.evaluate(session,{},frame)||!motion.update(session,mesh,frame))return false;
 for(const auto& p:motion.particles())if(rt::ik_length(rt::ik_sub(p.position,p.target))>1.e-9)return false;
 return true;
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
 CharacterGpu gpu;
 double worst=0;
 const bool graphics=graphics_enabled();
 if(!graphics)std::cout<<"No display. Skipping QRhi pixel checks.\n";
 for(int mm=1200;mm<=3200;++mm){
  const double h=mm*.001;
  mtb::character::CharacterModel model;
  CharacterSession session;
  LiveMesh surface;
  LiveMesh::Playback playback;
  LiveMesh::Frame animated;
  const auto frame=[&]{
   return surface.evaluate(session,playback,animated)&&surface.deform(animated.pose,points,animated.weights)
     &&points.size()==mesh->positions.size();
  };
  if(!model.set_body(mtb::character::Body::Height,h)||!session.configure(model)||
     !surface.bind(mesh,session)||!frame())return false;
  double bottom=1.e9,top=-1.e9;
  for(auto p:points){bottom=std::min(bottom,p.y);top=std::max(top,p.y);}
  if(std::abs(session.body().height-h)>1.e-7||std::abs(top-bottom-h)>1.e-4){
   std::cerr<<"Incorrect standing span "<<top-bottom<<" at "<<h<<'\n';return false;
  }
  playback={0,1.25,{}};
  if(!frame()||rt::ik_length(rt::ik_sub(animated.pose.world[9].position,session.pose().world[9].position))<.15*h||
     std::abs(animated.weights[1]-.6)>.00001)return false;
  if(graphics&&!render_checks(gpu,mesh,session,points,mm))return false;
  if(!textured(*mesh,points,h))return false;
  const auto start=points.front();
  if(!session.step({})||!frame()||session.body().support!=2||
     std::abs(points.front().x-start.x-session.body().feet.x)>1.e-6)return false;
  if(!session.step({0,1,true,true})||session.body().support||!frame())return false;
  if(!session.step({0,0,false,false,true},&animated.pose)||!session.ragdoll()||!frame())return false;
  if(rt::ik_length(rt::ik_sub(animated.pose.world[9].position,session.pose().world[9].position))>1.e-8)return false;
  for(auto scene:{Scene::Uphill,Scene::Rolling}){
   playback.clip=scene==Scene::Uphill?1:0;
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
  if(!compute_checks(graphics?&gpu:nullptr,session,surface,mm,worst)){
   std::cerr<<"Compute or secondary motion failed at "<<mm<<" mm\n";return false;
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
 if(graphics)std::cout<<"Maximum device position error "<<worst<<" m\n";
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
 if(!asset_checks(mesh)){std::cerr<<"Embedded asset checks failed\n";return 17;}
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
  LiveMesh::Frame frame;
  SecondaryMotion motion;
  const auto deform=[&]{
   LiveMesh::Playback playback{session.scene()==Scene::Uphill?1:0,std::fmod(session.tick()/60.,3.),{}};
   if(!surface.evaluate(session,playback,frame)||!surface.deform(frame.pose,points,frame.weights)||
      !motion.update(session,surface,frame))return false;
   for(const auto& p:motion.particles()){
    if(!rt::finite_vec3(p.position))return false;
    if(!p.mobility&&rt::ik_length(rt::ik_sub(p.position,points[p.vertex]))>1.e-8)return false;
   }
   return true;
  };
  bool wall=false;
  for(int tick=0;tick<250;++tick){
   if(!session.step({0,1,true})||!deform())return 6;
   wall|=session.contacts().wall;
  }
  if(!wall||session.body().feet.z>4.6*session.scale())return 7;
  if(!session.reset(Scene::Live))return 14;
  if(!surface.evaluate(session,{0,1.25,{}},frame))return 18;
  for(int tick=0;tick<540;++tick){
   Session::Input input;
   input.impact=tick==0;
   input.recover=session.state()==rt::RagdollState::Resting;
   if(!session.step(input,&frame.pose)||!deform())return 15;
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
