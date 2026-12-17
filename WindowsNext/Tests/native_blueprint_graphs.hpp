#pragma once
// The graphs compared by native_blueprint_parity_test: every node type by
// hand, then random ones from fixed seeds. The generator tool and the test
// both build this same list.
#include "../Source/AppShell/blueprint_cpp_generator.hpp"
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace parity {
using namespace mtb::blueprint;
namespace nodes=mtb::app::blueprint_nodes;
struct Case { std::string name; GraphDocument graph; mtb::app::blueprint_runtime::NodeValues values; };

// The same sequence with every compiler, unlike <random>'s distributions.
struct Random { std::uint64_t state; std::uint32_t below(std::uint32_t n){state=state*6364136223846793005ULL+1442695040888963407ULL;return static_cast<std::uint32_t>(state>>33U)%n;} };

struct Builder {
 Case c;
 explicit Builder(std::string name){c.name=std::move(name);c.graph.id=1;}
 NodeId add(std::uint32_t type,std::int64_t value=0){
  GraphNode n;n.id=c.graph.nodes.size()+1;n.type_id=type;
  for(const auto& p:nodes::info(type)->pins)n.pins.push_back({p.id,p.dir,p.type,p.required});
  if(type==nodes::Integer)c.values[n.id]=value;
  c.graph.nodes.push_back(n);return n.id;
 }
 Builder& wire(NodeId a,PinId out,NodeId b,PinId in){c.graph.connections.push_back({{a,out},{b,in}});return *this;}
 NodeId binary(std::uint32_t type,NodeId a,PinId ap,NodeId b,PinId bp){const auto n=add(type);wire(a,ap,n,1);wire(b,bp,n,2);return n;}
 NodeId print(NodeId a,PinId pin){const auto n=add(nodes::Print);if(a)wire(a,pin,n,3);return n;}
};

inline Case random_case(std::uint64_t seed){
 Random r{seed*7919+17};
 Builder b("random "+std::to_string(seed));
 using End=std::pair<NodeId,PinId>;
 std::vector<End> ints,bools;std::vector<NodeId> run;std::vector<End> exits;
 const std::int64_t special[]={0,1,-1,2,7,-13,1000,(std::numeric_limits<std::int64_t>::max)(),(std::numeric_limits<std::int64_t>::min)()};
 for(std::uint32_t i=0,count=2+r.below(4);i<count;++i)ints.push_back({b.add(nodes::Integer,special[r.below(r.below(4)?7:9)]),1});
 for(std::uint32_t i=0,count=1+r.below(3);i<count;++i)exits.push_back({b.add(r.below(3)?nodes::OnTick:nodes::OnStart),1});
 // Counters first: value nodes may read them before they ever run.
 for(std::uint32_t i=0,count=1+r.below(3);i<count;++i){const auto n=b.add(nodes::Counter);ints.push_back({n,3});run.push_back(n);exits.push_back({n,2});}
 if(r.below(2)){const auto n=b.add(nodes::PlayerPosition);ints.push_back({n,1});ints.push_back({n,2});}
 if(r.below(2)){const auto n=b.add(nodes::PlayerStatus);ints.push_back({n,1});ints.push_back({n,2});ints.push_back({n,3});bools.push_back({n,4});bools.push_back({n,5});}
 if(r.below(3)==0){const auto n=b.add(nodes::TimelineInfo);ints.push_back({n,1});ints.push_back({n,2});ints.push_back({n,3});}
 auto any=[&](const std::vector<End>& v){return v[r.below(static_cast<std::uint32_t>(v.size()))];};
 for(std::uint32_t i=0,count=4+r.below(12);i<count;++i){
  const auto kind=r.below(8);
  if(kind<3){const std::uint32_t t[]={nodes::Add,nodes::Subtract,nodes::Multiply};const auto x=any(ints),y=any(ints);ints.push_back({b.binary(t[kind],x.first,x.second,y.first,y.second),3});}
  else if(kind<5||bools.empty()){const auto x=any(ints),y=any(ints);bools.push_back({b.binary(kind%2?nodes::Greater:nodes::Equal,x.first,x.second,y.first,y.second),3});}
  else if(kind<7){const auto x=any(bools),y=any(bools);bools.push_back({b.binary(kind==5?nodes::And:nodes::Or,x.first,x.second,y.first,y.second),3});}
  else{const auto x=any(bools);const auto n=b.add(nodes::Not);b.wire(x.first,x.second,n,1);bools.push_back({n,2});}
 }
 for(std::uint32_t i=0,count=4+r.below(12);i<count;++i){
  const auto kind=r.below(9);
  if(kind<3){const auto v=bools.empty()||r.below(2)?any(ints):any(bools);const auto n=r.below(10)?b.print(v.first,v.second):b.print(0,0);run.push_back(n);exits.push_back({n,2});}
  else if(kind<5){const auto n=b.add(nodes::Branch);if(!bools.empty()&&r.below(8)){const auto v=any(bools);b.wire(v.first,v.second,n,2);}run.push_back(n);exits.push_back({n,3});exits.push_back({n,4});}
  else if(kind==5){const auto n=b.add(nodes::Sequence);run.push_back(n);exits.push_back({n,2});exits.push_back({n,3});}
  else if(kind==6){const auto n=b.add(nodes::DoOnce);run.push_back(n);exits.push_back({n,2});}
  else if(kind==7){const auto n=b.add(nodes::PlayerJump);run.push_back(n);exits.push_back({n,2});}
  else{const auto n=b.add(nodes::PlayerMove);const auto v=any(ints);b.wire(v.first,v.second,n,3);run.push_back(n);exits.push_back({n,2});}
 }
 // Forward wires mostly; now and then a loop, to compare the limits too.
 for(const auto& e:exits){
  const std::uint32_t fan=r.below(5)==0?2U:1U;
  for(std::uint32_t k=0;k<fan;++k){
   if(r.below(6)==0)continue;
   NodeId to=0;
   for(int t=0;t<8&&!to;++t){const auto n=run[r.below(static_cast<std::uint32_t>(run.size()))];if(n>e.first||r.below(40)==0)to=n;}
   if(!to||(k&&b.c.graph.connections.back().from.node_id==e.first&&b.c.graph.connections.back().to.node_id==to))continue;
   b.wire(e.first,e.second,to,1);
  }
 }
 return std::move(b.c);
}

inline std::vector<Case> cases(){
 std::vector<Case> out;
 {Builder b("every node");
  const auto s=b.add(nodes::OnStart),t=b.add(nodes::OnTick),five=b.add(nodes::Integer,5),neg=b.add(nodes::Integer,-7);
  const auto seq=b.add(nodes::Sequence),count=b.add(nodes::Counter),once=b.add(nodes::DoOnce),branch=b.add(nodes::Branch);
  const auto pos=b.add(nodes::PlayerPosition),status=b.add(nodes::PlayerStatus),line=b.add(nodes::TimelineInfo);
  const auto sum=b.binary(nodes::Add,five,1,neg,1),diff=b.binary(nodes::Subtract,sum,3,pos,1),prod=b.binary(nodes::Multiply,diff,3,count,3);
  const auto more=b.binary(nodes::Greater,count,3,five,1),same=b.binary(nodes::Equal,count,3,five,1),either=b.binary(nodes::Or,more,3,same,3),both=b.binary(nodes::And,either,3,status,5);
  const auto no=b.add(nodes::Not);b.wire(both,3,no,1);
  const auto p1=b.print(prod,3),p2=b.print(no,2),p3=b.print(line,3),p4=b.print(0,0),p5=b.print(count,3);
  const auto jump=b.add(nodes::PlayerJump),move=b.add(nodes::PlayerMove);b.wire(sum,3,move,3);
  b.wire(s,1,p5,1).wire(p5,2,p3,1).wire(t,1,seq,1).wire(seq,2,count,1).wire(seq,3,branch,1).wire(count,2,p1,1).wire(p1,2,once,1).wire(once,2,p4,1);
  b.wire(no,2,branch,2).wire(branch,3,jump,1).wire(branch,4,move,1).wire(jump,2,p2,1).wire(move,2,p2,1);
  out.push_back(std::move(b.c));}
 {Builder b("endless loop");const auto t=b.add(nodes::OnTick),s=b.add(nodes::Sequence);b.wire(t,1,s,1).wire(s,2,s,1);out.push_back(std::move(b.c));}
 {Builder b("too many pending");const auto t=b.add(nodes::OnTick),s=b.add(nodes::Sequence),c=b.add(nodes::Counter);b.wire(t,1,s,1).wire(s,2,s,1).wire(s,3,c,1).wire(s,3,s,1);out.push_back(std::move(b.c));}
 {Builder b("overflow names the inner node");const auto t=b.add(nodes::OnTick),m=b.add(nodes::Integer,(std::numeric_limits<std::int64_t>::max)()),one=b.add(nodes::Integer,1);
  const auto add=b.binary(nodes::Add,m,1,one,1),outer=b.binary(nodes::Multiply,one,1,add,3),p=b.print(outer,3);b.wire(t,1,p,1);out.push_back(std::move(b.c));}
 {Builder b("shared values are read once per node");const auto t=b.add(nodes::OnTick);auto last=b.add(nodes::PlayerPosition);PinId pin=1;
  for(int i=0;i<40;++i){last=b.binary(i%2?nodes::Subtract:nodes::Add,last,pin,last,pin);pin=3;}
  const auto p=b.print(last,3);b.wire(t,1,p,1);out.push_back(std::move(b.c));}
 {Builder b("nothing to run");b.add(nodes::Integer,(std::numeric_limits<std::int64_t>::min)());out.push_back(std::move(b.c));}
 for(std::uint64_t seed=1;seed<=200;++seed)out.push_back(random_case(seed));
 return out;
}
} // namespace parity
