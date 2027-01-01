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
out float elevation;
void main() {
    vec3 p=(skinMatrix()*vec4(point,1.)).xyz;
    elevation=clamp(p.y/(2.4*scale),0.,1.);
    p-=sun*p.y/sun.y;
    gl_Position=vec4(shadowUV(p)*2.-1.,1.-2.*elevation,1.);
}
#else
uniform mat4 vp;
in vec3 normal, color;
in vec2 surface;
in vec4 cloth; // Studio outfit: direction around the bone (x, z), v, garment (0 none, 1 top, 2 bottoms)
out vec3 world, n, albedo, rest;
out vec4 clothing;
out vec2 finish;
void main() {
    mat4 skin=skinMatrix();
    world=(skin*vec4(point,1.)).xyz;
    n=mat3(skin)*normal;
    rest=point;
    albedo=color;
    finish=surface;
    clothing=cloth;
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
const vec3 haze=vec3(.82,.426,.237);
const vec3 blue=vec3(.022,.075,.144);
vec3 sky(vec3 d) {
    float s=max(0.,dot(d,sun));
    vec3 tint=mix(haze,blue,smoothstep(-.1,.37,d.y));
    return tint+vec3(1.,.6,.25)*(.42*pow(s,14.)+1.3*pow(s,240.)+6.*smoothstep(.9987,.9989,s));
}
#ifdef CAST
in float elevation;
void main() {
    float fine=fract(elevation*255.);
    result=vec4(1.,elevation-fine/255.,fine,1.);
}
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
    vec2 az=d.xz/max(length(d.xz),.001);
    vec2 skyUV=d.xz/(.24+max(.0,d.y));
    float cloud=fbm(skyUV*vec2(3.,6.)+fbm(skyUV*5.));
    c+=smoothstep(.52,.84,cloud)*vec3(.107,.093,.084)*smoothstep(.03,.2,d.y);
    // Distant, overlapping sandstone ridges. Directional sampling avoids
    // a longitude seam during the orbit.

    if(d.y<.15)for(int i=0;i<4;i++) {
        float k=float(i);
        vec2 q=az*(7.+4.*k)+k*19.;
        float cliff=smoothstep(.34,.69,fbm(q));
        float ridge=(.027+.089*cliff+.023*fbm(5.*q))*(1.-.21*k)-.008*k;
        vec3 rock=mix(vec3(.71,.298,.159),vec3(.149,.051,.054),k/3.);
        float strata=fbm(q*vec2(6.,2.)+vec2(20.,120.)*d.y);
        float facets=fbm(q*8.+d.y*20.+strata*.85);
        float edge=fbm(q*3.+d.y*48.);
        float ledge=sin(550.*d.y+8.*edge+3.*strata);
        rock*=.27+.37*strata+.21*edge+.62*max(0.,facets-.45)+.043*ledge;
        rock=mix(rock,haze,.098+.138*(3.-k));
        rock=mix(rock,haze,.29*smoothstep(.0,.12,ridge-d.y));
        c=mix(c,rock,1.-smoothstep(ridge-.001,ridge+.001,d.y));

    }
    if(d.y<-.002) {
        vec3 p=eye-d*(eye.y/d.y);
        vec2 q=p.xz;
        float distanceToEye=length(p-eye);
        // Project a granular height field onto the IK plane. Mip filtering
        // and footprint fades remove high-frequency detail at the horizon.
        float spread=max(length(dFdx(q)),length(dFdy(q)));
        float variation=fbm(.85*q);
        float ripples=sin(q.x*26.+14.*variation+q.y*5.);
        float fade=1.-smoothstep(.009,.13,spread);
        float grit=texture(field,q*.61).r-.5;
        float coarse=texture(field,mat2(.83,.558,-.558,.83)*q*.093).r-.5;
        float h=.012*variation+.0022*ripples+.008*coarse+.003*grit;
        vec3 normal=cross(dFdx(vec3(q.x,h,q.y)),dFdy(vec3(q.x,h,q.y)));
        float light=dot(normalize(normal*sign(normal.y)+vec3(0.,1.e-10,0.)),sun);
        float terrain=(.40+.7*variation+.11*ripples*fade+.36*grit+.32*coarse);
        terrain*=mix(1.,clamp(.46+1.7*light,.29,1.78),fade);
        vec3 sand=mix(vec3(.145,.043,.026),vec3(.69,.278,.121),fbm(q*.16))*terrain;
        // Scattered mineral fragments with a lit bevel and a down-sun shadow.
        vec2 cell=mat2(.94,.342,-.342,.94)*q*4.2;
        float seed=noise2(floor(cell));
        vec2 uvStone=(fract(cell)-.5)+.54*vec2(fract(seed*17.)-.5,fract(seed*51.)-.5);
        float size=.042+.15*fract(seed*139.);
        float visible=fade*smoothstep(.71,.84,seed);
        float dist=length(uvStone*vec2(1.,1.22))+.068*coarse;
        float aa=clamp(2.*spread,.005,.12);
        float stone=visible*(1.-smoothstep(size-aa,size+aa,dist));
        float shadeStone=1.-smoothstep(.03,size+.074,length((uvStone+size*vec2(.64,.31))*vec2(.78,1.3)));
        sand*=1.-.66*shadeStone*visible;
        sand=mix(sand,vec3(.198,.078,.044)*(.54+1.6*max(0.,dot(uvStone/size,sun.xz))+.52*grit),stone);
        vec2 uv=shadowUV(p);
        float mask=0.;
        for(int i=-1;i<=1;i++) for(int j=-1;j<=1;j++)
            mask+=texture(shade,uv+vec2(i,j)*.0017).r/9.;
        sand*=mix(vec3(1.),vec3(.134,.216,.42),mask);
        vec2 r=(q-vec2(0.,travel))/scale;
        sand*=1.-.57*exp(-dot(r,r)*4.);
        sand=mix(sand,haze,1.-exp(-.018*distanceToEye));
        c=mix(c,sand,smoothstep(.002,.024,-d.y));
    }
    result=vec4(grade(c),1.);
}
#endif
#ifdef ACTOR
uniform sampler2D field, shade, skinMap, skinNormal, outfitTop, outfitBottoms;
uniform bool outfitOn;
in vec3 world, n, albedo, rest;
in vec4 clothing;
in vec2 finish;
const float pi=3.14159265;

// Compare receiver height with the nearest surface on the projected sun ray.
// Bias follows the surface slope. The depth map is independent of the camera.
float visibility(vec3 p,vec3 N,float nl) {
    p+=N*scale*(.002+.012*(1.-nl));
    vec2 st=shadowUV(p-sun*(p.y/sun.y));
    float receiver=p.y/scale+.006+.009*(1.-nl);
    vec2 stepUV=1./vec2(textureSize(shade,0));
    vec2 grid=st/stepUV-.5;
    vec2 center=floor(grid);
    vec2 weight=fract(grid);
    float sum=0.;
    for(int i=-1;i<=2;i++) for(int j=-1;j<=2;j++){
        vec2 sampleUV=(center+vec2(i,j)+.5)*stepUV;
        vec2 w=clamp(2.-abs(vec2(i,j)-weight),0.,1.);
        vec2 h=textureLod(shade,sampleUV,0.).gb;
        float top=2.4*(h.x+h.y/255.);
        sum+=w.x*w.y*smoothstep(.0,.015,top-receiver);
    }
    return 1.-sum/9.;
}
vec3 fresnel(vec3 f0,float cosine) {
    return f0+(1.-f0)*pow(clamp(1.-cosine,0.,1.),5.);
}
// Visible-normal GGX with height-correlated Smith masking.
vec3 specular(vec3 N,vec3 V,vec3 L,vec3 f0,float rough) {
    vec3 H=normalize(L+V);
    float nl=max(dot(N,L),0.),nv=max(dot(N,V),.001);
    float nh=max(dot(N,H),0.),vh=max(dot(V,H),0.);
    float a2=rough*rough*rough*rough;
    float term=nh*nh*(a2-1.)+1.;
    float D=a2/(pi*term*term);
    float G=.5/max(.0001,nl*sqrt(nv*nv*(1.-a2)+a2)+nv*sqrt(nl*nl*(1.-a2)+a2));
    return fresnel(f0,vh)*D*G*nl;
}
// Approximate the horizon and bright cloud bank in the curved visor.
vec3 environment(vec3 r,float rough) {
    vec2 az=r.xz/max(length(r.xz),.001);
    float ridge=.10+.093*sin(az.x*10.+az.y*13.)+.032*sin(az.y*45.+az.x*62.);
    float blur=.005+rough*rough*.65;
    float d=r.y-ridge;
    vec3 env=mix(vec3(.078,.048,.027),sky(r),smoothstep(-blur,blur,d));
    env=mix(env,vec3(.41,.21,.095),1.-smoothstep(-.17-blur,-.08+blur,r.y));
    env+=vec3(.24,.29,.39)*exp(-abs(r.y-.32)*10.)*smoothstep(.15,.6,az.y);
    return env;
}
void main() {
    vec3 N=normalize(n), V=normalize(eye-world);
    int surfaceID=int(floor(finish.x+.5));
    bool visor=surfaceID==1, cloth=surfaceID==3;
    // Older Python meshes supply a glass flag and an emissive flag.
    bool lit=surfaceID==5 || finish.y>.99;
    float rough=finish.y>0. && finish.y<.99?finish.y:(visor?.105:.32);
    float metallic=surfaceID==0?.12:visor?.88:surfaceID==2?.92:surfaceID==6?.85:surfaceID==10?.15:0.;
    // Object-space grain and filtered weave stay attached to the moving rig.
    vec2 uv=(rest.xy+rest.z*vec2(.64,-.81))/scale;
    float grain=texture(field,uv*1.8).r-.5;
    float mottle=texture(field,uv*.12).r-.5;
    float width=max(fwidth(uv.x),fwidth(uv.y));
    float weave=sin(uv.x*1170.)*sin(uv.y*1350.)*(1.-smoothstep(.0006,.0025,width));
    float dirt=texture(field,uv*.045+vec2(.31,.66)).r;
    float dust=smoothstep(.54,.95,dirt+.21*grain)*(1.-smoothstep(.06,.95,rest.y/scale));
    vec3 base=albedo*(1.+grain*.22+mottle*.18+(cloth?.37*weave:0.));
    // Same procedural image and UVs as the exported GLB's outfit primitives.
    if(outfitOn&&clothing.w>.5){
        // The direction interpolates through the seam; u comes from it per
        // fragment and its derivatives are unwrapped, as the GLB's welds are.
        vec2 st=vec2(2.*(atan(clothing.x,clothing.y)/(2.*pi)+.5),clothing.z);
        vec2 gx=dFdx(st),gy=dFdy(st);
        gx.x-=2.*floor(gx.x/2.+.5);gy.x-=2.*floor(gy.x/2.+.5);
        vec3 t=clothing.w>1.5?textureGrad(outfitBottoms,st,gx,gy).rgb:textureGrad(outfitTop,st,gx,gy).rgb;
        base=pow(t,vec3(2.2))*(1.+grain*.22+mottle*.18);
    }
    if(!visor)base=mix(base,vec3(.32,.12,.048),dust*.43);
    rough=clamp(rough+.123*grain+.086*mottle+.2*dust,.09,.94);
    bool skin=surfaceID==7, eyeSurface=surfaceID==8, hair=surfaceID==9;
    // UV derivatives produce a tangent frame independent of the joint pose.
    vec3 dpdx=dFdx(world),dpdy=dFdy(world);
    vec2 uvx=dFdx(albedo.xy),uvy=dFdy(albedo.xy);
    if(skin){
        vec2 st=albedo.xy;
        vec3 tint=textureGrad(skinMap,st,uvx,uvy).rgb;
        base=pow(tint,vec3(2.2))*vec3(.72,.62,.54);
        // Darken the lash line and the recess beneath the brow.
        vec2 orbit=vec2(abs(st.x-.5)-.072,st.y-.287);
        float crease=exp(-dot(orbit*vec2(26.,36.),orbit*vec2(26.,36.)));
        float lashes=exp(-abs(orbit.y)*440.)*(1.-smoothstep(.018,.037,abs(orbit.x)));
        base*=albedo.z*(1.-.48*crease-.47*lashes);
        vec3 detail=textureGrad(skinNormal,st,uvx,uvy).xyz*2.-1.;
        vec3 a=cross(dpdy,N), b=cross(N,dpdx);
        vec3 T=a*uvx.x+b*uvy.x, B=a*uvx.y+b*uvy.y;
        float strength=.61*inversesqrt(max(1e-22,max(dot(T,T),dot(B,B))));
        N=normalize(N*max(.32,detail.z)+(T*detail.x-B*detail.y)*strength);
        rough=clamp(.53+.095*mottle+.076*grain,.42,.67);
    }
    vec3 R=reflect(-V,N);
    float nv=max(dot(N,V),.001),nl=max(0.,dot(N,sun));
    float shadow=visibility(world,N,nl)*smoothstep(0.,.14,nl);
    vec3 f0=mix(vec3(.04),base,metallic);
    vec3 F=fresnel(f0,nv);
    vec3 bounce=mix(vec3(.315,.109,.055),vec3(.295,.445,.67),.5+.5*N.y);
    float edge=pow(clamp(1.-nv,0.,1.),3.);
    vec3 key=vec3(6.4,4.85,3.65);
    vec3 diffuse=(1.-F)*(1.-metallic)*base;
    vec3 c=diffuse*(bounce+shadow*nl*key/pi);
    c+=shadow*key*specular(N,V,sun,f0,rough);
    // Broad, cool fill on the camera side and a warm silhouette.
    vec3 soft=normalize(vec3(-.65,.89,.6));
    c+=vec3(.42,.58,.78)*(.42*diffuse*max(dot(N,soft),0.)+specular(N,V,soft,f0,max(.37,rough))*.42);
    c+=F*environment(R,rough)*(1.-.76*rough);
    if(cloth){
        float fold=sin(142.*uv.y+sin(uv.x*52.)*1.7+mottle*1.2);
        c*=1.+.09*fold+.16*grain;
        c+=base*edge*.45;
    }
    if(visor) {
        c+=vec3(.022,.061,.095)*max(R.y,0.);
        c+=vec3(.16,.24,.37)*smoothstep(.67,1.,dot(R,soft))*.42;
    }
    if(skin){
        // Approximate shallow scattering at the terminator and through ears.
        float wrap=clamp((dot(N,sun)+.46)/1.46,0.,1.);
        vec3 scatter=vec3(.87,.31,.16)*base*wrap*(1.-nl);
        float rim=pow(max(0.,dot(V,-sun)),4.)*edge;
        c+=scatter+vec3(.31,.052,.018)*rim+base*vec3(.18,.112,.09);
    }
    if(eyeSurface){
        c*=.46;
        c+=vec3(1.,.94,.88)*smoothstep(.984,.999,dot(R,soft))*.58;
        c+=vec3(1.,.97,.96)*smoothstep(.985,.999,dot(N,normalize(V+vec3(.2,.31,0.))))*.8;
    }
    if(hair){
        c+=base*.24+vec3(.22,.145,.096)*edge*max(0.,dot(N,sun));
    }
    if(lit)c=albedo*4.;
    result=vec4(grade(c),1.);
}
#endif
#endif
