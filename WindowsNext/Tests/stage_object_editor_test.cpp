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
}
