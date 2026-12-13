#include "../Source/AppShell/stage_object_editor.hpp"
#include <cassert>
int main(){
 using namespace mtb::app::stage_edit;
 using mtb::stage::ObjectKind;
 mtb::stage::InteractiveStage stage;

 // Ids are handed out in order and reused once an object goes.
 assert(next_object_id(stage)==1);
 assert(add_object(stage,1,ObjectKind::Static,{0,300,400,40},0));
 assert(next_object_id(stage)==2);
 assert(!add_object(stage,1,ObjectKind::Static,{0,0,10,10},0)); // id taken
 assert(!add_object(stage,2,ObjectKind::Static,{0,0,0,40},0));  // no width

 // Each kind keeps its own setting.
 assert(add_object(stage,2,ObjectKind::Door,{640,140,20,160},7));
 assert(stage.find(2)->locked&&stage.find(2)->required_key==7);
 assert(add_object(stage,3,ObjectKind::Door,{700,140,20,160},0));
 assert(!stage.find(3)->locked&&stage.find(3)->required_key==0);
 assert(add_object(stage,4,ObjectKind::Hazard,{200,304,60,16},40));
 assert(stage.find(4)->damage_per_second==40);
 assert(add_object(stage,5,ObjectKind::Destructible,{300,272,40,48},80));
 assert(stage.find(5)->health==80);
 assert(!add_object(stage,6,ObjectKind::Destructible,{300,272,40,48},0)); // no strength
 assert(!stage.find(6));

 // What the editor shows for a selected object round-trips.
 assert(detail_of(*stage.find(2))==7&&detail_of(*stage.find(4))==40&&detail_of(*stage.find(5))==80);
 assert(detail_of(*stage.find(1))==0&&!detail_label(ObjectKind::Static));
 assert(default_detail(ObjectKind::Hazard)==25&&default_detail(ObjectKind::Destructible)==50);

 // Editing in place keeps the id, and a rejected edit keeps the old object.
 assert(replace_object(stage,5,ObjectKind::Platform,{320,240,120,12},0));
 assert(stage.find(5)->kind==ObjectKind::Platform&&stage.find(5)->visual.bounds.x==320);
 assert(!replace_object(stage,5,ObjectKind::Destructible,{320,240,120,12},0));
 assert(stage.find(5)&&stage.find(5)->kind==ObjectKind::Platform&&stage.find(5)->visual.bounds.x==320);
 assert(!replace_object(stage,99,ObjectKind::Platform,{0,0,10,10},0));

 // Start points: the first is active, and removing the active one hands over.
 mtb::stage::StageCheckpointSystem points;
 assert(next_checkpoint_id(points)==1);
 assert(add_checkpoint(points,1,20,252)&&points.active_id()==1);
 assert(add_checkpoint(points,2,500,252)&&points.active_id()==1);
 assert(next_checkpoint_id(points)==3);
 assert(remove_checkpoint(points,1)&&points.active_id()==2);
 assert(remove_checkpoint(points,2)&&points.active_id()==0&&points.size()==0);
 assert(!remove_checkpoint(points,2));
 assert(add_checkpoint(points,1,0,0)&&points.active_id()==1);

 // A platform with a speed becomes a lift to the given end, and back.
 {
  mtb::stage::InteractiveStage lifts;
  const LiftPath up{100,100};
  assert(add_object(lifts,1,ObjectKind::Platform,{100,300,80,12},0));          // stays put
  assert(lifts.find(1)->speed==0&&detail_of(*lifts.find(1))==0);
  assert(add_object(lifts,2,ObjectKind::Platform,{100,300,80,12},40,&up));
  assert(lifts.find(2)->speed==40&&lifts.find(2)->end_y==100&&lifts.find(2)->returning);
  assert(detail_of(*lifts.find(2))==40&&detail_label(ObjectKind::Platform));
  assert(!add_object(lifts,3,ObjectKind::Platform,{100,300,80,12},40));          // nowhere to go
  const LiftPath nowhere{100,300};
  assert(!add_object(lifts,3,ObjectKind::Platform,{100,300,80,12},40,&nowhere)); // already there
  assert(!lifts.find(3));
  // Editing a lift keeps it a lift with the new path, or leaves it as it was.
  const LiftPath across{400,300};
  assert(replace_object(lifts,2,ObjectKind::Platform,{100,300,80,12},60,&across));
  assert(lifts.find(2)->speed==60&&lifts.find(2)->end_x==400);
  assert(!replace_object(lifts,2,ObjectKind::Platform,{100,300,80,12},60));
  assert(lifts.find(2)->speed==60&&lifts.find(2)->end_x==400);
 }

 // Checking a stage before it is played.
 mtb::stage::InteractiveStage level;
 mtb::stage::StageCheckpointSystem starts;
 assert(check_stage(level,starts).problem==StageProblem::NoGround);
 assert(add_object(level,1,ObjectKind::Static,{0,300,700,40},0));
 assert(check_stage(level,starts).problem==StageProblem::NoStartPoint);
 assert(add_checkpoint(starts,1,20,252));
 assert(check_stage(level,starts).playable());

 // A start point inside the ground, or hanging in the air, is reported.
 mtb::stage::StageCheckpointSystem sunken;
 assert(add_checkpoint(sunken,1,20,290));
 assert(check_stage(level,sunken).problem==StageProblem::StartPointInSolid);
 mtb::stage::StageCheckpointSystem floating;
 assert(add_checkpoint(floating,1,20,0));
 auto air=check_stage(level,floating);
 assert(air.problem==StageProblem::StartPointOffGround&&air.id==1);

 // A door whose key is not in the stage, and solid objects on top of each other.
 assert(add_object(level,2,ObjectKind::Door,{640,140,20,160},9));
 auto keyless=check_stage(level,starts);
 assert(keyless.problem==StageProblem::DoorKeyMissing&&keyless.id==2&&keyless.other_id==9);
 assert(add_object(level,9,ObjectKind::Pickup,{300,270,16,16},0));
 assert(check_stage(level,starts).playable());
 assert(add_object(level,10,ObjectKind::Platform,{100,310,80,12},0));
 auto clash=check_stage(level,starts);
 assert(clash.problem==StageProblem::ObjectsOverlap&&clash.other_id==10);
 assert(problem_text(StageProblem::None)!=problem_text(StageProblem::NoGround));

 // ---- Editing controls ----
 {
  assert(snap(37,16)==32&&snap(40,16)==48&&snap(-9,16)==-16&&snap(13,0)==13&&snap(13,1)==13);
  mtb::stage::InteractiveStage s;
  assert(add_object(s,1,ObjectKind::Static,{0,300,400,40},0));
  assert(add_object(s,2,ObjectKind::Hazard,{200,280,60,16},40));
  assert(add_object(s,3,ObjectKind::Static,{500,300,100,40},0));
  // Moving keeps the kind's setting and the list order.
  assert(move_object(s,2,10,-5));
  assert(s.find(2)->visual.bounds.x==210&&s.find(2)->visual.bounds.y==275&&s.find(2)->damage_per_second==40);
  assert(s.objects()[0].visual.id==1&&s.objects()[1].visual.id==2&&s.objects()[2].visual.id==3);
  assert(!move_object(s,99,1,1));
  assert(!move_object(s,2,200000,0)&&s.find(2)->visual.bounds.x==210); // refused, unchanged
  assert(snap_object(s,2,16)&&s.find(2)->visual.bounds.x==208&&s.find(2)->visual.bounds.y==272);
  // A lift carries its path when moved.
  LiftPath path{100,100};
  assert(add_object(s,4,ObjectKind::Platform,{0,100,80,16},3,&path));
  assert(move_object(s,4,50,0));
  assert(s.find(4)->start_x==50&&s.find(4)->end_x==150&&s.find(4)->end_y==100&&s.find(4)->speed==3);
  // Duplicating copies every setting under a new id.
  const auto copy=duplicate_object(s,2,32,0);
  assert(copy==5&&s.find(5)->kind==ObjectKind::Hazard&&s.find(5)->damage_per_second==40);
  assert(s.find(5)->visual.bounds.x==240&&s.find(2)->visual.bounds.x==208);
  assert(!duplicate_object(s,99,0,0));

  // Start points move and switch which one is active.
  mtb::stage::StageCheckpointSystem points;
  assert(add_checkpoint(points,1,10,250)&&add_checkpoint(points,2,500,250));
  assert(points.active_id()==1);
  assert(move_checkpoint(points,2,520,240)&&points.active_id()==1);
  assert(points.snapshot()[1].x==520&&points.snapshot()[1].y==240);
  assert(!move_checkpoint(points,7,0,0));
  assert(make_checkpoint_active(points,2)&&points.active_id()==2);
  assert(move_checkpoint(points,2,530,240)&&points.active_id()==2);

  // Undo and redo walk back and forth; a new change drops the redo steps.
  EditHistory history(2);
  StageSnapshot current{s,points};
  assert(!history.can_undo()&&!history.undo(current));
  history.record(current);
  current.objects.remove(5);
  history.record(current);
  current.objects.remove(4);
  assert(!current.objects.find(4)&&!current.objects.find(5));
  assert(history.undo(current)&&current.objects.find(4)&&!current.objects.find(5));
  assert(history.undo(current)&&current.objects.find(5));
  assert(!history.undo(current));
  assert(history.redo(current)&&!current.objects.find(5)&&current.objects.find(4));
  history.record(current);current.objects.remove(1);
  assert(!history.can_redo());
  // The limit drops the oldest step.
  history.record(current);history.record(current);
  assert(history.undo_count()==2);
  history.clear();
  assert(!history.can_undo()&&!history.can_redo());
 }
}
