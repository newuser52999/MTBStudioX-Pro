#include "../Source/Core/blueprint_debugger.hpp"
#include "../Source/Core/blueprint_profiler.hpp"
#include <array>
#include <chrono>
#include <span>
#include <limits>
#include <sstream>
#include <thread>
#include <type_traits>
#include <utility>

static_assert(noexcept(std::declval<mtb::blueprint::BlueprintProfiler::Scope&>().~Scope()));
static_assert(std::is_nothrow_move_constructible_v<mtb::blueprint::BlueprintProfiler::Scope>);
int main(){using namespace mtb::blueprint;
 BlueprintDebugger dbg(3U);
 if(!dbg.add_breakpoint(1,10)||dbg.add_breakpoint(1,10)||dbg.add_breakpoint(0,10)||!dbg.has_breakpoint(1,10))return 1;
 if(!dbg.should_break_before(1,10)||dbg.should_break_before(2,11))return 2;
 dbg.on_node_started(1,10,100,7);auto state=dbg.snapshot();
 if(state.mode!=DebugRunMode::Paused||state.current_node!=10||state.retained_events!=2)return 3;
 if(!dbg.remove_breakpoint(1,10)||dbg.has_breakpoint(1,10))return 4;
 dbg.step_node(1);dbg.on_node_started(1,11);dbg.on_node_finished(1,11);
 if(dbg.snapshot().mode!=DebugRunMode::Paused)return 5;
 dbg.mark_resumed(1);dbg.on_node_finished(1,12,true);state=dbg.snapshot();
 if(state.mode!=DebugRunMode::Running||state.retained_events!=3||!state.dropped_events)return 6;
 std::array<DebugEvent,2> copied{};if(dbg.copy_events(copied)!=2||copied[0].sequence>=copied[1].sequence)return 17;
 auto events=dbg.events_for(1);
 if(events.size()!=3||events[0].sequence>=events[1].sequence||events[2].kind!=DebugEventKind::NodeFailed||!events[2].has_error)return 7;
 dbg.pause(2,20);if(!dbg.should_break_before(2,99)||dbg.should_break_before(1,99))return 8;
 // A paused graph must not interrupt a different running graph.
 dbg.on_node_started(1,77);
 if(dbg.should_break_before(1,78)||!dbg.should_break_before(2,78)||
    dbg.snapshot(1).mode!=DebugRunMode::Running||
    dbg.snapshot(2).mode!=DebugRunMode::Paused)return 24;
 dbg.step_node(2);
 dbg.on_node_started(1,79);dbg.on_node_finished(1,79);
 if(dbg.snapshot(2).mode!=DebugRunMode::StepNode)return 25;
 dbg.on_node_finished(2,20);
 if(dbg.snapshot(2).mode!=DebugRunMode::Paused)return 26;
 BlueprintProfiler profiler(0.5);
 const std::array<NodeTimingSample,2> batch{{{1,20,1.5,false},{1,21,2.5,true}}};
 if(profiler.record_batch(std::span<const NodeTimingSample>{batch})!=2)return 18;
 if(!profiler.record(1,10,2)||!profiler.record(1,10,4,true)||profiler.record(1,10,std::numeric_limits<double>::quiet_NaN())||profiler.record(0,10,1)||profiler.record(1,0,1)||profiler.record(1,11,-1))return 9;
 NodeProfile p;if(!profiler.find(1,10,p)||p.calls!=2||p.failures!=1||p.total_ms!=6||p.min_ms!=2||p.max_ms!=4||p.mean_ms!=3||p.ema_ms!=3||p.failure_rate_percent()!=50)return 10;
 bool failed=false;{auto scope=profiler.measure(1,12,failed);std::this_thread::sleep_for(std::chrono::milliseconds(1));failed=true;}
 if(!profiler.find(1,12,p)||p.calls!=1||p.failures!=1)return 11;
 auto original_scope=profiler.measure(1,13);{auto moved_scope=std::move(original_scope);}
 if(!profiler.find(1,13,p)||p.calls!=1||p.failures!=0)return 22;
 auto summary=profiler.summary(1);if(summary.node_count!=5||summary.total_calls!=6||summary.total_failures!=3||summary.slowest_node.calls==0)return 12;
 auto sorted=profiler.snapshot(1);if(sorted.size()!=5||sorted.front().total_ms<sorted[1].total_ms)return 13;
 std::ostringstream csv;if(!profiler.export_csv(csv,1)||csv.str().find("graph_id,node_id,calls")!=0||csv.str().find("1,10,2,1")==std::string::npos)return 14;
 if(!profiler.record(2,1,0.5))return 21;
 auto all_graphs=profiler.summary();if(all_graphs.node_count!=6||all_graphs.total_calls!=7||all_graphs.total_failures!=3)return 23;
 profiler.reset(1);if(!profiler.snapshot(1).empty()||profiler.snapshot().empty())return 15;
 profiler.reset();if(!profiler.snapshot().empty()||profiler.dropped_samples()!=0U)return 16;
 BlueprintProfiler bounded(0.2,1U);
 if(!bounded.record(7,1,1.0)||bounded.record(7,2,2.0)||bounded.dropped_samples()!=1U||bounded.snapshot().size()!=1U)return 19;
 if(!bounded.record(7,1,3.0)||bounded.dropped_samples()!=1U)return 20;
 return 0;}
