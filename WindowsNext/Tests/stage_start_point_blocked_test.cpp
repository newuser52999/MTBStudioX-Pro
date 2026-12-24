// A start point inside a closed door or an unbroken breakable must be reported
// before play. Collision only pushes the player out of something they moved
// into, so a player who starts inside one walks straight through it (past a
// locked door without its key). Before this check only static ground counted.
#include "../Source/AppShell/stage_object_editor.hpp"
#include "../Source/Core/stage_play.hpp"
#include <cassert>
#include <cstdio>
#include <cwchar>

using namespace mtb::app::stage_edit;
using mtb::stage::ObjectKind;
using mtb::stage::StagePlay;

static constexpr double pw=StagePlay::player_width, ph=StagePlay::player_height;

static mtb::stage::InteractiveStage ground(){
 mtb::stage::InteractiveStage s;
 assert(add_object(s,1,ObjectKind::Static,{0,300,900,40},0));
 assert(add_object(s,9,ObjectKind::Pickup,{800,270,16,16},0)); // a key for locked doors
 return s;
}
static StageCheck check_at(const mtb::stage::InteractiveStage& s,double x){
 mtb::stage::StageCheckpointSystem points;
 assert(add_checkpoint(points,1,x,300-ph));
 return check_stage(s,points,pw,ph);
}

int main(){
 int failures=0;
 auto expect=[&failures](bool ok,int n){if(!ok){std::printf("check %d failed\n",n);++failures;}};

 // 1. Inside a locked door.
 {
  auto s=ground();
  assert(add_object(s,2,ObjectKind::Door,{300,100,20,200},9));
  const auto c=check_at(s,296);
  expect(c.problem==StageProblem::StartPointInSolid&&c.id==1&&c.other_id==2,1);
 }
 // 2. Inside an unlocked door that has not opened yet.
 {
  auto s=ground();
  assert(add_object(s,2,ObjectKind::Door,{300,100,20,200},0));
  expect(check_at(s,310).problem==StageProblem::StartPointInSolid,2);
 }
 // 3. Inside a breakable crate.
 {
  auto s=ground();
  assert(add_object(s,3,ObjectKind::Destructible,{290,252,40,48},50));
  const auto c=check_at(s,296);
  expect(c.problem==StageProblem::StartPointInSolid&&c.other_id==3,3);
 }
 // 4. A crate that does not collide, and one that is already broken, block nothing.
 {
  auto s=ground();
  mtb::stage::InteractiveObject ghost;
  ghost.visual.id=3;ghost.visual.bounds={290,252,40,48};ghost.visual.collidable=false;
  ghost.kind=ObjectKind::Destructible;ghost.health=50;
  assert(s.add(ghost));
  expect(check_at(s,296).playable(),4);
  auto broken=ground();
  assert(add_object(broken,3,ObjectKind::Destructible,{290,252,40,48},50));
  std::vector<mtb::stage::InteractiveObject> items(broken.objects().begin(),broken.objects().end());
  for(auto& o:items)if(o.visual.id==3){o.enabled=false;o.health=0;}
  assert(broken.replace_all(items));
  expect(check_at(broken,296).playable(),5);
 }
 // 5. One-way platforms, pickups and hazards do not trap a player.
 {
  auto s=ground();
  assert(add_object(s,4,ObjectKind::Platform,{280,270,80,12},0));
  assert(add_object(s,5,ObjectKind::Hazard,{290,290,40,10},25));
  assert(add_object(s,6,ObjectKind::Pickup,{300,260,14,14},0));
  expect(check_at(s,296).playable(),6);
 }
 // 6. Standing right beside a locked door is fine, and play keeps the player out.
 {
  auto s=ground();
  assert(add_object(s,2,ObjectKind::Door,{300,100,20,200},9));
  const double beside=300-pw;
  expect(check_at(s,beside).playable(),7);
  mtb::stage::StageCheckpointSystem points;
  assert(add_checkpoint(points,1,beside,300-ph));
  StagePlay play;
  expect(play.load(s,points),8);
  for(int i=0;i<90;++i)expect(play.update(1.0/60,{1}),9);
  expect(play.player().x<=300-pw+1e-6,10);
 }
 // 7. Ground still counts, and only the start point that is stuck is named.
 {
  auto s=ground();
  assert(add_object(s,3,ObjectKind::Destructible,{500,252,40,48},50));
  mtb::stage::StageCheckpointSystem points;
  assert(add_checkpoint(points,1,40,300-ph));
  assert(add_checkpoint(points,2,510,300-ph));
  const auto c=check_stage(s,points,pw,ph);
  expect(c.problem==StageProblem::StartPointInSolid&&c.id==2&&c.other_id==3,11);
  expect(check_at(s,40).playable(),12);
  expect(check_at(ground(),20).playable(),13);
  mtb::stage::StageCheckpointSystem sunken;
  assert(add_checkpoint(sunken,1,20,290));
  expect(check_stage(ground(),sunken,pw,ph).problem==StageProblem::StartPointInSolid,14);
 }
 // 8. The message names what a person should look for.
 expect(std::wcsstr(problem_text(StageProblem::StartPointInSolid),L"door")!=nullptr,15);

 if(failures)return 1;
 std::puts("stage_start_point_blocked_test passed");
 return 0;
}
