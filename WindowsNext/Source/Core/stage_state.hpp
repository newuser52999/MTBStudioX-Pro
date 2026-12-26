#pragma once
#include "stage_checkpoint.hpp"
#include <iomanip>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <limits>
#include <ostream>
#include <string>
#include <vector>
#include <utility>
namespace mtb::stage {
// Versioned, renderer-independent stage runtime persistence. Loading is
// transactional: malformed input never partially replaces live stage state.
inline bool save_stage_state(std::ostream& out,const InteractiveStage& stage,const StageCheckpointSystem& checkpoints){
 const auto points=checkpoints.snapshot();if(stage.size()>4096||points.size()>4096)return false;
 // All 17 digits so a save and reopen does not move anything; the caller's
 // stream precision is put back afterwards.
 const auto caller_precision=out.precision();
 out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<"MTB_STAGE_STATE_1\n"<<stage.size()<<' '<<points.size()<<' '<<checkpoints.active_id()<<'\n';
 for(const auto& o:stage.objects())out<<o.visual.id<<' '<<o.visual.bounds.x<<' '<<o.visual.bounds.y<<' '<<o.visual.bounds.width<<' '<<o.visual.bounds.height<<' '<<o.visual.layer<<' '<<int(o.visual.visible)<<' '<<int(o.visual.collidable)<<' '<<int(o.kind)<<' '<<o.health<<' '<<int(o.enabled)<<' '<<o.carrier<<' '<<o.vx<<' '<<o.vy<<' '<<o.previous_x<<' '<<o.previous_y<<' '<<o.impact_damage<<' '<<o.start_x<<' '<<o.start_y<<' '<<o.end_x<<' '<<o.end_y<<' '<<o.speed<<' '<<o.progress<<' '<<int(o.returning)<<' '<<int(o.locked)<<' '<<int(o.open)<<' '<<o.required_key<<' '<<o.door_progress<<' '<<o.door_speed<<' '<<o.damage_per_second<<' '<<o.active_period<<' '<<o.inactive_period<<' '<<o.phase<<' '<<int(o.hazard_enabled)<<'\n';
 for(const auto& p:points)out<<p.id<<' '<<p.x<<' '<<p.y<<'\n';
 out.precision(caller_precision);
 return bool(out);
}
inline bool load_stage_state(std::istream& in,InteractiveStage& stage,StageCheckpointSystem& checkpoints){
 std::string magic;std::size_t object_count=0,point_count=0;std::uint64_t active=0;
 if(!(in>>magic>>object_count>>point_count>>active)||magic!="MTB_STAGE_STATE_1"||object_count>4096||point_count>4096)return false;
 std::vector<InteractiveObject> objects;objects.reserve(object_count);
 auto read_bool=[&](int& v){return bool(in>>v)&&(v==0||v==1);};
 for(std::size_t i=0;i<object_count;++i){
 InteractiveObject o;int visible=0,collidable=0,kind=0,enabled=0,returning=0,locked=0,open=0,hazard=0;
 if(!(in>>o.visual.id>>o.visual.bounds.x>>o.visual.bounds.y>>o.visual.bounds.width>>o.visual.bounds.height>>o.visual.layer)||!read_bool(visible)||!read_bool(collidable)||!(in>>kind>>o.health)||!read_bool(enabled)||!(in>>o.carrier>>o.vx>>o.vy>>o.previous_x>>o.previous_y>>o.impact_damage>>o.start_x>>o.start_y>>o.end_x>>o.end_y>>o.speed>>o.progress)||!read_bool(returning)||!read_bool(locked)||!read_bool(open)||!(in>>o.required_key>>o.door_progress>>o.door_speed>>o.damage_per_second>>o.active_period>>o.inactive_period>>o.phase)||!read_bool(hazard)||kind<0||kind>static_cast<int>(ObjectKind::Hazard))return false;
 o.visual.visible=visible!=0;o.visual.collidable=collidable!=0;o.kind=static_cast<ObjectKind>(kind);o.enabled=enabled!=0;o.returning=returning!=0;o.locked=locked!=0;o.open=open!=0;o.hazard_enabled=hazard!=0;objects.push_back(o);
 }
 std::vector<CheckpointState> points;points.reserve(point_count);
 for(std::size_t i=0;i<point_count;++i){CheckpointState p; if(!(in>>p.id>>p.x>>p.y))return false;points.push_back(p);}
 in>>std::ws;if(!in.eof())return false;
 InteractiveStage next_stage;if(!next_stage.replace_all(objects))return false;
 StageCheckpointSystem next_checkpoints;if(!next_checkpoints.restore(points,active))return false;
 stage=std::move(next_stage);
 checkpoints=std::move(next_checkpoints);
 return true;
}
}
