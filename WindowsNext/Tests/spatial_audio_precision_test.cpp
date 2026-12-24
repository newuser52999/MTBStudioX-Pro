#include "../Source/Core/spatial_audio_stereo.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
using namespace mtb::audio;
static unsigned checks=0, failures=0;
static void check(bool ok) {
    ++checks;
    if (!ok) ++failures;
}
static bool near(double actual, double expected, double tolerance) {
    return std::abs(actual-expected)<=tolerance;
}
int main() {
    const SpatialPoint o{}, right{1,0,0};
    const double tiny=std::numeric_limits<double>::denorm_min();
    const auto diagonal=spatial_stereo(o,{tiny,tiny,0},right);
    check(diagonal.has_value());
    if (diagonal) {
        check(near(diagonal->left,std::sqrt((1-std::sqrt(0.5))*0.5),1e-7));
        check(near(diagonal->right,std::sqrt((1+std::sqrt(0.5))*0.5),1e-7));
    }
    const auto aligned=spatial_stereo(o,{tiny,tiny,0},{1,1,0});
    check(aligned && aligned->left==0 && aligned->right==1);
    // Independent half-angle oracle for directions very close to either pole.
    for (int exponent=1;exponent<=35;++exponent) {
        const double y=std::pow(10.0,-exponent);
        const double expected=std::sin(std::atan(y)*0.5);
        for (double sign:{-1.0,1.0}) {
            const auto s=spatial_stereo(o,{sign,y,0},right,1,0);
            check(s.has_value());
            if (!s) continue;
            const double weak=sign>0?s->left:s->right;
            const double strong=sign>0?s->right:s->left;
            check(near(weak,expected,expected*2e-6));
            check(near(strong,std::cos(std::atan(y)*0.5),1e-7));
            check(near(weak*weak+strong*strong,1,2e-7));
        }
    }
    // Scaling the same direction must preserve gain when rolloff is disabled.
    for (int exponent=-320;exponent<=8;++exponent) {
        const double x=std::pow(10.0,exponent);
        const auto s=spatial_stereo(o,{x,x,x},{1,2,3},1,0);
        const auto base=spatial_stereo(o,{1,1,1},{1,2,3},1,0);
        check(s && base && near(s->left,base->left,1e-7) && near(s->right,base->right,1e-7));
        check(s && s->mixer_gain<=1 && std::abs(s->mixer_pan)<=1);
    }
    std::printf("%u/%u checks passed (%u failed)\n",checks-failures,checks,failures);
    return failures?1:0;
}
