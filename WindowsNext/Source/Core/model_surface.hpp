#pragma once
namespace mtb::model {
// Linear glTF factors. Neutral clay for a primitive without an authored material.
struct Surface {float r=.43f,g=.54f,b=.70f,metal=0,roughness=.72f;};
struct Vertex {float x,y,z;Surface surface;};
static_assert(sizeof(Vertex)==8*sizeof(float));
}
