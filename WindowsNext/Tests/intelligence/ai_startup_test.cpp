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

    unsigned probes=0,requests=0;
    ai::LocalHttpExchangeFn transport=[&](const ai::LocalHttpRequest& req){
        if(req.method=="GET" && req.url==profile.endpoint+"/v1/models"){
            ++probes;
            return ai::LocalHttpResponse{200,R"({"data":[{"id":"mtb-test"}]})"};
        }
        ++requests;
        if(req.method!="POST" || req.url!=profile.endpoint+"/v1/chat/completions" ||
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
    // Use a fixture written after connection, just like an in-progress build.
    const auto index=dir/"build_lessons.tsv";
    const std::string header="MTBBUILD 1\n";
    const std::string row="build:0123456789abcdef\tmesh_compile_test\tlocal 1 -> 2\tC2220 mesh.cpp\t";
    const std::string broad="build:fedcba9876543210\tcompile\tlocal 1 -> 4\tC2220 mesh.cpp C3861 more.cpp\tBroad fix.\n";
    std::ofstream(index,std::ios::binary)<<header<<broad<<row<<"Check the index type.\n";
    question.prompt="Why did mesh_compile_test fail with C2220?";
    CHECK(missing.answer(runtime,question,ai::StudioDomain::Game).local_evidence_ids.empty());
    question.max_context_hits=1;
    const auto build=missing.answer(runtime,question,ai::StudioDomain::Game);
    CHECK(build.ok && build.used_offline_fallback && !build.used_remote);
    CHECK(build.local_evidence_ids==std::vector<std::string>{"build:0123456789abcdef"});
    CHECK(build.text.find("index type")!=std::string::npos);
    CHECK(missing.learning.build_match("C2220")->entry.id==build.local_evidence_ids.front());
    CHECK(missing.learning.build_match("C3861")->entry.id=="build:fedcba9876543210");
    auto offlineProfile=profile;
    offlineProfile.model="@offline";
    const auto previousProbes=probes;
    Connection noServer(offlineProfile,transport);
    noServer.open(dir);
    CHECK(noServer.status==ai::LocalModelProbeStatus::Disabled && !noServer.provider.ready());
    CHECK(noServer.answer(runtime,question,ai::StudioDomain::Game).text==build.text);
    CHECK(probes==previousProbes && requests==1);
    CHECK(!missing.learning.build_match("Draw a mesh with a character"));
    CHECK(!missing.learning.build_match("Why did my build fail?"));
    std::ofstream(index,std::ios::binary)<<header<<row<<"Recheck \"width\" after rebuild.\n";
    CHECK(missing.learning.build_match(question.prompt)->entry.content.find("Recheck")==0);
    bool delivered=false;
    Connection loopback(profile,[&](const ai::LocalHttpRequest& req){
        if(req.method=="GET")return transport(req);
        delivered=req.body.find("UNVERIFIED")!=std::string::npos &&
            req.body.find("Recheck")!=std::string::npos && req.body.find("build:0123456789abcdef")!=std::string::npos;
        return ai::LocalHttpResponse{200,R"({"choices":[{"message":{"content":"model fixture"}}]})"};
    });
    loopback.open(dir);
    runtime.learning()=loopback.learning;
    CHECK(runtime.register_provider(&loopback.provider));
    question.learn_on_success=true;
    question.learn_entry_id="private-note";
    const auto reply=runtime.execute(question,false);
    CHECK(delivered && reply.ok && !reply.used_offline_fallback && !reply.used_remote);
    CHECK(reply.local_evidence_ids==build.local_evidence_ids && !runtime.knowledge().find("private-note"));
    runtime.clear_providers();
    for(const auto& bad:{header+row+"truncated",header+row+"bad\textra\n",std::string(524289,'x')}){
        std::ofstream(index,std::ios::binary)<<bad;
        CHECK(!missing.learning.build_match(question.prompt));
    }
    return 0;
}
