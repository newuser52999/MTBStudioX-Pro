// Edge cases for the stage editor's undo history and the play camera added in
// PR #11: a refused restore must not move the history, snapping something
// already on the grid is not a change, and bad numbers never reach the camera.
#include "../Source/AppShell/stage_object_editor.hpp"
#include "../Source/AppShell/play_camera.hpp"
#include <cassert>
#include <cmath>
#include <limits>

using namespace mtb::app::stage_edit;
using mtb::stage::ObjectKind;

static StageSnapshot with_objects(std::initializer_list<std::uint64_t> ids){
 StageSnapshot s;
 double x=0;
 for(auto id:ids){assert(add_object(s.objects,id,ObjectKind::Static,{x,300,40,40},0));x+=50;}
 return s;
}
static std::size_t count(const StageSnapshot& s){return s.objects.objects().size();}

int main(){
 // ---- Undo/redo with a restore that can fail ----
 {
  EditHistory history;
  StageSnapshot current=with_objects({1});
  history.record(current);
  assert(add_object(current.objects,2,ObjectKind::Static,{100,300,40,40},0));
  history.record(current);
  assert(add_object(current.objects,3,ObjectKind::Static,{200,300,40,40},0));
  assert(count(current)==3&&history.undo_count()==2);

  StageSnapshot shown=current;            // what the project holds
  bool accept=false;
  auto apply=[&](const StageSnapshot& s){if(!accept)return false;shown=s;return true;};

  // Refused: the screen, `current` and both stacks stay exactly as they were.
  assert(!history.undo(current,apply));
  assert(count(current)==3&&count(shown)==3);
  assert(history.undo_count()==2&&history.redo_count()==0);
  // Accepted: one step back, and the project sees it.
  accept=true;
  assert(history.undo(current,apply));
  assert(count(current)==2&&count(shown)==2&&history.undo_count()==1&&history.redo_count()==1);
  // A refused redo leaves the redo step waiting instead of losing it.
  accept=false;
  assert(!history.redo(current,apply));
  assert(count(current)==2&&history.undo_count()==1&&history.redo_count()==1);
  // The next undo after a refusal is still the step the person expects (to 1
  // object), not one further back.
  accept=true;
  assert(history.undo(current,apply)&&count(current)==1&&count(shown)==1);
  assert(!history.undo(current,apply)); // nothing left
  assert(history.redo(current,apply)&&count(current)==2);
  assert(history.redo(current,apply)&&count(current)==3&&count(shown)==3);
  assert(!history.redo(current,apply)&&count(current)==3);
  // An empty history never calls apply.
  EditHistory empty;
  bool called=false;
  auto spy=[&](const StageSnapshot&){called=true;return true;};
  assert(!empty.undo(current,spy)&&!empty.redo(current,spy)&&!called);
 }

 // ---- Snapping something already on the grid is not a change ----
 {
  assert(on_grid(32,48,16)&&!on_grid(33,48,16)&&!on_grid(32,47,16));
  assert(on_grid(-16,0,16)&&on_grid(13,7,1)&&on_grid(13,7,0)); // grid off: always on it
  const double nan=std::numeric_limits<double>::quiet_NaN();
  assert(!on_grid(nan,0,16)); // NaN is never "on the grid", so it is not silently kept
  mtb::stage::InteractiveStage s;
  assert(add_object(s,1,ObjectKind::Static,{32,288,64,16},0));
  assert(on_grid(s.find(1)->visual.bounds.x,s.find(1)->visual.bounds.y,16));
  assert(snap_object(s,1,16)&&s.find(1)->visual.bounds.x==32); // still allowed, just unchanged
  assert(add_object(s,2,ObjectKind::Static,{37,330,64,16},0));
  assert(!on_grid(37,330,16)&&snap_object(s,2,16));
  assert(on_grid(s.find(2)->visual.bounds.x,s.find(2)->visual.bounds.y,16));
 }

 // ---- Camera: bad numbers never poison it ----
 {
  using namespace mtb::app::play_camera;
  const double nan=std::numeric_limits<double>::quiet_NaN();
  const double inf=std::numeric_limits<double>::infinity();
  const View view{640,360};
  const World world{0,0,1280,360};
  FollowCamera camera;
  camera.update(600,250,24,48,1,1.0/60,view,world);
  const double x0=camera.x(),y0=camera.y();
  assert(std::isfinite(x0)&&std::isfinite(y0));
  // A NaN or infinite player size is ignored (before, it made the camera NaN
  // for the rest of the level).
  camera.update(610,250,nan,48,1,1.0/60,view,world);
  camera.update(610,250,24,inf,1,1.0/60,view,world);
  assert(camera.x()==x0&&camera.y()==y0);
  // A bad view or tuning value is ignored too.
  camera.update(610,250,24,48,1,1.0/60,View{nan,360},world);
  Tuning bad;bad.look_ahead=nan;
  camera.update(610,250,24,48,1,1.0/60,view,world,bad);
  Tuning slow;slow.follow_x=nan;slow.follow_y=inf;
  camera.update(610,250,24,48,1,1.0/60,view,world,slow);
  assert(std::isfinite(camera.x())&&std::isfinite(camera.y()));
  // A stage with an unknown edge still follows the player, finitely.
  camera.update(700,250,24,48,1,1.0/60,view,World{0,0,nan,360});
  assert(std::isfinite(camera.x()));
  // And it still works normally afterwards.
  for(int i=0;i<600;++i)camera.update(600,250,24,48,1,1.0/60,view,world);
  assert(std::abs(camera.x()-(612+70-320))<0.5);
  // An unplaced camera given bad input stays unplaced, then places normally.
  FollowCamera fresh;
  fresh.update(100,100,nan,48,1,1.0/60,view,world);
  assert(!fresh.placed());
  fresh.update(100,250,24,48,1,1.0/60,view,world);
  assert(fresh.placed()&&fresh.x()==0);
  // Facing 0 counts as right; a huge frame is clamped, not a teleport past the edge.
  fresh.reset();
  fresh.update(1250,250,24,48,0,1e9,view,world);
  assert(fresh.x()==1280-640);
  // Hours of shaking stay bounded.
  Shake shake;
  for(int i=0;i<100000;++i)shake.advance(.25);
  shake.start(5,1);shake.advance(.1);
  assert(std::abs(shake.offset_x())<=5&&std::abs(shake.offset_y())<=5);
 }
 return 0;
}
