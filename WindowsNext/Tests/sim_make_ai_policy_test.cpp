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

 std::filesystem::remove_all(root,ec);
 return 0;
}
