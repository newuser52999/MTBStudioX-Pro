#include "mtb_restir_path_tracer.hpp"
#include <cstdio>
#include <limits>
#include <numbers>

using namespace mtb::lsr;
using namespace mtb::lsr::restir;
namespace {
unsigned checks=0, failures=0;
void check(bool ok,const char* what) {
 ++checks;
 if(!ok) { ++failures; if(failures<25) std::printf("FAIL: %s\n",what); }
}
bool near(double a,double b,double tol) { return std::isfinite(a)&&std::abs(a-b)<=tol; }
bool same(Vec3 a,Vec3 b) { return a.x==b.x&&a.y==b.y&&a.z==b.z; }
std::vector<Triangle> scene(bool blocker=false) {
 // Floor normal +Y, light normal -Y. Each light triangle has area 8.
 std::vector<Triangle> t{
 {{-6,0,-6},{6,0,6},{6,0,-6}},{{-6,0,-6},{-6,0,6},{6,0,6}},
 {{-2,5,-2},{2,5,-2},{2,5,2}},{{-2,5,-2},{2,5,2},{-2,5,2}}};
 if(blocker) {
  t.push_back({{-6,3,-6},{6,3,-6},{6,3,6}});
  t.push_back({{-6,3,-6},{6,3,6},{-6,3,6}});
 }
 return t;
}
constexpr unsigned W=4,H=4;
Ray camera(unsigned x,unsigned y,unsigned w,unsigned h) {
 return {{4*(static_cast<double>(x)+0.5)/w-2,2,4*(static_cast<double>(y)+0.5)/h-2},{0,-1,0}};
}
bool project(Vec3 p,double& u,double& v) { u=p.x/4+0.5; v=p.z/4+0.5; return true; }
// Independent fixed midpoint strata on the physical 4x4 square: no renderer
// integrand, RNG, PDF, reservoir, normal, BVH or visibility helper shared.
// The receiver and emitter are parallel and unobstructed, hence cos*cos/d²=25/d^4.
double reference(unsigned grid) {
 double sum=0;
 for(unsigned py=0;py<H;++py) for(unsigned px=0;px<W;++px) {
  const double x=4*(static_cast<double>(px)+0.5)/W-2;
  const double z=4*(static_cast<double>(py)+0.5)/H-2;
  for(unsigned j=0;j<grid;++j) for(unsigned i=0;i<grid;++i) {
   const double dx=4*(static_cast<double>(i)+0.5)/grid-2-x;
   const double dz=4*(static_cast<double>(j)+0.5)/grid-2-z;
   const double d2=25+dx*dx+dz*dz;
   sum+=8/std::numbers::pi_v<double>*25/(d2*d2)*16/(static_cast<double>(grid)*grid);
  }
 }
 return sum/(W*H);
}
void arithmetic() {
 const auto max=(std::numeric_limits<double>::max)();
 check(near(balance(max,max),0.5,1e-15),"balance large PDFs");
 check(near(power(max,max),0.5,1e-15),"power large PDFs");
 check(near(power(0.9,0.1)+power(0.1,0.9),1,1e-15),"power partition");
 check(power(std::nan(""),1)==0&&power(1,-1)==0&&power(0,0)==0,"invalid PDFs");
 check(near(area_to_solid_angle(0.0625,25,1),1.5625,1e-15),"area to omega");
 const double p_light=area_to_solid_angle(0.0625,25,1);
 const double p_bsdf=Lambert{}.pdf({0,0,1},{0,0,1});
 check(near(power(p_light,p_bsdf)+power(p_bsdf,p_light),1,1e-15),"same-measure MIS partition");
 check(area_to_solid_angle(1,1,0)==0&&area_to_solid_angle(1,1,2)==0,"invalid conversion");
 Pcg32 rng(42,54);
 check(rng.next()==0xa15c02b7u,"PCG known vector");
 DiReservoir d{};
 const DiSample s{};
 check(!d.add(s,std::nan(""),1,1,rng)&&d.M==0,"NaN no mutation");
 check(d.add(s,0,0,1,rng)&&d.M==1&&!d.selected,"valid zero draw counted");
 check(d.add(s,0.25,1,1,rng),"positive draw");
 d.finalize(1);
 check(d.M==1&&near(d.W,2,1e-15),"cap scales sum and M");
 DiReservoir big{};
 check(big.add(s,1,1,(std::numeric_limits<std::uint32_t>::max)(),rng),"max count accepted");
 check(!big.add(s,1,1,1,rng)&&big.M==(std::numeric_limits<std::uint32_t>::max)(),"count overflow rejected");
 DiReservoir huge{};
 check(huge.add(s,1,max,1,rng)&&!huge.add(s,1,max,1,rng)&&huge.M==1,"sum overflow rejected");
 unsigned chosen=0;
 for(unsigned j=0;j<20000;++j) {
  DiReservoir r{};
  DiSample a{}, b{}; a.position.x=1; b.position.x=2;
  check(r.add(a,1,1,1,rng)&&r.add(b,1,3,1,rng),"weighted add");
  if(r.sample.position.x==2) ++chosen;
 }
 check(std::abs(static_cast<double>(chosen)/20000-0.75)<0.015,"weighted selection frequency");
}
double sweep(const Bvh& bvh,std::span<const EmissiveTriangle> lights,bool reuse_history,double expected) {
 double seed_sum=0, seed_sq=0, max_weight=0,max_lum=0,max_gi_w=0;
 for(unsigned seed=0;seed<8;++seed) {
  FrameBuffers a,b;
  const auto bytes=FrameBuffers::required_bytes(W,H);
  check(a.resize(W,H,bytes)&&b.resize(W,H,bytes),"admitted buffer allocation");
  Config cfg{}; cfg.seed=seed+100003u; cfg.temporal=reuse_history;
  cfg.spatial_samples=reuse_history?4u:0u; cfg.reproject_distance=2.0;
  double sum=0;
  for(unsigned f=0;f<64;++f) {
   cfg.frame=f; cfg.reverse=false;
   if(!trace_restir_frame(a,bvh,lights,camera,project,cfg)) {check(false,"frame failed");return 0;}
   cfg.reverse=true;
   if(!trace_restir_frame(b,bvh,lights,camera,project,cfg)) {check(false,"reverse frame failed");return 0;}
   for(std::size_t i=0;i<a.previous.size();++i) {
    const auto& p=a.previous[i]; const auto& q=b.previous[i];
    check(p.surface.valid&&nonnegative(p.hdr)&&nonnegative(p.direct)&&nonnegative(p.indirect),"pixel finite nonnegative");
    check(std::isfinite(p.di.W)&&p.di.W>=0&&p.di.M<=cfg.history_cap,"DI bounded history");
    check(std::isfinite(p.gi.W)&&p.gi.W>=0&&p.gi.M<=1,"GI bounded history");
    check(same(p.direct,q.direct)&&same(p.indirect,q.indirect)&&same(p.hdr,q.hdr)&&p.di.M==q.di.M&&p.di.W==q.di.W,"reverse traversal exact");
    check(p.direct.x>0&&p.direct.x<10,"lit scene nonzero bounded");
    check(same(p.hdr,p.direct+p.indirect+p.emission),"actual diagnostic sums to HDR");
    if(!reuse_history) check(p.di.M==cfg.candidates,"fresh candidate count");
    else if(f==1) check(p.di.M>=cfg.candidates,"temporal count");
    sum+=p.direct.x;
    max_weight=(std::max)(max_weight,p.di.W);
    max_gi_w=(std::max)(max_gi_w,p.gi.W);
    max_lum=(std::max)(max_lum,luminance(p.hdr));
   }
  }
  const double mean=sum/(64u*W*H);
  seed_sum+=mean; seed_sq+=mean*mean;
 }
 const double mean=seed_sum/8, se=std::sqrt((std::max)(0.0,(seed_sq-8*mean*mean)/7)/8);
 const double error=std::abs(mean-expected)/expected;
 std::printf("%s 8x64: mean=%.12f ref=%.12f rel_error=%.8f seed_SE=%.9f max_di_W=%.9f max_gi_W=%.9f max_HDR=%.9f\n",
  reuse_history?"reuse":"fresh",mean,expected,error,se,max_weight,max_gi_w,max_lum);
 check(error<(reuse_history?0.05:0.02),"relative reference error");
 check(max_weight<100&&max_gi_w<1000&&max_lum<10,"scene-specific ceilings");
 return mean;
}
void scenarios(const Bvh& lit,std::span<const EmissiveTriangle> lights) {
 FrameBuffers b;
 const auto budget=FrameBuffers::required_bytes(W,H);
 check(!b.resize(W,H,budget-1)&&b.resize(W,H,budget),"budget refusal and admission");
 check(!b.resize(0,H,budget)&&b.width==W&&!b.resize(16385,1,budget),"invalid dimensions transactional");
 Config cfg{};cfg.spatial_samples=0;cfg.gi=false;
 check(trace_restir_frame(b,lit,lights,camera,project,cfg),"first frame");
 cfg.frame=1;
 check(trace_restir_frame(b,lit,lights,camera,project,cfg),"history frame");
 check(b.previous[0].di.M==8,"explicit previous history reused");
 cfg.frame=2; cfg.scene_revision=1;
 check(trace_restir_frame(b,lit,lights,camera,project,cfg)&&b.previous[0].di.M==4,"revision invalidation");
 auto invalid_uv=[](Vec3,double& u,double& v){u=std::nan("");v=1e300;return true;};
 cfg.frame=3;
 check(trace_restir_frame(b,lit,lights,camera,invalid_uv,cfg)&&b.previous[0].di.M==4,"nonfinite reprojection rejected");
 auto miss=[](unsigned,unsigned,unsigned,unsigned){return Ray{{30,2,30},{0,-1,0}};};
 cfg.frame=4;
 check(trace_restir_frame(b,lit,lights,miss,project,cfg)&&!b.previous[0].surface.valid&&b.previous[0].di.M==0,"miss clears history");
 cfg.frame=5;
 check(trace_restir_frame(b,lit,lights,camera,project,cfg)&&b.previous[0].di.M==4,"disocclusion fresh");
 Bvh blocked;
 check(blocked.build(scene(true)).ok,"blocker build");
 cfg.frame=6;cfg.scene_revision=2;cfg.gi=false;
 check(trace_restir_frame(b,blocked,lights,camera,project,cfg),"blocked frame");
 for(const auto& p:b.previous) check(same(p.direct,{}),"blocked canonical sample zero");
 cfg.frame=7;cfg.scene_revision=3;cfg.gi=true;
 check(trace_restir_frame(b,lit,{},camera,project,cfg),"unlit frame");
 for(const auto& p:b.previous) check(same(p.hdr,{}),"no artificial GI");
 // A diffuse wall can receive the overhead light and reflect it back to the floor.
 auto bounced=scene();
 bounced.push_back({{3,0,-6},{3,8,6},{3,8,-6}});
 bounced.push_back({{3,0,-6},{3,0,6},{3,8,6}});
 Bvh bounce_bvh;
 check(bounce_bvh.build(bounced).ok,"bounce scene build");
 cfg.scene_revision=4; cfg.temporal=false;
 double gi=0;
 for(unsigned f=0;f<64;++f) {
  cfg.frame=f;
  check(trace_restir_frame(b,bounce_bvh,lights,camera,project,cfg),"bounce frame");
  for(const auto& pixel:b.previous) {
   check(nonnegative(pixel.indirect),"bounce diagnostic nonnegative");
   gi+=pixel.indirect.x;
  }
 }
 std::printf("diffuse wall mean indirect=%.12f\n",gi/(64u*W*H));
 check(gi>0,"real secondary illumination nonzero");
 const auto saved_frame=b.last_frame;
 const std::array<EmissiveTriangle,1> bad{{{100,{1,1,1}}}};
 check(!trace_restir_frame(b,lit,bad,camera,project,cfg)&&b.last_frame==saved_frame,"bad light index rejected");
 const std::array<EmissiveTriangle,2> duplicate{{{2,{1,1,1}},{2,{1,1,1}}}};
 check(!trace_restir_frame(b,lit,duplicate,camera,project,cfg),"duplicate light rejected");
}
}
int main() {
 arithmetic();
 Bvh bvh;
 check(bvh.build(scene()).ok,"scene builds");
 check(near(triangle_area(bvh.triangles()[2]),8,1e-15)&&near(triangle_area(bvh.triangles()[3]),8,1e-15),"actual light areas");
 const std::array<EmissiveTriangle,2> lights{{{2,{10,10,10}},{3,{10,10,10}}}};
 const double r16=reference(16),r32=reference(32),r64=reference(64),r128=reference(128);
 std::printf("reference grids 16/32/64/128: %.12f %.12f %.12f %.12f\n",r16,r32,r64,r128);
 check(r128>0&&std::abs(r64-r128)/r128<0.001&&std::abs(r32-r64)<std::abs(r16-r32),"reference convergence");
 sweep(bvh,lights,false,r128); sweep(bvh,lights,true,r128);
 scenarios(bvh,lights);
 std::printf("RESTIR checks=%u failures=%u\n",checks,failures);
 return failures?1:0;
}
