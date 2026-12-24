#include "character_gpu.hpp"
#include <QApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <algorithm>
#include <iostream>
#include <numeric>

using namespace mtb::editor;
namespace {
bool measure(CharacterGpu& gpu,const std::shared_ptr<GlbMesh>& mesh,double height,
             bool compute,int warmup,int frames,QJsonArray& results){
 mtb::character::CharacterModel model;
 CharacterSession session;
 LiveMesh live;
 LiveMesh::Frame frame;
 SecondaryMotion motion;
 if(!model.set_body(mtb::character::Body::Height,height)||!session.configure(model)||
    !session.reset(CharacterSession::Scene::Rolling)||!session.seek(120)||!live.bind(mesh,session))return false;
 std::vector<double> samples;
 std::vector<LiveMesh::Vec> points;
 QElapsedTimer clock;
 for(int i=0;i<warmup+frames;++i){
  clock.start();
  if(!session.step({})||!live.evaluate(session,{0,session.tick()/60.,{}},frame)||
     !motion.update(session,live,frame))return false;
  CharacterGpu::View view{{1280,720},session.pose().world[1].position,{0,0,1},{.28,.96,0},{-.96,.28,0},
                           285/session.scale(),-38,true,true};
  QImage image;
  if(compute)image=gpu.render(session,{live,frame,motion},view);
  else{
   if(!live.deform(frame.pose,points,frame.weights))return false;
   motion.apply(points);
   image=gpu.render(session,mesh,points,view);
  }
  const double elapsed=double(clock.nsecsElapsed())/1.e6;
  if(image.isNull()||motion.particles().empty())return false;
  if(i==0||i==warmup+frames-1){
   int visible=0;
   for(int y=0;y<720;y+=8)for(int x=0;x<1280;x+=8)visible+=qAlpha(image.pixel(x,y))==255;
   if(visible<100)return false;
  }
  if(i>=warmup)samples.push_back(elapsed);
 }
 std::sort(samples.begin(),samples.end());
 const double mean=std::accumulate(samples.begin(),samples.end(),0.)/frames;
 const auto percentile=[&](int percent){return samples[std::size_t((frames*percent+99)/100-1)];};
 results.append(QJsonObject{{"height_m",height},{"deformation",compute?"compute":"cpu"},
    {"mean_ms",mean},{"median_ms",percentile(50)},{"p95_ms",percentile(95)},{"fps",1000/mean}});
 return true;
}
}

int main(int argc,char** argv){
 QApplication app(argc,argv);
 const auto args=app.arguments();
 auto mesh=std::make_shared<GlbMesh>();
 if(!read_glb_mesh_file(":/benchmark/Trail.glb",*mesh))return 1;
 CharacterGpu gpu;
 CharacterSession test;
 LiveMesh live;
 LiveMesh::Frame frame;
 SecondaryMotion motion;
 if(!test.configure({})||!live.bind(mesh,test)||!live.evaluate(test,{0,1.25,{}},frame)||
    !motion.update(test,live,frame)||
    gpu.render(test,{live,frame,motion},{{256,256},test.pose().world[1].position,
               {1,0,0},{0,1,0},{0,0,1},110}).isNull()){
  std::cerr<<"Compute pipeline unavailable. No benchmark recorded.\n";return 2;
 }
 std::cerr<<gpu.backend().toStdString()<<" / "<<gpu.adapter().toStdString()<<"\n";
 if(!gpu.hardware()&&!args.contains("--allow-software")){
  std::cerr<<"Physical GPU not verified. No benchmark recorded.\n";return 3;
 }
 const bool quick=args.contains("--quick");
 const int warmup=quick?8:60,frames=quick?32:240;
 QJsonArray samples;
 for(double h:{1.2,1.8,3.2})for(bool compute:{false,true})
  if(!measure(gpu,mesh,h,compute,warmup,frames,samples)){
   std::cerr<<"Invalid benchmark frame.\n";return 4;
  }
 const QJsonDocument report(QJsonObject{
  {"adapter",gpu.adapter()},{"backend",gpu.backend()},{"hardware_verified",gpu.hardware()},
  {"commit",MTB_BENCHMARK_COMMIT},{"resolution","1280x720"},{"shadow_map","1024x1024"},
  {"vertices",int(mesh->positions.size())},{"triangles",int(mesh->triangles())},
  {"timing","Wall clock per frame including physics, deformation, PBR and image readback, excluding widget display"},
  {"warmup_frames",warmup},{"measured_frames",frames},{"samples",samples}});
 const auto json=report.toJson();
 std::cout<<json.constData();
 const auto index=args.indexOf("--output");
 if(index>=0){
  QSaveFile file(args.value(index+1));
  if(!file.open(QIODevice::WriteOnly)||file.write(json)!=json.size()||!file.commit())return 5;
 }
 return 0;
}
