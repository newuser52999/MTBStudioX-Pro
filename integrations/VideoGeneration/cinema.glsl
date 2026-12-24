// Shared Y-up scene. Planar projection onto the same ground used by native IK.
uniform vec3 sun, eye;
uniform float travel, scale;
vec2 shadowUV(vec3 p) {
    return (p.xz - vec2(0.,travel))/(10.*scale) + vec2(.79,.65);
}
#ifdef VERTEX
#ifdef LAND
uniform mat4 inverseVP;
out vec3 ray;
void main() {
    vec2 xy=vec2(gl_VertexID==1?3.:-1.,gl_VertexID==2?3.:-1.);
    vec4 farPoint=inverseVP*vec4(xy,1.,1.);
    ray=farPoint.xyz/farPoint.w-eye;
    gl_Position=vec4(xy,0.,1.);
}
#else
in vec3 point;
in float joint;
uniform mat4 bones[52];
#ifdef WEIGHTED_SKIN
in vec2 influence;
#endif
mat4 skinMatrix() {
    mat4 primary = bones[int(joint)];
#ifdef WEIGHTED_SKIN
    if (influence.y > 0.) {
        return primary * (1. - influence.y) + bones[int(influence.x)] * influence.y;
    }
#endif
    return primary;
}
#ifdef CAST
void main() {
    vec3 p=(skinMatrix()*vec4(point,1.)).xyz;
    p-=sun*p.y/sun.y;
    gl_Position=vec4(shadowUV(p)*2.-1.,0.,1.);
}
#else
uniform mat4 vp;
in vec3 normal, color;
in vec2 surface;
out vec3 world, n, albedo;
out vec2 finish;
void main() {
    mat4 skin=skinMatrix();
    world=(skin*vec4(point,1.)).xyz;
    n=mat3(skin)*normal;
    albedo=color;
    finish=surface;
    gl_Position=vp*vec4(world,1.);
}
#endif
#endif
#endif

#ifdef FRAGMENT
out vec4 result;
vec3 grade(vec3 x) {
    // Filmic shoulder with a cool lifted black.
    x=max(x,vec3(0.))+.005*vec3(.45,.85,1.6);
    return pow(clamp(x*(2.51*x+.03)/(x*(2.43*x+.59)+.14),0.,1.),vec3(.45455));
}
const vec3 haze=vec3(1.25,.54,.24);
const vec3 blue=vec3(.014,.084,.17);
vec3 sky(vec3 d) {
    float s=max(0.,dot(d,sun));
    vec3 tint=mix(haze,blue,smoothstep(-.1,.37,d.y));
    return tint+vec3(1.,.6,.25)*(.42*pow(s,14.)+1.3*pow(s,240.)+6.*smoothstep(.9987,.9989,s));
}
#ifdef CAST
void main() { result=vec4(1.); }
#endif
#ifdef LAND
uniform sampler2D field, shade;
in vec3 ray;
float noise2(vec2 p) {
    vec2 u=fract(p);
    return textureLod(field,(floor(p)+u*u*(3.-2.*u)+.5)/256.,0.).r;
}
float fbm(vec2 p) {
    return .52*noise2(p)+.27*noise2(p*2.11)+.14*noise2(p*4.52)+.07*noise2(p*9.13);
}
void main() {
    vec3 d=normalize(ray);
    vec3 c=sky(d);
    vec2 az=normalize(d.xz);
    float cloud=fbm(az*vec2(6.,8.)+vec2(1.,32.)*d.y);
    c+=smoothstep(.52,.84,cloud)*vec3(.55,.31,.18)*smoothstep(.03,.2,d.y);
    // Distant, overlapping sandstone ridges. Directional sampling avoids
    // a longitude seam during the orbit.

    for(int i=0;i<4;i++) {
        float k=float(i);
        vec2 q=az*(7.+4.*k)+k*19.;
        float cliff=smoothstep(.37,.65,fbm(q));
        float ridge=(.036+.145*cliff+.048*fbm(5.*q))*(1.-.21*k)-.008*k;
        vec3 rock=mix(vec3(.71,.298,.159),vec3(.149,.051,.054),k/3.);
        float strata=fbm(q*vec2(3.,1.)+vec2(1.,54.)*d.y);
        float edge=fbm(q*15.+d.y*6.);
        rock*=.47+.42*strata+.36*edge;
        rock=mix(rock,haze,.29*smoothstep(.0,.12,ridge-d.y));
        c=mix(c,rock,1.-smoothstep(ridge-.001,ridge+.001,d.y));

    }
    if(d.y<0.) {
        vec3 p=eye-d*(eye.y/d.y);
        vec2 q=p.xz;
        float distanceToEye=length(p-eye);
        float variation=fbm(.85*q);
        float ripples=sin(q.x*21.+9.*variation+q.y*3.);
        float terrain=.6+.49*variation+.065*ripples*exp(-.09*distanceToEye);
        terrain+=.12*(texture(field,q*.54).x-.5);
        vec3 sand=mix(vec3(.36,.083,.042),vec3(.94,.345,.126),fbm(q*.16))*terrain;
        vec2 uv=shadowUV(p);
        float mask=0.;
        for(int i=-1;i<=1;i++) for(int j=-1;j<=1;j++)
            mask+=texture(shade,uv+vec2(i,j)*.0017).r/9.;
        sand*=mix(vec3(1.),vec3(.134,.216,.42),mask);
        vec2 r=(q-vec2(0.,travel))/scale;
        sand*=1.-.49*exp(-dot(r,r)*4.);
        sand=mix(sand,haze,1.-exp(-.018*distanceToEye));
        c=mix(c,sand,smoothstep(.002,.024,-d.y));
    }
    result=vec4(grade(c),1.);
}
#endif
#ifdef ACTOR
in vec3 world, n, albedo;
in vec2 finish;
void main() {
    vec3 N=normalize(n), V=normalize(eye-world);
    vec3 R=reflect(-V,N);
    float rim=pow(clamp(1.-dot(N,V),0.,1.),3.);
    float diffuse=max(0.,dot(N,sun));
    vec3 fill=mix(vec3(.55,.25,.18),vec3(.51,.71,.93),N.y*.5+.5);
    vec3 c=albedo*(fill*.72+vec3(2.3,1.72,1.21)*diffuse);
    c+=vec3(1.,.75,.53)*(.4*pow(max(0.,dot(R,sun)),24.)+rim*(.09+diffuse));
    if(finish.x>.5) {
        float edge=smoothstep(-.08,.09,R.y);
        vec3 reflected=mix(vec3(.112,.037,.006),sky(R)*vec3(.85,.54,.21),edge);
        c=albedo+reflected*(.4+rim)+vec3(.07,.17,.23)*max(0.,R.y);
        c+=vec3(1.,.58,.18)*pow(max(0.,dot(R,sun)),85.);
    }
    if(finish.y>.5) c=albedo*3.;
    result=vec4(grade(c),1.);
}
#endif
#endif
