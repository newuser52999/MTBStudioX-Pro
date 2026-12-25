// Blueprint Studio multi-node selection (Source/Core/blueprint_selection.hpp).
#include "../Source/Core/blueprint_selection.hpp"
#include "../Source/Core/blueprint_clipboard.hpp"
#include <cstdio>
#include <limits>
#include <random>
#include <set>

namespace {
int failures=0;
void check(bool ok,const char* what)
{
    if(!ok){++failures;std::printf("FAILED: %s\n",what);}
}

using namespace mtb::blueprint;
using Ids=std::vector<NodeId>;

GraphNode node(NodeId id)
{
    GraphNode n;n.id=id;n.type_id=4;
    n.pins.push_back({1,PinDirection::Input,PinType::Integer,false});
    n.pins.push_back({2,PinDirection::Output,PinType::Integer,false});
    return n;
}
GraphDocument chain(NodeId count)
{
    GraphDocument g;g.id=5;
    for(NodeId i=1;i<=count;++i)g.nodes.push_back(node(i));
    for(NodeId i=1;i<count;++i)g.connections.push_back({{i,2},{i+1,1}});
    return g;
}
bool invariant(const NodeSelection& s)
{
    const auto& ids=s.ids();
    for(std::size_t i=0;i<ids.size();++i){
        if(ids[i]==0)return false;
        if(i&&ids[i-1]>=ids[i])return false;
    }
    return s.empty()?s.primary()==0:s.contains(s.primary());
}

void basics()
{
    NodeSelection s;
    check(s.empty()&&s.primary()==0&&!s.contains(0)&&invariant(s),"empty start");
    s.set_only(4);
    check(s.ids()==Ids{4}&&s.primary()==4,"set_only");
    s.set_only(0);
    check(s.empty()&&s.primary()==0,"set_only(0) clears");
    s.add(7);s.add(3);s.add(7);s.add(0);
    check(s.ids()==(Ids{3,7})&&s.primary()==7,"add sorts, no repeats, primary last added");
    s.remove(7);
    check(s.ids()==Ids{3}&&s.primary()==3,"primary removed passes to lowest");
    s.remove(99);s.remove(0);
    check(s.ids()==Ids{3}&&invariant(s),"remove unknown is a no-op");
    s.toggle(5);s.toggle(3);
    check(s.ids()==Ids{5}&&s.primary()==5,"toggle in and out");
    s.toggle(5);
    check(s.empty()&&s.primary()==0,"toggle last out empties");
}

void choose_and_all()
{
    NodeSelection s;
    s.choose({9,0,2,9,5},false);
    check(s.ids()==(Ids{2,5,9})&&s.primary()==2,"choose: zero dropped, sorted, lowest primary");
    s.choose({5,9},true);
    check(s.ids()==(Ids{2,5,9})&&s.primary()==2,"additive with nothing new keeps primary");
    s.choose({1,5},true);
    check(s.ids()==(Ids{1,2,5,9})&&s.primary()==1,"additive: lowest new id becomes primary");
    s.choose({},false);
    check(s.empty()&&s.primary()==0,"replace with nothing clears");
    s.choose({},true);
    check(s.empty(),"add nothing to nothing");

    const auto g=chain(4);
    s.set_only(3);s.select_all(g);
    check(s.ids()==(Ids{1,2,3,4})&&s.primary()==3,"select all keeps the primary");
    s.clear();s.select_all(g);
    check(s.size()==4&&s.primary()==1,"select all from empty");
    s.select_all(GraphDocument{});
    check(s.empty(),"select all of an empty graph");
}

void prune()
{
    auto g=chain(5);
    NodeSelection s;s.choose({2,4,5},false);s.add(4);
    remove_nodes(g,{4});
    s.prune(g);
    check(s.ids()==(Ids{2,5})&&s.primary()==2&&invariant(s),"prune drops missing, primary moves");
    s.prune(GraphDocument{});
    check(s.empty()&&s.primary()==0,"prune against empty graph");
}

void mouse()
{
    NodeSelection s;
    // Plain press on a node: it alone; drag starts.
    check(s.press(3,false)&&s.ids()==Ids{3},"press picks node");
    s.release(false);
    check(s.ids()==Ids{3},"click keeps single");
    // Ctrl adds and removes; a Ctrl press that removes does not drag.
    check(s.press(5,true)&&s.ids()==(Ids{3,5})&&s.primary()==5,"ctrl press adds");
    s.release(false);
    check(!s.press(3,true)&&s.ids()==Ids{5},"ctrl press removes, no drag");
    s.release(false);
    s.press(1,true);s.release(false);s.press(3,true);s.release(false);
    check(s.ids()==(Ids{1,3,5}),"three chosen");
    // Plain press on a chosen node keeps the group for a drag...
    check(s.press(5,false)&&s.ids()==(Ids{1,3,5})&&s.primary()==5,"press on chosen keeps group");
    s.release(true);
    check(s.ids()==(Ids{1,3,5}),"drag keeps group");
    // ...and a click without moving leaves it alone.
    s.press(3,false);s.release(false);
    check(s.ids()==Ids{3}&&s.primary()==3,"click on chosen collapses");
    // Press on an unchosen node replaces the group.
    s.choose({1,2},false);
    s.press(7,false);s.release(false);
    check(s.ids()==Ids{7},"press elsewhere replaces");
    // Empty canvas: clears, unless Ctrl.
    s.choose({1,2},false);
    check(!s.press(0,true)&&s.size()==2,"ctrl on canvas keeps");
    s.release(false);
    check(!s.press(0,false)&&s.empty(),"canvas press clears");
    s.release(false);
    // A release without a matching press, or after the pending node was
    // removed, does nothing.
    s.choose({1,2},false);s.release(false);
    check(s.size()==2,"stray release");
    s.press(2,false);s.remove(2);s.release(false);
    check(s.ids()==Ids{1},"pending node removed before release");
    // Single chosen node: press then click leaves it as it was.
    s.set_only(4);s.press(4,false);s.release(false);
    check(s.ids()==Ids{4},"click on lone chosen node");
}

void boxes()
{
    const auto b=selection_box(10,20,0,5);
    check(b.left==0&&b.top==5&&b.right==10&&b.bottom==20,"box corners in any order");
    const auto nan=std::numeric_limits<double>::quiet_NaN();
    const auto bad=selection_box(nan,0,5,5);
    check(bad.left==0&&bad.right==0&&bad.top==0&&bad.bottom==0,"non-finite box is empty");
    const auto inf=selection_box(0,0,std::numeric_limits<double>::infinity(),5);
    check(inf.right==0,"infinite corner refused");
    const std::vector<NodeBox> nodes={
        {3,{0,0,10,10}},{1,{20,0,30,10}},{2,{0,20,10,30}},{0,{0,0,100,100}},{1,{20,0,30,10}}};
    check(nodes_in_box(nodes,{5,5,25,8})==(Ids{1,3}),"box touching two");
    check(nodes_in_box(nodes,{10,10,10,10})==Ids{3},"zero box on a corner touches");
    check(nodes_in_box(nodes,{15,5,20,5})==Ids{1},"box ending on a left edge touches");
    check(nodes_in_box(nodes,{11,11,19,19}).empty(),"gap between nodes");
    check(nodes_in_box(nodes,{-1000,-1000,1000,1000})==(Ids{1,2,3}),"all, id 0 skipped, repeat once");
    check(nodes_in_box({}, {0,0,1,1}).empty(),"no nodes");
}

void removal()
{
    auto g=chain(5);
    check(remove_nodes(g,{2,4,99,4})==2,"two removed, unknown ignored");
    std::set<NodeId> left;for(const auto& n:g.nodes)left.insert(n.id);
    check(left==(std::set<NodeId>{1,3,5})&&g.connections.empty(),"wires touching removed nodes go");
    auto h=chain(4);
    check(remove_nodes(h,{})==0&&h.connections.size()==3,"remove nothing");
    check(remove_nodes(h,{4})==1&&h.connections.size()==2,"inner wires stay");
}

// Copy of a multi-selection keeps the wires between chosen nodes only.
void copy_group()
{
    const auto g=chain(5);
    NodeSelection s;s.choose({2,3,5},false);
    const auto f=copy_fragment(g,s.ids());
    check(f.nodes.size()==3&&f.connections.size()==1&&f.connections.front().from.node_id==2&&
          f.connections.front().to.node_id==3,"group copy keeps inner wire");
}

void random_rounds()
{
    std::mt19937 rng(20261225);
    for(int round=0;round<300;++round){
        auto g=chain(1+NodeId(rng()%12));
        NodeSelection s;
        for(int step=0;step<40;++step){
            const NodeId id=NodeId(rng()%15);
            const bool ctrl=(rng()&1U)!=0;
            switch(rng()%6){
            case 0:{const bool drag=s.press(id,ctrl);s.release((rng()&1U)!=0);
                    if(drag&&!s.contains(id)){check(false,"drag of an unchosen node");}
                    break;}
            case 1:s.toggle(id);break;
            case 2:s.choose({id,NodeId(rng()%15)},ctrl);break;
            case 3:s.select_all(g);break;
            case 4:remove_nodes(g,{id});s.prune(g);break;
            default:s.remove(id);break;
            }
            if(!invariant(s)){check(false,"random invariant");round=300;break;}
        }
        // Everything chosen after a prune exists in the graph.
        s.prune(g);
        for(const auto id:s.ids()){
            bool found=false;for(const auto& n:g.nodes)found=found||n.id==id;
            if(!found){check(false,"pruned id still chosen");break;}
        }
    }
}
} // namespace

int main()
{
    basics();
    choose_and_all();
    prune();
    mouse();
    boxes();
    removal();
    copy_group();
    random_rounds();
    if(failures){std::printf("%d failure(s)\n",failures);return 1;}
    std::printf("blueprint_selection_test: all passed\n");
    return 0;
}
