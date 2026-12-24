// Shared C++ / HLSL. Unit directions, world distances in metres. All paths
// terminate after at most one reflected ray and one visibility ray.
struct Hit { float t; uint id; };

float noiseAt(float x,float y) RT_CONST {
    uint h=uint(int(floor(x)))*3266489917u+uint(int(floor(y)))*668265263u;
    h=(h^(h>>13))*2246822519u;
    return float((h^(h>>16))&65535u)*(1.f/65535.f);
}
float inverseAxis(float v) RT_CONST {
    return abs(v)>1.e-8f ? 1.f/v : (v<0.f ? -1.e8f : 1.e8f);
}
Hit shoot(float3 origin,float3 dir,float limit,bool anyHit) RT_CONST {
    Hit hit;
    hit.t=limit; hit.id=0xffffffffu;
    float3 inv=float3(inverseAxis(dir.x),inverseAxis(dir.y),inverseAxis(dir.z));
    uint cur=0;
    while(cur<cam.nodeCount){
        Node box=nodes[cur];
        float3 a=(box.lo-origin)*inv, b=(box.hi-origin)*inv;
        float3 enter=min(a,b), leave=max(a,b);
        float nearT=max(0.f,max(enter.x,max(enter.y,enter.z)));
        float farT=min(hit.t,min(leave.x,min(leave.y,leave.z)));
        if(nearT>farT){cur=box.end; continue;}
        ++cur;
        for(uint j=0;j<box.count;++j){
            uint id=box.start+j;
            Face f=faces[id];
            float3 h=cross(dir,f.v);
            float det=dot(f.u,h);
            if(abs(det)<1.e-10f)continue;
            float3 s=origin-f.a;
            float u=dot(s,h)/det;
            if(u<0.f || u>1.f)continue;
            float3 q=cross(s,f.u);
            float v=dot(dir,q)/det;
            if(v<0.f || u+v>1.f)continue;
            // Alpha test the branch cards in local barycentric coordinates.
            // The same holes transmit sun and are visible in reflections.
            if(f.kind==4u){
                float side=abs(2.f*u+v-1.f);
                float tooth=noiseAt(v*63.f+side*13.f,f.a.x*27.f+f.a.y);
                float tip=noiseAt(side*64.f,v*96.f);
                if(side>(1.f-v)*(.19f+.59f*tooth+.31f*tip))continue;
            }
            float t=dot(f.v,q)/det;
            if(t>.00015f && t<hit.t){
                hit.id=id; hit.t=t;
                if(anyHit)return hit;
            }
        }
    }
    return hit;
}
float3 unpackRGB(uint v) RT_CONST {
    float3 c=float3(float((v>>16)&255u),float((v>>8)&255u),float(v&255u))*(1.f/255.f);
    return c*c;
}
uint encodeChannel(float v) RT_CONST {
    // Compress bright highlights while preserving the middle range.
    v=max(v,0.f);
    if(v>.68f)v=.68f+.32f*(v-.68f)/(v-.36f);
    return uint(sqrt(saturate(v))*255.f+.5f);
}
float patch(float x,float y) RT_CONST {
    float i=floor(x),j=floor(y);
    float a=x-i,b=y-j;
    a=a*a*(3.f-2.f*a); b=b*b*(3.f-2.f*b);
    return (1.f-b)*((1.f-a)*noiseAt(i,j)+a*noiseAt(i+1.f,j))+
            b*((1.f-a)*noiseAt(i,j+1.f)+a*noiseAt(i+1.f,j+1.f));
}
float fresnel(float cosine) RT_CONST {
    float m=1.f-saturate(cosine);
    return m*m*m*m*m;
}
float3 skyAt(float3 dir) RT_CONST {
    float forward=max(.18f,dir.x*cam.cs+dir.y*cam.sn);
    float side=dir.y*cam.cs-dir.x*cam.sn;
    float u=saturate(.5f+.195f*cam.lens+.525f*side/forward);
    float v=saturate(.83f-.59f*dir.z*cam.focal/(cam.horizon*forward));
    if(dir.z<0.f)v=min(.985f,.83f-.45f*dir.z);
    float3 c=lerp(float3(.097f,.245f,.48f),float3(1.f,.56f,.22f),v);
    if(cam.skyWidth>1 && cam.skyHeight>1){
        uint x=uint(u*float(cam.skyWidth-1));
        uint y=uint(v*float(cam.skyHeight-1));
        c=unpackRGB(sky[y*cam.skyWidth+x]);
    }
    float dx=u-.68f,dy=v-.472f;
    float radius=dx*dx+dy*dy*.19f;
    return c+float3(1.f,.48f,.13f)*(.20f/(1.f+radius*450.f)+2.f/(1.f+radius*28000.f));
}
float3 faceColor(Face f) RT_CONST {
    float3 c=unpackRGB(f.paint);
    if(f.kind==3u)return c*4.f+float3(.24f,0.f,0.f);
    return c;
}
float3 bounce(float3 pos,float3 dir) RT_CONST {
    float dist=dir.z<-.0001f?min(72.f,-pos.z/dir.z):72.f;
    Hit r=shoot(pos,dir,dist,false);
    float3 env=dir.z<0.f?float3(.045f,.042f,.051f):skyAt(dir);
    if(r.id==0xffffffffu)return env;
    Face f=faces[r.id];
    float3 c=faceColor(f);
    if(f.kind==3u)c=c*2.f;
    return lerp(c,env,saturate(r.t*.012f));
}
#ifdef __cplusplus
// Additional diffuse transport for paused captures. Cosine sampling cancels
// the Lambertian cosine / pi term. Direct lighting at the first hit is handled
// by shadeRay. Subsequent hits gather sunlight, emission and environment light.
float3 indirect(float3 pos,float3 n,float3 sunDir,uint seed) const {
    auto uniform=[&seed](){
        seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
        return float(seed>>8)*(1.f/16777216.f);
    };
    float3 result(0,0,0),weight(1,1,1);
    for(int i=0;i<3;++i){
        const float r=sqrt(uniform()),angle=6.2831853f*uniform();
        const auto tangent=normalize(cross(n,abs(n.z)>.9f?float3(1,0,0):float3(0,0,1)));
        const float3 dir=tangent*(r*std::cos(angle))+cross(n,tangent)*(r*sin(angle))
                          +n*sqrt(max(0.f,1.f-r*r));
        const float plane=dir.z<-.0001f?-pos.z/dir.z:10000.f;
        const Hit h=shoot(pos,dir,min(plane,100.f),false);
        if(h.id==0xffffffffu && plane>100.f){
            result=result+weight*skyAt(dir);
            break;
        }
        pos=pos+dir*h.t;
        if(h.id==0xffffffffu){
            n=float3(0,0,1);
            weight=weight*float3(.034f,.048f,.063f);
        }else{
            const Face& f=faces[h.id];
            if(f.kind==3u){result=result+weight*faceColor(f);break;}
            n=normalize(cross(f.u,f.v));
            if(dot(n,dir)>0.f)n=n*(-1.f);
            weight=weight*unpackRGB(f.paint);
        }
        pos=pos+n*.0005f;
        float nl=saturate(dot(n,sunDir));
        if(nl>0 && shoot(pos,sunDir,54.f,true).id==0xffffffffu)
            result=result+weight*float3(1.f,.61f,.29f)*(nl*1.23f);
    }
    return result;
}
#endif
float3 ambientLight(float3 base,float3 pos,float3 n,float3 sunDir,uint seed) RT_CONST {
#ifdef __cplusplus
    if(seed!=0u)return base*.43f+indirect(pos,n,sunDir,seed)*.97f;
#endif
    float3 irradiance=lerp(cam.lower,cam.upper,.5f+.5f*n.z);
    return lerp(base,irradiance,cam.probeWeight);
}
float3 sunVector() RT_CONST {
    if(cam.stage!=0u)return normalize(float3(.58f,-.69f,.64f));
    return normalize(float3(cam.cs-cam.sunX*cam.sn,cam.sn+cam.sunX*cam.cs,
                            .606f*cam.horizon/cam.focal));
}
// Metallic-roughness BRDF. GGX normal distribution, Schlick Fresnel and
// height-correlated Smith masking. Return reflected radiance in linear light.
float3 surfaceLight(Face f,float3 n,float3 viewDir,float3 toLight,float3 incoming,float3 ambient) RT_CONST {
    float3 white=float3(1.f,1.f,1.f);
    float3 base=unpackRGB(f.paint);
    float rough=max(.09f,float(f.material&255u)/255.f);
    float metal=float((f.material>>8)&255u)/255.f;
    float nl=saturate(dot(n,toLight)),nv=max(.001f,dot(n,viewDir));
    float3 hv=viewDir+toLight;
    float3 halfway=hv*(1.f/sqrt(max(.000001f,dot(hv,hv))));
    float nh=saturate(dot(n,halfway));
    float a=rough*rough,aa=a*a;
    float d=nh*nh*(aa-1.f)+1.f;
    float distribution=aa/(3.14159265f*d*d);
    float visibility=.5f/max(.00001f,nl*sqrt(nv*nv*(1.f-aa)+aa)+nv*sqrt(nl*nl*(1.f-aa)+aa));
    float3 f0=lerp(white*.04f,base,metal);
    float3 fr=lerp(f0,white,fresnel(dot(viewDir,halfway)));
    float3 diffuse=base*(white-fr)*((1.f-metal)*.31830989f);
    float3 direct=(diffuse+fr*(distribution*visibility))*(incoming*nl);
    return direct+base*ambient*(1.f-.57f*metal);
}
float3 shadeRay(float px,float py,uint seed) RT_CONST {
    float3 origin=float3(cam.eyeX,cam.eyeY,cam.eyeZ);
    float right=(px-.5f*float(cam.width))/cam.focal;
    float3 ray=normalize(float3(cam.cs-right*cam.sn,cam.sn+right*cam.cs,(cam.horizon-py)/cam.focal));
    float ground=ray.z<-.00001f?-cam.eyeZ/ray.z:1.e6f;
    float limit=min(ground,120.f);
    Hit hit=shoot(origin,ray,limit,false);
    if(hit.id==0xffffffffu && ground>120.f)return skyAt(ray);
    float3 pos=origin+ray*hit.t;
    float3 sunDir=sunVector();
    float3 warm=float3(1.f,.61f,.29f);
    float3 haze=float3(.34f,.30f,.28f);
    float fog=saturate((hit.t-9.f)*.008f);
    if(hit.id!=0xffffffffu){
        Face f=faces[hit.id];
        float3 n=normalize(cross(f.u,f.v));
        if(dot(n,ray)>0.f)n=n*(-1.f);
        float3 c=faceColor(f);
        if(f.kind!=3u){
            float ndl=saturate(dot(n,sunDir));
            float3 start=pos+n*.0005f;
            if(ndl>0.f && shoot(start,sunDir,50.f,true).id!=0xffffffffu)ndl=0.f;
            float ambient=.63f+.22f*n.z;
            float3 indirectLight=ambientLight(float3(ambient,ambient,ambient+.08f),start,n,sunDir,seed);
            c=surfaceLight(f,n,ray*(-1.f),sunDir,warm*(ndl>0.f?5.2f:0.f),indirectLight);
            if(cam.stage!=0u){
                float3 fill=normalize(float3(-.67f,.45f,.42f));
                c=c+surfaceLight(f,n,ray*(-1.f),fill,float3(.86f,1.32f,1.75f),float3(0.f,0.f,0.f));
            }
            if(f.kind==4u){
                float needle=noiseAt(pos.y*53.f+pos.x*47.f,pos.z*93.f);
                float rim=needle*needle*needle*ndl;
                c=c*(.34f+needle)+float3(.172f,.092f,.017f)*rim;
                fog=fog*.63f;
            }
            if(f.kind==1u || f.kind==2u || f.kind==5u || f.kind==9u){
                float3 dir=reflect(ray,n);
                float3 env=bounce(start,dir);
                float base=f.kind==2u?.51f:(f.kind==5u?.32f:.12f);
                float spec=base+(.91f-base)*fresnel(-dot(n,ray));
                c=lerp(c,env,spec);
                float glint=1.f-saturate(dot(dir,sunDir));
                c=c+warm*(ndl*2.4f/(1.f+glint*380.f));
            }
        }
        // Lens scatter around the rear light strip. Geometric visibility and
        // emissive reflections are evaluated separately from this optical glow.
        if(cam.stage==0u && hit.t>5.f && hit.t<7.f){
            float lx=(abs(px-cam.lampX)/cam.lampZ-.49f);
            float ly=(py-cam.lampY)/cam.lampZ;
            float halo=saturate(1.f-lx*lx*9.f-ly*ly*53.f);
            c=c+float3(.92f,.018f,.006f)*(halo*halo*cam.lampPower);
        }
        return lerp(c,haze,fog*.79f);
    }
    if(cam.stage!=0u){
        float3 start=float3(pos.x,pos.y,.001f);
        float lit=shoot(start,sunDir,45.f,true).id==0xffffffffu?1.f:0.f;
        float3 base=float3(.059f,.081f,.112f);
        float seam=min(abs(pos.x-floor(pos.x+.5f)),abs(pos.y-floor(pos.y+.5f)));
        float grain=patch(pos.x*13.f,pos.y*16.f);
        base=base*(.82f+.31f*grain);
        if(seam<.008f)base=base*.36f;
        float3 c=base*(ambientLight(float3(.41f,.47f,.55f),start,float3(0.f,0.f,1.f),sunDir,seed)+warm*(lit*.83f));
        float3 reflection=bounce(start,float3(ray.x,ray.y,-ray.z));
        c=lerp(c,reflection,(.047f+.39f*fresnel(-ray.z))*(.62f+.38f*grain));
        return lerp(c,haze,fog);
    }
    float y=pos.y-cam.amplitude*sin(cam.phase+pos.x*cam.frequency);
    float lane=abs(y);
    float grain=noiseAt(pos.x*64.f,pos.y*64.f)-.5f;
    if(lane>=5.19f){
        float3 grass=float3(.045f,.065f,.029f)*(.94f+grain*.6f);
        return lerp(grass,skyAt(ray),saturate((ground-13.f)*.063f));
    }
    float3 start=float3(pos.x,pos.y,.001f);
    Hit blocker=shoot(start,sunDir,54.f,true);
    float lit=blocker.id==0xffffffffu?1.f:0.f;
    float tire=abs(abs(lane-(lane>1.325f?2.65f:0.f))-.62f);
    float worn=saturate(1.f-4.f*tire);
    float detail=saturate(1.3f-ground*.055f);
    float wet=patch(pos.x*.58f,pos.y*1.4f)*.72f+patch(pos.x*2.5f,pos.y*4.f)*.28f;
    float pool=saturate((wet-.35f)*3.4f-.31f*worn);
    float3 base=float3(.022f,.031f,.048f)*((1.f+grain*detail*.65f)*(1.f-.29f*worn));
    if(lane>4.7f)base=int(floor(pos.x+160.f))%3==0?float3(.59f,.028f,.012f):float3(.68f,.66f,.58f);
    else if((lane>4.43f && lane<4.56f) ||
            (abs(lane-1.325f)<.049f && int(floor(pos.x+160.f))%6<3))
        base=float3(.64f,.61f,.52f)*(.86f+grain*detail*.28f);
    if(pos.x>=120.f && pos.x<121.f && lane<4.7f)
        base=((int((y+6.f)*2.f)+int((pos.x-120.f)*2.f))&1)==0?float3(.82f,.79f,.68f):float3(.01f,.01f,.01f);
    base=base*(ambientLight(float3(.52f,.55f,.63f),start,float3(0.f,0.f,1.f),sunDir,seed)+warm*(lit*.64f));
    float ripple=(1.f-pool*.84f)*detail;
    float dx=(patch(pos.x*33.f,pos.y*9.f)-.5f)*.056f*ripple;
    float dy=grain*.028f*ripple;
    float3 reflected=reflect(ray,normalize(float3(dx,dy,1.f)));
    float3 env=bounce(start,reflected);
    float spec=(.12f+.64f*fresnel(-ray.z))*(.45f+.55f*pool);
    if(lane>4.7f)spec=spec*.28f;
    float alignSun=1.f-saturate(dot(reflected,sunDir));
    float shine=lit*(.48f+grain*detail*.58f)/(1.f+alignSun*290.f);
    // Broad specular lobe around bright emitters on rough wet pavement.
    float3 result=lerp(base,env,spec)+warm*shine;
    float lx=(abs(px-cam.lampX)/cam.lampZ-.41f);
    float ly=(py-cam.lampY)/cam.lampZ-1.08f;
    float streak=saturate(1.f-lx*lx*14.f-ly*ly*3.1f);
    result=result+float3(.58f,.017f,.004f)*(streak*streak*cam.lampPower*(.57f+grain*.45f));
    if(blocker.t<.95f)result=result*(.61f+.39f*blocker.t);
    return lerp(result,haze,fog*.72f);
}
uint renderPixel(uint x,uint y) RT_CONST {
    float px=float(x)+.5f,py=float(y)+.5f;
    float3 c;
    if(cam.samples==2u)c=(shadeRay(px-.25f,py-.25f,0u)+shadeRay(px+.25f,py+.25f,0u))*.5f;
    else c=shadeRay(px,py,0u);
    return (encodeChannel(c.x)<<16)|(encodeChannel(c.y)<<8)|encodeChannel(c.z);
}
