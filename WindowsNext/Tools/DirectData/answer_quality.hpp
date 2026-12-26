#pragma once
#ifdef MTB_QUALITY_CURL
#include <curl/curl.h>
namespace quality {
struct Reply {
    std::string data;
    std::size_t limit;
    static std::size_t receive(char* bytes,std::size_t size,std::size_t count,void* state) noexcept {
        auto& r=*static_cast<Reply*>(state);
        if(size&&count>(r.limit-r.data.size())/size)return 0;
        try{r.data.append(bytes,size*count);}catch(...){return 0;}
        return size*count;
    }
};
// Test-only Linux transport. The provider validates the loopback endpoint first.
inline ai::LocalHttpResponse send(const ai::LocalHttpRequest& req){
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> curl(curl_easy_init(),curl_easy_cleanup);
    if(!curl)return {};
    Reply reply{{},req.max_response_bytes};
    auto* h=curl.get();
    curl_easy_setopt(h,CURLOPT_URL,req.url.c_str());
    curl_easy_setopt(h,CURLOPT_PROXY,"");
    curl_easy_setopt(h,CURLOPT_TIMEOUT_MS,static_cast<long>(req.timeout_ms));
    curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,&Reply::receive);
    curl_easy_setopt(h,CURLOPT_WRITEDATA,&reply);
    std::unique_ptr<curl_slist,decltype(&curl_slist_free_all)> headers(
        curl_slist_append(nullptr,"Content-Type: application/json"),curl_slist_free_all);
    if(req.method=="POST"){
        curl_easy_setopt(h,CURLOPT_HTTPHEADER,headers.get());
        curl_easy_setopt(h,CURLOPT_POSTFIELDS,req.body.c_str());
    }
    long status=0;
    if(curl_easy_perform(h)!=CURLE_OK||curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status)!=CURLE_OK)return {};
    return {static_cast<int>(status),std::move(reply.data)};
}
}
#endif

namespace quality {
inline int run(const fs::path& dir,const std::string& endpoint,const std::string& model){
    ai::startup::Preferences prefs{false,endpoint,model,""};
    CHECK(prefs.valid()&&endpoint.rfind("http://127.0.0.1:",0)==0);
    const auto file=dir/"quality.jsonl";
    {
        std::ofstream out(file,std::ios::binary);
        out<<R"({"content":")";
        long long used=0;
        auto at=[&](long long offset,const std::string& fact){
            while(used<offset){out.put('.');++used;}
            out<<fact;
            used+=static_cast<long long>(fact.size());
        };
        at(0,"Lunaris marker code is FEN-482. Survey entry.");
        at(32764,"Vespergate marker code is KIP-739.");
        at(670000,"Orchidvale marker code is TUL-526.");
        at(1320000,"Survey at Ravenfall has marker code NEX-853.");
        out<<R"(","id":"atlas","schema":"mtb.knowledge.1","kind":"source-reference","title":"Local Atlas","summary":"Site codes","source_ref":"test-fixture","evidence_ref":"","tags":[]})";
        out.close();
        CHECK(out.good());
    }
    {
        std::ifstream in(file,std::ios::binary);
        auto staged=dd::Review::stage(in);
        CHECK(staged&&dd::save_reviewed(dir,"game",*staged));
    }
    ai::LocalHttpExchangeFn transport;
#ifdef MTB_QUALITY_CURL
    transport=send;
#else
    transport=ai::make_default_loopback_transport();
#endif
    std::string sent;
    ai::startup::Connection conn(prefs,[&](const ai::LocalHttpRequest& req){
        if(req.method=="POST")sent=req.body;
        return transport(req);
    });
    conn.open(dir);
    CHECK(conn.status==ai::LocalModelProbeStatus::Ready&&conn.reference_count==1);
    ai::LocalAiRuntime runtime;
    struct Case {const char* name;const char* expected;ai::StudioDomain domain;};
    using D=ai::StudioDomain;
    const Case cases[]={{"Lunaris","FEN-482",D::Game},{"Vespergate","KIP-739",D::Game},
        {"Orchidvale","TUL-526",D::Game},{"Survey at Ravenfall","NEX-853",D::Game},
        {"Lostglen","UNKNOWN",D::Game},{"Lunaris","UNKNOWN",D::Movie}};
    int score=0;
    for(const auto& test:cases){
        sent.clear();
        ai::AiTaskRequest request;
        request.prompt=std::string("For ")+test.name+
            ", what is the marker code? Use only the reference excerpts. Reply with just the code or UNKNOWN if absent.";
        const auto answer=conn.answer(runtime,request,test.domain);
        CHECK(!sent.empty()&&answer.ok&&!answer.used_remote&&!answer.used_offline_fallback&&
              !answer.used_verified_measurement&&answer.provider==ai::Provider::LocalCpu);
        auto value=answer.text;
        value.erase(0,value.find_first_not_of(" \n\r\t"));
        value.erase(value.find_last_not_of(" \n\r\t")+1);
        const bool grounded=std::string(test.expected)=="UNKNOWN"?
            (test.domain!=D::Movie||sent.find("direct:atlas")==std::string::npos):
            (sent.find(test.expected)!=std::string::npos&&sent.find("UNVERIFIED")!=std::string::npos);
        const bool pass=grounded&&value==test.expected;
        score+=pass?1:0;
        std::cout<<(pass?"PASS ":"FAIL ")<<test.name<<" evidence="<<grounded<<" answer="
                 <<dd::quote(value.substr(0,100))<<std::endl;
    }
    std::cout<<"Live local model "<<model<<" exact answers "<<score<<"/6\n";
    return score==6?0:1;
}
}
