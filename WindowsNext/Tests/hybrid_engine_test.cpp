#include "../Source/Core/hybrid_engine.hpp"
#include "../Source/Core/local_llm_provider.hpp"
#include "../Source/Core/intelligence/experiment_aaa_quality_rubric.hpp"
#include <utility>
#include <vector>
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
 if(host.change_graphics(settings::Graphics::OpenGL)!=Activation::Busy)return 22;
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
 std::string captured_engine_body;
 ai::LocalLlmProvider engine_llm(engine_llm_cfg,[&](const ai::LocalHttpRequest& r)->ai::LocalHttpResponse{
  captured_engine_body=r.body;
  if(r.url!="http://localhost:52625/v1/chat/completions")return {404,""};
  return {200,"{\"choices\":[{\"message\":{\"content\":\"Local model grounded game stage guidance.\"}}]}"};
 });
 if(!ai_host.ai_runtime().register_provider(&engine_llm))return 39;
 const auto engine_llm_reply=ai_host.query_ai({"How do I keep stage physics deterministic?","game"});
 if(!engine_llm_reply.ok||engine_llm_reply.used_remote||engine_llm_reply.used_offline_fallback||
    engine_llm_reply.provider!=ai::Provider::LocalCpu||
    engine_llm_reply.provenance!="local-llm:fastflowlm/llama3.2:1b")return 40;
 const auto aaa_game_reply=ai_host.query_ai({"AAA readiness review for the game engine","game"});
 if(!aaa_game_reply.ok||captured_engine_body.find("game.frame_pacing")==std::string::npos||
    captured_engine_body.find("core.crash_recovery")==std::string::npos||
    captured_engine_body.find("audio.clipping_noise")!=std::string::npos||
    captured_engine_body.find("model-generated identifiers or claims are not evidence")==std::string::npos||
    captured_engine_body.find("Without a trusted artifact verifier")==std::string::npos)return 44;
 const auto aaa_inferred_reply=ai_host.query_ai({"Is the game engine AAA-ready?",""});
 if(!aaa_inferred_reply.ok||captured_engine_body.find("game.frame_pacing")==std::string::npos||
    captured_engine_body.find("audio.clipping_noise")!=std::string::npos)return 48;
 const auto aaa_multidomain_reply=ai_host.query_ai({"AAA readiness of video and music","shared"});
 if(!aaa_multidomain_reply.ok||captured_engine_body.find("video.frame_integrity")==std::string::npos||
    captured_engine_body.find("audio.clipping_noise")==std::string::npos||
    captured_engine_body.find("game.frame_pacing")!=std::string::npos)return 49;
 const auto aaa_all_reply=ai_host.query_ai({"AAA readiness review for all engines","shared"});
 if(!aaa_all_reply.ok||captured_engine_body.find("anime.motion_continuity")==std::string::npos||
    captured_engine_body.find("audio.clipping_noise")==std::string::npos||
    captured_engine_body.find("video.frame_integrity")==std::string::npos||
    captured_engine_body.find("export.package_reopen")==std::string::npos)return 45;

 const auto release_review=ai_host.query_ai({"Is the whole build ready for release?","shared"});
 if(!release_review.ok||captured_engine_body.find("export.package_reopen")==std::string::npos||
    captured_engine_body.find("physics.determinism_stability")==std::string::npos||
    captured_engine_body.find("ai.knowledge_provenance")==std::string::npos)return 64;
 const auto mtbx_review=ai_host.query_ai({"Production-ready?","MTBX"});
 if(!mtbx_review.ok||captured_engine_body.find("physics.determinism_stability")==std::string::npos||
    captured_engine_body.find("audio.clipping_noise")!=std::string::npos)return 65;
 // Restore the all-domain prompt capture for the later assertions.
 if(!ai_host.query_ai({"AAA readiness review for all engines","shared"}).ok)return 66;

 // AAA quality understanding: the Hybrid Engine must not label a domain release-ready
 // until every SharedCore + selected Game gate has target/build-matched evidence.
 using namespace ai::v2::quality;
 AaaProfile aaa_profile{"game-aaa", "AMD-890M-32GB-Windows-DX12",
                        "hybrid-test-build", {EngineDomain::Game}};
 std::vector<GateAssessment> aaa_assessments;
 for(const auto& spec:kRequirements) {
  if(spec.domain!=EngineDomain::SharedCore&&spec.domain!=EngineDomain::Game)continue;
  std::vector<EvidenceRecord> evidence;
  const auto make_evidence=[&](EvidenceKind kind) {
   evidence.push_back({kind,std::string("hybrid-engine-test:")+spec.key,
                       aaa_profile.target_id,aaa_profile.build_revision});
  };
  if(spec.evidence_policy==EvidencePolicy::ProvenanceAudit) {
   make_evidence(EvidenceKind::ProvenanceAudit);
  } else {
   make_evidence(EvidenceKind::AutomatedTest);
   if(spec.evidence_policy==EvidencePolicy::AutomatedAndVisualReview)
    make_evidence(EvidenceKind::VisualReview);
   else if(spec.evidence_policy==EvidencePolicy::AutomatedAndAudioReview)
    make_evidence(EvidenceKind::AudioReview);
   else if(spec.evidence_policy==EvidencePolicy::AutomatedAndVisualAudioReview) {
    make_evidence(EvidenceKind::VisualReview);
    make_evidence(EvidenceKind::AudioReview);
   }
  }
  aaa_assessments.push_back({spec.id,GateOutcome::Pass,std::move(evidence),
                             "HybridEngine focused evidence fixture."});
 }
 // Test-only verifier represents a trusted fixture registry, not real build artifacts.
 const EvidenceVerifier aaa_fixture=[](const AaaProfile& p,const RequirementSpec& spec,
                                        const GateAssessment& a){
  return a.requirement==spec.id&&std::all_of(a.evidence.begin(),a.evidence.end(),
   [&](const EvidenceRecord& e){
    return e.reference==std::string("hybrid-engine-test:")+spec.key&&
           e.target_id==p.target_id&&e.build_revision==p.build_revision;
   });
 };
 const auto evaluate_fixture=[&](const AaaProfile& p,const std::vector<GateAssessment>& a){
  return evaluate_aaa_readiness(p,a,aaa_fixture);
 };
 // Exercise the actual binding adapter using an independent synthetic snapshot.
 const auto trusted_aaa_snapshot=aaa_assessments;
 const auto bound_aaa=make_bound_evidence_verifier(
  [&](const AaaProfile&,const RequirementSpec& spec,ResolvedGateAssessment& resolved){
   for(const auto& a:trusted_aaa_snapshot)if(a.requirement==spec.id){
    resolved={aaa_profile.profile_id,aaa_profile.target_id,aaa_profile.build_revision,a,aaa_profile.required_domains};
    return true;
   }
   return false;
  });
 if(evaluate_aaa_readiness(aaa_profile,aaa_assessments,bound_aaa).readiness!=Readiness::ReadyForRelease)return 54;
 auto replay=aaa_profile;replay.profile_id="other-profile";
 if(evaluate_aaa_readiness(replay,aaa_assessments,bound_aaa).readiness!=Readiness::InvalidEvidence)return 55;
 auto relabel=aaa_assessments;relabel.front().evidence.front().kind=EvidenceKind::MeasuredBenchmark;
 if(evaluate_aaa_readiness(aaa_profile,relabel,bound_aaa).readiness!=Readiness::InvalidEvidence)return 56;
 auto altered_outcome=aaa_assessments;altered_outcome.front().outcome=GateOutcome::Fail;
 if(evaluate_aaa_readiness(aaa_profile,altered_outcome,bound_aaa).readiness!=Readiness::InvalidEvidence)return 57;
 auto narrowed=aaa_profile;narrowed.required_domains={EngineDomain::SharedCore};
 std::vector<GateAssessment> core_claims;
 for(const auto& a:aaa_assessments)
  if(find_requirement(a.requirement)->domain==EngineDomain::SharedCore)core_claims.push_back(a);
 const auto narrowed_result=evaluate_aaa_readiness(narrowed,core_claims,bound_aaa);
 if(narrowed_result.readiness!=Readiness::InvalidEvidence||narrowed_result.passed_gates!=0)return 58;
 auto equivalent_scope=aaa_profile;
 equivalent_scope.required_domains={EngineDomain::SharedCore,EngineDomain::Game,EngineDomain::Game};
 if(evaluate_aaa_readiness(equivalent_scope,aaa_assessments,bound_aaa).readiness!=Readiness::ReadyForRelease)return 59;
 if(captured_engine_body.find("full domain scope")==std::string::npos||
    captured_engine_body.find("attestation proves origin")==std::string::npos)return 60;
 auto weaker_spec=kRequirements[0];weaker_spec.acceptance="Any test is enough";
 if(bound_aaa(aaa_profile,weaker_spec,aaa_assessments.front()))return 61;
 const auto direct_throw=make_bound_evidence_verifier(
  [](const AaaProfile&,const RequirementSpec&,ResolvedGateAssessment&)->bool{throw 1;});
 if(direct_throw(aaa_profile,kRequirements[0],aaa_assessments.front()))return 62;
 if(captured_engine_body.find("without substituting weaker criteria")==std::string::npos)return 63;
 auto oversized_evidence=aaa_assessments;
 oversized_evidence.front().evidence.resize(kMaxGateEvidenceRecords+1, oversized_evidence.front().evidence.front());
 unsigned oversized_calls=0;
 const auto oversized_result=evaluate_aaa_readiness(aaa_profile,oversized_evidence,
  [&](const AaaProfile&,const RequirementSpec& spec,const GateAssessment&){
   if(spec.id==oversized_evidence.front().requirement)++oversized_calls;
   return true;
  });
 if(oversized_result.readiness!=Readiness::InvalidEvidence||
    oversized_result.invalid_evidence_gates!=1||oversized_calls!=0)return 67;
 const auto no_verifier=evaluate_aaa_readiness(aaa_profile,aaa_assessments);
 if(no_verifier.readiness!=Readiness::Incomplete||no_verifier.passed_gates!=0||
    no_verifier.incomplete_gates!=no_verifier.required_gates)return 52;
 auto forged=aaa_assessments;
 forged.front().evidence.front().reference="model-invented-reference";
 const auto forged_result=evaluate_fixture(aaa_profile,forged);
 if(forged_result.readiness!=Readiness::InvalidEvidence||
    forged_result.invalid_evidence_gates!=1||forged_result.results.front().evidence_sufficient)return 53;
 const auto aaa_ready=evaluate_fixture(aaa_profile,aaa_assessments);
 if(aaa_ready.readiness!=Readiness::ReadyForRelease||
    aaa_ready.required_gates!=aaa_ready.passed_gates)return 41;
 auto aaa_incomplete=aaa_assessments;
 aaa_incomplete.pop_back();
 if(evaluate_fixture(aaa_profile,aaa_incomplete).readiness!=Readiness::Incomplete)return 42;
 auto aaa_wrong_build=aaa_assessments;
 aaa_wrong_build.front().evidence.front().build_revision="stale-build";
 if(evaluate_fixture(aaa_profile,aaa_wrong_build).readiness!=Readiness::InvalidEvidence)return 43;
 auto aaa_blank_reference=aaa_assessments;
 aaa_blank_reference.front().evidence.front().reference=" \t\r\n";
 if(evaluate_fixture(aaa_profile,aaa_blank_reference).readiness!=Readiness::InvalidEvidence)return 46;
 auto aaa_blank_profile=aaa_profile;
 aaa_blank_profile.build_revision=" \t";
 if(evaluate_fixture(aaa_blank_profile,aaa_assessments).readiness!=Readiness::InvalidProfile)return 47;
 auto aaa_duplicate=aaa_assessments;
 aaa_duplicate.push_back(aaa_duplicate.front());
 const auto duplicate_result=evaluate_fixture(aaa_profile,aaa_duplicate);
 if(duplicate_result.readiness!=Readiness::InvalidEvidence||
    duplicate_result.invalid_evidence_gates!=1||
    duplicate_result.passed_gates+1!=duplicate_result.required_gates||
    duplicate_result.results.front().outcome!=GateOutcome::Inconclusive)return 50;
 auto aaa_bad_outcome=aaa_assessments;
 aaa_bad_outcome.front().outcome=static_cast<GateOutcome>(255);
 const auto bad_outcome_result=evaluate_fixture(aaa_profile,aaa_bad_outcome);
 if(bad_outcome_result.readiness!=Readiness::InvalidEvidence||
    bad_outcome_result.invalid_evidence_gates!=1||
    bad_outcome_result.passed_gates+1!=bad_outcome_result.required_gates)return 51;
 return 0;
}
