// Fuzz of PhysicsBridge::resolve_character_motion, the collision step every
// platformer and Survival Horror move goes through. A body that starts clear
// of every solid block and moves less than its own size and the smallest
// block in one step must end clear of every solid block, never further than
// it asked to go, and with hit flags that match what happened. Blocks are
// ground, closed doors and unbroken breakables, packed close together so
// corners, gaps the body only just fits and blocks touching each other all
// come up. Open doors, broken crates, hazards and pickups never block.
#include "../Source/Core/stage_physics_basic.hpp"
#include "../Source/Core/stage_objects.hpp"
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <cstdio>
#include <random>
#include <limits>
#include <vector>

using namespace mtb::stage;
using mtb::scene2d::Bounds;

namespace {
int failures=0;
void check(bool ok,const char* what,unsigned seed){
 if(ok)return;
 if(++failures<=10)std::fprintf(stderr,"stage_collision_resolve_fuzz: %s (stage %u)\n",what,seed);
}
// Overlap by more than rounding (1e-9 of the coordinates): a body put flush
// against a block may sit a rounding step inside it, which is touching.
bool overlaps(const Bounds& a,const Bounds& b){
 const double t=1e-9*(std::max)({1.0,std::abs(a.x),std::abs(a.y),std::abs(b.x),std::abs(b.y)});
 return a.x<b.x+b.width-t&&b.x<a.x+a.width-t&&a.y<b.y+b.height-t&&b.y<a.y+a.height-t;
}
bool blocking(const InteractiveStage& stage,const InteractiveObject& o){
 if(!o.enabled||!o.visual.collidable)return false;
 if(o.kind==ObjectKind::Static||o.kind==ObjectKind::Destructible)return true;
 return o.kind==ObjectKind::Door&&!stage.door_passable(o.visual.id);
}
}

int main(){
 BasicPhysics basic;PhysicsBridge bridge;
 if(!bridge.select(PhysicsProvider::External,basic.callbacks())||!bridge.register_character({1,0,0,0,0})){
  std::fprintf(stderr,"stage_collision_resolve_fuzz: bridge setup failed\n");return 1;
 }
 std::mt19937 rng(20261219u);
 auto uni=[&](double lo,double hi){return std::uniform_real_distribution<double>(lo,hi)(rng);};
 unsigned moves=0,blocked_moves=0,stages=0;
 for(unsigned s=0;s<600;++s){
  InteractiveStage stage;std::uint64_t id=10;
  const double cell=uni(12,40);
  const unsigned count=4+static_cast<unsigned>(rng()%30);
  for(unsigned i=0;i<count;++i){
   InteractiveObject o;o.visual.id=id++;
   // Snap some blocks to a grid so edges touch exactly, as editor Snap does.
   const bool snapped=rng()%2==0;
   double x=uni(0,300),y=uni(0,300);
   if(snapped){x=std::floor(x/cell)*cell;y=std::floor(y/cell)*cell;}
   o.visual.bounds={x,y,snapped?cell:uni(cell*.5,cell*3),snapped?cell:uni(cell*.5,cell*3)};
   const unsigned k=static_cast<unsigned>(rng()%10);
   o.kind=k<5?ObjectKind::Static:k<7?ObjectKind::Door:k<8?ObjectKind::Destructible:k<9?ObjectKind::Hazard:ObjectKind::Pickup;
   if(!stage.add(o)){check(false,"stage object refused",s);continue;}
   if(o.kind==ObjectKind::Door&&rng()%2==0){stage.set_door_open(o.visual.id,true);stage.advance_doors(.25);stage.advance_doors(.25);} // open: passable
   if(o.kind==ObjectKind::Hazard)stage.configure_hazard(o.visual.id,10,0,0);
   if(o.kind==ObjectKind::Destructible&&rng()%3==0){bool gone=false;stage.damage(o.visual.id,1000,gone);}
  }
  std::vector<Bounds> solids;double smallest=1e9;
  for(const auto& o:stage.objects())if(blocking(stage,o)){
   solids.push_back(o.visual.bounds);
   smallest=(std::min)(smallest,(std::min)(o.visual.bounds.width,o.visual.bounds.height));
  }
  ++stages;
  for(unsigned m=0;m<200;++m){
   const double w=uni(6,cell),h=uni(6,cell*1.5);
   Bounds from{uni(-20,320),uni(-20,320),w,h};
   if(rng()%4==0){from.x=std::round(from.x/cell)*cell;from.y=std::round(from.y/cell)*cell;} // flush against an edge
   bool clear=true;for(const auto& b:solids)if(overlaps(from,b)){clear=false;break;}
   if(!clear)continue;
   const double reach=(std::min)({w,h,smallest})*.95;
   Bounds to=from;to.x+=uni(-reach,reach);to.y+=uni(-reach,reach);
   if(rng()%6==0)to.x=from.x; // straight drops and jumps
   if(rng()%6==0)to.y=from.y; // flat runs
   PhysicsBridge::CharacterResolution r;
   if(!bridge.resolve_character_motion(stage,1,from,to,1.0/60.0,r)){check(false,"resolve refused a valid move",s);continue;}
   ++moves;
   bool inside=false;for(const auto& b:solids)if(overlaps(r.bounds,b))inside=true;
   check(!inside,"body ended inside a solid block",s);
   if(inside&&failures<=3){std::fprintf(stderr,"  from %.17g %.17g %.17g %.17g to %.17g %.17g -> %.17g %.17g L%d R%d G%d C%d\n",from.x,from.y,w,h,to.x,to.y,r.bounds.x,r.bounds.y,r.hit_left,r.hit_right,r.grounded,r.hit_ceiling);
    for(const auto& b:solids)if(overlaps(r.bounds,b)||overlaps(Bounds{(std::min)(from.x,to.x)-1,(std::min)(from.y,to.y)-1,w+std::abs(to.x-from.x)+2,h+std::abs(to.y-from.y)+2},b))std::fprintf(stderr,"  block %.17g %.17g %.17g %.17g%s\n",b.x,b.y,b.width,b.height,overlaps(r.bounds,b)?" <- inside":"");}
   check(r.bounds.width==w&&r.bounds.height==h,"body size changed",s);
   check(std::isfinite(r.bounds.x)&&std::isfinite(r.bounds.y),"body position not finite",s);
   const double dx=to.x-from.x,dy=to.y-from.y;
   // Never pushed further than asked, or backwards past where it started.
   const double gx=r.bounds.x-from.x,gy=r.bounds.y-from.y;
   check(dx>=0?(gx>=-1e-9&&gx<=dx+1e-9):(gx<=1e-9&&gx>=dx-1e-9),"horizontal move overshot or reversed",s);
   check(dy>=0?(gy>=-1e-9&&gy<=dy+1e-9):(gy<=1e-9&&gy>=dy-1e-9),"vertical move overshot or reversed",s);
   if(r.hit_left)check(dx<0,"hit_left while not moving left",s);
   if(r.hit_right)check(dx>0,"hit_right while not moving right",s);
   if(r.hit_ceiling)check(dy<0,"hit_ceiling while not moving up",s);
   if(r.bounds.x!=to.x||r.bounds.y!=to.y)++blocked_moves;
   // An unobstructed move goes exactly where it asked.
   bool path_clear=true;
   {Bounds sweep{(std::min)(from.x,to.x),(std::min)(from.y,to.y),w+std::abs(dx),h+std::abs(dy)};
    for(const auto& b:solids)if(overlaps(sweep,b))path_clear=false;}
   if(path_clear)check(r.bounds.x==to.x&&r.bounds.y==to.y&&!r.hit_left&&!r.hit_right&&!r.hit_ceiling,"clear move was changed",s);
  }
 }
 // Non-blocking kinds never stop the body, and a door that opens stops blocking.
 {
  InteractiveStage stage;InteractiveObject door;door.visual.id=5;door.visual.bounds={20,0,10,40};door.kind=ObjectKind::Door;
  InteractiveObject crate;crate.visual.id=6;crate.visual.bounds={40,0,10,40};crate.kind=ObjectKind::Destructible;
  if(!stage.add(door)||!stage.add(crate)||!stage.configure_door(5,true,9)){std::fprintf(stderr,"stage_collision_resolve_fuzz: door setup failed\n");return 1;}
  PhysicsBridge::CharacterResolution r;
  check(bridge.resolve_character_motion(stage,1,{5,10,10,10},{14,10,10,10},1.0/60.0,r)&&r.hit_right&&r.bounds.x==10,"closed door did not stop the body",0);
  check(stage.unlock_door(5,9)&&stage.set_door_open(5,true)&&stage.advance_doors(.25)&&stage.advance_doors(.25)&&stage.door_passable(5),"door would not open",0);
  check(bridge.resolve_character_motion(stage,1,{5,10,10,10},{14,10,10,10},1.0/60.0,r)&&!r.hit_right&&r.bounds.x==14,"open door still blocked",0);
  check(bridge.resolve_character_motion(stage,1,{25,10,10,10},{34,10,10,10},1.0/60.0,r)&&r.hit_right&&r.bounds.x==30,"crate did not stop the body",0);
  bool gone=false;check(stage.damage(6,100,gone)&&gone,"crate would not break",0);
  check(bridge.resolve_character_motion(stage,1,{25,10,10,10},{34,10,10,10},1.0/60.0,r)&&!r.hit_right&&r.bounds.x==34,"broken crate still blocked",0);
 }
 // Found by this fuzz: landing put the body flush as b.y - height, which can
 // round to one step inside the floor. The next step then judged the body as
 // already inside and let it fall straight through.
 {
  InteractiveStage stage;InteractiveObject ground;ground.visual.id=5;ground.kind=ObjectKind::Static;
  ground.visual.bounds={235.96454753566772,235.74957484159196,35.946650991344349,24.720835231535847};
  if(!stage.add(ground)){std::fprintf(stderr,"stage_collision_resolve_fuzz: ground setup failed\n");return 1;}
  Bounds body{232.89094513133639,212.74925039626183,20.03685247848269,16.669559949850211};
  bool landed=false;
  for(int i=0;i<6;++i){
   PhysicsBridge::CharacterResolution r;Bounds to=body;to.y+=11.37;
   if(!bridge.resolve_character_motion(stage,1,body,to,1.0/60.0,r)){check(false,"drop step refused",1);break;}
   check(!r.bounds.intersects(ground.visual.bounds),"falling body ended inside the floor",1);
   if(i>0)check(r.grounded&&r.bounds.y==body.y,"body sank through the floor after landing",1);
   landed=landed||r.grounded;body=r.bounds;
  }
  check(landed,"falling body never landed",1);
 }
 // The same rounding on two touching floor tiles: walking across the seam must
 // not catch on the second tile's side.
 {
  InteractiveStage stage;
  for(std::uint64_t i=0;i<3;++i){InteractiveObject t;t.visual.id=20+i;t.kind=ObjectKind::Static;t.visual.bounds={30.3*static_cast<double>(i),100.1,30.3,20.7};if(!stage.add(t)){std::fprintf(stderr,"stage_collision_resolve_fuzz: tile setup failed\n");return 1;}}
  Bounds body{2.1,60.05,13.3,17.9};
  PhysicsBridge::CharacterResolution r;
  for(int i=0;i<4;++i){Bounds to=body;to.y+=9.81;if(bridge.resolve_character_motion(stage,1,body,to,1.0/60.0,r))body=r.bounds;}
  check(r.grounded,"body did not land on the tiles",2);
  for(int i=0;i<40;++i){
   Bounds to=body;to.x+=1.7;to.y+=0.2; // gravity pulls a little every step
   if(!bridge.resolve_character_motion(stage,1,body,to,1.0/60.0,r)){check(false,"walk step refused",2);break;}
   check(!r.hit_right,"walking body caught on a tile seam",2);
   check(r.grounded,"walking body lost the floor",2);
   body=r.bounds;
  }
  check(body.x>2.1+1.7*40-1e-6,"walking body did not get across the tiles",2);
 }
 // Represented-area guards shared with scene2d: positive stored sizes may
 // round back to their origin. Such objects have no collision area.
 {
  const double x=1e20;
  const double ulp=std::nextafter(x,(std::numeric_limits<double>::infinity)())-x;
  InteractiveStage stage;
  InteractiveObject wall;wall.visual.id=100;wall.kind=ObjectKind::Static;
  wall.visual.bounds={x,-2,1,4};
  check(wall.visual.bounds.valid()&&!wall.visual.bounds.has_area()&&stage.add(wall),"collapsed wall setup",3);
  const Bounds left{x-16*ulp,0,2*ulp,1},right{x+16*ulp,0,2*ulp,1};
  check(left.has_area()&&right.has_area(),"represented character setup",3);
  PhysicsBridge::CharacterResolution r;
  check(bridge.resolve_character_motion(stage,1,left,right,1.0/120.0,r)&&
        !r.hit_right&&r.bounds.x==right.x,"collapsed wall blocked rightward motion",3);
  check(bridge.resolve_character_motion(stage,1,right,left,1.0/120.0,r)&&
        !r.hit_left&&r.bounds.x==left.x,"collapsed wall blocked leftward motion",3);
  // A true positive represented wall at the same scale still blocks.
  check(stage.remove(100),"collapsed wall removal",3);
  wall.visual.bounds.width=2*ulp;
  check(wall.visual.bounds.has_area()&&stage.add(wall),"represented wall setup",3);
  check(bridge.resolve_character_motion(stage,1,left,right,1.0/120.0,r)&&
        r.hit_right&&r.bounds.x==x-left.width,"represented wall stopped blocking",3);

  InteractiveStage platforms;
  InteractiveObject platform;platform.visual.id=101;platform.kind=ObjectKind::Platform;
  platform.visual.bounds={-10,x,20,1};
  check(platform.visual.bounds.valid()&&!platform.visual.bounds.has_area()&&platforms.add(platform),"collapsed platform setup",4);
  const Bounds above{0,x-16*ulp,1,2*ulp},below{0,x+16*ulp,1,2*ulp};
  check(bridge.resolve_character_motion(platforms,1,above,below,1.0/120.0,r)&&
        !r.grounded&&r.support_platform==0&&r.bounds.y==below.y,"collapsed platform supported a landing",4);
  const bool attached=bridge.attach_character_to_platform(platforms,1,101,{0,x-2*ulp,1,2*ulp});
  check(!attached,"attached to a collapsed platform",4);
  if(attached)bridge.detach_character_from_platform(1);
  check(platforms.remove(101),"collapsed platform removal",4);
  platform.visual.bounds.height=2*ulp;
  check(platform.visual.bounds.has_area()&&platforms.add(platform),"represented platform setup",4);
  check(bridge.resolve_character_motion(platforms,1,above,below,1.0/120.0,r)&&
        r.grounded&&r.support_platform==101&&r.bounds.y==x-above.height,"represented platform stopped supporting landings",4);

  InteractiveStage decorative;
  platform.visual.id=102;platform.visual.bounds={0,10,100,10};platform.visual.collidable=false;
  check(decorative.add(platform),"decorative platform setup",5);
  const bool decoration_attached=bridge.attach_character_to_platform(decorative,1,102,{1,8,1,2});
  check(!decoration_attached,"attached to a noncollidable platform",5);
  if(decoration_attached)bridge.detach_character_from_platform(1);

  // A previously attached platform can collapse when its origin changes.
  // Refuse before carrying, and rollback a platform that collapses during
  // the same step without publishing a passenger displacement.
  PhysicsBodyState original_body{},after_body{};
  check(bridge.read_character(1,original_body),"passenger state setup",5);
  InteractiveStage riding;
  platform.visual.id=104;platform.visual.collidable=true;platform.visual.bounds={0,10,100,10};
  check(riding.add(platform)&&bridge.attach_character_to_platform(riding,1,104,{1,8,1,2}),"real platform attachment setup",5);
  check(riding.move(104,x,10)&&!riding.find(104)->visual.bounds.has_area(),"existing platform collapse setup",5);
  check(!bridge.advance_platforms_with_passengers(riding,0)&&bridge.read_character(1,after_body)&&
        after_body.x==original_body.x&&after_body.y==original_body.y,"carried passenger on already collapsed geometry",5);
  check(bridge.detach_character_from_platform(1),"detach after rejected carry",5);
  InteractiveStage moving;
  const double end=std::ldexp(1.0,53),start=end-2;
  platform.visual.id=105;platform.visual.bounds={start,10,1,1};
  check(platform.visual.bounds.has_area()&&moving.add(platform)&&
        moving.configure_platform(105,start,10,end,10,8,false)&&
        bridge.set_character_position(1,start,9)&&
        bridge.attach_character_to_platform(moving,1,105,{start,9,1,1}),"moving platform collapse setup",5);
  check(!bridge.advance_platforms_with_passengers(moving,.25)&&
        moving.find(105)->visual.bounds.x==start&&moving.find(105)->progress==0&&
        bridge.read_character(1,after_body)&&after_body.x==start&&after_body.y==9,
        "platform/passenger transaction published collapsed destination",5);
  check(bridge.detach_character_from_platform(1)&&bridge.set_character_position(1,original_body.x,original_body.y),"restore passenger after rejection",5);

  InteractiveStage empty;
  const Bounds collapsed{x,0,1,2};
  PhysicsBridge::CharacterContact contact;
  contact.object_id=999;contact.hazards={888};
  check(!bridge.query_character_contacts(empty,1,collapsed,1.0/120.0,contact)&&
        contact.object_id==999&&contact.hazards==std::vector<std::uint64_t>{888},"collapsed contact query published a result",6);
  r.bounds={42,43,1,1};r.support_platform=777;
  check(!bridge.resolve_character_motion(empty,1,collapsed,collapsed,1.0/120.0,r)&&
        r.bounds.x==42&&r.support_platform==777,"collapsed motion published a result",6);
  const double max=(std::numeric_limits<double>::max)();
  const Bounds far_left{-max*.75,0,max*.001,1},far_right{max*.75,0,max*.001,1};
  check(far_left.has_area()&&far_right.has_area(),"finite endpoint setup",6);
  r.bounds={42,43,1,1};r.support_platform=777;
  check(!bridge.resolve_character_motion(empty,1,far_left,far_right,1.0/120.0,r)&&
        r.bounds.x==42&&r.support_platform==777,"overflowing displacement published a result",6);
  // Existing public stage configuration can place a platform where its
  // finite origin + finite stored extent overflows. Refuse queries against
  // this malformed collidable geometry rather than silently skipping it.
  InteractiveStage malformed;
  platform.visual.id=103;platform.visual.collidable=true;platform.visual.bounds={0,0,max*.5,1};
  check(malformed.add(platform)&&malformed.configure_platform(103,max,0,max,0,1,false)&&
        !malformed.find(103)->visual.bounds.valid(),"invalid stage endpoint setup",7);
  contact.object_id=999;contact.hazards={888};
  check(!bridge.query_character_contacts(malformed,1,{0,0,1,1},1.0/120.0,contact)&&
        contact.object_id==999&&contact.hazards==std::vector<std::uint64_t>{888},"invalid collidable geometry accepted in contact query",7);
  r.bounds={42,43,1,1};r.support_platform=777;
  check(!bridge.resolve_character_motion(malformed,1,{0,0,1,1},{1,1,1,1},1.0/120.0,r)&&
        r.bounds.x==42&&r.support_platform==777,"invalid collidable geometry accepted in motion query",7);
 }
 std::printf("stage_collision_resolve_fuzz: %u stages, %u moves, %u stopped by a block, %d failures\n",stages,moves,blocked_moves,failures);
 if(moves<50000||blocked_moves<1000){std::fprintf(stderr,"stage_collision_resolve_fuzz: too few moves exercised\n");return 2;}
 return failures?1:0;
}
