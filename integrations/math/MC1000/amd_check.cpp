#include "../../../WindowsNext/Source/Core/amd_resize.hpp"
#include <chrono>
#include <iostream>
#include <random>

namespace mc=mtb::math::mc1000;
using Clock=std::chrono::steady_clock;
using mtb::settings::Compute;
using mc::Pixels;
static double ms(Clock::time_point start) {
    return std::chrono::duration<double,std::milli>(Clock::now()-start).count();
}
static bool policy() {
    using namespace mtb::upscale;
    using mtb::settings::UpscaleSelection;
    UpscaleSelection selected{{Status::Ready,Backend::NativeLSR},Compute::CPU};
    if (wants_amd(selected,false,512,512) || wants_amd(selected,true,1,1) ||
        !wants_amd(selected,true,512,512)) return false;
    selected.device=Compute::NPU;
    if (wants_amd(selected,false,512,512)) return false;
    selected.device=Compute::GPU;
    if (wants_amd(selected,true,512,512) || !wants_amd(selected,false,1,1)) return false;
    selected.result.status=Status::Incompatible;
    if (!wants_amd(selected,false,1,1)) return false;
    selected.result.status=Status::Disabled;
    return !wants_amd(selected,false,1,1);
}
static bool images(mc::Compute& engine,bool benchmark) {
    Pixels dst={7};
    if (engine.resize({},1,1,2,2,dst) || engine.resize({0,1,2,3},1,1,0,2,dst) ||
        engine.resize({0,1,2,3},1,1,16385,1,dst) || dst!=Pixels{7}) return false;
    if (!engine.images_ready()) {
        if (engine.resize({0,1,2,3},1,1,2,2,dst) || dst!=Pixels{7}) return false;
        std::cout<<"Image compute unavailable. Existing DX12/CPU selection retained.\n";
        return true;
    }
    std::mt19937 random(470);
    auto check=[&](unsigned w,unsigned h,unsigned dw,unsigned dh) {
        Pixels input(std::size_t(w)*h*4),ref;
        for (auto& x:input) x=static_cast<std::uint8_t>(random());
        auto start=Clock::now();
        if (!mtb::upscale::resize_rgba(input,w,h,dw,dh,ref)) return false;
        const auto cpu=ms(start);
        start=Clock::now();
        if (!engine.resize(input,w,h,dw,dh,dst) || dst.size()!=ref.size()) return false;
        const auto elapsed=ms(start);
        int error=0;
        for (std::size_t i=0;i<dst.size();++i)
            error=(std::max)(error,std::abs(int(dst[i])-int(ref[i])));
        std::cout<<w<<"x"<<h<<" -> "<<dw<<"x"<<dh<<" max channel difference "<<error
                 <<" | CPU "<<cpu<<" ms | OpenCL incl. copies "<<elapsed<<" ms\n";
        return error<=1;
    };
    return check(1,1,17,13) && check(57,1,1,19) && check(513,257,513,257) &&
        check(137,73,371,279) && check(389,245,67,83) && check(16384,1,127,1) &&
        (!benchmark || (check(1920,1080,3840,2160) && check(3840,2160,1920,1080)));
}
static bool vectors(mc::Compute& engine,bool software) {
    const mc::Vec3 axis={0.25,-0.5,0.75};
    std::vector<mc::Projection> results;
    if (engine.project({},axis,results)!=mc::Route::Cpu || !results.empty()) return false;
    if (engine.project({{3,4,0}},axis,results)!=mc::Route::Cpu ||
        results.size()!=1 || std::abs(results[0].value+0.25)>1e-12) return false;
    std::vector<mc::Vec3> input(131075);
    std::mt19937 rng(1000);
    for (auto& x:input) x={double(rng())-2e9,double(rng())-2e9,double(rng())-2e9};
    input[0]={};
    input[1]={NAN,0,0};
    input[2]={1e-260,1e-260,0};
    input[65535]={INFINITY,0,0};
    input[65536]={1.6e308,1.6e308,0};
    input.back()={1e290,-1e290,1e290};
    const auto expected=engine.vectors_ready() ?
        (software ? mc::Route::SoftwareTest : mc::Route::Amd) : mc::Route::Cpu;
    auto start=Clock::now();
    if (engine.project(input,axis,results)!=expected || results.size()!=input.size()) return false;
    const double elapsed=ms(start);
    std::vector<mc::Projection> reference(input.size());
    start=Clock::now();
    for (std::size_t i=0;i<input.size();++i) reference[i]=mc::reference_projection(input[i],axis);
    const double cpu=ms(start);
    double max_error=0;
    for (std::size_t i=0;i<input.size();++i) {
        const auto& r=reference[i];
        const auto& g=results[i];
        if (r.status!=g.status) return false;
        for (double e:{r.normal.x-g.normal.x,r.normal.y-g.normal.y,r.normal.z-g.normal.z,r.value-g.value}) {
            if (!(std::abs(e)<=1e-12)) return false;
            max_error=(std::max)(max_error,std::abs(e));
        }
    }
    std::cout<<input.size()<<" MC1000 projections | CPU "<<cpu<<" ms | "
             <<(engine.vectors_ready()?"OpenCL incl. copies":"CPU fallback")<<" "<<elapsed
             <<" ms | max error "<<max_error<<"\n";
    return true;
}
int main(int argc,char** argv) {
    const std::string arg=argc>1 ? argv[1] : "";
    const bool strict=arg=="--require-amd",software=arg=="--software";
    if (argc>2 || (!arg.empty() && !strict && !software)) return 1;
    mc::Compute engine(software);
    std::cout<<engine.description()<<std::endl;
    if (!policy() || !images(engine,strict || software) || !vectors(engine,software)) {
        std::cerr<<"FAIL: routing, dispatch or numerical comparison failed.\n";
        return 1;
    }
    if ((strict || software) && (!engine.images_ready() || !engine.vectors_ready())) {
        std::cerr<<"INCOMPLETE: both requested OpenCL paths must run to verify acceleration.\n";
        return 2;
    }
    std::cout<<(strict?"PASS: AMD GPU verified for both workloads.\n":
                software?"PASS: software OpenCL only.\n":"PASS: available routes and fallback checked.\n");
    return 0;
}
