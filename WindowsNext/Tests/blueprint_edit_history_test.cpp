// Blueprint Studio undo and redo (Source/Core/blueprint_edit_history.hpp).
#include "../Source/Core/blueprint_edit_history.hpp"
#include <cstdio>
#include <map>
#include <string>

namespace {
int failures=0;
void check(bool ok,const char* what)
{
    if(!ok){++failures;std::printf("FAILED: %s\n",what);}
}

using namespace mtb::blueprint;

// Stand-in for the editor's Qt layout: positions and Integer constants.
struct Layout {
    std::map<NodeId,std::pair<double,double>> positions;
    std::map<NodeId,long long> values;
    bool operator==(const Layout& o)const{return positions==o.positions&&values==o.values;}
};
using History=BlueprintEditHistory<Layout>;
using State=History::State;

State with_node(State s,NodeId id,std::uint32_t type,double x,double y)
{
    GraphNode n;n.id=id;n.type_id=type;
    n.pins.push_back({1,PinDirection::Output,PinType::Integer,false});
    n.pins.push_back({2,PinDirection::Input,PinType::Integer,true});
    s.graph.nodes.push_back(n);
    s.layout.positions[id]={x,y};
    return s;
}
// What the workspace does: begin with the state on screen, change it, commit.
template<class Change> bool edit(History& h,State& screen,Change change)
{
    h.begin(screen);
    change(screen);
    return h.commit(screen);
}
auto show(State& screen){return [&screen](const State& s){screen=s;return true;};}
} // namespace

int main()
{
    // 1. Add two nodes and a wire; undo walks back one edit at a time, redo forward.
    {
        History h;State screen;screen.graph.id=7;
        check(!h.can_undo()&&!h.can_redo(),"empty history has nothing to undo");
        check(edit(h,screen,[](State& s){s=with_node(s,1,4,0,0);}),"add node 1 is a step");
        check(edit(h,screen,[](State& s){s=with_node(s,2,5,200,0);}),"add node 2 is a step");
        check(edit(h,screen,[](State& s){s.graph.connections.push_back({{1,1},{2,2}});}),"connect is a step");
        check(h.undo_count()==3,"three steps");
        check(h.undo(screen,show(screen))&&screen.graph.connections.empty()&&screen.graph.nodes.size()==2,"undo removes the wire");
        check(h.undo(screen,show(screen))&&screen.graph.nodes.size()==1&&!screen.layout.positions.count(2),"undo removes node 2 and its position");
        check(h.undo(screen,show(screen))&&screen.graph.nodes.empty()&&screen.graph.id==7,"undo removes node 1, graph id kept");
        check(!h.undo(screen,show(screen)),"nothing more to undo");
        check(h.redo_count()==3,"three redo steps");
        check(h.redo(screen,show(screen))&&h.redo(screen,show(screen))&&h.redo(screen,show(screen)),"redo all three");
        check(screen.graph.nodes.size()==2&&screen.graph.connections.size()==1,"redo restores nodes and wire");
        check(!h.redo(screen,show(screen))&&h.undo_count()==3,"nothing more to redo");
    }
    // 2. A new edit after undo drops the redo branch.
    {
        History h;State screen;
        edit(h,screen,[](State& s){s=with_node(s,1,4,0,0);});
        edit(h,screen,[](State& s){s=with_node(s,2,4,0,100);});
        h.undo(screen,show(screen));
        check(h.can_redo(),"redo available after undo");
        check(edit(h,screen,[](State& s){s.layout.values[1]=42;}),"value change is a step");
        check(!h.can_redo(),"a new edit clears redo");
        check(h.undo(screen,show(screen))&&!screen.layout.values.count(1)&&screen.graph.nodes.size()==1,"undo the value change only");
    }
    // 3. No-op edits add nothing: a click on a node, a dialog left unchanged.
    {
        History h;State screen=with_node({},1,4,10,20);
        check(!edit(h,screen,[](State&){}),"unchanged state is not a step");
        check(!h.can_undo()&&!h.pending(),"no step and nothing pending after a no-op");
        // Moved there and back within one drag: still nothing.
        h.begin(screen);
        screen.layout.positions[1]={50,50};
        h.begin(screen);
        screen.layout.positions[1]={10,20};
        check(!h.commit(screen)&&!h.can_undo(),"drag back to the start is not a step");
    }
    // 4. A drag over many mouse events is one step back to where it began.
    {
        History h;State screen=with_node({},1,4,0,0);
        for(int i=1;i<=30;++i){h.begin(screen);screen.layout.positions[1]={double(i),double(2*i)};}
        check(h.commit(screen)&&h.undo_count()==1,"drag is one step");
        check(h.undo(screen,show(screen))&&screen.layout.positions[1]==std::make_pair(0.0,0.0),"undo puts the node at the drag start");
        check(h.redo(screen,show(screen))&&screen.layout.positions[1]==std::make_pair(30.0,60.0),"redo puts it at the drag end");
    }
    // 5. commit without begin (a breakpoint toggle) adds nothing; cancel drops a begin.
    {
        History h;State screen=with_node({},1,4,0,0);
        screen.layout.values[1]=3;
        check(!h.commit(screen)&&!h.can_undo(),"commit without begin is ignored");
        h.begin(screen);h.cancel();
        screen.layout.values[1]=4;
        check(!h.commit(screen)&&!h.can_undo(),"cancelled begin is not committed later");
    }
    // 6. Undo during a held drag drops the drag's begin instead of committing it later.
    {
        History h;State screen;
        edit(h,screen,[](State& s){s=with_node(s,1,4,0,0);});
        h.begin(screen);screen.layout.positions[1]={5,5};
        check(h.undo(screen,show(screen))&&screen.graph.nodes.empty()&&!h.pending(),"undo mid-drag restores and clears pending");
        check(!h.commit(screen)&&h.undo_count()==0&&h.redo_count()==1,"the release after it adds no step");
    }
    // 7. A refused apply leaves both stacks and the screen as they were.
    {
        History h;State screen;
        edit(h,screen,[](State& s){s=with_node(s,1,4,0,0);});
        edit(h,screen,[](State& s){s=with_node(s,2,4,0,0);});
        const auto refuse=[](const State&){return false;};
        check(!h.undo(screen,refuse)&&h.undo_count()==2&&h.redo_count()==0&&screen.graph.nodes.size()==2,"refused undo changes nothing");
        check(h.undo(screen,show(screen))&&screen.graph.nodes.size()==1,"next undo is still the last edit");
        check(!h.redo(screen,refuse)&&h.redo_count()==1&&h.undo_count()==1,"refused redo changes nothing");
        check(h.redo(screen,show(screen))&&screen.graph.nodes.size()==2,"redo after a refusal");
    }
    // 8. Passing the screen itself as `current` (aliasing) still records it.
    {
        History h;State screen;
        edit(h,screen,[](State& s){s=with_node(s,1,4,0,0);});
        check(h.undo(screen,[&screen](const State& s){screen=s;return true;}),"undo with aliased current");
        check(h.redo(screen,show(screen))&&screen.graph.nodes.size()==1,"redo brings back the aliased state");
    }
    // 9. The limit keeps the newest steps.
    {
        History h(3);State screen;
        for(int i=1;i<=5;++i)edit(h,screen,[i](State& s){s.layout.values[1]=i;});
        check(h.undo_count()==3,"limit 3");
        while(h.undo(screen,show(screen))){}
        check(screen.layout.values[1]==2,"oldest kept step returns value 2");
        History zero(0);State z;
        edit(zero,z,[](State& s){s.layout.values[1]=1;});
        edit(zero,z,[](State& s){s.layout.values[1]=2;});
        check(zero.undo_count()==1,"limit 0 means one step");
    }
    // 10. same_graph sees every field that changes behaviour.
    {
        State a=with_node({},1,4,0,0);
        a.graph.connections.push_back({{1,1},{1,2}});
        auto b=a;check(same_graph(a.graph,b.graph),"copy is the same");
        b=a;b.graph.id=9;check(!same_graph(a.graph,b.graph),"graph id differs");
        b=a;b.graph.schema_version=2;check(!same_graph(a.graph,b.graph),"schema differs");
        b=a;b.graph.nodes[0].type_id=5;check(!same_graph(a.graph,b.graph),"node type differs");
        b=a;b.graph.nodes[0].pins[1].required=false;check(!same_graph(a.graph,b.graph),"pin required differs");
        b=a;b.graph.nodes[0].pins[0].type=PinType::Float;check(!same_graph(a.graph,b.graph),"pin type differs");
        b=a;b.graph.connections[0].to.pin_id=1;check(!same_graph(a.graph,b.graph),"wire end differs");
        b=a;b.graph.connections.clear();check(!same_graph(a.graph,b.graph),"wire count differs");
    }
    // 11. clear() forgets steps and any pending begin (another graph opened).
    {
        History h;State screen;
        edit(h,screen,[](State& s){s=with_node(s,1,4,0,0);});
        h.begin(screen);
        h.clear();
        check(!h.can_undo()&&!h.can_redo()&&!h.pending(),"clear empties the history");
    }
    if(failures){std::printf("%d failed checks\n",failures);return 1;}
    std::printf("blueprint_edit_history_test: all checks passed\n");
    return 0;
}
