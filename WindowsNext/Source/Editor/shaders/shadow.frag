#version 440
#extension GL_GOOGLE_include_directive : require
#include "material.glsl"
layout(location=2) in vec2 uv;
layout(location=7) in vec3 projected;
layout(location=0) out vec4 color;
void main() {
    float alpha = coverage(mat.base.a * texture(baseMap,uv).a);
    // Stable spatial coverage for translucent strands in the light's view.
    float threshold = fract(dot(floor(gl_FragCoord.xy),vec2(.75487766,.56984029)));
    if (alpha <= threshold) discard;
    float z = clamp(.5 + .5 * projected.z, 0.0, 1.0) * 255.0;
    color = vec4(floor(z)/255.0,fract(z),0,1);
}
