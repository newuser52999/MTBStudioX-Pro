#include "../Source/Core/sim_make_ai_policy.hpp"
#include "../Source/Core/local_ai_runtime.hpp"
#include <filesystem>
#include <fstream>
#include <string>

namespace {
class FakeAiProvider final : public mtb::ai::AiInferenceProvider {
 mtb::ai::Provider id_;
 bool ready_;
 bool supports_;
 bool succeeds_;
public:
 unsigned calls=0;
 std::string reply;
 FakeAiProvider(mtb::ai::Provider id,bool ready=true,bool supports=true,bool succeeds=true,
                std::string text="ok")
  : id_(id),ready_(ready),supports_(supports),succeeds_(succeeds),reply(std::move(text)) {}
 mtb::ai::Provider id()const override{return id_;}
 bool ready()const override{return ready_;}
 bool supports_task(const std::string&)const override{return supports_;}
 bool execute(const mtb::ai::AiTaskRequest&,const std::vector<mtb::ai::LocalKnowledgeMatch>& hits,
              std::string& response_text,std::string& provenance_out)override {
  ++calls;
  if(!succeeds_)return false;
  response_text=reply+" (hits="+std::to_string(hits.size())+")";
  provenance_out="fake-provider";
  return true;
 }
};
}

int main(){
 using namespace mtb::sim_make;
 AiPolicy policy;
 if(policy.enabled()||policy.research_enabled()||policy.provider()!=AiProvider::None)return 1;
 if(policy.set_research_enabled(true)||policy.record_source({"https://example.test/a","1","ref"}))return 2;
 if(policy.configure(AiProvider::Remote,true,false)||!policy.configure(AiProvider::Local,true,false))return 3;
 if(!policy.set_research_enabled(true)||!policy.record_source({"https://example.test/a","v1","Docs"}))return 4;
 if(policy.record_source({"https://example.test/a","v1","Docs"})||policy.sources().size()!=1)return 5;
 if(!policy.configure(AiProvider::None,false,false)||policy.research_enabled()||!policy.sources().empty())return 6;
 if(!policy.configure(AiProvider::Remote,true,true)||!policy.enabled()||!policy.online_enabled())return 7;

 // LocalKnowledgeBase search, atomic persistence, backup fallback, and corruption rejection.
 const auto root=std::filesystem::temp_directory_path()/"mtbstudiox_local_ai_test";
 std::error_code ec;
 std::filesystem::remove_all(root,ec);
 const auto kb_file=root/"local_knowledge.mtbai";
 mtb::ai::LocalKnowledgeBase kb;
 kb.seed_defaults();
 if(kb.size()<3)return 8;
 if(!kb.upsert({"custom:shader","rendering","D3D12 Compute Resize",
                "Compile resize_rgba.hlsl with cs_5_1 and verify root signature bounds.",
                {"d3d12","shader","resize"},"local-notes",true,0}))return 9;
 const auto hits=kb.search("backup recovery autosave","persistence",3,true);
 if(hits.empty()||hits[0].entry.id!="builtin:project-backup-recovery")return 10;
 if(!kb.save_to_file(kb_file)||!kb.save_to_file(kb_file))return 11;
 mtb::ai::LocalKnowledgeBase reloaded;
 if(!reloaded.load_from_file(kb_file)||!reloaded.find("custom:shader"))return 12;
 // Tamper primary file and verify strict load rejects it while backup recovery succeeds.
 {std::ofstream tamper(kb_file,std::ios::binary|std::ios::trunc);tamper<<"MTBLOCALAI 1 0000000000000000\n0\n";}
 mtb::ai::LocalKnowledgeBase strict_check;
 if(strict_check.load_from_file(kb_file))return 13;
 if(!strict_check.load_from_file_with_backup(kb_file)||!strict_check.find("custom:shader"))return 14;

 // LocalAiRuntime: local-first routing, immediate fallback across degraded local providers,
 // remote consent enforcement, learning feedback, and deterministic offline fallback.
 mtb::ai::LocalAiRuntime runtime;
 FakeAiProvider npu_fail(mtb::ai::Provider::LocalNpu,true,true,false,"npu");
 FakeAiProvider gpu_ok(mtb::ai::Provider::LocalGpu,true,true,true,"gpu-answer");
 FakeAiProvider cpu_ok(mtb::ai::Provider::LocalCpu,true,true,true,"cpu-answer");
 FakeAiProvider remote_ok(mtb::ai::Provider::Claude,true,true,true,"remote-answer");
 if(!runtime.register_provider(&npu_fail)||runtime.register_provider(&npu_fail))return 15;
 if(!runtime.register_provider(&gpu_ok)||!runtime.register_provider(&cpu_ok)||
    !runtime.register_provider(&remote_ok))return 16;

 mtb::ai::AiTaskRequest req;
 req.prompt="How does backup recovery work?";
 req.domain="persistence";
 req.allow_remote=true;
 req.learn_on_success=true;
 req.learn_entry_id="learned:backup-tip";
 // NPU fails once and falls back immediately to GPU without calling remote Claude.
 const auto first=runtime.execute(req,true);
 if(!first.ok||first.provider!=mtb::ai::Provider::LocalGpu||first.used_remote||
    npu_fail.calls!=1||gpu_ok.calls!=1||remote_ok.calls!=0||
    !runtime.knowledge().find("learned:backup-tip"))return 17;

 // Offline fallback when no local or approved remote provider can run.
 runtime.clear_providers();
 runtime.register_provider(&remote_ok);
 // Remote is registered, but policy is offline_first with online=false -> must use deterministic offline fallback.
 const auto offline=runtime.execute(req,false);
 if(!offline.ok||!offline.used_offline_fallback||offline.used_remote||
    remote_ok.calls!=0||offline.text.find("Offline MTB AI")==std::string::npos)return 18;

 // Explicit online + paid + external_data consent permits remote when no local provider is available.
 runtime.configure_policy(false,true,true,true);
 const auto remote_res=runtime.execute(req,false);
 if(!remote_res.ok||!remote_res.used_remote||remote_res.provider!=mtb::ai::Provider::Claude||
    remote_ok.calls!=1)return 19;

 // Intelligence Core: EpisodicMemoryStore persistence, pitfall avoidance, cross-studio transfer,
 // and learning promotion so MTB AI uses what it has learned across all five studios.
 const auto mem_file=root/"episodic_memory.mtbmem";
 mtb::ai::IntelligenceCore intel;
 // Record two repeated failures for a risky strategy and two successes for a safer strategy.
 if(!intel.learn_from_outcome({
     "ep:fail1",mtb::ai::StudioDomain::Asset3D,"Import oversized unvalidated mesh",
     "strategy:direct-mesh-load",mtb::ai::EpisodeOutcome::Failed,
     "Direct mesh import without budget check caused out-of-memory crash.",
     {"mesh","asset3d","memory","budget"},0.1,10,"strategy:staged-mesh-budget"})||
    !intel.learn_from_outcome({
     "ep:fail2",mtb::ai::StudioDomain::Game,"Import oversized unvalidated mesh in stage",
     "strategy:direct-mesh-load",mtb::ai::EpisodeOutcome::Failed,
     "Skipped LOD and budget check stalled Game runtime.",
     {"mesh","game","budget"},0.1,11,"strategy:staged-mesh-budget"}))return 20;
 if(!intel.learn_from_outcome({
     "ep:ok1",mtb::ai::StudioDomain::Asset3D,"Import mesh with memory budget",
     "strategy:staged-mesh-budget",mtb::ai::EpisodeOutcome::Succeeded,
     "Stage GLB with FNV-1a hash and enforce memory budget before Game handoff.",
     {"mesh","asset3d","budget","glb"},0.95,12,{}})||
    !intel.learn_from_outcome({
     "ep:ok2",mtb::ai::StudioDomain::Animation,"Bind staged character mesh to skeleton",
     "strategy:staged-mesh-budget",mtb::ai::EpisodeOutcome::Succeeded,
     "Verified staged character mesh bound cleanly to bone hierarchy.",
     {"mesh","animation","skeleton","budget"},0.92,13,{} }))return 21;
 // Repeatedly successful strategy should be promoted to verified LocalKnowledgeBase.
 if(!intel.knowledge().find("strategy:staged-mesh-budget"))return 22;

 // Add the failing strategy as an unverified knowledge entry too, to verify reasoning
 // demotes it and attaches explicit pitfall warnings.
 if(!intel.knowledge().upsert({
     "strategy:direct-mesh-load","game","Direct Mesh Load",
     "Load mesh directly into game scene without budget staging.",
     {"mesh","game"},"legacy-note",false,0}))return 23;

 const auto reasoning=intel.reason({"How should I import a character mesh with memory budget for Game?",
                                    mtb::ai::StudioDomain::Game,false,5,5});
 if(!reasoning.ok||reasoning.primary_entry_id=="strategy:direct-mesh-load"||
    reasoning.warnings.empty()||reasoning.action_steps.empty()||
    reasoning.reasoning_trace.empty()||reasoning.cross_studio_transfers.empty())return 24;

 // EpisodicMemoryStore atomic save + tamper rejection + .bak recovery.
 if(!intel.memory().save_to_file(mem_file)||!intel.memory().save_to_file(mem_file))return 25;
 {std::ofstream tamper_mem(mem_file,std::ios::binary|std::ios::trunc);tamper_mem<<"MTBAIMEM 1 0000000000000000\n0\n";}
 mtb::ai::EpisodicMemoryStore reloaded_mem;
 if(reloaded_mem.load_from_file(mem_file))return 26;
 if(!reloaded_mem.load_from_file_with_backup(mem_file)||reloaded_mem.size()!=4||
    !reloaded_mem.track_record("strategy:direct-mesh-load",mtb::ai::StudioDomain::Game).known_pitfall)return 27;

 // Verify all five studios have baseline offline guidance retrievable.
 for(auto studio:{mtb::ai::StudioDomain::Game,mtb::ai::StudioDomain::Asset3D,
                  mtb::ai::StudioDomain::Animation,mtb::ai::StudioDomain::Movie,
                  mtb::ai::StudioDomain::Simulation}){
  const auto res=intel.reason({"workflow runtime validation",studio,false,3,3});
  if(!res.ok)return 28;
 }

 std::filesystem::remove_all(root,ec);
 return 0;
}
