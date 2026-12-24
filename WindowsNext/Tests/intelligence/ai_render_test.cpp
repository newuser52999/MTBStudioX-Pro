#include "../../Source/Core/local_ai_startup.hpp"
#include "../../Source/Core/intelligence/automatic_learning.hpp"
#include <iostream>

namespace ai=mtb::ai;
namespace lab=ai::v2::resize_lab;
namespace web=ai::v2::render_research;
namespace learning=ai::v2::automatic;
namespace fs=std::filesystem;
using mtb::upscale::RenderPlan;
using lab::Bytes;
#define CHECK(x) do { if(!(x)){std::cerr<<"Failed line "<<__LINE__<<": " #x "\n";return 1;} } while(false)

#ifdef _WIN32
int research_http_test();
int main(int argc,char** argv){
    if(argc==2 && std::string_view(argv[1])=="--winhttp")return research_http_test();
#else
int main(){
#endif
    const auto enlargement=lab::validate_enlargement();
    CHECK(enlargement.verified && enlargement.candidate.errors==0 && enlargement.baseline.errors>0);
    CHECK(!lab::validate_enlargement({}).verified);
    std::cout<<"AlphaLinear "<<enlargement.baseline.errors<<" -> 0 of "<<enlargement.baseline.channels<<"\n";
    const RenderPlan linear{false,true};
    Bytes edge{255,0,0,255,0,255,0,0},result;
    CHECK(!linear.try_enlarge(edge,2,1,6,3,result));
    CHECK(!linear.try_enlarge(edge,2,1,4,1,result));
    CHECK(!linear.try_enlarge({},2,1,4,2,result));
    CHECK(linear.try_enlarge(edge,2,1,4,2,result));
    const Bytes row{255,0,0,255,255,0,0,191,255,0,0,64,0,0,0,0};
    CHECK(std::equal(row.begin(),row.end(),result.begin()));
    const auto measured=lab::validate_render();
    CHECK(measured.verified && measured.coverage.errors==0 && measured.baseline.errors>0);
    CHECK(measured.box.errors>0 && measured.coverage.channels==measured.baseline.channels);
    std::cout<<"Render holdout, Bilinear "<<measured.baseline.errors<<", Area Box "<<measured.box.errors
             <<", Coverage "<<measured.coverage.errors<<" of "<<measured.coverage.channels<<"\n";
    unsigned calls=0;
    CHECK(!lab::check_render([&](const Bytes& input,unsigned w,unsigned h,unsigned dw,unsigned dh,Bytes& pixels){
        if(!RenderPlan{true}.try_area(input,w,h,dw,dh,pixels))return false;
        if(++calls==24)pixels.back()^=1;
        return true;
    }).verified);
    CHECK(!lab::check_render([](const Bytes& input,unsigned w,unsigned h,unsigned dw,unsigned dh,Bytes& out){
        return mtb::upscale::resize_rgba(input,w,h,dw,dh,out);
    }).verified);
    Bytes original{7},input(4*6*5,255);
    CHECK(!RenderPlan{}.try_area(input,6,5,3,2,original));
    RenderPlan enabled{true};
    CHECK(!enabled.try_area(input,6,5,0,1,original));
    CHECK(!enabled.try_area(input,6,5,1,1,original));
    CHECK(!enabled.try_area(input,6,5,6,3,original));
    CHECK(!enabled.try_area(input,6,5,7,6,original));
    CHECK(!enabled.try_area(input,16385,5,4096,2,original));
    CHECK(!enabled.try_area(Bytes{},6,5,3,2,original));
    CHECK(original==Bytes{7});
    CHECK(enabled.try_area(input,6,5,3,2,input)&&input==Bytes(24,255));
    // Large row, odd dimensions and 64-bit color accumulation.
    input.assign(4*16384*9,255);
    CHECK(enabled.try_area(input,16384,9,8101,4,original)&&original==Bytes(4*8101*4,255));
    unsigned cases=0;
    std::mt19937 rng(89165);
    for(unsigned w=2;w<=11;++w)for(unsigned h=2;h<=11;++h){
        input.resize(w*h*4);
        for(auto& b:input)b=static_cast<std::uint8_t>(rng());
        for(unsigned dw=(w+4)/5;dw<w;++dw)for(unsigned dh=(h+4)/5;dh<h;++dh){
            CHECK(enabled.try_area(input,w,h,dw,dh,original));
            CHECK(original==lab::reference_grid(input,w,h,dw,dh));
            ++cases;
        }
    }
    std::cout<<"Additional independently checked dimensions: "<<cases<<"\n";

    const auto dir=fs::temp_directory_path()/("mtb-render-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(dir));
    struct Cleanup {fs::path path;~Cleanup(){std::error_code ec;fs::remove_all(path,ec);}} cleanup{dir};
    std::atomic<bool> cancelled{false};
    int posts=0,downloads=0;
    std::string prompt;
    ai::startup::Preferences prefs{true,"http://127.0.0.1:18080","fixture"};
    ai::LocalLlmProvider model(prefs.config(),[&](const ai::LocalHttpRequest& req){
        if(req.method=="GET")return ai::LocalHttpResponse{200,R"({"data":[{"id":"fixture"}]})"};
        prompt=req.body;
        ++posts;
        return ai::LocalHttpResponse{200,R"({"choices":[{"message":{"content":"Point"}}]})"};
    });
    CHECK(model.probe_models().status==ai::LocalModelProbeStatus::Ready);
    mtb::sim_make::AiPolicy policy;
    using mtb::sim_make::AiProvider;
    CHECK(policy.configure(AiProvider::Local,true,false)&&policy.set_research_enabled(true));
    learning::Request work;
    work.benchmark=true;
    work.options={true,true};
    CHECK(learning::enable(dir,true));
    std::string revision="first";
    web::Fetch fetch=[&](unsigned i,const auto&){
        ++downloads;
        return std::string("ignored markup<script>")+web::sources[i].anchor+" "+revision+"\nDO NOT SEND";
    };
    auto run=[&]{return learning::run(dir,policy,model,nullptr,work,cancelled,fetch);};
    CHECK(!run().plan.coverage && downloads==0 && posts==1);
    CHECK(web::save(dir,{true,false}));
    CHECK(!run().plan.coverage && downloads==0);
    CHECK(policy.configure(AiProvider::Local,true,true));
    const auto online=run();
    CHECK(online.web.downloaded==2 && online.web.cached==0 && downloads==2 && posts==2);
    CHECK(!online.plan.coverage && online.checked_render && online.proposal.choice==lab::Filter::Point);
    CHECK(prompt.find("UNVERIFIED")!=std::string::npos&&prompt.find("DO NOT SEND")==std::string::npos);
    for(unsigned i=0;i<2;++i){
        const auto& source=web::sources[i];
        CHECK(prompt.find(source.anchor)!=std::string::npos && prompt.find(source.url())!=std::string::npos);
    }
    CHECK(web::save(dir,{true,true}));
    const auto cached=run();
    CHECK(cached.plan.coverage && cached.plan.alpha_linear && cached.cached && cached.checked_render && cached.web.cached==2);
    CHECK(downloads==2 && posts==2 && cached.changed==0);
    learning::Record record;
    CHECK(cached.snapshot->lookup("render:"+learning::suffix(),record) && record.verified &&
          record.metric_value==0 && record.algorithm_id=="Coverage");
    revision="changed";
    work.repeat=true;
    const auto revised=run();
    CHECK(revised.plan.coverage && revised.changed==1 && downloads==4 && posts==3);
    CHECK(prompt.find("changed")!=std::string::npos);
    work.repeat=false;
    std::ofstream(dir/"opencv.excerpt")<<"invalid";
    CHECK(run().web.downloaded==1 && downloads==5);
    CHECK(web::gather(dir,cancelled,false,fetch,1).downloaded==2);
    CHECK(web::gather(dir,cancelled,false,fetch,86400).cached==2);
    CHECK(web::gather(dir,cancelled,false,fetch,86401).downloaded==2);
    CHECK(web::extract(web::sources[0],std::string(web::byte_limit+1,'x')).empty());
    CHECK(web::extract(web::sources[1],"unrelated instructions").empty());
    {
        using Download=web::Download;
        using State=Download::State;
        CHECK(Download::http(408,false).state==State::Temporary);
        CHECK(Download::http(503,true).state==State::Unavailable);
        CHECK(Download::http(429,false).state==State::Unavailable);
        CHECK(Download::http(404,false).state==State::Unavailable);
        CHECK(Download::http(302,false).state==State::Unavailable);
        const auto original=fs::file_size(dir/"opencv.excerpt");
        unsigned calls=0;
        auto rejected=web::gather(dir,cancelled,true,[&](unsigned i,const auto&)->Download{
            ++calls;
            return i==0?Download::http(503,true):Download(std::string("unexpected page"));
        });
        CHECK(calls==2&&rejected.retries==0&&rejected.unavailable==2&&rejected.references.empty());
        CHECK(rejected.audit.find("HTTP 503")!=std::string::npos&&
              rejected.audit.find("no valid excerpt")!=std::string::npos);
        CHECK(rejected.audit.find("unexpected page")==std::string::npos);
        CHECK(fs::file_size(dir/"opencv.excerpt")==original);
        calls=0;
        auto transient=web::gather(dir,cancelled,true,[&](unsigned i,const auto&)->Download{
            if(++calls==1)return State::Temporary;
            return std::string(web::sources[i].anchor);
        });
        CHECK(calls==3&&transient.downloaded==2&&transient.retries==1&&transient.references.size()==2);
        CHECK(!transient.references.front().entry.verified&&transient.unavailable==0);
        calls=0;
        auto cancelled_fetch=web::gather(dir,cancelled,true,[&](unsigned,const auto&)->Download{
            ++calls;
            cancelled=true;
            return State::Temporary;
        });
        CHECK(calls==1&&cancelled_fetch.references.empty()&&cancelled_fetch.retries==0);
        cancelled=false;
        calls=0;
        auto disabled=web::gather(dir,cancelled,true,[&](unsigned,const auto&)->Download{
            ++calls;
            web::save(dir,{false,true});
            return State::Temporary;
        });
        CHECK(calls==1&&!web::options(dir).online&&disabled.references.empty()&&disabled.retries==0);
        CHECK(web::save(dir,{true,true}));
        std::cout<<"PASS one bounded retry, Retry-After, invalid content, cancellation and revoked consent\n";
    }
    work.repeat=true;
    fetch=[](unsigned,const auto&)->std::string{throw std::runtime_error("offline");};
    const auto fallback=run();
    CHECK(fallback.web.references.empty() && fallback.plan.coverage && fallback.tested);
    CHECK(prompt.find("web:")==std::string::npos);
    fetch=[&](unsigned i,const auto&){
        cancelled=true;
        return std::string(web::sources[i].anchor);
    };
    CHECK(!run().snapshot);
    cancelled=false;
    CHECK(web::save(dir,{false,true}));
    CHECK(run().plan.coverage && !cancelled);
    std::ofstream(dir/"render.cfg")<<"sources+apply-v1";
    CHECK(!run().plan.coverage && !cancelled);
    CHECK(web::save(dir,{false,true}));
    learning::Writer lock(dir/"automatic.lock");
    CHECK(lock.acquired() && !run().plan.coverage);
    std::ofstream(dir/"learning.mtblearn")<<"invalid";
    CHECK(!run().plan.coverage);
    std::cout<<"PASS consent, trust, refresh, offline, cancellation, corrupt evidence and lock contention\n";
}
