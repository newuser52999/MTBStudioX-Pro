#include "../Source/Core/spatial_audio_occlusion.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>
using mtb::audio::SpatialOcclusionFilter;
static unsigned checks=0;
static void check(bool v) { ++checks; if (!v) { std::fprintf(stderr,"failed check %u\n",checks); std::exit(1); } }
static bool near(double a,double b,double tol=1e-6) { return std::abs(a-b)<=tol; }
static double amplitude(unsigned rate,double hz) {
    SpatialOcclusionFilter f;
    check(f.reset(rate,1)); check(f.set_target(1,0));
    std::vector<float> pcm(rate);
    for (unsigned i=0;i<rate;++i) pcm[i]=static_cast<float>(std::sin(2*std::numbers::pi_v<double>*hz*i/rate));
    check(f.process(pcm));
    double power=0;
    for (unsigned i=rate/2;i<rate;++i) power+=static_cast<double>(pcm[i])*pcm[i];
    return std::sqrt(2*power/static_cast<double>(rate-rate/2));
}
int main() {
    SpatialOcclusionFilter f;
    std::array<float,3> odd{1,0,-1};
    check(!f.process(odd)); check(!f.set_target(0,0));
    check(!f.reset(7999,1)); check(!f.reset(48000,3));
    check(f.reset(48000,2)); check(!f.process(odd)); check(odd[0]==1 && odd[2]==-1);
    std::array<float,4> bypass{0.5f,-0.5f,1,-1};
    const auto original=bypass;
    check(f.process(bypass)); check(bypass==original);
    check(!f.set_target(-1,0)); check(!f.set_target(1.1,0));
    check(!f.set_target(std::numeric_limits<double>::quiet_NaN(),0));
    check(!f.set_target(1,48001)); check(!f.reset(0,1));
    check(f.process(bypass)); check(bypass==original);
    for (unsigned rate : {8000u,44100u,48000u,96000u,192000u}) {
        check(near(amplitude(rate,800),0.2/std::sqrt(2.0),2e-6));
        check(amplitude(rate,100)>amplitude(rate,3000));
        check(f.reset(rate,1)); check(f.set_target(1,0));
        std::vector<float> dc(rate,1);
        check(f.process(dc)); check(near(dc.back(),0.2));
        for (float x:dc) check(std::isfinite(x) && x>=0 && x<=0.200001f);
    }
    // A single channel impulse must never leak to the other channel.
    check(f.reset(48000,2)); check(f.set_target(1,0));
    std::vector<float> impulse(8192,0); impulse[0]=1;
    check(f.process(impulse)); check(impulse[0]>0 && impulse[0]<0.2f);
    for (std::size_t i=2;i<impulse.size();i+=2) {
        check(impulse[i]>=0 && impulse[i]<=impulse[i-2]); check(impulse[i+1]==0);
    }
    check(impulse[impulse.size()-2]==0);
    // Callback chunk size and repeated identical control updates must not change PCM.
    SpatialOcclusionFilter a,b;
    check(a.reset(44100,2)); check(b.reset(44100,2));
    check(a.set_target(0.9,735)); check(b.set_target(0.9,735));
    std::vector<float> whole(4000), chunked;
    for (std::size_t i=0;i<whole.size();++i) whole[i]=static_cast<float>(std::sin(static_cast<double>(i)*0.13));
    chunked=whole;
    check(a.process(whole));
    for (std::size_t i=0;i<chunked.size();i+=20) {
        check(b.set_target(0.9,735)); check(b.process(std::span<float>(chunked).subspan(i,20)));
    }
    check(whole==chunked);
    check(a.set_target(0,0));
    std::array<float,4> invalid{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),2,-2};
    check(a.process(invalid)); check(invalid[0]==0 && invalid[1]==0 && invalid[2]==1 && invalid[3]==-1);
    std::printf("PASS %u checks\n",checks);
}
