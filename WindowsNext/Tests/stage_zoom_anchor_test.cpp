// Stage editor zoom keeps the view's centre in place (Claude).
// Before, Rig::project scaled about the screen's top-left corner, so zooming
// in made the stage slide away to the bottom right.
#include "../Source/Core/stage_background.hpp"
#include <cassert>
#include <cmath>
#include <limits>
using mtb::parallax::Position;
using mtb::parallax::Rig;
static bool near(double a,double b){return std::abs(a-b)<1e-9;}
int main(){
 Rig rig;
 assert(rig.add({1,0,0,0,true}));     // backdrop at the origin, does not follow the camera
 assert(rig.add({2,1,400,300,true}));  // foreground layer whose corner sits at the view centre
 assert(rig.add({3,.5,100,50,true}));
 const Position centre{400,300};
 Position p;

 // 1. A point at the view centre stays there at every zoom, for every depth.
 for(double zoom:{.1,.8,1.0,1.25,2.0,8.0}){
  assert(rig.project(2,{0,0},zoom,p,centre)&&near(p.x,400)&&near(p.y,300));
 }
 // With the camera moved, a depth-1 layer offset by the camera still sits at the centre.
 assert(rig.move(2,464,268));
 assert(rig.project(2,{64,-32},3,p,centre)&&near(p.x,400)&&near(p.y,300));

 // 2. Zoom 1 draws exactly as before, whatever the pivot.
 for(std::uint64_t id:{1u,2u,3u}){
  Position old_way,new_way;
  assert(rig.project(id,{20,10},1,old_way));
  assert(rig.project(id,{20,10},1,new_way,centre));
  assert(near(old_way.x,new_way.x)&&near(old_way.y,new_way.y));
 }

 // 3. The default pivot keeps the original top-left formula.
 assert(rig.project(3,{20,10},2,p)&&near(p.x,2*(100-20*.5))&&near(p.y,2*(50-10*.5)));
 assert(rig.project(3,{20,10},2,p,{0,0})&&near(p.x,180)&&near(p.y,90));

 // 4. Distances from the centre scale by the zoom factor, so the backdrop
 //    grows outward in every direction instead of towards the bottom right.
 assert(rig.project(1,{0,0},2,p,centre));
 assert(near(p.x,400+2*(0-400))&&near(p.y,300+2*(0-300)));  // (-400,-300)

 // 5. Zoom in then out (x1.25, /1.25) puts every layer back where it was.
 Position before,after;
 assert(rig.project(3,{5,7},1,before,centre));
 assert(rig.project(3,{5,7},1.25/1.25,after,centre));
 assert(near(before.x,after.x)&&near(before.y,after.y));

 // 6. A non-finite pivot is refused and leaves the result alone.
 p={11,22};
 const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
 assert(!rig.project(1,{0,0},2,p,{nan,0})&&p.x==11&&p.y==22);
 assert(!rig.project(1,{0,0},2,p,{0,inf})&&p.x==11&&p.y==22);

 // 7. Background sprites: position follows the pivot, size is still width*zoom.
 mtb::stage::Background background;
 assert(background.add({{1,0,0,0,true},10,800,600}));
 auto commands=background.commands({0,0},2,centre);
 assert(commands.size()==1);
 const auto& b=commands[0].sprite.bounds;
 assert(near(b.x,-400)&&near(b.y,-300)&&near(b.width,1600)&&near(b.height,1200));
 // The 800x600 backdrop filled the 800x600 view at zoom 1 and still covers it,
 // centred, at zoom 2 (before, it hung off the bottom right).
 assert(near(b.x+b.width/2,400)&&near(b.y+b.height/2,300));
 // Old call without a pivot is unchanged.
 auto legacy=background.commands({0,0},2);
 assert(legacy.size()==1&&near(legacy[0].sprite.bounds.x,0)&&near(legacy[0].sprite.bounds.y,0));
 // A bad pivot draws nothing rather than drawing in the wrong place.
 assert(background.commands({0,0},2,{nan,nan}).empty());
 return 0;
}
