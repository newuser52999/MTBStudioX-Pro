// Thrown pickups hitting breakable objects (stage_objects.hpp,
// InteractiveStage::resolve_projectile_impacts). A fast pickup whose move this
// frame crosses two breakables must hit the one its path reaches first; before,
// it hit whichever came first in the object list, so a crate thrown past a near
// box broke the far one. Touching an edge is not a hit, as Bounds::intersects
// already says: a pickup sliding along the top of a box leaves it alone.
#include "../Source/Core/stage_objects.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>
using namespace mtb::stage;

static int failed(int check){std::fprintf(stderr,"stage projectile order test failed at check %d\n",check);return check;}

static InteractiveObject pickup(std::uint64_t id,double px,double py,double x,double y,double w=4,double h=4,unsigned damage=40){
 InteractiveObject o;o.visual.id=id;o.visual.bounds={x,y,w,h};o.previous_x=px;o.previous_y=py;o.kind=ObjectKind::Pickup;o.impact_damage=damage;return o;
}
static InteractiveObject box(std::uint64_t id,double x,double y,double w,double h,unsigned health=100){
 InteractiveObject o;o.visual.id=id;o.visual.bounds={x,y,w,h};o.kind=ObjectKind::Destructible;o.health=health;return o;
}
static unsigned health(const InteractiveStage& s,std::uint64_t id){const auto* o=s.find(id);return o?o->health:~0u;}

struct Rng{std::uint64_t s;std::uint64_t next(){s^=s<<13;s^=s>>7;s^=s<<17;return s;}
 double unit(){return double(next()>>11)/9007199254740992.0;}};

// Reference: walk the move in small steps and report the first box whose
// overlap (strict, as Bounds::intersects) begins earliest.
static std::uint64_t first_by_stepping(const InteractiveObject& p,const std::vector<InteractiveObject>& boxes){
 const int steps=20000;
 for(int i=0;i<=steps;++i){
  const double f=double(i)/steps;
  mtb::scene2d::Bounds at=p.visual.bounds;
  at.x=p.previous_x+(p.visual.bounds.x-p.previous_x)*f;
  at.y=p.previous_y+(p.visual.bounds.y-p.previous_y)*f;
  for(const auto& b:boxes)if(at.intersects(b.visual.bounds))return b.visual.id;
 }
 return 0;
}

int main(){
 // 1-3. List order far box first; the path reaches the near box first.
 {
  InteractiveStage s;
  if(!s.add(pickup(1,0,0,200,0))||!s.add(box(10,150,0,10,10))||!s.add(box(11,50,0,10,10))||!s.set_motion(1,1000,0))return failed(1);
  if(s.resolve_projectile_impacts()!=1)return failed(2);
  if(health(s,11)!=60||health(s,10)!=100||s.find(1)->vx!=0)return failed(3);
 }
 // 4-5. The same moving left: the box at x 150 is reached first.
 {
  InteractiveStage s;
  if(!s.add(pickup(1,200,0,0,0))||!s.add(box(11,50,0,10,10))||!s.add(box(10,150,0,10,10))||!s.set_motion(1,-1000,0))return failed(4);
  if(s.resolve_projectile_impacts()!=1||health(s,10)!=60||health(s,11)!=100)return failed(5);
 }
 // 6-7. Falling diagonally: the lower box in the list is reached later.
 {
  InteractiveStage s;
  if(!s.add(pickup(1,0,0,100,100))||!s.add(box(20,70,70,10,10))||!s.add(box(21,20,20,10,10))||!s.set_motion(1,600,600))return failed(6);
  if(s.resolve_projectile_impacts()!=1||health(s,21)!=60||health(s,20)!=100)return failed(7);
 }
 // 8-9. Sliding along the top of a box (bottom edge on its top edge) is not a hit.
 {
  InteractiveStage s;
  if(!s.add(pickup(1,0,6,40,6))||!s.add(box(30,10,10,20,20))||!s.set_motion(1,500,0))return failed(8);
  if(s.resolve_projectile_impacts()!=0||health(s,30)!=100||s.find(1)->vx!=500)return failed(9);
 }
 // 10. Grazing a corner exactly is not a hit either.
 {
  InteractiveStage s;
  if(!s.add(pickup(1,0,0,20,20))||!s.add(box(31,4,24,10,10))||!s.set_motion(1,300,300))return failed(10);
  if(s.resolve_projectile_impacts()!=0||health(s,31)!=100)return failed(10);
 }
 // 11. Ending the frame just touching a box is not a hit; the next frame's move into it is.
 {
  InteractiveStage s;
  if(!s.add(pickup(1,0,0,46,0))||!s.add(box(32,50,0,10,10))||!s.set_motion(1,300,0))return failed(11);
  if(s.resolve_projectile_impacts()!=0||health(s,32)!=100)return failed(11);
  if(!s.snapshot_motion()||!s.move(1,52,0)||s.resolve_projectile_impacts()!=1||health(s,32)!=60)return failed(11);
 }
 // 12. A box already behind the start of the move is not hit; the one ahead is.
 {
  InteractiveStage s;
  if(!s.add(box(40,0,0,10,10))||!s.add(pickup(1,10,0,100,0))||!s.add(box(41,60,0,10,10))||!s.set_motion(1,900,0))return failed(12);
  if(s.resolve_projectile_impacts()!=1||health(s,40)!=100||health(s,41)!=60)return failed(12);
 }
 // 13. A pickup that did not move this frame but overlaps a box still hits it (as before).
 {
  InteractiveStage s;
  if(!s.add(pickup(1,0,0,0,0))||!s.add(box(50,1,1,10,10,50))||!s.set_motion(1,10,0))return failed(13);
  if(s.resolve_projectile_impacts()!=1||health(s,50)!=10||s.find(1)->vx!=0)return failed(13);
 }
 // 14. Two pickups in one frame each hit their own nearest box; a broken box is not hit twice.
 {
  InteractiveStage s;
  if(!s.add(pickup(1,0,0,200,0,4,4,200))||!s.add(pickup(2,0,0,200,0,4,4,200))||
     !s.add(box(61,150,0,10,10))||!s.add(box(60,50,0,10,10))||!s.set_motion(1,1000,0)||!s.set_motion(2,1000,0))return failed(14);
  if(s.resolve_projectile_impacts()!=2||s.find(60)->enabled||s.find(61)->enabled)return failed(14);
 }
 // 15. A stopped pickup and a non-collidable box are left alone.
 {
  InteractiveStage s;auto ghost=box(71,50,0,10,10);ghost.visual.collidable=false;
  if(!s.add(pickup(1,0,0,200,0))||!s.add(ghost)||!s.add(box(70,150,0,10,10)))return failed(15);
  if(s.resolve_projectile_impacts()!=0||health(s,70)!=100)return failed(15); // not moving
  if(!s.set_motion(1,1000,0)||s.resolve_projectile_impacts()!=1||health(s,71)!=100||health(s,70)!=60)return failed(15);
 }
 // 16. Seeded random throws against a row of boxes in random list order agree
 //     with stepping the move: the same box (or none) is hit.
 {
  Rng r{0x9e3779b97f4a7c15ull};
  for(int round=0;round<400;++round){
   InteractiveStage s;std::vector<InteractiveObject> boxes;
   const int count=2+int(r.next()%5);
   for(int i=0;i<count;++i){
    auto b=box(static_cast<std::uint64_t>(100+i),std::floor(r.unit()*300)+0.5,std::floor(r.unit()*300)+0.5,5+std::floor(r.unit()*40),5+std::floor(r.unit()*40));
    bool clash=false;for(const auto& o:boxes)if(o.visual.bounds.intersects(b.visual.bounds))clash=true;
    if(clash)continue;
    boxes.push_back(b);
   }
   for(std::size_t i=boxes.size();i>1;--i)std::swap(boxes[i-1],boxes[r.next()%i]);
   const double px=std::floor(r.unit()*340)-20+0.25,py=std::floor(r.unit()*340)-20+0.25;
   const double qx=std::floor(r.unit()*340)-20+0.25,qy=std::floor(r.unit()*340)-20+0.25;
   auto p=pickup(1,px,py,qx,qy);
   bool starts_inside=false;{mtb::scene2d::Bounds at=p.visual.bounds;at.x=px;at.y=py;for(const auto& b:boxes)if(at.intersects(b.visual.bounds))starts_inside=true;}
   if(starts_inside||(px==qx&&py==qy))continue;
   if(!s.add(p))return failed(16);
   for(const auto& b:boxes)if(!s.add(b))return failed(16);
   if(!s.set_motion(1,qx-px,qy-py))return failed(16);
   const auto expected=first_by_stepping(p,boxes);
   const unsigned hits=s.resolve_projectile_impacts();
   std::uint64_t hit=0;for(const auto& b:boxes)if(health(s,b.visual.id)!=100){if(hit)return failed(16);hit=b.visual.id;}
   if(hits!=(expected?1u:0u)||hit!=expected){
    std::fprintf(stderr,"round %d: expected %llu, hit %llu\n",round,(unsigned long long)expected,(unsigned long long)hit);
    return failed(16);
   }
  }
 }
 // 17. Collision-disabled projectiles or targets cannot cause damage via
 // either public impact API or automatic resolution (moved or stationary).
 int regressions=0;
 for(int ghost=0;ghost<2;++ghost)for(int moved=0;moved<2;++moved)for(int api=0;api<3;++api){
  InteractiveStage s;auto p=pickup(1,moved?0:10,0,10,0);auto t=box(80,10,0,4,4);
  if(ghost==0)p.visual.collidable=false;else t.visual.collidable=false;
  if(!s.add(p)||!s.add(t)||!s.set_motion(1,1,0))return failed(17);
  bool destroyed=true;
  const bool hit=api==0?s.impact(1,80,40,destroyed):api==1?s.swept_impact(1,80,40,destroyed):s.resolve_projectile_impacts()!=0;
  if(hit||health(s,80)!=100||s.find(1)->vx!=1||(api!=2&&destroyed)){failed(17);++regressions;}
 }
 // 18. A stopped projectile cannot apply its old sweep a second time.
 {
  InteractiveStage s;bool destroyed=false;
  if(!s.add(pickup(1,0,0,30,0))||!s.add(box(81,8,0,4,4))||!s.add(box(82,20,0,4,4))||!s.set_motion(1,30,0))return failed(18);
  if(!s.swept_impact(1,81,40,destroyed)||destroyed||health(s,81)!=60||s.find(1)->vx!=0)return failed(18);
  destroyed=true;
  if(s.swept_impact(1,82,40,destroyed)||destroyed||health(s,82)!=100){failed(18);++regressions;}
 }
 // 19. Exact power-of-two scaled scenes: nonzero displacement is not
 // stationary, even below 1e-12. Both axes and directions, with strict
 // edge-touch rejection. Independently known crossing geometry.
 for(int e:{-500,-100,-50,-40,-10,0,10,100,500}){
  const double u=std::ldexp(1.0,e);
  for(int axis=0;axis<2;++axis)for(int reverse=0;reverse<2;++reverse)for(int touching=0;touching<2;++touching){
   InteractiveStage s;
   const double start=reverse?8*u:0;
   const double finish=touching?(reverse?4*u:2*u):(reverse?0:8*u);
   const double velocity=reverse?-1.0:1.0;
   auto p=axis==0?pickup(1,start,0,finish,0,u,u):pickup(1,0,start,0,finish,u,u);
   auto t=axis==0?box(83,3*u,0,u,u):box(83,0,3*u,u,u);
   if(!s.add(p)||!s.add(t)||!s.set_motion(1,axis==0?velocity:0,axis==1?velocity:0))return failed(19);
   const unsigned hits=s.resolve_projectile_impacts();
   if(hits!=(touching?0u:1u)||health(s,83)!=(touching?100u:60u)){failed(19);++regressions;}
  }
 }
 if(regressions){std::fprintf(stderr,"projectile eligibility/scale regressions: %d\n",regressions);return 17;}
 std::puts("85 projectile eligibility/scale regression scenarios passed");
 // 20. Independent integer 1D batch oracle: multiple moving pickups,
 // disabled/ghost boxes, arbitrary IDs and ties, live health changes.
 {
  Rng r{0x907a2ba3d39e381bull};
  for(int round=0;round<200;++round){
   InteractiveStage s;
   struct P{int from,to,y;unsigned damage;bool collidable;std::uint64_t id;bool hit=false;};
   struct T{int x,y,w;unsigned health;bool collidable;std::uint64_t id;};
   std::vector<P> ps;std::vector<T> ts;
   // Alternate insertion, using noncontiguous IDs and several coincident boxes.
   for(std::uint64_t i=0;i<20;++i){
    const int x=int(r.next()%21),y=int(r.next()%3)*5,w=1+int(r.next()%4);
    const unsigned hp=20u+unsigned(r.next()%81);
    const bool active=r.next()%5!=0,collidable=r.next()%4!=0;
    auto t=box(1000-7*i,x,y,w,2,hp);t.enabled=active;t.visual.collidable=collidable;
    if(!s.add(t))return failed(20);
    ts.push_back({x,y,w,hp,active&&collidable,t.visual.id});
    if(i>=12)continue;
    const int from=int(r.next()%31)-5,to=int(r.next()%31)-5,py=int(r.next()%3)*5;
    const unsigned d=1u+unsigned(r.next()%100);
    auto p=pickup(2000+11*i,from,py,to,py,2,2,d);p.visual.collidable=r.next()%5!=0;
    if(!s.add(p)||!s.set_motion(p.visual.id,from<=to?1:-1,0))return failed(20);
    ps.push_back({from,to,py,d,p.visual.collidable,p.visual.id});
   }
   unsigned expected=0;
   for(auto& p:ps){
    if(!p.collidable)continue;
    int best=1000;T* target=nullptr;
    for(auto& t:ts){
     if(!t.collidable||t.health==0||p.y!=t.y)continue;
     const int lo=t.x-2,hi=t.x+t.w;
     int distance=0;
     if(p.to>p.from){if(p.from>=hi||p.to<=lo)continue;distance=(std::max)(0,lo-p.from);}
     else if(p.to<p.from){if(p.from<=lo||p.to>=hi)continue;distance=(std::max)(0,p.from-hi);}
     else if(p.from<=lo||p.from>=hi)continue;
     if(distance<best){best=distance;target=&t;}
    }
    if(target){target->health=target->health>p.damage?target->health-p.damage:0;p.hit=true;++expected;}
   }
   if(s.resolve_projectile_impacts()!=expected)return failed(20);
   for(const auto& t:ts)if(health(s,t.id)!=t.health||(t.health==0&&s.find(t.id)->enabled))return failed(20);
   for(const auto& p:ps)if((s.find(p.id)->vx==0)!=p.hit)return failed(20);
  }
 }
 std::puts("200 multi-projectile integer-oracle batches passed");
 // 21. A stored width of one at 2^54 collapses to zero represented
 // area. The first target is invisible to overlap queries, so a sweep
 // must pass through it to the later, representable box on either axis.
 const double far=std::ldexp(1.0,54);
 int bad=0;
 for(bool vertical:{false,true})for(bool batch:{false,true}){
  InteractiveStage s;
  auto p=pickup(1,far-32,0,far+32,0,8,8);
  auto flat=box(2,far,0,1,8);
  auto solid=box(3,far+16,0,8,8);
  if(vertical){
   for(auto* obj:{&p,&flat,&solid}){
    auto& b=obj->visual.bounds;
    std::swap(b.x,b.y);std::swap(b.width,b.height);
    std::swap(obj->previous_x,obj->previous_y);
   }
  }
  if(flat.visual.bounds.has_area()||!solid.visual.bounds.has_area()||
     !s.add(p)||!s.add(flat)||!s.add(solid)||!s.set_motion(1,vertical?0:1,vertical?1:0))return failed(21);
  bool destroyed=false;
  if(batch){
   if(s.resolve_projectile_impacts()!=1||health(s,2)!=100||health(s,3)!=60)++bad;
  }else if(s.swept_impact(1,2,40,destroyed)||destroyed||health(s,2)!=100||
           !s.swept_impact(1,3,40,destroyed)||health(s,3)!=60)++bad;
 }
 // Check the flying object's area as well. Its Y extent rounds to
 // zero throughout the horizontal sweep, inside a larger target.
 {
  InteractiveStage s;
  const auto p=pickup(1,0,far,32,far,4,1);
  const auto t=box(2,12,far-8,4,16);
  double when=-1;
  if(!s.add(p)||!s.add(t)||!s.set_motion(1,1,0))return failed(21);
  if(InteractiveStage::sweep_entry(p,t,when)||when!=-1||
     s.resolve_projectile_impacts()!=0||health(s,2)!=100)++bad;
 }
 // 22. A release starts a fresh path even before the next snapshot.
 {
  InteractiveStage s;
  if(!s.add(pickup(1,0,0,0,0))||!s.add(box(2,40,0,4,4))||
     !s.pickup(1,7,{0,0,4,4})||!s.release(7,100,0,60,0))return failed(22);
  if(s.resolve_projectile_impacts()!=0||health(s,2)!=100||s.find(1)->vx!=60)++bad;
 }
 if(bad){std::fprintf(stderr,"invalid sweep/release cases: %d\n",bad);return failed(21);}
 std::puts("stage projectile order test passed");
 return 0;
}
