#include "../../Source/Core/local_ai_startup.hpp"
#include <chrono>
#include <iostream>

namespace ai = mtb::ai;
namespace v2 = ai::v2;
namespace fs = std::filesystem;
using namespace mtb::ai::startup;

#define CHECK(test) do { if (!(test)) { std::cerr << "Failed at line " << __LINE__ << ": " #test "\n"; return 1; } } while (false)

int main() {
    const auto dir = fs::temp_directory_path() /
        ("mtb-ai-startup-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(dir));
    struct Cleanup {
        fs::path dir;
        ~Cleanup(){ std::error_code ec; fs::remove_all(dir,ec); }
    } cleanup{dir};
    Preferences profile{true,"http://127.0.0.1:18080","mtb-test"};
    Preferences result = profile;
    CHECK(read_profile(dir,result)==ProfileStatus::Missing && !result.connect_on_start);
    CHECK(!save_profile({},profile));
    CHECK(save_profile(dir,profile));
    CHECK(read_profile(dir,result)==ProfileStatus::Loaded && result.connect_on_start);
    CHECK(result.endpoint==profile.endpoint && result.model==profile.model);
    result.connect_on_start=false;
    CHECK(save_profile(dir,result));
    CHECK(read_profile(dir,result)==ProfileStatus::Loaded && !result.connect_on_start);
    for(const auto* host:{"https://remote.test:8080","http://127.0.0.1:0","http://localhost:80/v1",
                          "http://key@localhost:80","http://localhost:80?key=x","http://10.1.2.3:80"}){
        auto invalid=profile;
        invalid.endpoint=host;
        CHECK(!save_profile(dir,invalid));
    }
    for(const auto& model:std::vector<std::string>{"","    ","bad\n1",std::string(129,'x'),"\xff"}){
        auto invalid=profile;
        invalid.model=model;
        CHECK(!save_profile(dir,invalid));
    }
    const auto cfg=dir/"connection.cfg";
    for(const auto& text:std::vector<std::string>{"MTBLOCALAI 1\n1\nhttp://localhost:80\nx\ntrailing",
             "MTBLOCALAI 1\n1\nhttp://example.org:80\nx\n","MTBLOCALAI 1\n1\n",std::string(2048,'x')}){
        std::ofstream(cfg,std::ios::binary)<<text;
        result=profile;
        CHECK(read_profile(dir,result)==ProfileStatus::Invalid && !result.connect_on_start);
    }

    // Version 1 never enables process creation, even with startup enabled.
    CHECK(save_profile(dir,profile));
    CHECK(read_profile(dir,result)==ProfileStatus::Loaded && !result.managed());
    auto managed=profile;
    managed.gguf=u8"C:\\Local AI\\Qwen \u03a9.GGUF";
    CHECK(save_profile(dir,managed));
    CHECK(read_profile(dir,result)==ProfileStatus::Loaded && result.managed());
    CHECK(result.gguf==managed.gguf && result.connect_on_start && result.model==managed.model);
    CHECK(result.config().runtime==ai::LocalModelRuntimeKind::LlamaCpp);
    for(const auto* name:{"..\\model.gguf","C:model.gguf","C:\\tool.exe","C:\\run.cmd:alt.gguf",
                          "\\\\share\\model.gguf","C:\\bad\" --host foo.gguf","C:\\evil\nfile.gguf"}){
        auto bad=managed;
        bad.gguf=name;
        CHECK(!save_profile(dir,bad));
    }
    for(const auto* address:{"http://localhost:8080","http://[::1]:8080","http://127.0.0.1:80"}){
        auto bad=managed;
        bad.endpoint=address;
        CHECK(!save_profile(dir,bad));
    }
    for(const auto* alias:{"--host","-a","two words","test\"","a/b"}){
        auto bad=managed;
        bad.model=alias;
        CHECK(!save_profile(dir,bad));
    }
    for(const auto* text:{"MTBLOCALAI 2\n1\nhttp://127.0.0.1:18080\ntest\n\n",
                          "MTBLOCALAI 1\n1\nhttp://127.0.0.1:18080\ntest\nC:\\a.gguf\n",
                          "MTBLOCALAI 2\n1\nhttp://127.0.0.1:18080\ntest\nC:\\a.gguf\n--extra\n"}){
        std::ofstream(cfg,std::ios::binary)<<text;
        result=managed;
        CHECK(read_profile(dir,result)==ProfileStatus::Invalid && !result.connect_on_start && !result.managed());
    }

    unsigned probes=0,requests=0;
    ai::LocalHttpExchangeFn transport=[&](const ai::LocalHttpRequest& req){
        if(req.method=="GET" && req.timeout_ms==2000 && req.url==profile.endpoint+"/v1/models"){
            ++probes;
            return ai::LocalHttpResponse{200,R"({"data":[{"id":"mtb-test"}]})"};
        }
        ++requests;
        if(req.method!="POST" || req.timeout_ms!=30000 || req.url!=profile.endpoint+"/v1/chat/completions" ||
           req.body.find("LANTERN-742")==std::string::npos ||
           req.body.find("texture too large")==std::string::npos)return ai::LocalHttpResponse{};
        return ai::LocalHttpResponse{200,R"({"choices":[{"message":{"content":"live transport fixture"}}]})"};
    };
    auto discovery=profile.config();
    discovery.model_id.clear();
    ai::LocalLlmProvider listing(discovery,transport);
    CHECK(listing.list_models().models==std::vector<std::string>{"mtb-test"});
    CHECK(!listing.ready() && listing.probe_models().status==ai::LocalModelProbeStatus::InvalidConfig);
    CHECK(probes==1 && !requests);
    discovery.base_url="http://remote.test:80";
    ai::LocalLlmProvider remote(discovery,transport);
    CHECK(remote.list_models().status==ai::LocalModelProbeStatus::InvalidConfig && probes==1);
    probes=0;
    Connection empty(profile,transport);
    empty.open(dir);
    CHECK(empty.status==ai::LocalModelProbeStatus::Ready && probes==1 && requests==0);
    CHECK(empty.references==StoreStatus::Missing && empty.lessons==StoreStatus::Missing);
    const auto refs=dir/"knowledge.mtbknowledge",lessons=dir/"learning.mtblearn";
    v2::EnhancedKnowledgeBase kb;
    CHECK(kb.upsert({"manual:zephyr","shared","Zephyr validation","Passphrase LANTERN-742",
                     {"zephyr"},"manual:test",true,98,1}));
    CHECK(kb.save_to_file(refs) && kb.save_to_file(refs));
    v2::EnhancedEpisodicMemoryStore memory;
    v2::AlgorithmLearningRecord record;
    record.id="failure:orion";
    record.studio=v2::StudioDomain::Game;
    record.algorithm_id="orion";
    record.outcome=v2::LearningOutcome::Failed;
    record.why_explanation="texture too large";
    record.provenance="manual:test";
    record.licence="MIT";
    CHECK(memory.record(record) && memory.save_to_file(lessons));
    std::ofstream(refs)<<"corrupt";
    Connection connected(profile,transport);
    connected.open(dir);
    CHECK(connected.references==StoreStatus::Recovered && connected.reference_count==1);
    CHECK(connected.lessons==StoreStatus::Loaded && connected.lesson_count==1);
    ai::LocalAiRuntime runtime;
    runtime.learning()=connected.learning;
    ai::AiTaskRequest question;
    question.prompt="Zephyr validation and Orion";
    const auto answer=connected.answer(runtime,question,ai::StudioDomain::Game);
    CHECK(answer.ok && !answer.used_remote && !answer.used_offline_fallback &&
          answer.local_evidence_ids.size()==2 && requests==1);
    CHECK(runtime.register_provider(&connected.provider));
    runtime.unregister_provider(&connected.provider);
    CHECK(runtime.execute(question).provider==ai::Provider::None && requests==1);

    auto unavailable=profile;
    unavailable.model="absent";
    Connection missing(unavailable,transport);
    missing.open(dir);
    CHECK(missing.status==ai::LocalModelProbeStatus::ModelUnavailable);
    runtime.learning()=missing.learning;
    const auto offline=missing.answer(runtime,question,ai::StudioDomain::Game);
    CHECK(offline.ok && offline.used_offline_fallback && offline.provenance=="manual:test");
    CHECK(offline.text.find("LANTERN-742")!=std::string::npos && requests==1);
    question.max_context_hits=0;
    CHECK(missing.answer(runtime,question,ai::StudioDomain::Game).local_evidence_ids.empty());

    std::ofstream(lessons)<<"bad record";
    Connection partial(profile,transport);
    partial.open(dir);
    CHECK(partial.lessons==StoreStatus::Invalid && !partial.lesson_count);
    CHECK(partial.references==StoreStatus::Recovered && partial.reference_count==1);
    CHECK(partial.learning.recall("Zephyr",ai::StudioDomain::Game,1).references.size()==1);
    CHECK(requests==1);
    return 0;
}
