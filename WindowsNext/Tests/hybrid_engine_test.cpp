#include "../Source/Core/hybrid_engine.hpp"
#include "../Source/Core/local_llm_provider.hpp"
int main(){
 using namespace mtb;
 hybrid::HybridEngine host;
 auto yes=[](){return true;};auto stop=[](){};
 for(auto b:{Backend::DirectX12,Backend::Vulkan,Backend::OpenGL})
  if(!host.services().graphics().add(b,yes,yes,stop))return 1;
 if(!host.services().rendering().add(Backend::MTBLSR,yes,yes,stop))return 2;
 for(auto b:{Backend::MTBX1,Backend::MTBX2,Backend::MTBX3,Backend::PhysX})
  if(!host.services().physics().add(b,yes,yes,stop))return 3;
 sim_make::ProjectSetup setup;setup.project_name="Hybrid Engine project";
 setup.engine=sim_make::EngineId::Platformer;setup.physics=stage::PhysicsProvider::MTBX;
 if(!host.create_project(setup)||!host.project().open())return 4;
 if(!host.select_specialist_engine(sim_make::EngineId::Fighting)||
    host.project().engines().selected()!=sim_make::EngineId::Fighting)return 5;
 settings::Preferences prefs;prefs.graphics=settings::Graphics::Vulkan;prefs.physics=settings::Physics::MTBX2;
 if(!host.configure(prefs)||!settings::valid(host.preferences()))return 6;
 if(host.start_graphics()!=Activation::Active)return 7;
 if(host.change_graphics(settings::Graphics::OpenGL)!=Activation::Active||
    host.services().graphics().current()!=Backend::OpenGL)return 18;
 if(host.change_graphics(settings::Graphics::Vulkan)!=Activation::Active||
    host.services().graphics().current()!=Backend::Vulkan)return 19;
 auto runtime_preferences=prefs;runtime_preferences.compute=settings::Compute::CPU;
 if(!host.update_preferences(runtime_preferences))return 20;
 if(host.start_renderer()!=Activation::Active)return 21;
 if(host.change_graphics(settings::Graphics::OpenGL)!=Activation::Busy||host.restart_graphics()!=Activation::Busy)return 22;
 if(host.start_physics()!=Activation::Active||!host.physics_running()||!host.running())return 8;
 if(host.change_physics(settings::Physics::MTBX3)!=Activation::Active||
    host.services().physics().current()!=Backend::MTBX3)return 23;
 if(host.change_physics(settings::Physics::PhysX)!=Activation::Active||
    host.services().physics().current()!=Backend::PhysX||
    host.project().setup().physics!=stage::PhysicsProvider::PhysX)return 24;
 if(host.change_physics(settings::Physics::MTBX2)!=Activation::Active||
    host.services().physics().current()!=Backend::MTBX2)return 25;
 if(host.start_graphics()!=Activation::Invalid||host.start_renderer()!=Activation::Invalid||
    host.start_physics()!=Activation::Invalid)return 9;
 if(!host.shutdown()||host.running()||host.physics_running())return 10;

 hybrid::HybridEngine provider_check;
 provider_check.services().physics().add(Backend::MTBX1,yes,yes,stop);
 sim_make::ProjectSetup mtbx_project;mtbx_project.project_name="MTBX project";
 mtbx_project.engine=sim_make::EngineId::Platformer;mtbx_project.physics=stage::PhysicsProvider::MTBX;
 if(!provider_check.create_project(mtbx_project))return 11;
 settings::Preferences physx_preference;physx_preference.physics=settings::Physics::PhysX;
 if(!provider_check.configure(physx_preference)||provider_check.start_physics()!=Activation::Active)return 12;
 if(!provider_check.shutdown())return 13;

 hybrid::HybridEngine graphics_rollback;
 graphics_rollback.services().graphics().add(Backend::DirectX12,yes,yes,stop);
 graphics_rollback.services().graphics().add(Backend::Vulkan,yes,[]{return false;},stop);
 sim_make::ProjectSetup graphics_project;graphics_project.project_name="Graphics rollback";
 if(!graphics_rollback.create_project(graphics_project)||
    graphics_rollback.start_graphics()!=Activation::Active)return 26;
 if(graphics_rollback.change_graphics(settings::Graphics::Vulkan)!=Activation::Failed||
    graphics_rollback.services().graphics().current()!=Backend::DirectX12||
    graphics_rollback.preferences().graphics!=settings::Graphics::DirectX12||
    !graphics_rollback.running())return 27;
 if(!graphics_rollback.shutdown())return 28;

 {
  int starts=0,stops=0;
  bool available=true,fail_stop=false;
  hybrid::HybridEngine recovery;
  if(recovery.restart_graphics()!=Activation::Invalid)return 46;
  if(!recovery.services().graphics().add(Backend::DirectX12,[&]{return available;},
     [&]{return ++starts!=2;},[&]{if(fail_stop)throw 1;++stops;}))return 47;
  if(!recovery.create_project(graphics_project)||recovery.start_graphics()!=Activation::Active)return 48;
  if(recovery.change_graphics(settings::Graphics::DirectX12)!=Activation::AlreadyActive||starts!=1||stops)return 49;
  if(recovery.restart_graphics()!=Activation::Failed||recovery.running()||starts!=2||stops!=1||
     recovery.services().graphics().current()!=Backend::Count)return 50;
  available=false;
  if(recovery.restart_graphics()!=Activation::Unavailable||starts!=2||stops!=1)return 51;
  available=true;
  if(recovery.restart_graphics()!=Activation::Active||!recovery.running()||starts!=3||stops!=1)return 52;
  fail_stop=true;
  if(recovery.restart_graphics()!=Activation::Failed||!recovery.running()||starts!=3||stops!=1)return 53;
  fail_stop=false;
  if(recovery.restart_graphics()!=Activation::Active||!recovery.running()||starts!=4||stops!=2)return 54;
  if(!recovery.project().open()||!recovery.shutdown()||stops!=3)return 55;
 }

 hybrid::HybridEngine physics_rollback;
 physics_rollback.services().physics().add(Backend::MTBX1,yes,yes,stop);
 physics_rollback.services().physics().add(Backend::MTBX2,yes,[]{return false;},stop);
 sim_make::ProjectSetup physics_project;physics_project.project_name="Physics rollback";
 if(!physics_rollback.create_project(physics_project)||
    physics_rollback.start_physics()!=Activation::Active)return 29;
 if(physics_rollback.change_physics(settings::Physics::MTBX2)!=Activation::Failed||
    physics_rollback.services().physics().current()!=Backend::MTBX1||
    physics_rollback.preferences().physics!=settings::Physics::MTBX1||
    !physics_rollback.physics_running())return 30;
 if(!physics_rollback.shutdown())return 31;

 hybrid::HybridEngine sim;
 sim.services().graphics().add(Backend::DirectX12,yes,yes,stop);
 sim.services().rendering().add(Backend::MTBLSR,yes,yes,stop);
 sim_make::ProjectSetup city;city.project_name="City";city.engine=sim_make::EngineId::TransportTycoon;
 city.physics=stage::PhysicsProvider::None;
 if(!sim.create_project(city)||sim.start_physics()!=Activation::Unavailable||
    sim.change_physics(settings::Physics::MTBX1)!=Activation::Unavailable)return 11;
 if(sim.start_graphics()!=Activation::Active||sim.start_renderer()!=Activation::Active)return 12;
 if(!sim.shutdown())return 13;
 settings::Preferences invalid;invalid.interval=99;
 if(sim.configure(invalid))return 17;

 // Local-first MTB AI policy gating inside HybridEngine.
 hybrid::HybridEngine ai_host;
 sim_make::ProjectSetup offline_proj;offline_proj.project_name="Offline AI";
 offline_proj.offline_first=true;offline_proj.online_enabled=false;
 if(!ai_host.create_project(offline_proj))return 32;
 if(ai_host.query_ai({"How do project backups recover?"}).ok)return 33;
 if(!ai_host.project().ai().configure(sim_make::AiProvider::Local,true,false))return 34;
 const auto ai_reply=ai_host.query_ai({"How do project backups recover?"});
 if(!ai_reply.ok||ai_reply.used_remote||!ai_reply.used_offline_fallback)return 35;
 if(ai_host.query_offline_knowledge("asset integrity","assets").empty())return 36;

 // Cross-studio episodic learning and offline reasoning via HybridEngine.
 if(!ai_host.record_ai_outcome({
     "ep:movie-sync",ai::StudioDomain::Movie,"Sync timeline subtitle and audio",
     "strategy:sample-accurate-timeline",ai::EpisodeOutcome::Succeeded,
     "Align audio and subtitle clips using MediaTimeline sample boundaries.",
     {"timeline","audio","subtitle","movie"},0.96,1,{} })||
    !ai_host.record_ai_outcome({
     "ep:game-fail",ai::StudioDomain::Game,"Skip physics bridge reset",
     "strategy:skip-physics-reset",ai::EpisodeOutcome::Failed,
     "Skipping physics bridge reset left stale fighter positions between rounds.",
     {"fighting","physics","stage","reset"},0.1,2,"strategy:checkpoint-reset"}))return 37;
 const auto reasoned=ai_host.reason_offline("fighting physics stage reset");
 if(!reasoned.ok||reasoned.target_studio!=ai::StudioDomain::Game||
    reasoned.warnings.empty()||reasoned.action_steps.empty())return 38;

 // Register a local loopback LLM backend on HybridEngine and run local inference offline.
 ai::LocalLlmConfig engine_llm_cfg;
 engine_llm_cfg.runtime=ai::LocalModelRuntimeKind::FastFlowLM;
 engine_llm_cfg.device_provider=ai::Provider::LocalCpu;
 engine_llm_cfg.base_url="http://localhost:52625";
 engine_llm_cfg.model_id="llama3.2:1b";
 engine_llm_cfg.enabled=true;
 auto durable=std::make_shared<ai::v2::EnhancedEpisodicMemoryStore>();
 ai::v2::AlgorithmLearningRecord sample;
 sample.id="game:physics";
 sample.studio=ai::v2::StudioDomain::Game;
 sample.algorithm_id="stage-physics";
 sample.why_explanation="Game-specific measured timestep.";
 sample.provenance="physics-fixture";
 sample.licence="MIT";
 if(!durable->record(sample))return 41;
 ai_host.ai_runtime().learning().attach(durable);
 std::string local_body;
 ai::LocalLlmProvider engine_llm(engine_llm_cfg,[&](const ai::LocalHttpRequest& r)->ai::LocalHttpResponse{
  local_body=r.body;
  if(r.url!="http://localhost:52625/v1/chat/completions")return {404,""};
  if(r.body.find("trial-formula")!=std::string::npos)
   return {200,R"({"choices":[{"message":{"content":"Use $dt / steps$ in this trial."}}]})"};
  return {200,"{\"choices\":[{\"message\":{\"content\":\"Local model grounded game stage guidance.\"}}]}"};
 });
 if(!ai_host.ai_runtime().register_provider(&engine_llm))return 39;
 const auto engine_llm_reply=ai_host.query_ai({"How do I keep stage physics deterministic?","game"});
 if(!engine_llm_reply.ok||engine_llm_reply.used_remote||engine_llm_reply.used_offline_fallback||
    engine_llm_reply.provider!=ai::Provider::LocalCpu||
    engine_llm_reply.provenance!="local-llm:fastflowlm/llama3.2:1b")return 40;
 const auto scoped=ai_host.query_ai({"stage physics"});
 if(!scoped.ok||scoped.local_evidence_ids.size()!=1||
    local_body.find("physics-fixture")==std::string::npos)return 42;
 ai::v2::research::ResearchQuarantine proposals;
 const sim_make::ResearchSource source{"https://example.org/timestep","1","Physics methods"};
 if(!ai_host.project().ai().set_research_enabled(true)||
    !ai_host.project().ai().record_source(source))return 43;
 const auto research=ai_host.query_local_research({"trial-formula stage physics"},source,
    "2026-12-24T00:00:00Z",proposals);
 if(research.captured_ids.size()!=1||local_body.find("physics-fixture")!=std::string::npos)return 44;
 const auto* proposal=proposals.find(research.captured_ids.front());
 if(!proposal||proposal->studio_scope!="Game"||proposal->body!="dt / steps"||
    proposal->state!=ai::v2::research::ReviewState::Captured)return 45;
 return 0;
}
