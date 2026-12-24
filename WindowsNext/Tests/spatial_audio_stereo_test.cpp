#include "../Source/Core/spatial_audio_stereo.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace mtb::audio;
static unsigned checks = 0;
static void check(bool ok) { ++checks; if (!ok) { std::fprintf(stderr,"failed check %u\n",checks); std::exit(1); } }
static bool near(double a,double b) { return std::abs(a-b) < 2e-6; }
int main() {
    const SpatialPoint origin{}, right{1,0,0};
    const auto center = spatial_stereo(origin,origin,right);
    check(center.has_value()); check(near(center->left,std::sqrt(0.5))); check(near(center->left,center->right));
    const auto east = spatial_stereo(origin,{1,0,0},right);
    check(east.has_value()); check(east->left==0 && east->right==1 && east->mixer_pan==1);
    const auto west = spatial_stereo(origin,{-1,0,0},right);
    check(west.has_value()); check(west->right==0 && west->left==1 && west->mixer_pan==-1);
    const auto far = spatial_stereo(origin,{10,0,0},right);
    check(far.has_value()); check(near(far->right,0.1));
    const auto cap = spatial_stereo(origin,{100,0,0},right,1,1,10);
    check(cap.has_value()); check(near(cap->right,0.1));
    const auto vertical = spatial_stereo(origin,{0,1,0},right);
    check(vertical.has_value()); check(near(vertical->left,vertical->right));
    const auto rotated = spatial_stereo(origin,{0,0,1},{0,0,12});
    check(rotated.has_value()); check(rotated->right==1 && rotated->left==0);
    const auto silent = spatial_stereo(origin,origin,right,1,1,10,0);
    check(silent.has_value()); check(silent->mixer_gain==0 && silent->mixer_pan==0);
    const auto inf = std::numeric_limits<double>::infinity();
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    check(!spatial_stereo(origin,{inf,0,0},right)); check(!spatial_stereo(origin,origin,{0,0,0}));
    check(!spatial_stereo(origin,origin,right,nan)); check(!spatial_stereo(origin,origin,right,0));
    check(!spatial_stereo(origin,origin,right,1,-1)); check(!spatial_stereo(origin,origin,right,2,1,1));
    check(!spatial_stereo(origin,origin,right,1,1,10,5)); check(!spatial_stereo(origin,{1e10,0,0},right));
    for(int i=-10000;i<=10000;++i) {
        const double angle=static_cast<double>(i)*0.001;
        const auto s=spatial_stereo(origin,{std::sin(angle),0,std::cos(angle)},right);
        check(s.has_value());
        check(near(static_cast<double>(s->left)*s->left+static_cast<double>(s->right)*s->right,1));
        check(near(s->left,s->mixer_gain*(s->mixer_pan>0?1-s->mixer_pan:1)));
        check(near(s->right,s->mixer_gain*(s->mixer_pan<0?1+s->mixer_pan:1)));
        check(s->mixer_gain>=0 && s->mixer_gain<=1 && std::abs(s->mixer_pan)<=1);
    }
    std::printf("PASS %u checks\n",checks);
}
