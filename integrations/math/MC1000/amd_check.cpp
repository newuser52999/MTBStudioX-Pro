#include "../../../WindowsNext/Source/Core/amd_resize.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <limits>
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
// A synchronous resize includes allocation, transfers, compute and readback.
// The 120 Hz interval is a reference for one stage, not an FPS measurement.
using Samples=std::array<double,120>;
struct Timing {
    double median, p95, p99, worst;
    std::size_t over_budget;
};
static Timing summarize(Samples values) {
    constexpr double budget=1000.0/120.0;
    std::sort(values.begin(),values.end());
    // Nearest rank for p95 and p99, midpoint for the median.
    const auto slow=std::upper_bound(values.begin(),values.end(),budget);
    return {(values[59]+values[60])*0.5,values[113],values[118],values.back(),
            static_cast<std::size_t>(values.end()-slow)};
}
static bool timing_test() {
    Samples data{};
    for (std::size_t i=0;i<data.size();++i) data[i]=double(data.size()-i);
    auto t=summarize(data);
    if (t.median!=60.5 || t.p95!=114 || t.p99!=119 || t.worst!=120 || t.over_budget!=112)
        return false;
    data.fill(1000.0/120.0);
    if (summarize(data).over_budget!=0) return false;
    data[0]=9.0;
    return summarize(data).over_budget==1;
}
static bool measure_4k(mc::Compute& engine,Pixels& input,Pixels& dst) {
    Samples elapsed{};
    constexpr std::size_t warmup=5;
    std::cout<<"Measuring 1080p to 4K, 5 warm-up and 120 timed resizes..."<<std::endl;
    for (std::size_t i=0;i<elapsed.size()+warmup;++i) {
        // The clamped top-left output must track the newest upload.
        input.front()=static_cast<std::uint8_t>(i);
        const auto start=Clock::now();
        if (!engine.resize(input,1920,1080,3840,2160,dst)) return false;
        const auto duration=ms(start);
        if (dst.size()!=3840u*2160*4 || dst.front()!=input.front()) return false;
        if (i>=warmup) elapsed[i-warmup]=duration;
    }
    const auto t=summarize(elapsed);
    std::cout<<"4K resize only, including copies (ms) | median "<<t.median
             <<" | p95 "<<t.p95<<" | p99 "<<t.p99<<" | worst "<<t.worst
             <<"\nOver 8.33 ms (120 Hz interval): "<<t.over_budget<<"/120"
             <<" | excludes rendering and display.\n";
    return true;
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
        if (error>1) return false;
        return !(benchmark && w==1920 && h==1080 && dw==3840 && dh==2160)
            || measure_4k(engine,input,dst);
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
    const double tiny=std::numeric_limits<double>::denorm_min();
    input[65537]={tiny,-tiny,0};
    input.back()={1e290,-1e290,1e290};
    const auto expected=engine.vectors_ready() ?
        (software ? mc::Route::SoftwareTest : mc::Route::Amd) : mc::Route::Cpu;
    // Exercise both sides of the device threshold and the batch boundary.
    const double large=std::ldexp(1.0,60);
    for (std::size_t count : {4095u,4096u,65537u}) {
        const std::vector<mc::Vec3> diagonal_input(count,mc::Vec3{1,1,1});
        const auto route=engine.project(diagonal_input,{large,1,-large},results);
        if (route!=(count<4096 ? mc::Route::Cpu : expected) || results.size()!=count) return false;
        for (const auto& result:results) {
            if (!(result.status==0 && std::abs(result.value-1/std::sqrt(3.0))<=1e-12)) return false;
        }
    }
    auto start=Clock::now();
    if (engine.project(input,axis,results)!=expected || results.size()!=input.size()) return false;
    const double elapsed=ms(start);
    // Check extreme directions independently of the CPU reference.
    const double diagonal=std::sqrt(0.5);
    for (std::size_t i : {65536u,65537u}) {
        const auto& p=results[i];
        const double y=i==65536 ? diagonal : -diagonal;
        if (!(p.status==static_cast<double>(mc::Status::Ok) &&
              std::abs(p.normal.x-diagonal)<=1e-12 && std::abs(p.normal.y-y)<=1e-12 &&
              p.normal.z==0.0)) return false;
    }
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
    if (!timing_test() || !policy() || !images(engine,strict || software) || !vectors(engine,software)) {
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
