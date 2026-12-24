#pragma once
#include <cstdint>
#include <vector>
namespace mtb::model {
// 80 MiB of preview vertices and 12 MiB of indices at the upper bounds.
inline constexpr unsigned maxPreviewVertices=1000000;
inline constexpr unsigned maxPreviewTriangles=1000000;
struct Texture {
 unsigned width=0,height=0;
 std::vector<std::uint8_t> rgba;
};
// Texture indices are one-based. Zero selects the untextured material.
struct Surface {
 float r=.43f,g=.54f,b=.70f,metal=0,roughness=.72f;
 unsigned colorMap=0,normalMap=0;
 float normalScale=1;
 unsigned mrMap=0,aoMap=0;
 float aoStrength=1;
 unsigned material=0; // one-based glTF material, 0 for the default
};
struct Vertex {float x,y,z;Surface surface;float u=0,v=0,nx=0,ny=0,nz=0;};
static_assert(sizeof(Vertex)==20*sizeof(float));
}
