#include "../Source/Core/spatial_audio_geometry.hpp"
#include "../Source/Core/spatial_audio_occlusion.hpp"
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>
using namespace mtb::audio;
static unsigned checks=0;
static void check(bool v) { ++checks; if (!v) { std::fprintf(stderr,"failed check %u\n",checks); std::exit(1); } }
static bool near(std::optional<double> v,double expected,double tol=1e-10) {
    return v && std::abs(*v-expected)<=tol;
}
int main() {
    const SpatialPoint a{-2,0,0}, b{2,0,0};
    const AcousticBox box{{-0.25,-1,-1},{0.25,1,1},0.8};
    const std::array<AcousticBox,1> one{box};
    check(near(spatial_box_obstruction(a,b,{}),0));
    check(near(spatial_box_obstruction(a,b,one),0.4));
    check(near(spatial_box_obstruction(b,a,one),0.4));
    check(near(spatial_box_obstruction(a,b,one,0.1),0.8));
    check(near(spatial_box_obstruction({0,0,0},b,one),0.2));
    check(near(spatial_box_obstruction({0,0,0},{0.1,0,0},one),0.08));
    check(near(spatial_box_obstruction({0,0,0},{0,0,0},one),0));
    check(near(spatial_box_obstruction({-2,1,0},{2,1,0},one),0));
    check(near(spatial_box_obstruction({-2,2,0},{2,2,0},one),0));
    check(near(spatial_box_obstruction(a,{-0.25,0,0},one),0));
    check(near(spatial_box_obstruction({-2,0,0},{2,0,2},one),std::sqrt(5.0)*0.1));
    const std::array<AcousticBox,2> duplicates{box,box};
    check(near(spatial_box_obstruction(a,b,duplicates),0.4));
    const AcousticBox strong{{0.5,-1,-1},{1.5,1,1},1};
    std::array<AcousticBox,2> order{box,strong};
    check(near(spatial_box_obstruction(a,b,order),1));
    std::swap(order[0],order[1]);
    check(near(spatial_box_obstruction(a,b,order),1));
    order[1].opacity=-1;
    check(!spatial_box_obstruction(a,b,order)); // validate even after saturation
    check(!spatial_box_obstruction(a,a,order));
    const double nan=std::numeric_limits<double>::quiet_NaN();
    check(!spatial_box_obstruction({nan,0,0},b,one));
    check(!spatial_box_obstruction(a,b,one,nan));
    check(!spatial_box_obstruction(a,b,one,0));
    check(!spatial_box_obstruction(a,b,one,1e10));
    auto invalid=one; invalid[0].upper.x=invalid[0].lower.x;
    check(!spatial_box_obstruction(a,b,invalid));
    invalid=one; invalid[0].lower.z=nan;
    check(!spatial_box_obstruction(a,b,invalid));
    std::vector<AcousticBox> many(max_acoustic_boxes,box);
    check(near(spatial_box_obstruction(a,b,many),0.4));
    many.push_back(box); check(!spatial_box_obstruction(a,b,many));
    // Independent analytic 1D overlap oracle, every axis, both directions.
    for (int i=-30;i<=30;++i) for (int j=-30;j<=30;++j) {
        const double x=i/10.0, y=j/10.0;
        const double overlap=(std::max)(0.0,(std::min)((std::max)(x,y),0.25)-(std::max)((std::min)(x,y),-0.25));
        const double expected=0.8*overlap;
        check(near(spatial_box_obstruction({x,0,0},{y,0,0},one),expected));
        const std::array<AcousticBox,1> by{{{{-1,-0.25,-1},{1,0.25,1},0.8}}};
        const std::array<AcousticBox,1> bz{{{{-1,-1,-0.25},{1,1,0.25},0.8}}};
        check(near(spatial_box_obstruction({0,x,0},{0,y,0},by),expected));
        check(near(spatial_box_obstruction({0,0,x},{0,0,y},bz),expected));
    }
    // Tiny near-parallel motion and large coordinates remain finite.
    const double tiny=std::numeric_limits<double>::denorm_min();
    check(near(spatial_box_obstruction({-2,0,0},{2,tiny,0},one),0.4));
    check(near(spatial_box_obstruction({-1e9,0,0},{1e9,0,0},one),0.4,1e-6));
    // End-to-end CPU filter handoff, no device or mixer required.
    SpatialOcclusionFilter f;
    check(f.reset(48000,1));
    const auto obstruction=spatial_box_obstruction(a,b,one);
    check(obstruction.has_value()); check(f.set_target(*obstruction,0));
    std::array<float,4800> pcm{}; pcm.fill(1);
    check(f.process(pcm)); check(std::abs(pcm.back()-0.68f)<1e-6f);
    std::printf("PASS %u checks\n",checks);
}
