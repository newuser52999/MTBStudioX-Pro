#include "../Source/Core/cpu_upscale.hpp"
#include <iostream>

int main() {
    using mtb::upscale::resize_rgba;
    using Image = std::vector<std::uint8_t>;
    Image out;
    const Image pair{0,0,0,255,200,200,200,255};
    if (!resize_rgba(pair,2,1,3,1,out) || out != Image{0,0,0,255,100,100,100,255,200,200,200,255}) return 1;
    auto old = out;
    if (resize_rgba(pair,0,1,3,1,out) || out != old) return 2;
    if (resize_rgba(pair,1,1,1,1,out) || out != old) return 3;
    if (resize_rgba(pair,2,1,16385,1,out) || out != old) return 4;

    Image bars;
    for (auto v : Image{0,0,255,255,0,0}) bars.insert(bars.end(),{v,v,v,255});
    for (int phase=0; phase<6; ++phase) {
        if (!resize_rgba(bars,6,1,1,1,out) || out != Image{85,85,85,255}) {
            std::cerr << "6:1 stripe mean at phase " << phase << " expected 85, got " << int(out.at(0)) << '\n';
            return 5;
        }
        if (!resize_rgba(bars,1,6,1,1,out) || out != Image{85,85,85,255}) return 6;
        std::rotate(bars.begin(),bars.begin()+4,bars.end());
    }
    // A 3:2 reduction splits the middle pixel equally between the two outputs.
    Image ramp{0,0,0,255,60,30,0,255,240,120,0,255};
    if (!resize_rgba(ramp,3,1,2,2,out) || out != Image{20,10,0,255,180,90,0,255,20,10,0,255,180,90,0,255}) return 7;
    if (!resize_rgba(ramp,1,3,2,2,out) || out != Image{20,10,0,255,20,10,0,255,180,90,0,255,180,90,0,255}) return 8;
    // Transparent colors must not bleed into opaque pixels during reduction.
    Image edge{255,0,0,0,0,0,255,255};
    if (!resize_rgba(edge,2,1,1,1,edge) || edge != Image{0,0,255,128}) return 9;
    if (!resize_rgba(Image{5,6,7,0,8,9,10,0},1,2,1,1,out) || out != Image{0,0,0,0}) return 10;
    if (!resize_rgba(bars,3,2,1,1,out) || out != Image{85,85,85,255}) return 11;
    return 0;
}
