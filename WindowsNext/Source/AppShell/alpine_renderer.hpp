#pragma once
#include "../../../studio_pipeline/race.hpp"
#include <vector>
#include <future>
#include <cstdint>

namespace mtb::alpine {
using Pixel=std::uint32_t;
struct Sky {
    int width=0,height=0;
    std::vector<Pixel> pixels;
    bool valid()const{return width>1 && height>1 && pixels.size()==std::size_t(width)*height;}
};
struct Point {double x,y,z;};
struct Screen {double x,y,d;};
inline Pixel rgb(int r,int g,int b){
    return (unsigned(std::clamp(r,0,255))<<16)|(unsigned(std::clamp(g,0,255))<<8)|unsigned(std::clamp(b,0,255));
}
inline Pixel mix(Pixel a,Pixel b,int weight){
    const auto k=unsigned(std::clamp(weight,0,256));
    return ((((a&0xff00ff)*(256-k)+(b&0xff00ff)*k)>>8)&0xff00ff)|
           ((((a&0x00ff00)*(256-k)+(b&0x00ff00)*k)>>8)&0x00ff00);
}
inline unsigned hash(unsigned h){
    h^=h>>16;h*=0x7feb352d;h^=h>>15;h*=0x846ca68b;return h^(h>>16);
}
class Renderer {
    int w=0,h=0;
    double cx=0,cy=0,cs=1,sn=0,horizon=0,focal=0,lens=0,sun=0;
    static constexpr double cameraHeight=2.35;
    std::vector<float> depth;
    const Sky* reflection=nullptr;
    double glossCentre=0,glossScale=0;
    bool chassis=false;
    std::vector<Pixel> pixels;
    Screen project(Point p)const{
        const double dx=p.x-cx,dy=p.y-cy;
        const double d=cs*dx+sn*dy;
        const double k=focal/std::max(.2,d);
        return {w*.5+(cs*dy-sn*dx)*k,horizon+(cameraHeight-p.z)*k,d};
    }
    // Rasterize with reciprocal camera depth. Both faces of the thin bodywork
    // are visible. The terrain is written first with its own depth.
    Pixel material(Pixel base,int x,int y)const{
        if(base==0x21212b || base==0x0b0e15)
            return mix(pixels[y*w+x],0x090914,base==0x21212b?96:176);
        if(!reflection)return base;
        const auto& sky=*reflection;
        const double relative=(x-glossCentre)*glossScale;
        const double v=(y-horizon)/h;
        const double stripe=relative*relative;
        const int u=int(std::clamp(.5+.33*relative+lens*.28,.01,.99)*sky.width);
        const int row=int((.40+.24*stripe+v)*sky.height)%sky.height;
        const auto env=sky.pixels[row*sky.width+u];
        const unsigned r=(base>>16)&255,g=(base>>8)&255,b=base&255;
        if(b>r && b>=40 && b<150 && g<120){
            const int sy=int(std::clamp(1.17-v*2.4+stripe*.45,.01,.99)*sky.height);
            return mix(base,sky.pixels[sy*sky.width+u],83);
        }
        if(r+g+b<135 || r+g+b>610 || (r>220&&g<75))return base;
        const int strength=int(35+45*std::min(stripe,1.));
        const Pixel reflected=mix(base,env,strength);
        const double gleam=(relative-.68)*14;
        return mix(reflected,0xffe3b4,int(103/(1+gleam*gleam)));
    }
    void triangle(Screen a,Screen b,Screen c,Pixel paint){
        if(std::min({a.d,b.d,c.d})<.25)return;
        const int left=std::max(0,int(std::min({a.x,b.x,c.x})));
        const int top=std::max(0,int(std::min({a.y,b.y,c.y})));
        const int right=std::min(w-1,int(std::max({a.x,b.x,c.x})));
        const int bottom=std::min(h-1,int(std::max({a.y,b.y,c.y})));
        if(left>right||top>bottom)return;
        const double bx=b.x-a.x,by=b.y-a.y,dx=c.x-a.x,dy=c.y-a.y;
        const double area=bx*dy-by*dx;
        if(std::abs(area)<.01)return;
        const double k=1/area,iz=1/a.d,jz=1/b.d-iz,kz=1/c.d-iz;
        paint=mix(paint,0xf9c993,int(std::max(0.,a.d-12)*.96));
        for(int y=top;y<=bottom;++y){
            double u=((left+.5-a.x)*dy-(y+.5-a.y)*dx)*k;
            double v=((y+.5-a.y)*bx-(left+.5-a.x)*by)*k;
            int index=y*w+left;
            for(int x=left;x<=right;++x,++index,u+=dy*k,v-=by*k){
                if(u<-.000001||v<-.000001||u+v>1.000001)continue;
                const auto z=float(iz+u*jz+v*kz);
                if(z>depth[index]){depth[index]=z;pixels[index]=chassis?material(paint,x,y):paint;}
            }
        }
    }
    void quad(Point a,Point b,Point c,Point d,Pixel color){
        const auto s=project(a),t=project(b),u=project(c),v=project(d);
        triangle(s,t,u,color);triangle(s,u,v,color);
    }
    void glow(Screen p,double radius,int r,int g,int b){
        if(p.d<=0||radius<1)return;
        const double scale=1/(radius*radius);
        for(int y=std::max(0,int(p.y-radius));y<std::min(h,int(p.y+radius));++y)
            for(int x=std::max(0,int(p.x-radius));x<std::min(w,int(p.x+radius));++x){
                double f=1-((x-p.x)*(x-p.x)+(y-p.y)*(y-p.y))*scale;
                if(f<=0||depth[y*w+x]>1/p.d+.025)continue;
                f=f*f*f;
                auto& c=pixels[y*w+x];
                c=rgb(int((c>>16)&255)+int(r*f),int((c>>8)&255)+int(g*f),int(c&255)+int(b*f));
            }
    }
    void landscape(const lab::Circuit& road,const Sky& sky,int begin,int end){
        const int line=int(horizon)+1;
        const bool hasSky=sky.valid();
        const double span=.70,origin=.15+lens*.195;

        if(begin<line)std::fill(depth.begin()+begin*w,depth.begin()+std::min(end,line)*w,0.f);
        for(int row=begin;row<std::min(end,line);++row){
            const int sy=int((.24+.59*row/line)*sky.height);
            for(int x=0;x<w;++x){
                const int sx=int((origin+span*x/w)*sky.width);
                pixels[row*w+x]=hasSky?sky.pixels[sy*sky.width+sx]:mix(0x6193bc,0xffd890,256*row/line);
            }
        }
        // Ground plane inverse projection. Cache the road's analytic centre at
        // 10 cm intervals to avoid evaluating a sine per sample.
        std::array<float,2001> centres{};
        for(int i=0;i<=2000;++i)centres[i]=float(road.center(cx+i*.1));
        for(int row=std::max(begin,line);row<end;++row){
            const double d=focal*cameraHeight/(row-horizon);
            const double pitch=d/focal;
            const double startX=d*cs+w*.5*pitch*sn,startY=cy+d*sn-w*.5*pitch*cs;
            const float inv=float(1/d);
            const int fog=int(std::clamp((d-28)*1.6,0.,218.));
            const int level=int(15*std::min(1.,18/d));
            const int gr=int(26+29*std::min(1.,d*.024));
            double dx=startX,y=startY;
            for(int x=0;x<w;++x,dx-=pitch*sn,y+=pitch*cs){
                const int index=row*w+x;
                depth[index]=inv;
                const double pos=std::clamp(dx*10,0.,1999.);
                const int station=int(pos);
                const double s=cx+dx,t=y-(centres[station]+(pos-station)*(centres[station+1]-centres[station]));
                const double lateral=std::abs(t);
                const unsigned rnd=hash(unsigned(int(s*57))*6719u+unsigned(int(y*57)));
                const int noise=(int(rnd&31)-16)*level/16;
                const double light=(x-sun)/w;
                const int sheen=int((15+double(rnd>>27))/(1+light*light*95));
                Pixel color;
                if(lateral<4.7){
                    const double tire=std::abs(std::abs(lateral-(lateral>1.34?2.65:0.))-.62);
                    const int a=gr+noise+(tire<.21?-7:0);
                    color=rgb(a+sheen+4,a+sheen*2/3+9,a+sheen/3+16);
                    if((lateral>4.43&&lateral<4.56)||
                       (std::abs(lateral-1.325)<.049 && (int(s+160)%6)<3))
                        color=mix(color,0xfff4d5,174+noise);
                    if(s>=120&&s<121)color=((int((t+6)*2)+int((s-120)*2))&1)?0x191b21:0xfff4df;
                }else if(lateral<5.19){
                    color=mix(int(s+160)%3?0xf0ded2:0xcc3924,0x262635,20+int(rnd&63));
                }else{
                    color=rgb(57+noise*2,67+noise*2,47+noise);
                }
                if(lateral>4.2)color=mix(color,0x101728,int(std::min(115.,(lateral-4.2)*105)));
                const int foliage=int(std::clamp((d-18)*9.,0.,256.));
                if(hasSky&&lateral>5.19&&foliage>0){
                    const int sx=int((origin+span*x/w)*sky.width);
                    const int sy=int(std::min(.999,.83+.59*(row-line)/line)*sky.height);
                    color=mix(color,sky.pixels[sy*sky.width+sx],foliage);
                }else color=mix(color,0xb7a398,fog);
                pixels[index]=color;
            }
        }
    }
    void course(const lab::Circuit& road){
        // Tapered evergreen silhouettes, steel barriers, reflector posts and gates.
        for(int station=int(cx)+110;station>int(cx)-2;--station){
            const double s=station;
            for(double side:{-1.,1.}){
                const double y=road.center(s)+5.36*side,y1=road.center(s+1)+5.36*side;
                auto rail=[&](double z,double top,Pixel paint){
                    quad({s,y,z},{s+1,y1,z},{s+1,y1,top},{s,y,top},paint);
                };
                rail(.16,.27,0x232737);rail(.27,.30,0x89939e);
                rail(.30,.47,0x353c48);rail(.47,.54,0xa9b1ad);rail(.54,.64,0x55586a);
                rail(.64,.68,0xffdaaa);
                if(station%3==0){
                    quad({s,y,0},{s,y+.11*side,0},{s,y+.11*side,.95},{s,y,.95},0x222939);
                    quad({s-.01,y,.72},{s-.01,y+.11*side,.72},{s-.01,y+.11*side,.91},{s-.01,y,.91},0xff691a);
                }
                const unsigned seed=hash(unsigned(station+45)+(side>0?451u:0u));
                if(seed%5<3){
                    const double treeY=y+side*(2+seed%8);
                    const double size=2+(seed>>12)%540*.01;
                    auto p=project({s,treeY,size});
                    if(p.d<2||p.x<-w*.4||p.x>w*1.4)continue;
                    const double high=focal*size/p.d;
                    const double breadth=high*.19;
                    if(p.x+breadth<0 || p.x-breadth>w)continue;
                    const int start=std::max(0,int(p.y)),end=std::min(h,int(p.y+high));
                    const auto fog=int(std::max(0.,p.d-12)*.95);
                    for(int row=start;row<end;++row){
                        const double fraction=std::clamp((row-p.y)/high,0.,1.);
                        const auto key=hash(seed+unsigned(fraction*180));
                        const double width=breadth*(.05+.82*fraction)*(.58+.42*(key&63)/63.);
                        const int l=std::max(0,int(p.x-width)),r=std::min(w,int(p.x+width));
                        for(int x=l;x<r;++x){
                            const int i=row*w+x;
                            if(depth[i]>1/p.d)continue;
                            const auto twig=hash(key+unsigned((x-l)*107/std::max(1.,breadth)));
                            const double f=std::abs(x-p.x)/width;
                            if(f>.62 && (twig&255)<(f-.62)*380)continue;
                            const int shade=(twig>>8)&15;
                            const int gold=x>p.x&&f>.68?int((twig>>18)&63):0;
                            const Pixel tree=rgb(8+shade+gold,25+shade+gold/2,27+shade);
                            pixels[i]=mix(tree,0xbda497,fog);
                            depth[i]=float(1/p.d);
                        }
                    }
                }
                if(station%16==0){
                    quad({s,y,0},{s,y+.06,0},{s,y+.06,3.9},{s,y,3.9},0x121c27);
                    const auto flag=station%32?0xff632b:0x122333;
                    quad({s,y,1.45},{s,y+side*.66,1.45},{s,y+side*.66,3.9},{s,y,3.9},flag);
                    for(int i=0;i<3;++i){
                        const double z=2.1+i*.21;
                        quad({s-.01,y,z},{s-.01,y+side*.66,z+.28},{s-.01,y+side*.66,z+.39},{s-.01,y,z+.11},0xfef3da);
                    }
                }
            }
        }
        const double y=road.center(120);
        for(double side:{-1.,1.})quad({120,y+side*5,0},{120,y+side*5.4,0},{120,y+side*5.4,5.6},{120,y+side*5,5.6},0x1f2736);
        quad({120,y-5.4,4.4},{120,y+5.4,4.4},{120,y+5.4,5.6},{120,y-5.4,5.6},0x171f32);
        for(int i=0;i<32;++i){
            const double v=y-4.8+i*.3,z=4.7+.3*(i%2);
            quad({119.98,v,z},{119.98,v+.3,z},{119.98,v+.3,z+.3},{119.98,v,z+.3},0xffeed5);
        }
    }
    void vehicle(const preview::Car& car,Pixel paint){
        const auto& b=car.body;
        const double c=std::cos(b.heading),s=std::sin(b.heading);
        auto at=[&](double x,double y,double z){return Point{b.x+c*x-s*y,b.y+s*x+c*y,z};};
        const auto centre=project(at(0,0,0));
        if(centre.d<2.6||centre.x<-w*.4||centre.x>w*1.4)return;
        glossCentre=centre.x;
        glossScale=centre.d/focal;
        const Pixel ink=0x0c1017,rubber=0x0c0b10,chrome=0xd3e6f0;
        auto tint=[&](int light){return light>0?mix(paint,0xfff3df,light):mix(paint,0x040915,-light);};
        auto panel=[&](double x,double left,double right,double z,double top,Pixel color){
            quad(at(x,left,z),at(x,right,z),at(x,right,top),at(x,left,top),color);
        };
        // A contact patch and a softer shadow beneath the floor.
        for(int k=0;k<2;++k){
            double wide=.94-k*.09;
            quad(at(-2.24+k*.23,-wide-.18,.009+k*.01),at(1.63,-wide,.009+k*.01),
                 at(1.63,wide,.009+k*.01),at(-2.24+k*.23,wide,.009+k*.01),k?0x0b0e15:0x21212b);
        }
        for(double side:{-1.,1.}){
            for(double axle:{-1.17,1.12}){
                for(int i=0;i<24;++i){
                    auto wheel=[&](int j,double radius,double y){
                        const double a=j*.2617993878;
                        return at(axle+radius*std::cos(a),side*y,.324+radius*std::sin(a));
                    };
                    quad(wheel(i,.323,.58),wheel(i,.323,.84),wheel(i+1,.323,.84),wheel(i+1,.323,.58),
                         mix(rubber,0x3e444a,int(60+50*std::sin(i*.2618))));
                    for(int j=0;j<3;++j){
                        const double radius=j==0?.323:j==1?.248:.226;
                        const double inner=j==0?.248:j==1?.226:0;
                        quad(wheel(i,radius,.84),wheel(i+1,radius,.84),wheel(i+1,inner,.84),wheel(i,inner,.84),
                             j==0?rubber:j==1?0x908678:i%3?0x101620:0x606478);
                    }
                }
            }
        }
        // Low mid-engine coupe. Cross sections define the sills, flared arches,
        // shoulders, glasshouse, roof crown and the centre stripe.
        struct Slice {double x,width,deck,roof,glass;};
        const Slice mesh[]{
            {-1.85,.69,.64,.67,.46},{-1.76,.797,.76,.76,.43},{-1.58,.82,.795,.79,.45},
            {-1.28,.827,.82,.84,.47},{-1.04,.823,.80,.94,.505},{-.72,.796,.755,1.085,.54},
            {-.47,.775,.726,1.151,.548},{-.18,.78,.72,1.177,.55},{.23,.788,.712,1.16,.545},
            {.45,.79,.705,1.10,.56},{.95,.82,.748,.793,.612},{1.22,.819,.743,.698,.55},
            {1.55,.78,.62,.59,.53},{1.83,.68,.45,.42,.43}};
        for(double side:{-1.,1.}){
            auto ring=[&](Slice a){
                const auto p=[&](double y,double z){return at(a.x,y*side,z);};
                return std::array<Point,12>{p(a.width*.91,.13),p(a.width,.19),p(a.width*.97,.37),
                    p(a.width,.57),p(a.width*.99,a.deck-.04),p(a.width*.935,a.deck),
                    p(a.width*.84,a.deck+.012),p(a.glass+.03,a.roof-.045),p(a.glass,a.roof-.016),
                    p(.19,a.roof+.008),p(.154,a.roof+.009),p(0,a.roof+.015)};
            };
            for(int i=0;i<13;++i){
                const auto left=ring(mesh[i]),right=ring(mesh[i+1]);
                const bool window=i>=3&&i<=9;
                const bool glass=(i>=3&&i<=5)||(i>=8&&i<=9);
                const Pixel shade[]{ink,tint(-179),tint(-106),tint(-44),tint(65),tint(161),
                    window?0x182131u:tint(24),window?0x354254u:tint(-35),
                    glass?mix(0x0d1a29,0x88a2be,i==5?135:45):tint(i==6?103:33),
                    glass?0x24364au:0xf4eee4u,glass?0x213144u:0x1b2632u};
                for(int j=0;j<11;++j)quad(left[j],right[j],right[j+1],left[j+1],shade[j]);
            }
            for(double x:{-.72,.37}){
                quad(at(x,.68*side,.72),at(x+.055,.68*side,.72),at(x+.055,.54*side,1.11),at(x,.54*side,1.11),ink);
            }
            // Mirror, rear deck vents and wing uprights.
            quad(at(.48,side*.63,.77),at(.43,side*.89,.8),at(.43,side*.89,.863),at(.48,side*.63,.81),ink);
            panel(.42,.79*side,.955*side,.82,.878,tint(-80));
            panel(.417,.805*side,.939*side,.826,.863,0x465667);
            for(int j=0;j<5;++j){
                const double x=-1.58+j*.052;
                quad(at(x,.24*side,.832),at(x+.026,.24*side,.837),at(x+.026,.58*side,.83),at(x,.58*side,.825),ink);
            }
            quad(at(-1.73,.47*side,.73),at(-1.57,.47*side,.73),at(-1.7,.47*side,.968),at(-1.79,.47*side,.968),ink);
            panel(-1.77,.45*side,.48*side,.74,.966,ink);
            quad(at(-1.95,.874*side,.91),at(-1.61,.874*side,.91),at(-1.61,.874*side,1.015),at(-1.95,.874*side,1.047),tint(-80));
        }
        quad(at(-1.94,-.88,.994),at(-1.65,-.88,.949),at(-1.65,.88,.949),at(-1.94,.88,.994),0x141c27);
        panel(-1.94,-.883,.883,.96,.994,0x0f141a);
        panel(-1.943,-.87,.87,.988,.999,0xffd7aa);
        panel(1.83,-.68,.68,.13,.44,tint(-60));
        panel(-1.85,-.70,.70,.13,.66,tint(-78));
        panel(-1.855,-.705,.705,.47,.65,ink);
        panel(-1.859,-.68,.68,.614,.627,0xfc152d);
        panel(-1.864,-.14,.14,.63,.653,0xff463a);
        panel(-1.856,-.66,.66,.3,.413,0x161722);
        for(int i=-30;i<=30;++i)panel(-1.857,i*.021,i*.021+.003,.305,.407,0x36414a);
        panel(-1.87,-.727,.727,.117,.274,ink);
        panel(-1.875,-.706,.706,.114,.13,tint(20));
        for(int i=-3;i<=3;++i)panel(-1.89,i*.104-.009,i*.104+.009,.086,.24,0x353b46);
        panel(-1.882,-.172,.172,.332,.427,0x090b11);
        panel(-1.884,-.158,.158,.342,.417,0xfce8b2);
        for(int i=-4;i<=4;++i)panel(-1.887,i*.029,i*.029+.015,.359,.397,0x302b2c);
        for(double side:{-1.,1.}){
            for(int j=0;j<2;++j){
                double z=.559-j*.038;
                panel(-1.874,.27*side,.68*side,z,z+.019,0xff1317);
                panel(-1.875,.28*side,.665*side,z+.004,z+.012,0xffccc6);
            }
            quad(at(-1.877,.25*side,.58),at(-1.877,.3*side,.58),at(-1.877,.365*side,.523),at(-1.877,.322*side,.523),0xff3327);
            for(int j=0;j<2;++j){
                const double y=(.47+j*.135)*side;
                for(int k=0;k<14;++k){
                    auto pipe=[&](int t,double radius){return at(-1.905,y+radius*std::cos(t*.448799),.225+radius*std::sin(t*.448799));};
                    quad(pipe(k,.061),pipe(k+1,.061),pipe(k+1,.046),pipe(k,.046),k<7?chrome:0x4f5661);
                }
            }
            auto lamp=project(at(-1.895,.52*side,.554));
            glow(lamp,focal*(car.braking?.38:.239)/lamp.d,car.braking?165:94,6,1);
        }
    }
public:
    // Returns top-down BGRX for the Win32 DIB and the headless regression harness.
    const std::vector<Pixel>& render(const preview::Race& race,const Sky& sky,int width,int height){
        if(width<320||height<180||width>3840||height>2160)throw std::invalid_argument("racing view dimensions");
        w=width;h=height;
        pixels.resize(w*h);depth.resize(w*h);
        const auto& b=race.cars[0].body;
        const double tangent=b.tangent(b.x+2);
        lens=std::clamp(tangent*.72+std::clamp(b.heading,-.65,.65)*.28,-.61,.61);
        cs=std::cos(lens);sn=std::sin(lens);
        cx=b.x-7.7*cs;cy=b.y-7.7*sn;
        focal=w*.75;horizon=h*.366;
        sun=(.53-lens*.195)*w/.70;
        reflection=sky.valid()?&sky:nullptr;
        const int split=int(h*.68);
        if(w>=960){
            auto upper=std::async(std::launch::async,[&]{landscape(b,sky,0,split);});
            landscape(b,sky,split,h);
            upper.get();
        }else landscape(b,sky,0,h);
        course(b);
        glow({sun,horizon*.394,100},w*.185,80,37,12);
        chassis=true;
        const Pixel colors[]{0x03cebf,0xff980a,0xde193c};
        for(int i=2;i>=0;--i){
            const auto& car=race.cars[i];
            if(i && (car.finish||car.body.x<b.x-2.2))continue;
            vehicle(car,colors[i]);
        }
        chassis=false;
        reflection=nullptr;
        return pixels;
    }
};
} // namespace mtb::alpine
