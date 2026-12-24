#version 440
#extension GL_GOOGLE_include_directive : require
#include "material.glsl"
layout(location=0) in vec3 pos;
layout(location=1) in vec3 n;
layout(location=2) in vec2 uv;
layout(location=3) in vec2 mr;
layout(location=4) in vec2 bump;
layout(location=5) in vec2 ao;
layout(location=6) in vec2 emitCoord;
layout(location=7) in vec3 projected;
layout(std140,binding=0) uniform Scene {
    mat4 mvp;
    mat4 light;
    vec4 eye;
    vec4 sun;
    vec4 settings; // texel size, framebuffer Y sign, textures, shadows
} scene;
layout(binding=3) uniform sampler2D mrMap;
layout(binding=4) uniform sampler2D normalMap;
layout(binding=5) uniform sampler2D aoMap;
layout(binding=6) uniform sampler2D emissionMap;
layout(binding=7) uniform sampler2D shadowMap;
layout(location=0) out vec4 color;

float visibility(float nl) {
    if (scene.settings.w == 0 || any(greaterThan(abs(projected),vec3(1)))) return 1.0;
    vec2 st = .5 + projected.xy * vec2(.5,scene.settings.y*.5);
    float z = .5 + projected.z*.5 - (.001 + .005 * (1.0 - nl));
    float lit = 0;
    for (int i=-1; i<=1; ++i) for (int j=-1; j<=1; ++j) {
        vec2 depth = texture(shadowMap,st+vec2(i,j)*scene.settings.x).rg;
        lit += step(z,depth.x+depth.y/255.0);
    }
    return lit/9.0;
}

vec3 surfaceNormal(vec3 N) {
    // Construct a tangent frame from the posed triangle and this map's UVs.
    vec3 dx=dFdx(pos), dy=dFdy(pos);
    vec2 du=dFdx(bump), dv=dFdy(bump);
    float det=du.x*dv.y-du.y*dv.x;
    vec3 T=(dx*dv.y-dy*du.y)*sign(det);
    T-=N*dot(N,T);
    if (dot(T,T)<1e-20 || mat.factors.z==0 || scene.settings.z==0) return N;
    T=normalize(T);
    vec3 B=cross(N,T)*sign(dot(cross(N,T),dy*du.x-dx*dv.x)*det);
    vec3 m=texture(normalMap,bump).xyz*2.0-1.0;
    return normalize(N*m.z + (T*m.x+B*m.y)*mat.factors.z);
}

vec3 linearRGB(vec3 c) {
    return mix(c/12.92,pow((c+.055)/1.055,vec3(2.4)),step(.04045,c));
}
vec3 displayRGB(vec3 c) {
    c=clamp(c*(2.51*c+.03)/(c*(2.43*c+.59)+.14),0.0,1.0);
    return mix(12.92*c,1.055*pow(c,vec3(1.0/2.4))-.055,step(.0031308,c));
}

void main() {
    if (mat.flags.w>0) {
        color=vec4(0,0,0,.64*(1.0-visibility(.7)));
        return;
    }
    vec4 tex=texture(baseMap,uv);
    float alpha=coverage(mat.base.a*tex.a);
    vec3 N=surfaceNormal(normalize(n));
    if (!gl_FrontFacing) N=-N;
    vec3 L=scene.sun.xyz,V=scene.eye.xyz,H=normalize(L+V);
    vec3 base=mat.base.rgb, glow=mat.emission.rgb;
    vec2 material=mat.factors.xy;
    float occlusion=1.0;
    if (scene.settings.z>0) {
        base*=linearRGB(tex.rgb);
        material*=texture(mrMap,mr).bg;
        occlusion=mix(1.0,texture(aoMap,ao).r,mat.factors.w);
        glow*=linearRGB(texture(emissionMap,emitCoord).rgb);
    }
    float metal=material.x, rough=max(.08,material.y);
    float nl=max(0.0,dot(N,L)),nv=max(.001,dot(N,V)),nh=max(0.0,dot(N,H));
    // GGX distribution, Smith visibility and Schlick Fresnel.
    float a2=rough*rough*rough*rough;
    float f=nh*nh*(a2-1.0)+1.0;
    float D=a2/(3.141593*f*f);
    float G=.5/max(.0001,nl*sqrt(nv*nv*(1.0-a2)+a2)+nv*sqrt(nl*nl*(1.0-a2)+a2));
    vec3 F0=mix(vec3(.04),base,metal);
    vec3 F=F0+(1.0-F0)*pow(1.0-clamp(dot(V,H),0.0,1.0),5.0);
    vec3 diffuse=(1.0-metal)*(1.0-F)*base;
    vec3 direct=(diffuse/3.141593+D*G*F)*nl*vec3(3.7,3.36,3.02)*visibility(nl);
    vec3 sky=mix(vec3(.13,.105,.105),vec3(.48,.62,.89),N.y*.5+.5);
    vec3 R=reflect(-V,N);
    vec3 env=mix(vec3(.07,.055,.06),vec3(.61,.79,1.1),smoothstep(-.25,.5,R.y));
    env+=vec3(.8,1.2,1.7)*pow(max(dot(R,normalize(vec3(.55,.46,-.7))),0.0),mix(80.0,3.0,rough));
    vec3 reflected=F0+(max(vec3(1.0-rough),F0)-F0)*pow(1.0-min(nv,1.0),5.0);
    vec3 indirect=(sky*diffuse+env*reflected*(1.0-.6*rough))*occlusion;
    color=vec4(displayRGB(direct+indirect+glow)*alpha,alpha);
}
