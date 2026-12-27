#pragma once
#include "trace_scene.hpp"
#include "../../../studio_pipeline/sparring.hpp"

namespace mtb::studio {
using V=trace::float3;
using Pixel=trace::uint;
using namespace trace;
constexpr float pi=3.14159265359f;
inline float length(V a){return std::sqrt(dot(a,a));}
inline V unit(V a){return a*(1.f/std::max(length(a),.00001f));}
inline float smooth(float x){x=saturate(x);return x*x*(3.f-2.f*x);}
struct Chain {V joint,end;};
// The hint picks the bend plane. Clamp unreachable targets to the annulus
// formed by the two bones instead of stretching a limb or flipping the knee.
inline Chain solve(V root,V goal,V hint,float a,float b){
    V delta=goal-root;
    V axis=length(delta)>.0001f?unit(delta):V(0,0,-1);
    const float d=std::clamp(length(delta),std::abs(a-b)+.0001f,a+b-.0001f);
    V bend=hint-axis*dot(axis,hint);
    if(length(bend)<.0001f)bend=cross(axis,std::abs(axis.z)<.9f?V(0,0,1):V(1,0,0));
    const float along=(a*a-b*b+d*d)/(2*d);
    const float offset=std::sqrt(std::max(0.f,a*a-along*along));
    return {root+axis*along+unit(bend)*offset,root+axis*d};
}

struct Mesh {
    Scene& s;
    int slices;
    void quad(V a,V b,V c,V d,Pixel color,Surface kind=Stone){
        s.add(a,b,c,color,kind);s.add(a,c,d,color,kind);
    }
    void box(V p,V size,Pixel color,Surface kind=Stone){
        V a=p-size*.5f,x(size.x,0,0),y(0,size.y,0),z(0,0,size.z);
        quad(a,a+x,a+x+y,a+y,color,kind);
        quad(a+z,a+x+z,a+x+y+z,a+y+z,color,kind);
        for(V o:{a,a+y})quad(o,o+x,o+x+z,o+z,color,kind);
        for(V o:{a,a+x})quad(o,o+y,o+y+z,o+z,color,kind);
    }
    // Truncated elliptical sections form armour plates, fabric folds and limbs.
    void tube(V a,V b,float r0,float r1,Pixel color,Surface kind=Fabric,float ratio=1.f,int count=0){
        V axis=unit(b-a);
        V u=unit(cross(axis,std::abs(axis.y)<.86f?V(0,1,0):V(0,0,1)));
        V v=cross(axis,u)*ratio;
        int n=count?count:slices;
        V last=u;
        for(int i=1;i<=n;++i){
            float angle=i*2*pi/n;
            V next=u*std::cos(angle)+v*std::sin(angle);
            quad(a+last*r0,b+last*r1,b+next*r1,a+next*r0,color,kind);
            s.add(a,a+next*r0,a+last*r0,color,kind);
            s.add(b,b+last*r1,b+next*r1,color,kind);
            last=next;
        }
    }
    void ball(V p,V radius,Pixel color,Surface kind=Fabric){
        int n=slices/2;
        auto ring=[&](int i,int j){
            const float az=i*2*pi/slices,el=pi*(float(j)/n-.5f);
            return p+V(std::cos(az)*std::cos(el),std::sin(az)*std::cos(el),std::sin(el))*radius;
        };
        for(int i=0;i<slices;++i){
            V a=ring(i,0),b=ring(i+1,0);
            for(int j=1;j<=n;++j){
                V c=ring(i+1,j),d=ring(i,j);
                quad(a,b,c,d,color,kind);a=d;b=c;
            }
        }
    }
};

struct Pose {
    V root{};
    float facing=1,travel=0,walking=0,time=0;
    unsigned technique=0,age=0;
    bool guard=false,down=false,air=false;
    float yaw=0,recoil=0;
};
inline Pose duelist(const sparring::Bout& bout,unsigned i){
    const auto& p=bout.positions();
    const float sign=p[i].x<p[1-i].x?1.f:-1.f;
    const auto& match=bout.match();
    auto h=match.roster().active_health(i+1);
    return {{0,float((p[i].x+20-320)/60),0},sign,float(bout.travel(i)/60),float(bout.walking(i)),
            float(bout.frames())/120.f,martial::current(match,i+1),match.move_age(i+1),
            h&&h->blocking,!h||h->hp==0,false,0,float(bout.recoil(i))};
}
struct Rig {
    V pelvis,chest,neck,head;
    V hips[2],shoulders[2];
    Chain legs[2],arms[2];
    V look,across;
    float effort;
};
inline Rig pose(const Pose& p){
    Rig r{};
    const auto id=p.technique;
    const auto& move=martial::moves[id];
    float age=float(p.age),start=float(move.begin),end=float(move.end);
    float load=id?smooth(age/(start*.55f)):0;
    float thrust=id?smooth((age-start*.43f)/(start*.57f)):0;
    float recover=id?smooth((age-end)/(float(move.duration)-end)):0;
    const float drive=thrust*(1-recover),wind=load*(1-thrust);
    const float kick=id==2||id==4||id==5?1.f:0.f;
    const float lift=(kick>0?load*(1-recover):0);
    const float spin=id==4?smooth(age/(start+1))*2*pi:0;
    const float turn=spin+(id==2?.86f:id==5?.44f:id==1?-.58f:.20f)*drive;
    V f(std::sin(p.yaw)*p.facing,std::cos(p.yaw)*p.facing,0);
    V x(std::cos(p.yaw),-std::sin(p.yaw),0),z(0,0,1);
    r.look=f*std::cos(turn)+x*std::sin(turn);
    r.across=x*std::cos(turn)-f*std::sin(turn);
    const float stride=p.travel*p.facing*2*pi/1.46f;
    float bob=.012f*std::sin(p.time*3.2f)+.024f*p.walking*std::cos(stride*2);
    float crouch=(p.guard?.074f:0.f)+wind*(id==3?.19f:.09f);
    r.pelvis=p.root+z*(.881f+bob-crouch)+f*((.115f+.105f*kick)*drive);
    const float lean=drive*(kick?-.145f:.164f)+.034f;
    r.chest=r.pelvis+z*(.45f-.035f*drive)+f*lean;
    r.chest=r.chest-f*p.recoil-z*(p.recoil*.28f);
    r.neck=r.chest+z*.134f+f*.022f;
    r.head=r.neck+z*.159f+f*(.041f-.33f*p.recoil);
    r.effort=drive;
    for(int i=0;i<2;++i){
        float side=i?1.f:-1.f;
        // In stance, foot speed relative to the root exactly cancels
        // translation. A smoothstep swing travels to the next footprint
        // with zero world velocity at lift-off and touchdown.
        float cycle=stride/(2*pi)+i*.5f;
        cycle-=std::floor(cycle);
        float swing=std::max(0.f,cycle*2-1);
        const float offset=1.46f*(.25f-cycle+smooth(swing));
        float step=p.walking*offset/.365f;
        const float clearance=16*swing*swing*(1-swing)*(1-swing)*p.walking;
        r.hips[i]=r.pelvis+r.across*(.102f*side);
        V ankle=p.root+x*(.14f*side)+f*(.268f*side*(1-p.walking)+.365f*step)+z*(.095f+.177f*clearance);
        if(p.air)ankle=ankle+z*(i?.38f:.17f)-f*(i?0.f:.28f);
        if(!i && kick){
            V chamber=r.hips[i]+f*.14f-z*.35f-x*.14f;
            V extended=r.hips[i]+f*.93f+z*(id==2?.52f:id==4?.38f:.09f);
            ankle=lerp(ankle,lerp(chamber,extended,thrust),lift);
        }
        r.legs[i]=solve(r.hips[i],ankle,f+z*.26f+x*(side*.18f),.461f,.453f);
        r.shoulders[i]=r.chest+r.across*(side*.207f)+z*.024f;
        V fist=r.chest+x*(side*.154f)+f*(i?.35f:.228f)+z*(i?.096f:.174f);
        fist=lerp(fist,r.chest+x*(side*.25f)-z*.39f-f*(step*.37f),p.walking*.84f);
        if(p.guard)fist=r.head+f*.185f+x*(side*.093f)-z*.018f;
        if(id==martial::palm){
            // Both wrists draw toward the ribs and drive forward together.
            const V chamber=r.chest+x*(side*.185f)+f*.09f-z*.12f;
            const V target=r.shoulders[i]+f*.665f+z*.08f-x*(side*.105f);
            fist=lerp(fist,lerp(chamber,target,thrust),load*(1-recover));
        }else if((id==1&&i)||(id==3&&!i)){
            const V chamber=r.chest+f*.083f+x*(side*.22f)-z*(id==3?.238f:.025f);
            V target=r.shoulders[i]+f*(id==3?.45f:.74f)+z*(id==3?.557f:.144f)-x*(side*.12f);
            fist=lerp(fist,lerp(chamber,target,thrust),load*(1-recover));
        }else if(kick)fist=lerp(fist,r.shoulders[i]-r.look*.28f+x*(side*.31f)+z*.045f,lift);
        r.arms[i]=solve(r.shoulders[i],fist,x*(side*.68f)-z-f*.28f,.327f,.344f);
    }
    return r;
}
inline void warrior(Mesh& m,const Pose& p,bool rival){
    const Pixel suit=rival?0xbf2838:0x008f9a,edge=rival?0xff8549:0x49ffe7;
    constexpr Pixel dark=0x151c2a,carbon=0x263141,brass=0xd4a568,wrap=0xebe1c5;
    V z(0,0,1);
    if(p.down){
        Pose fallen{};
        fallen.root=p.root;fallen.facing=p.facing;
        const auto first=m.s.faces.size();
        warrior(m,fallen,rival);
        auto rotate=[&](V q){return V(q.x,-p.facing*q.z,p.facing*q.y);};
        const V base=p.root+V(0,.71f*p.facing,.208f);
        for(auto i=first;i<m.s.faces.size();++i){
            auto& part=m.s.faces[i];
            part.a=base+rotate(part.a-p.root);
            part.u=rotate(part.u);part.v=rotate(part.v);
        }
        return;
    }
    const Rig r=pose(p);
    const V axis=r.chest-r.pelvis;
    auto trunk=[&](float a,float b,float w,float t,Pixel col,Surface k){
        m.tube(r.pelvis+axis*a,r.pelvis+axis*b,w,t,col,k,.74f);
    };
    trunk(-.14f,.91f,.178f,.195f,dark,Leather);
    trunk(.29f,.85f,.156f,.227f,suit,Fabric);
    trunk(.74f,1.15f,.214f,.218f,suit,Lacquer);
    trunk(1.15f,1.28f,.218f,.127f,carbon,Metal);
    trunk(.05f,.22f,.196f,.189f,carbon,Leather);
    trunk(.13f,.17f,.198f,.198f,brass,Metal);
    m.ball(r.pelvis+r.look*.146f+z*.06f,{.057f,.05f,.049f},brass,Metal);
    for(int i=0;i<2;++i){
        const V hip=r.hips[i],knee=r.legs[i].joint,ankle=r.legs[i].end;
        const V sh=r.shoulders[i],elbow=r.arms[i].joint,hand=r.arms[i].end;
        m.tube(hip,knee,.128f,.086f,dark);
        m.ball(knee,{.098f,.1f,.094f},carbon,Leather);
        m.tube(knee,ankle,.088f,.055f,carbon,Leather);
        m.tube(lerp(knee,ankle,.21f),lerp(knee,ankle,.72f),.094f,.071f,suit,Lacquer);
        for(float t:{.17f,.72f,.83f})
            m.tube(lerp(knee,ankle,t),lerp(knee,ankle,t+.047f),.094f-.03f*t,.094f-.03f*t,brass,Metal);
        const V foot=ankle+r.look*.059f-z*.023f;
        m.tube(foot-r.look*.125f,foot+r.look*.142f,.081f,.065f,dark,Leather);
        m.tube(sh,elbow,.087f,.068f,dark);
        m.ball(sh,{.117f,.122f,.103f},suit,Lacquer);
        m.tube(lerp(sh,elbow,.21f),lerp(sh,elbow,.33f),.108f,.099f,brass,Metal);
        m.tube(elbow,hand,.075f,.054f,carbon,Leather);
        m.ball(elbow,{.072f,.075f,.074f},dark);
        m.tube(lerp(elbow,hand,.13f),lerp(elbow,hand,.6f),.083f,.072f,suit,Lacquer);
        for(int j=0;j<4;++j){
            float t=.59f+j*.069f;
            m.tube(lerp(elbow,hand,t),lerp(elbow,hand,t+.052f),.071f,.069f,j?wrap:brass,j?Fabric:Metal);
        }
        m.ball(hand,{.083f,.091f,.088f},dark,Leather);
        m.ball(hand+r.look*.042f+z*.018f,{.076f,.068f,.066f},suit,Lacquer);
        // Individual knuckle plates follow the fist, even in guard.
        for(int finger=0;finger<4;++finger){
            V plate=hand+r.look*.098f+r.across*((finger-1.5f)*.027f)+z*.022f;
            m.tube(plate-z*.019f,plate+z*.019f,.014f,.013f,brass,Metal,1,6);
        }
        m.ball(hand+r.across*(i?-.062f:.062f),{.042f,.057f,.044f},carbon,Leather);
        for(int j=0;j<3;++j){
            float t=.34f+j*.108f;
            V a=r.pelvis+axis*t+r.across*(i?.155f:-.155f);
            m.tube(a,a+axis*.07f,.041f,.043f,carbon,Metal);
        }
    }
    m.tube(r.neck-z*.09f,r.neck+z*.09f,.111f,.106f,dark);
    m.ball(r.head,{.124f,.141f,.16f},carbon,Leather);
    m.ball(r.head+r.look*.063f-z*.045f,{.105f,.115f,.101f},suit,Lacquer);
    m.tube(r.head+z*.01f,r.head+z*.066f,.147f,.135f,dark,Glass);
    m.tube(r.head+z*.061f,r.head+z*.099f,.141f,.119f,brass,Metal);
    for(float sign:{-1.f,1.f}){
        V a=r.head+r.look*.147f+z*.026f;
        m.tube(a+r.across*(sign*.012f),a+r.across*(sign*.094f)-r.look*.033f+z*.022f,.008f,.011f,edge,Light);
        m.ball(r.head+r.across*(sign*.118f),{.032f,.061f,.065f},brass,Metal);
    }
    m.tube(r.neck-z*.034f,r.neck+z*.028f,.147f,.131f,suit);
    V prev=r.neck-r.look*.087f;
    for(int i=1;i<=8;++i){
        float t=float(i)/8;
        V next=r.neck-r.look*(.087f+t*(.31f+.24f*r.effort))-z*(t*.31f-.045f*std::sin(t*7-p.time*5));
        m.quad(prev,prev-z*.075f,next-z*.075f,next,suit,Fabric);prev=next;
    }
}
}
