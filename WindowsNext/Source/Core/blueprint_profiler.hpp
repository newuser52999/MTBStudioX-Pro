#pragma once
// Shared Core node-level Blueprint profiler. C++20, header-only.
#include <algorithm>
#include <chrono>
#include <concepts>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <locale>
#include <mutex>
#include <limits>
#include <ostream>
#include <ranges>
#include <span>
#include <unordered_map>
#include <vector>
namespace mtb::blueprint {
using GraphId=std::uint64_t;using NodeId=std::uint64_t;
static_assert(std::unsigned_integral<GraphId> && std::unsigned_integral<NodeId>);
struct NodeTimingSample { GraphId graph_id=0; NodeId node_id=0; double elapsed_ms=0.0; bool failed=false; };
struct NodeProfile {
 GraphId graph_id=0,node_id=0;std::uint64_t calls=0,failures=0;
 double total_ms=0,min_ms=0,max_ms=0,mean_ms=0,ema_ms=0,last_ms=0;
 double average_ms()const noexcept{return calls?total_ms/static_cast<double>(calls):0;}
 double failure_rate_percent()const noexcept{return calls?100.0*static_cast<double>(failures)/static_cast<double>(calls):0;}
};
struct ProfilerSummary {std::size_t node_count=0;std::uint64_t total_calls=0,total_failures=0;double total_time_ms=0;NodeProfile slowest_node{};};
class BlueprintProfiler final {
public:
 static constexpr double default_ema_alpha=0.20;
 static constexpr std::size_t default_max_profiles=65'536U;
 explicit BlueprintProfiler(
  double alpha=default_ema_alpha,
  std::size_t max_profiles=default_max_profiles)
  :alpha_(std::isfinite(alpha)?std::max(0.01,std::min(1.0,alpha)):default_ema_alpha),
   max_profiles_(max_profiles){} 
 BlueprintProfiler(const BlueprintProfiler&)=delete;BlueprintProfiler& operator=(const BlueprintProfiler&)=delete;
 bool record(GraphId g,NodeId n,double ms,bool failed=false){
  if(!g||!n||!std::isfinite(ms)||ms<0.0)return false;
  std::lock_guard<std::mutex> lock(mutex_);
  const Key key{g,n};
  auto it=profiles_.find(key);
  if(it==profiles_.end()){
   if(max_profiles_==0U||profiles_.size()>=max_profiles_){
    increment_dropped_locked();
    return false;
   }
   try{
    it=profiles_.try_emplace(key).first;
   }catch(...){
    increment_dropped_locked();
    return false;
   }
  }
  auto& p=it->second;
  if(p.calls==UINT64_MAX||!std::isfinite(p.total_ms+ms)){
   increment_dropped_locked();
   return false;
  }
  if(!p.calls){
   p.graph_id=g;p.node_id=n;
   p.min_ms=p.max_ms=p.mean_ms=p.ema_ms=ms;
  }else{
   p.min_ms=std::min(p.min_ms,ms);
   p.max_ms=std::max(p.max_ms,ms);
   p.mean_ms+=(ms-p.mean_ms)/static_cast<double>(p.calls+1U);
   p.ema_ms=alpha_*ms+(1.0-alpha_)*p.ema_ms;
  }
  ++p.calls;
  if(failed)++p.failures;
  p.last_ms=ms;p.total_ms+=ms;
  return true;
 }
 // Batch input uses std::span so callers can profile an existing buffer.
 std::size_t record_batch(std::span<const NodeTimingSample> samples){
  std::size_t accepted=0;
  for(const auto& sample:samples)
   if(record(sample.graph_id,sample.node_id,sample.elapsed_ms,sample.failed))++accepted;
  return accepted;
 }
 class Scope final {
 public:
  Scope(BlueprintProfiler& p,GraphId g,NodeId n)noexcept:owner_(&p),graph_(g),node_(n),start_(Clock::now()){}
  Scope(BlueprintProfiler& p,GraphId g,NodeId n,bool& failed)noexcept:Scope(p,g,n){failed_=&failed;}
  ~Scope() noexcept {
  if(!owner_)return;
  try{
   const double ms=std::chrono::duration<double,std::milli>(Clock::now()-start_).count();
   (void)owner_->record(graph_,node_,ms,failed_&&*failed_);
  }catch(...){
   // Profiling is observational: instrumentation must never terminate
   // graph execution, including while another exception is unwinding.
  }
 }
  Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
  Scope(Scope&& o)noexcept:owner_(o.owner_),graph_(o.graph_),node_(o.node_),start_(o.start_),failed_(o.failed_){o.owner_=nullptr;}
  Scope& operator=(Scope&&)=delete;
 private:using Clock=std::chrono::steady_clock;BlueprintProfiler* owner_;GraphId graph_;NodeId node_;Clock::time_point start_;bool* failed_=nullptr;
 };
 Scope measure(GraphId g,NodeId n)noexcept{return Scope(*this,g,n);}
 Scope measure(GraphId g,NodeId n,bool& failed)noexcept{return Scope(*this,g,n,failed);}
 bool find(GraphId g,NodeId n,NodeProfile& out)const{std::lock_guard<std::mutex> l(mutex_);auto i=profiles_.find(Key{g,n});if(i==profiles_.end())return false;out=i->second;return true;}
 std::vector<NodeProfile> snapshot(GraphId g=0)const{std::lock_guard<std::mutex> l(mutex_);std::vector<NodeProfile> out;out.reserve(profiles_.size());for(const auto& x:profiles_)if(!g||x.first.graph==g)out.push_back(x.second);std::ranges::sort(out,[](const NodeProfile&a,const NodeProfile&b){if(a.total_ms!=b.total_ms)return a.total_ms>b.total_ms;if(a.graph_id!=b.graph_id)return a.graph_id<b.graph_id;return a.node_id<b.node_id;});return out;}
 ProfilerSummary summary(GraphId g=0)const{
  const auto list=snapshot(g);
  ProfilerSummary s;
  s.node_count=list.size();
  for(const auto& p:list){
   s.total_calls=saturating_add(s.total_calls,p.calls);
   s.total_failures=saturating_add(s.total_failures,p.failures);
   const double combined=s.total_time_ms+p.total_ms;
   s.total_time_ms=std::isfinite(combined)
    ? combined : (std::numeric_limits<double>::max)();
   if(p.calls&&(s.slowest_node.calls==0U||
      p.total_ms>s.slowest_node.total_ms))s.slowest_node=p;
  }
  return s;
 }
 bool export_csv(std::ostream& out,GraphId g=0)const{auto list=snapshot(g);out.imbue(std::locale::classic());out<<"graph_id,node_id,calls,failures,total_ms,average_ms,min_ms,max_ms,mean_ms,ema_ms,last_ms,failure_rate_percent\n"<<std::setprecision(12);for(const auto&p:list)out<<p.graph_id<<','<<p.node_id<<','<<p.calls<<','<<p.failures<<','<<p.total_ms<<','<<p.average_ms()<<','<<p.min_ms<<','<<p.max_ms<<','<<p.mean_ms<<','<<p.ema_ms<<','<<p.last_ms<<','<<p.failure_rate_percent()<<'\n';return static_cast<bool>(out);}
 void reset(GraphId g=0){std::lock_guard<std::mutex> l(mutex_);if(!g){profiles_.clear();dropped_samples_=0U;return;}for(auto i=profiles_.begin();i!=profiles_.end();)if(i->first.graph==g)i=profiles_.erase(i);else ++i;}
 double ema_alpha()const noexcept{return alpha_;}
 std::size_t max_profiles()const noexcept{return max_profiles_;}
 std::size_t dropped_samples()const{std::lock_guard<std::mutex> lock(mutex_);return dropped_samples_;}
private:
 static constexpr std::uint64_t saturating_add(
  std::uint64_t a,std::uint64_t b)noexcept{
  return b>(std::numeric_limits<std::uint64_t>::max)()-a
   ? (std::numeric_limits<std::uint64_t>::max)() : a+b;
 }
 void increment_dropped_locked()noexcept{
  if(dropped_samples_!=(std::numeric_limits<std::size_t>::max)())
   ++dropped_samples_;
 }
 struct Key{GraphId graph;NodeId node;bool operator==(const Key&o)const noexcept{return graph==o.graph&&node==o.node;}};
 struct Hash{std::size_t operator()(const Key&k)const noexcept{const auto a=static_cast<std::size_t>(k.graph),b=static_cast<std::size_t>(k.node);return a^(b+static_cast<std::size_t>(0x9e3779b9U)+(a<<6U)+(a>>2U));}};
 double alpha_;std::size_t max_profiles_;mutable std::mutex mutex_;std::unordered_map<Key,NodeProfile,Hash> profiles_;std::size_t dropped_samples_=0U;
};
} // namespace mtb::blueprint
