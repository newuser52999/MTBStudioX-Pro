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
// Independent 4D midpoint integration of the two-segment diffuse transport.
// Receiver (x=+-0.25, y=0), downward patch (y=2, [-1,1]^2),
// upward light (y=1, x=[2,3], z=[-0.5,0.5]). Both segments are unobstructed.
double gi_reference(unsigned g) {
 double total=0;
 const double area_cell=4.0/(static_cast<double>(g)*g);
 const double light_cell=1.0/(static_cast<double>(g)*g);
 const double brdf=0.8/std::numbers::pi_v<double>;
 for(const double receiver_x:{-0.25,0.25})
  for(unsigned iy=0;iy<g;++iy) for(unsigned ix=0;ix<g;++ix) {
   const double bx=-1+2*(static_cast<double>(ix)+0.5)/g;
   const double bz=-1+2*(static_cast<double>(iy)+0.5)/g;
   const double d1=4+(bx-receiver_x)*(bx-receiver_x)+bz*bz;
   double secondary=0;
   for(unsigned j=0;j<g;++j) for(unsigned k=0;k<g;++k) {
    const double lx=2+(static_cast<double>(k)+0.5)/g;
    const double lz=-0.5+(static_cast<double>(j)+0.5)/g;
    const double d2=1+(lx-bx)*(lx-bx)+(lz-bz)*(lz-bz);
    secondary+=20*brdf*light_cell/(d2*d2);
   }
   total+=secondary*brdf*4*area_cell/(d1*d1);
  }
 return total/2;
}
std::vector<Triangle> gi_scene() {
 return {
 {{-6,0,-6},{6,0,6},{6,0,-6}},{{-6,0,-6},{-6,0,6},{6,0,6}},
 {{-1,2,-1},{1,2,-1},{1,2,1}},{{-1,2,-1},{1,2,1},{-1,2,1}},
 {{2,1,-0.5},{3,1,0.5},{3,1,-0.5}},{{2,1,-0.5},{2,1,0.5},{3,1,0.5}}
 };
}
void gi_measure_tests(const Bvh& bvh) {
 const Surface a{{0,0,0},{0,1,0},{0.8,0.8,0.8},true};
 const Surface b{{1,0,0},{0,1,0},{0.8,0.8,0.8},true};
 GiSample sample{{0,2,0},{0,-1,0},{2,2,2},0};
 const auto ka=gi_area_scale(a,sample),kb=gi_area_scale(b,sample);
 check(near(ka,0.25,1e-15)&&near(kb,2/std::pow(5.0,1.5),1e-15),"solid angle area differential");
 check(near(kb/ka,8/std::pow(5.0,1.5),1e-15),"reconnection jacobian");
 const auto pi=std::numbers::pi_v<double>;
 sample.area_pdf=gi_area_pdf(a,sample,1/pi);
 check(near(sample.area_pdf,0.25/pi,1e-15),"area PDF conversion");
 check(near(gi_integrand(a,sample).x/sample.area_pdf,1.6,1e-14),"area directional estimator equality");
 Pcg32 rng(123,8);
 GiReservoir src{},dst{};
 const auto pa=gi_target(a,sample),pb=gi_target(b,sample);
 check(src.add(sample,pa,pa/sample.area_pdf,1,rng),"source GI add");
 src.finalize(1);
 check(reuse_gi_fresh(dst,src,b,rng),"shift fresh sample");
 dst.finalize(24);
 check(near(dst.W,src.W,1e-12)&&near(dst.sum,pb/src.sample.area_pdf,1e-12),"no duplicate Jacobian");
 check(near(shade_gi(b,dst,bvh,1e-4).x,gi_integrand(b,sample).x/sample.area_pdf,1e-12),"reconnected output");
 GiReservoir zero{};
 check(zero.add({},0,0,1,rng)&&reuse_gi_fresh(dst,zero,b,rng),"miss counted in reuse");
 dst.finalize(24);
 check(dst.M==2&&near(dst.W,src.W/2,1e-12),"zero draw normalization");
 check(!reuse_gi_fresh(src,dst,b,rng),"recursive GI inputs refused");
 auto invalid=sample; invalid.hit_normal={0,1,0};
 check(gi_area_scale(a,invalid)==0&&gi_target(a,invalid)==0,"backface rejection");
 invalid.hit_pos=a.position;
 check(gi_area_scale(a,invalid)==0&&gi_area_pdf(a,sample,std::nan(""))==0,"degenerate/nonfinite density");
 auto blocked_scene=gi_scene();
 blocked_scene.push_back({{-2,1,-2},{2,1,-2},{2,1,2}});
 blocked_scene.push_back({{-2,1,-2},{2,1,2},{-2,1,2}});
 Bvh blocked;
 check(blocked.build(blocked_scene).ok,"GI blocker build");
 check(same(shade_gi(b,src,blocked,1e-4),{}),"shifted GI visibility rejected");
}
void gi_sweep(const Bvh& bvh,std::span<const EmissiveTriangle> lights,double expected,bool reuse_enabled) {
 constexpr unsigned frames=4096;
 constexpr unsigned seeds=8;
 constexpr unsigned width=2,height=1;
 auto cam=[](unsigned x,unsigned,unsigned,unsigned) {
  return Ray{{-0.25+0.5*x,0.5,0},{0,-1,0}};
 };
 auto proj=[](Vec3 p,double& u,double& v){u=p.x+0.5;v=0.5;return true;};
 double sums=0,squares=0;
 unsigned reused=0,zero_draws=0;
 for(unsigned seed=0;seed<seeds;++seed) {
  FrameBuffers a,b;
  const auto budget=FrameBuffers::required_bytes(width,height);
  check(a.resize(width,height,budget)&&b.resize(width,height,budget),"GI framebuffer admitted");
  Config cfg{};cfg.seed=500003+seed;cfg.temporal=reuse_enabled;cfg.gi_reuse=reuse_enabled;
  cfg.spatial_samples=reuse_enabled?4u:0u;cfg.radius_px=1;cfg.reproject_distance=1;
  double sum=0;
  for(unsigned f=0;f<frames;++f) {
   cfg.frame=f;cfg.reverse=false;
   if(!trace_restir_frame(a,bvh,lights,cam,proj,cfg)) {check(false,"GI frame failed");return;}
   cfg.reverse=true;
   if(!trace_restir_frame(b,bvh,lights,cam,proj,cfg)) {check(false,"GI reverse frame failed");return;}
   for(std::size_t i=0;i<a.previous.size();++i) {
    const auto& p=a.previous[i];const auto& q=b.previous[i];
    check(p.surface.valid&&p.gi_initial.M==1,"every primary GI draw counted");
    check(nonnegative(p.indirect)&&same(p.direct,{})&&same(p.hdr,p.indirect),"isolated GI diagnostic");
    check(p.gi.M>=1&&p.gi.M<=(reuse_enabled?3u:1u)&&std::isfinite(p.gi.W),"GI reuse count bounded");
    check(same(p.indirect,q.indirect)&&p.gi.W==q.gi.W&&p.gi.M==q.gi.M,"GI traversal invariance");
    if(!p.gi_initial.selected) ++zero_draws;
    if(p.gi.M>1) ++reused;
    sum+=p.indirect.x;
   }
  }
  const double mean=sum/(frames*width*height);sums+=mean;squares+=mean*mean;
  if(reuse_enabled) {
   cfg.frame=frames;cfg.scene_revision=1;cfg.spatial_samples=0;
   check(trace_restir_frame(a,bvh,lights,cam,proj,cfg)&&a.previous[0].gi.M==1,"GI revision clears temporal reuse");
  }
 }
 const double mean=sums/seeds;
 const double se=std::sqrt((std::max)(0.0,(squares-sums*sums/seeds)/(seeds-1)/seeds));
 const double rel=std::abs(mean-expected)/expected;
 std::printf("GI %s: mean=%.12f ref=%.12f rel=%.8f seed_SE=%.12f reused=%u zero_draws=%u\n",
  reuse_enabled?"fresh-pool":"fresh",mean,expected,rel,se,reused,zero_draws);
 check(rel<0.05,"GI numerical reference tolerance");
 check(zero_draws>0&&(!reuse_enabled||reused>0),"GI zero paths and reuse exercised");
}
void gi_regression() {
 Bvh bvh;
 check(bvh.build(gi_scene()).ok,"GI reference scene builds");
 const std::array<EmissiveTriangle,2> lights{{{4,{20,20,20}},{5,{20,20,20}}}};
 gi_measure_tests(bvh);
 const auto r16=gi_reference(16),r32=gi_reference(32),r64=gi_reference(64);
 std::printf("GI grids 16/32/64: %.12f %.12f %.12f\n",r16,r32,r64);
 check(r64>0&&std::abs(r64-r32)/r64<0.002&&std::abs(r64-r32)<std::abs(r32-r16),"GI quadrature convergence");
 gi_sweep(bvh,lights,r64,false);gi_sweep(bvh,lights,r64,true);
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
 gi_regression();
 std::printf("RESTIR checks=%u failures=%u\n",checks,failures);
 return failures?1:0;
}
