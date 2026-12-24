#include "../Source/Core/spatial_audio_motion.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace mtb::audio;
static unsigned checks = 0;
static void check(bool ok) { ++checks; if (!ok) { std::fprintf(stderr,"failed check %u\n",checks); std::exit(1); } }
static bool near(double a,double b,double tolerance=1e-12) { return std::abs(a-b)<=tolerance; }
int main() {
    const SpatialPoint zero{}, east{10,0,0};
    const auto ratio = [&](SpatialPoint lv,SpatialPoint sv) {
        const auto r=spatial_doppler_ratio(zero,east,lv,sv,340.0);
        check(r.has_value()); return *r;
    };
    check(near(ratio(zero,zero),1));
    check(near(ratio(zero,{-34,0,0}),340.0/306.0));
    check(near(ratio(zero,{34,0,0}),340.0/374.0));
    check(near(ratio({34,0,0},zero),1.1));
    check(near(ratio({-34,0,0},zero),0.9));
    check(near(ratio({34,0,0},{34,0,0}),1));
    check(near(ratio({0,200,0},{0,0,200}),1));
    check(ratio(zero,{-1e9,0,0})==4.0);
    check(ratio({-1e9,0,0},zero)==0.25);
    check(spatial_doppler_ratio(zero,zero,zero,east)==1.0);
    check(spatial_doppler_ratio(zero,east,zero,east,340,0)==1.0);
    const double inf=std::numeric_limits<double>::infinity();
    const double nan=std::numeric_limits<double>::quiet_NaN();
    check(!spatial_doppler_ratio(zero,east,{nan,0,0},zero));
    check(!spatial_doppler_ratio(zero,east,zero,{inf,0,0}));
    check(!spatial_doppler_ratio(zero,east,zero,zero,0));
    check(!spatial_doppler_ratio(zero,east,zero,zero,340,-1));
    check(!spatial_doppler_ratio(zero,east,zero,zero,340,nan));
    check(!spatial_doppler_ratio(zero,{1e10,0,0},zero,zero));
    const SpatialMotion a{0.0,1.0,1.0}, b{1.0,0.0,2.0};
    const auto hold=smooth_spatial_motion(a,b,0,0);
    check(hold && hold->left==0 && hold->right==1 && hold->pitch_ratio==1);
    const auto snap=smooth_spatial_motion(a,b,1,0);
    check(snap && snap->left==1 && snap->right==0 && snap->pitch_ratio==2);
    const auto tiny=smooth_spatial_motion(a,b,1,std::numeric_limits<double>::denorm_min());
    check(tiny && tiny->left==1 && tiny->pitch_ratio==2);
    const auto whole=smooth_spatial_motion(a,b,12,0.1);
    check(whole && near(whole->left,1-std::exp(-1.0)));
    auto state=a;
    for(unsigned i=0;i<12;++i) { const auto next=smooth_spatial_motion(state,b,1,0.1); check(next.has_value()); state=*next; }
    check(near(state.left,whole->left) && near(state.right,whole->right) && near(state.pitch_ratio,whole->pitch_ratio));
    check(!smooth_spatial_motion(a,b,1,nan));
    check(!smooth_spatial_motion(a,b,1,-1));
    check(!smooth_spatial_motion({nan,0,1},b,1));
    check(!smooth_spatial_motion(a,{0,0,5},1));
    check(!motion_mixer_stereo({0,inf,1}));
    const auto silent=motion_mixer_stereo({0,0,1});
    check(silent && silent->mixer_gain==0 && silent->mixer_pan==0);
    for(int i=-10000;i<=10000;++i) {
        const double v=static_cast<double>(i)*0.02;
        const auto r=ratio(zero,{v,0,0});
        check(r>=0.25 && r<=4.0);
        const auto s=spatial_stereo(zero,{std::sin(v),0,std::cos(v)},{1,0,0});
        check(s.has_value());
        const auto motion=smooth_spatial_motion(a,{s->left,s->right,r},1,0.03);
        check(motion && valid_spatial_motion(*motion));
        const auto mixer=motion_mixer_stereo(*motion);
        check(mixer.has_value());
        check(near(mixer->left,mixer->mixer_gain*(mixer->mixer_pan>0?1-mixer->mixer_pan:1),2e-6));
        check(near(mixer->right,mixer->mixer_gain*(mixer->mixer_pan<0?1+mixer->mixer_pan:1),2e-6));
    }
    std::printf("PASS %u checks\n",checks);
}
