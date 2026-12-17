#pragma once
// Shared Core support for the Blueprint Studio debugger. C++20, header-only.
// The graph executor must honor pause/step state and call these hooks.
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <deque>
#include <mutex>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>
namespace mtb::blueprint {
using GraphId=std::uint64_t; using NodeId=std::uint64_t;
using ExecutionSequence=std::uint64_t;
static_assert(std::unsigned_integral<GraphId> && std::unsigned_integral<NodeId>);
enum class DebugEventKind:std::uint8_t { NodeStarted,NodeCompleted,NodeFailed,BreakpointReached,GraphPaused,GraphResumed,GraphStopped };
enum class DebugRunMode:std::uint8_t { Running,Paused,StepNode,StepGraph };
struct DebugEvent { ExecutionSequence sequence=0; GraphId graph_id=0; NodeId node_id=0; DebugEventKind kind=DebugEventKind::NodeStarted; std::uint64_t timestamp_ns=0; std::uint32_t thread_tag=0; bool has_error=false; };
struct DebuggerSnapshot { DebugRunMode mode=DebugRunMode::Running; GraphId graph_id=0; NodeId current_node=0; ExecutionSequence last_sequence=0; std::size_t breakpoint_count=0; std::size_t retained_events=0; std::uint64_t dropped_events=0; };
class BlueprintDebugger final {
public:
 static constexpr std::size_t default_event_capacity=4096U;
 explicit BlueprintDebugger(std::size_t event_capacity=default_event_capacity):capacity_(event_capacity?event_capacity:1U){}
 BlueprintDebugger(const BlueprintDebugger&)=delete; BlueprintDebugger& operator=(const BlueprintDebugger&)=delete;
 bool add_breakpoint(GraphId g,NodeId n){if(!g||!n)return false;std::lock_guard<std::mutex> l(mutex_);return breakpoints_.insert(BreakpointKey{g,n}).second;}
 bool remove_breakpoint(GraphId g,NodeId n){std::lock_guard<std::mutex> l(mutex_);return breakpoints_.erase(BreakpointKey{g,n})!=0U;}
 bool has_breakpoint(GraphId g,NodeId n)const{std::lock_guard<std::mutex> l(mutex_);return breakpoints_.count(BreakpointKey{g,n})!=0U;}
 void clear_breakpoints(){std::lock_guard<std::mutex> l(mutex_);breakpoints_.clear();}
 void resume(GraphId g){std::lock_guard<std::mutex> l(mutex_);auto& st=states_[g];st.mode=DebugRunMode::Running;graph_id_=g;current_node_=st.current_node;mode_=st.mode;}
 void pause(GraphId g,NodeId n=0U){std::lock_guard<std::mutex> l(mutex_);auto& st=states_[g];st.mode=DebugRunMode::Paused;st.current_node=n;graph_id_=g;current_node_=n;mode_=st.mode;append({0,g,n,DebugEventKind::GraphPaused,0,0,false});}
 void step_node(GraphId g){std::lock_guard<std::mutex> l(mutex_);auto& st=states_[g];st.mode=DebugRunMode::StepNode;graph_id_=g;current_node_=st.current_node;mode_=st.mode;}
 void step_graph(GraphId g){std::lock_guard<std::mutex> l(mutex_);auto& st=states_[g];st.mode=DebugRunMode::StepGraph;graph_id_=g;current_node_=st.current_node;mode_=st.mode;}
 void stop(GraphId g){std::lock_guard<std::mutex> l(mutex_);auto& st=states_[g];st.mode=DebugRunMode::Paused;st.current_node=0;graph_id_=g;current_node_=0;mode_=st.mode;append({0,g,0,DebugEventKind::GraphStopped,0,0,false});}
 bool should_break_before(GraphId g,NodeId n){std::lock_guard<std::mutex> l(mutex_);const auto it=states_.find(g);if(it!=states_.end()&&it->second.mode==DebugRunMode::Paused)return true;if(breakpoints_.count(BreakpointKey{g,n})!=0U){auto& st=states_[g];st.mode=DebugRunMode::Paused;st.current_node=n;graph_id_=g;current_node_=n;mode_=st.mode;append({0,g,n,DebugEventKind::BreakpointReached,0,0,false});return true;}return false;}
 void on_node_started(GraphId g,NodeId n,std::uint64_t ns=0U,std::uint32_t thread=0U){std::lock_guard<std::mutex> l(mutex_);auto& st=states_[g];st.current_node=n;graph_id_=g;current_node_=n;mode_=st.mode;append({0,g,n,DebugEventKind::NodeStarted,ns,thread,false});}
 void on_node_finished(GraphId g,NodeId n,bool failed=false,std::uint64_t ns=0U,std::uint32_t thread=0U){std::lock_guard<std::mutex> l(mutex_);auto& st=states_[g];st.current_node=n;if(st.mode==DebugRunMode::StepNode)st.mode=DebugRunMode::Paused;graph_id_=g;current_node_=n;mode_=st.mode;append({0,g,n,failed?DebugEventKind::NodeFailed:DebugEventKind::NodeCompleted,ns,thread,failed});}
 void on_graph_tick_finished(GraphId g){std::lock_guard<std::mutex> l(mutex_);const auto it=states_.find(g);if(it!=states_.end()&&it->second.mode==DebugRunMode::StepGraph){it->second.mode=DebugRunMode::Paused;if(graph_id_==g)mode_=it->second.mode;}}
 void mark_resumed(GraphId g){std::lock_guard<std::mutex> l(mutex_);auto& st=states_[g];st.mode=DebugRunMode::Running;graph_id_=g;current_node_=st.current_node;mode_=st.mode;append({0,g,current_node_,DebugEventKind::GraphResumed,0,0,false});}
 // Discard transient graph controls without deleting user breakpoints or history.
 // The executor calls this only when graph execution has been quiesced.
 void clear_graph_state(GraphId g){
  if(!g)return;
  std::lock_guard<std::mutex> l(mutex_);
  states_.erase(g);
  if(graph_id_==g){graph_id_=0;current_node_=0;mode_=DebugRunMode::Running;}
 }
 // Copies the newest events into caller-owned storage without allocating.
 std::size_t copy_events(std::span<DebugEvent> destination)const{
  std::lock_guard<std::mutex> l(mutex_);
  const auto count=std::min(destination.size(),events_.size());
  auto it=events_.end()-static_cast<std::ptrdiff_t>(count);
  for(std::size_t i=0;i<count;++i,++it)destination[i]=*it;
  return count;
 }
 std::vector<DebugEvent> events()const{std::lock_guard<std::mutex> l(mutex_);return {events_.begin(),events_.end()};}
 std::vector<DebugEvent> events_for(GraphId g)const{std::lock_guard<std::mutex> l(mutex_);std::vector<DebugEvent> out;for(const auto& e:events_)if(e.graph_id==g)out.push_back(e);return out;}
 DebuggerSnapshot snapshot()const{std::lock_guard<std::mutex> l(mutex_);return {mode_,graph_id_,current_node_,next_sequence_-1U,breakpoints_.size(),events_.size(),dropped_events_};}
 DebuggerSnapshot snapshot(GraphId g)const{std::lock_guard<std::mutex> l(mutex_);const auto it=states_.find(g);return {it==states_.end()?DebugRunMode::Running:it->second.mode,g,it==states_.end()?0U:it->second.current_node,next_sequence_-1U,breakpoints_.size(),events_.size(),dropped_events_};}
private:
 struct GraphState{DebugRunMode mode=DebugRunMode::Running;NodeId current_node=0;};
 struct BreakpointKey{GraphId graph;NodeId node;bool operator==(const BreakpointKey& o)const noexcept{return graph==o.graph&&node==o.node;}};
 struct BreakpointHash{std::size_t operator()(const BreakpointKey& k)const noexcept{const auto a=static_cast<std::size_t>(k.graph),b=static_cast<std::size_t>(k.node);return a^(b+static_cast<std::size_t>(0x9e3779b9U)+(a<<6U)+(a>>2U));}};
 void append(DebugEvent e){e.sequence=next_sequence_++;if(events_.size()==capacity_){events_.pop_front();++dropped_events_;}events_.push_back(e);}
 mutable std::mutex mutex_;std::size_t capacity_;std::deque<DebugEvent> events_;std::unordered_set<BreakpointKey,BreakpointHash> breakpoints_;std::unordered_map<GraphId,GraphState> states_;DebugRunMode mode_=DebugRunMode::Running;GraphId graph_id_=0;NodeId current_node_=0;ExecutionSequence next_sequence_=1;std::uint64_t dropped_events_=0;
};
} // namespace mtb::blueprint
