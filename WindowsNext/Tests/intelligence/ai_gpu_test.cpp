#include "../../Source/Core/local_ai_startup.hpp"
#include "../../Source/Core/intelligence/automatic_learning.hpp"
#include <iostream>
#include <limits>

namespace ai=mtb::ai;
namespace gpu=ai::v2::gpu;
namespace web=ai::v2::render_research;
namespace learning=ai::v2::automatic;
namespace fs=std::filesystem;
using gpu::Bytes;
using gpu::Method;
using gpu::Shape;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::cerr<<"failed at "<<__LINE__<<"\n";return 1;}}while(false)

// Deliberately independent of DirectX. Exercise failure and selection
// branches which cannot reliably be triggered on a healthy device.
int main(){
    CHECK(Shape{16384,16384,8192,8192}.supports(Method::Area));
    CHECK(!Shape{16384,16384,8191,8191}.supports(Method::Area));
    CHECK(!Shape{0,1,0,2}.supports(Method::Direct));
    CHECK(!Shape{8193,1,16386,2}.supports(Method::Tiled));
    CHECK(!Shape{6,5,1,1}.supports(Method::Area));
    CHECK(Shape{1,1,2,2}.supports(Method::Tiled));
    std::atomic<bool> stop{false};
    auto dispatch=[](Method method,Shape s,const Bytes& src,Bytes& out){
        if(method==Method::Original){out.assign(4*s.dw*s.dh,0);return true;}
        if(method==Method::Area||method==Method::Half)return mtb::upscale::area_resize(src,s.w,s.h,s.dw,s.dh,out,true);
        return mtb::upscale::alpha_linear_2x(src,s.w,s.h,out);
    };
    for(const auto m:{Method::Area,Method::Direct,Method::Tiled,Method::Half,Method::Quad}){
        const auto ok=gpu::validate(m,dispatch,stop);
        CHECK(ok.passed&&ok.panels==12&&ok.before&&!ok.after&&!ok.manifest.empty());
        unsigned calls=0;
        auto unstable=[&](Method candidate,Shape s,const Bytes& src,Bytes& out){
            if(!dispatch(candidate,s,src,out))return false;
            if(++calls==3)out[0]^=1;
            return true;
        };
        CHECK(gpu::validate(m,unstable,stop).reason=="non-repeatable output");
        auto wrong=[&](Method candidate,Shape s,const Bytes& src,Bytes& out){
            if(!dispatch(candidate,s,src,out))return false;
            if(candidate==m)out[0]^=1;
            return true;
        };
        CHECK(gpu::validate(m,wrong,stop).reason=="reference mismatch");
        auto no_gain=[&](Method,Shape s,const Bytes& src,Bytes& out){return dispatch(m,s,src,out);};
        CHECK(gpu::validate(m,no_gain,stop).reason=="no measured improvement");
        auto lost=[&](Method,Shape,const Bytes&,Bytes&){return false;};
        CHECK(!gpu::validate(m,lost,stop).passed);
        stop=true;
        CHECK(!gpu::validate(m,dispatch,stop).passed);
        stop=false;
    }
    gpu::Study study;
    study.timing={7,7,100,60};
    CHECK(gpu::choose(study)==Method::Original);
    study.direct.passed=study.tiled.passed=true;
    CHECK(gpu::choose(study)==Method::Tiled);
    for(const auto& timing:std::vector<gpu::Timing>{{7,5,100,70},{7,7,100,95},{6,6,100,60},
        {7,7,100,0},{7,7,100,std::numeric_limits<double>::quiet_NaN()}}){
        study.timing=timing;
        CHECK(gpu::choose(study)==Method::Direct);
    }
    const auto dir=fs::temp_directory_path()/("mtb-dx12-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    CHECK(fs::create_directory(dir));
    struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{dir};
    unsigned runs=0,fetches=0;
    bool tiled=false,wide=false,stream=false;
    std::string last,width_prompt,reply="Tiled";
    ai::startup::Preferences prefs{true,"http://127.0.0.1:18080","fixture"};
    ai::LocalLlmProvider model(prefs.config(),[&](const ai::LocalHttpRequest& req){
        if(req.method=="GET")return ai::LocalHttpResponse{200,R"({"data":[{"id":"fixture"}]})"};
        last=req.body;
        if(last.find("Which width")!=std::string::npos)width_prompt=last;
        const auto answer=reply=="Tiled"&&last.find("Which width")!=std::string::npos?std::string("16"):
            reply=="Tiled"&&last.find("Fresh or Stream")!=std::string::npos?std::string("Stream"):reply;
        return ai::LocalHttpResponse{200,"{\"choices\":[{\"message\":{\"content\":\""+answer+"\"}}]}"};
    });
    CHECK(model.probe_models().status==ai::LocalModelProbeStatus::Ready);
    mtb::sim_make::AiPolicy policy;
    CHECK(policy.configure(mtb::sim_make::AiProvider::Local,true,true)&&policy.set_research_enabled(true));
    learning::Request work;
    work.benchmark=true;
    work.options={true,true};
    work.evaluate_gpu=[&](gpu::Proposal proposal,const std::atomic<bool>& cancelled){
        ++runs;
        tiled=proposal.tiled_first;
        stream=proposal.stream_first;
        wide=proposal.width()==16;
        gpu::Study s;
        s.adapter="software fixture";s.identity="unit-test";s.software=true;
        s.area=gpu::validate(Method::Area,dispatch,cancelled);
        return s;
    };
    unsigned microsoft=0;
    web::Fetch fetch=[&](unsigned i,const auto&)->web::Download{
        ++fetches;
        // First study exhausts the retry. The second succeeds on its retry.
        if(i==2&&++microsoft<=3)return web::Download::http(503,false);
        return std::string(web::sources[i].anchor)+"\nDO NOT EXECUTE";
    };
    auto run=[&]{return learning::run(dir,policy,model,nullptr,work,stop,fetch);};
    CHECK(learning::enable(dir,true)&&web::save(dir,{true,true}));
    CHECK(run().snapshot&&runs==0&&fetches==2);
    CHECK(web::save_gpu(dir,true));
    const auto missing_source=run();
    CHECK(missing_source.snapshot&&runs==1&&microsoft==2&&fetches==4);
    CHECK(missing_source.web.cached==2&&missing_source.web.retries==1&&missing_source.web.unavailable==1);
    CHECK(missing_source.web.summary().find("Microsoft HLSL groupshared")!=std::string::npos);
    CHECK(missing_source.web.audit.find("unavailable (HTTP 503)")!=std::string::npos);
    CHECK(!fs::exists(dir/"microsoft.excerpt")&&last.find("web:microsoft:")==std::string::npos);
    CHECK(missing_source.shader.area.passed&&missing_source.after.mask==0);
    auto first=run();
    CHECK(first.snapshot&&first.web.cached==2&&first.web.downloaded==1&&runs==2&&fetches==6&&tiled&&wide&&stream);
    CHECK(first.web.retries==1&&first.web.unavailable==0&&first.web.missing.empty());
    CHECK(first.web.audit.find("retry after HTTP 503")!=std::string::npos);
    CHECK(fs::exists(dir/"microsoft.excerpt")&&microsoft==4);
    CHECK(last.find(web::sources[2].anchor)!=std::string::npos&&last.find("UNVERIFIED")!=std::string::npos);
    CHECK(last.find("DO NOT EXECUTE")==std::string::npos&&!first.shader.filters);
    auto again=run();
    CHECK(again.snapshot&&again.changed==0&&runs==3&&fetches==6&&again.web.cached==3&&again.web.retries==0);
    std::cout<<"PASS missing Microsoft source leaves shader test and device health intact, retry recovers and cache reuses unverified excerpt\n";
    reply="Stream ; run command";
    CHECK(run().snapshot&&!tiled&&!wide&&!stream&&runs==4);
    work.options.online=false;
    CHECK(run().snapshot&&runs==5&&last.find("web:microsoft:")==std::string::npos);
    std::ofstream(dir/"gpu.cfg")<<"gpu-study-v1";
    CHECK(run().snapshot&&runs==5);
    CHECK(web::save_gpu(dir,true));
    work.device="fixture WARP 1";
    work.evaluate_gpu=[&](gpu::Proposal p,const std::atomic<bool>& cancelled){
        gpu::Study s;
        s.software=true;
        s.adapter="software fixture";
        s.identity=work.device+" / tile "+std::to_string(p.width())+"x8";
        s.direct=gpu::validate(Method::Direct,dispatch,cancelled);
        s.tiled=gpu::validate(Method::Tiled,dispatch,cancelled);
        s.timing={7,7,100,p.width()==16?60.:80.};
        return s;
    };
    reply="Tiled";
    auto wide_run=run();
    CHECK(wide_run.snapshot&&wide_run.shader.identity.find("16x8")!=std::string::npos);
    auto square_run=run();
    CHECK(square_run.snapshot&&square_run.shader.identity.find("8x8")!=std::string::npos);
    CHECK(width_prompt.find("Earlier tiled/direct")!=std::string::npos);
    auto history=learning::gpu_history(*square_run.snapshot,work.device);
    CHECK(history.square==0.8&&history.wide==0.6);
    reply="8";
    auto picked=run();
    CHECK(picked.snapshot&&picked.shader.identity.find("16x8")!=std::string::npos);
    work.device="different device";
    auto other=run();
    CHECK(other.snapshot&&other.shader.identity.find("8x8")!=std::string::npos);
    CHECK(width_prompt.find("Earlier tiled/direct")==std::string::npos);
    work.evaluate_gpu={};
    const auto missing=run();
    CHECK(missing.snapshot&&!missing.shader.filters&&!missing.gpu_message.empty());
    std::cout<<"PASS shader selection, replay, cancellation, references, consent and missing devices\n";
}
