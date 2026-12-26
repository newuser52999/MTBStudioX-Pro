// Blueprint Studio copy and paste (Source/Core/blueprint_clipboard.hpp).
#include "../Source/Core/blueprint_clipboard.hpp"
#include "../Source/Core/blueprint_edit_history.hpp"
#include <cstdio>
#include <limits>
#include <map>
#include <random>

namespace {
int failures=0;
void check(bool ok,const char* what)
{
    if(!ok){++failures;std::printf("FAILED: %s\n",what);}
}

using namespace mtb::blueprint;

// Node shapes like the editor's: exec in 1 / out 2, Integer in 3,4 / out 5.
GraphNode exec_node(NodeId id,std::uint32_t type)
{
    GraphNode n;n.id=id;n.type_id=type;
    n.pins.push_back({1,PinDirection::Input,PinType::Execution,false});
    n.pins.push_back({2,PinDirection::Output,PinType::Execution,false});
    n.pins.push_back({3,PinDirection::Input,PinType::Integer,false});
    return n;
}
GraphNode int_node(NodeId id,std::uint32_t type)
{
    GraphNode n;n.id=id;n.type_id=type;
    n.pins.push_back({3,PinDirection::Input,PinType::Integer,false});
    n.pins.push_back({4,PinDirection::Input,PinType::Integer,false});
    n.pins.push_back({5,PinDirection::Output,PinType::Integer,false});
    return n;
}
// Start(1) -exec-> Print(2); Int(3) and Int(4) -> Add(5) -> Print.
GraphDocument sample()
{
    GraphDocument g;g.id=77;
    g.nodes={exec_node(1,1),exec_node(2,3),int_node(3,4),int_node(4,4),int_node(5,5)};
    g.connections={{{1,2},{2,1}},{{3,5},{5,3}},{{4,5},{5,4}},{{5,5},{2,3}}};
    return g;
}
bool has_wire(const GraphDocument& g,NodeId a,PinId pa,NodeId b,PinId pb)
{
    for(const auto& c:g.connections)
        if(c.from.node_id==a&&c.from.pin_id==pa&&c.to.node_id==b&&c.to.pin_id==pb)return true;
    return false;
}
NodeId mapped(const NodeIdMap& m,NodeId old)
{
    for(const auto& [a,b]:m)if(a==old)return b;
    return 0;
}

void copy_keeps_inner_wires_only()
{
    const auto g=sample();
    const auto f=copy_fragment(g,{5,3,4,99,3});
    check(f.nodes.size()==3,"copy: three nodes, unknown and repeated ids ignored");
    check(f.nodes.size()==3&&f.nodes[0].id==3&&f.nodes[1].id==4&&f.nodes[2].id==5,"copy: source order");
    check(f.connections.size()==2,"copy: only the two wires inside the selection");
    check(fragment_consistent(f),"copy: fragment consistent");
    check(copy_fragment(g,{}).empty()&&copy_fragment(g,{42}).empty(),"copy: nothing chosen is empty");
}

void paste_adds_fresh_ids_and_wires()
{
    auto g=sample();
    const auto f=copy_fragment(g,{3,4,5});
    const auto m=paste_fragment(g,f);
    check(m.has_value(),"paste: accepted");
    if(!m)return;
    check(g.nodes.size()==8&&g.connections.size()==6,"paste: three nodes and two wires added");
    check(m->size()==3&&mapped(*m,3)==6&&mapped(*m,4)==7&&mapped(*m,5)==8,"paste: ids above the highest, in order");
    check(has_wire(g,6,5,8,3)&&has_wire(g,7,5,8,4),"paste: inner wires point at the new nodes");
    check(has_wire(g,3,5,5,3)&&has_wire(g,5,5,2,3),"paste: originals untouched");
    check(validate_graph(g).valid(),"paste: graph still valid");
    // Pasting again goes on counting up, and the copy keeps pin ids.
    const auto m2=paste_fragment(g,f);
    check(m2&&mapped(*m2,3)==9&&mapped(*m2,5)==11&&g.nodes.size()==11,"paste twice: fresh ids again");
    check(g.nodes.back().pins.size()==3&&g.nodes.back().pins[2].id==5,"paste: pin ids kept");
}

void paste_into_empty_and_other_graph()
{
    const auto src=sample();
    GraphDocument empty;empty.id=5;
    const auto m=paste_fragment(empty,copy_fragment(src,{1,2}));
    check(m&&empty.nodes.size()==2&&mapped(*m,1)==1&&mapped(*m,2)==2,"paste into empty graph starts at 1");
    check(has_wire(empty,1,2,2,1)&&empty.id==5,"paste into another graph: wire and graph id kept");
    // Gaps in ids: fresh ids go above the highest, never into a gap.
    GraphDocument gappy;gappy.id=9;gappy.nodes={int_node(2,4),int_node(40,4)};
    const auto m2=paste_fragment(gappy,copy_fragment(src,{3}));
    check(m2&&mapped(*m2,3)==41,"paste: id above highest, not in a gap");
}

void refusals_leave_graph_alone()
{
    const auto before=sample();
    auto g=before;
    check(!paste_fragment(g,GraphFragment{}),"refused: empty fragment");
    GraphFragment dup;dup.nodes={int_node(3,4),int_node(3,4)};
    check(!paste_fragment(g,dup),"refused: duplicate ids in fragment");
    GraphFragment zero;zero.nodes={int_node(0,4)};
    check(!paste_fragment(g,zero),"refused: zero id in fragment");
    GraphFragment dangling=copy_fragment(before,{3});
    dangling.connections.push_back({{3,5},{9,3}});
    check(!paste_fragment(g,dangling),"refused: wire to a node not in the fragment");
    GraphFragment bad_pin=copy_fragment(before,{3,5});
    bad_pin.connections.push_back({{3,77},{5,3}});
    check(!paste_fragment(g,bad_pin),"refused: wire to a missing pin");
    GraphFragment wrong_way=copy_fragment(before,{3,5});
    wrong_way.connections={{{5,3},{3,5}}};
    check(!paste_fragment(g,wrong_way),"refused: wire from an input");
    GraphFragment no_type;no_type.nodes={int_node(3,0)};
    check(!paste_fragment(g,no_type),"refused: node without a type");
    GraphValidationLimits tight;tight.max_nodes=6;
    check(!paste_fragment(g,copy_fragment(before,{3,4}),tight),"refused: over the node limit");
    check(paste_fragment(g,copy_fragment(before,{3}),tight).has_value()&&g.nodes.size()==6,"accepted: exactly at the node limit");
    g=before;
    GraphValidationLimits wires;wires.max_connections=5;
    check(!paste_fragment(g,copy_fragment(before,{3,4,5}),wires),"refused: over the wire limit");
    check(same_graph(g,before),"refusals: graph unchanged");
    // No ids left above the highest.
    GraphDocument top;top.id=1;top.nodes={int_node(std::numeric_limits<NodeId>::max()-1,4)};
    const GraphDocument top_before=top;
    check(paste_fragment(top,copy_fragment(before,{3})).has_value(),"accepted: last free id");
    check(top.nodes.back().id==std::numeric_limits<NodeId>::max(),"last free id used");
    check(!paste_fragment(top,copy_fragment(before,{3})),"refused: no ids left");
    check(top.nodes.size()==2,"refused overflow: graph unchanged");
    (void)top_before;
}

void invalid_graph_not_made_worse()
{
    // An older graph with a dangling wire still accepts a good paste...
    auto g=sample();
    g.connections.push_back({{3,5},{123,3}});
    check(!validate_graph(g).valid(),"precondition: graph invalid");
    const auto before=g;
    check(paste_fragment(g,copy_fragment(sample(),{3,5})).has_value(),"good paste into invalid graph");
    // ...but not a bad one.
    auto h=before;
    GraphFragment mismatched=copy_fragment(sample(),{1,3});
    mismatched.connections={{{3,5},{1,1}}};  // Integer into an exec pin
    check(!paste_fragment(h,mismatched)&&same_graph(h,before),"bad paste into invalid graph refused");
}

void undo_of_paste_restores_graph()
{
    // What the editor does: begin before the paste, commit after, undo.
    struct Layout{std::map<NodeId,int> v;bool operator==(const Layout& o)const{return v==o.v;}};
    BlueprintEditHistory<Layout> h;
    BlueprintEditState<Layout> screen{sample(),{}};
    const auto before=screen;
    h.begin(screen);
    const auto m=paste_fragment(screen.graph,copy_fragment(screen.graph,{3,4,5}));
    for(const auto& [a,b]:m.value_or(NodeIdMap{}))screen.layout.v[b]=int(a);
    check(h.commit(screen),"paste is one undo step");
    check(h.undo(screen,[&](const auto& s){screen=s;return true;}),"undo paste");
    check(same_state(screen,before),"undo paste: graph and layout as before");
    // A refused paste adds no step.
    h.begin(screen);
    (void)paste_fragment(screen.graph,GraphFragment{});
    check(!h.commit(screen),"refused paste adds no step");
}

void random_copies_stay_valid()
{
    std::mt19937 rng(1234);
    for(int round=0;round<300;++round){
        auto g=sample();
        const int pastes=int(rng()%6);
        for(int p=0;p<pastes;++p){
            std::vector<NodeId> pick;
            for(const auto& n:g.nodes)if(rng()%2)pick.push_back(n.id);
            const auto f=copy_fragment(g,pick);
            const auto nodes=g.nodes.size(),wires=g.connections.size();
            const auto m=paste_fragment(g,f);
            if(f.empty()){check(!m&&g.nodes.size()==nodes,"random: empty refused");continue;}
            check(m.has_value(),"random: paste accepted");
            check(g.nodes.size()==nodes+f.nodes.size()&&g.connections.size()==wires+f.connections.size(),"random: counts");
        }
        check(validate_graph(g).valid(),"random: graph valid after pastes");
    }
}
} // namespace

int main()
{
    copy_keeps_inner_wires_only();
    paste_adds_fresh_ids_and_wires();
    paste_into_empty_and_other_graph();
    refusals_leave_graph_alone();
    invalid_graph_not_made_worse();
    undo_of_paste_restores_graph();
    random_copies_stay_valid();
    if(failures){std::printf("%d failed\n",failures);return 1;}
    std::printf("blueprint_clipboard_test: all passed\n");
    return 0;
}
