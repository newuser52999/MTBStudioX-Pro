#version 440
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 baseUV;
layout(location=3) in vec2 mrUV;
layout(location=4) in vec2 normalUV;
layout(location=5) in vec2 aoUV;
layout(location=6) in vec2 emitUV;
layout(std140,binding=0) uniform Scene {
    mat4 mvp;
    mat4 light;
    vec4 eye;
    vec4 sun;
    vec4 settings;
} scene;

layout(location=0) out vec3 pos;
layout(location=1) out vec3 n;
layout(location=2) out vec2 uv;
layout(location=3) out vec2 mr;
layout(location=4) out vec2 bump;
layout(location=5) out vec2 ao;
layout(location=6) out vec2 emitCoord;
layout(location=7) out vec3 projected;

void main() {
    gl_Position = scene.mvp * vec4(position, 1);
    projected = (scene.light * vec4(position, 1)).xyz;
    pos = position;
    n = normal;
    uv = baseUV;
    mr = mrUV;
    bump = normalUV;
    ao = aoUV;
    emitCoord = emitUV;
}
