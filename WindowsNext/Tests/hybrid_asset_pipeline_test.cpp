#include "../Source/Core/hybrid_asset_pipeline.hpp"
#include <chrono>
#include <thread>
#include <stdexcept>
int main(){
 using namespace mtb;
 sim_make::HybridProjectSession project;
 sim_make::ProjectSetup setup;setup.project_name="Asset pipeline test";
 setup.engine=sim_make::EngineId::Fighting;
 if(!project.create(setup))return 1;
 hybrid::AssetImportPipeline<int> pipeline;
 sim_make::AssetRecord hero{41,sim_make::EngineId::Fighting,sim_make::AssetKind::Character,
  "Hero","Assets/Characters/hero.fbx","",sim_make::AssetState::Pending};
 if(!pipeline.start(project,hero,[]{return hybrid::DecodedAsset<int>{42,"sha256:hero"};}))return 2;
 if(!pipeline.busy()||project.assets().count(setup.engine)!=1)return 3;
 if(pipeline.start(project,{42,sim_make::EngineId::Platformer,sim_make::AssetKind::Character,
    "Wrong engine","Assets/wrong.fbx","",sim_make::AssetState::Pending},[]{return hybrid::DecodedAsset<int>{0,""};}))return 4;
 hybrid::AssetImportCompletion<int> result;
 auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 while(std::chrono::steady_clock::now()<deadline&&!pipeline.poll(result))
  std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(result.id!=41||result.state!=sim_make::AssetState::Imported||!result.image||
    *result.image!=42||result.content_hash!="sha256:hero"||
    project.assets().find(41)->state!=sim_make::AssetState::Imported)return 5;

 sim_make::AssetRecord broken{43,sim_make::EngineId::Fighting,sim_make::AssetKind::Audio,
  "Broken audio","Assets/Audio/broken.wav","",sim_make::AssetState::Pending};
 if(!pipeline.start(project,broken,[]()->hybrid::DecodedAsset<int>{throw std::runtime_error("decode failed");}))return 6;
 deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 while(std::chrono::steady_clock::now()<deadline&&!pipeline.poll(result))
  std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(result.id!=43||result.state!=sim_make::AssetState::Failed||
    project.assets().find(43)->state!=sim_make::AssetState::Failed)return 7;

 sim_make::AssetRecord duplicate=hero;
 if(pipeline.start(project,duplicate,[]{return hybrid::DecodedAsset<int>{1,""};}))return 8;
 if(project.assets().count(setup.engine)!=2)return 9;
 return 0;
}
