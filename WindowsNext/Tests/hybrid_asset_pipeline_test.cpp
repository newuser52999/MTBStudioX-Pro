#include "../Source/Core/hybrid_engine.hpp"
#include <chrono>
#include <thread>
#include <stdexcept>
#include <sstream>
int main(){
 using namespace mtb;
 hybrid::HybridEngine host;
 sim_make::ProjectSetup setup;setup.project_name="Asset pipeline test";
 setup.engine=sim_make::EngineId::Fighting;
 if(!host.create_project(setup))return 1;
 auto& project=host.project();
 auto& pipeline=host.asset_imports();
 sim_make::AssetRecord hero{41,sim_make::EngineId::Fighting,sim_make::AssetKind::Character,
  "Hero","Assets/Characters/hero.fbx","",sim_make::AssetState::Pending};
 if(!pipeline.start(project,hero,[]{return hybrid::DecodedAsset<std::vector<std::uint8_t>>{{1,2,3,4},"sha256:hero"};}))return 2;
 if(!pipeline.busy()||project.assets().count(setup.engine)!=1)return 3;
 hybrid::AssetImportCompletion<std::vector<std::uint8_t>> result;
 auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 while(std::chrono::steady_clock::now()<deadline&&!pipeline.poll(result))
  std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(result.id!=41||result.state!=sim_make::AssetState::Imported||!result.image||
    *result.image!=std::vector<std::uint8_t>({1,2,3,4})||result.content_hash!="sha256:hero"||
    project.assets().find(41)->state!=sim_make::AssetState::Imported)return 5;
 if(pipeline.start(project,{42,sim_make::EngineId::Platformer,sim_make::AssetKind::Character,
    "Wrong engine","Assets/wrong.fbx","",sim_make::AssetState::Pending},[]{return hybrid::DecodedAsset<std::vector<std::uint8_t>>{{0},""};}))return 10;
 if(project.assets().count(sim_make::EngineId::Platformer)!=0)return 11;

 sim_make::AssetRecord broken{43,sim_make::EngineId::Fighting,sim_make::AssetKind::Audio,
  "Broken audio","Assets/Audio/broken.wav","",sim_make::AssetState::Pending};
 if(!pipeline.start(project,broken,[]()->hybrid::DecodedAsset<std::vector<std::uint8_t>>{throw std::runtime_error("decode failed");}))return 6;
 deadline=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 while(std::chrono::steady_clock::now()<deadline&&!pipeline.poll(result))
  std::this_thread::sleep_for(std::chrono::milliseconds(1));
 if(result.id!=43||result.state!=sim_make::AssetState::Failed||
    project.assets().find(43)->state!=sim_make::AssetState::Failed)return 7;

 sim_make::AssetRecord duplicate=hero;
 if(pipeline.start(project,duplicate,[]{return hybrid::DecodedAsset<std::vector<std::uint8_t>>{{9},""};}))return 8;
 if(project.assets().count(setup.engine)!=2)return 9;
 std::array<float,8> dialogue{{1,1,.75f,.75f,.5f,.5f,.25f,.25f}};
 if(!project.assets().add({44,setup.engine,sim_make::AssetKind::Audio,"Voice line","Audio/voice.wav","sha256:voice",sim_make::AssetState::Imported}))return 12;
 if(!host.bind_voice_line(44,{dialogue.data(),4,48000,2},.5f))return 13;
 auto voice=host.play_voice_line();
 if(!voice.valid()||host.audio_mixer().active_voices()!=1)return 14;
 std::array<float,8> mixed{};
 if(!host.mix_audio(mixed.data(),4,48000,2)||mixed[0]<.49f||mixed[0]>.51f)return 15;
 if(host.audio_mixer().active_voices()!=0)return 16;
 std::stringstream saved;
 if(!host.save_project(saved))return 10;
 hybrid::HybridEngine restored;
 if(!restored.load_project(saved)||!restored.project().open()||
    restored.project().assets().count(setup.engine)!=3||
    restored.project().assets().find(41)->state!=sim_make::AssetState::Imported||
    restored.project().assets().find(43)->state!=sim_make::AssetState::Failed||
    !restored.project().assets().find(44))return 11;
 return 0;
}
