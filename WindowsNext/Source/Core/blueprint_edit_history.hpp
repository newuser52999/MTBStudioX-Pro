#pragma once
// Undo and redo for Blueprint Studio graph editing.
//
// The editor keeps a graph document plus its own layout (node positions,
// constant values). Each edit stores the whole state as it was before, which is
// simple and exact for graphs of editor size. Layout is a template parameter so
// this header stays free of Qt; it needs operator==.
//
// Use begin() just before a change and commit() just after it:
//  - commit() adds a step only when the state really changed, so a click on a
//    node that does not move it, or a dialog left with the same value, leaves
//    the history alone;
//  - a second begin() before commit() keeps the first "before" state, so a
//    drag that moves a node over many mouse events is one step;
//  - commit() without begin() (for example a breakpoint toggle, which the
//    editor keeps out of the history) does nothing.
// Undo and redo hand the restored state to an apply callback; if it refuses,
// both stacks are put back so the next undo is still the step the person sees.
#include "blueprint_graph_document.hpp"
#include <cstddef>
#include <deque>
#include <optional>
#include <utility>

namespace mtb::blueprint {

inline bool same_pin(const GraphPin& a,const GraphPin& b) noexcept
{
    return a.id==b.id&&a.direction==b.direction&&a.type==b.type&&a.required==b.required;
}

inline bool same_graph(const GraphDocument& a,const GraphDocument& b) noexcept
{
    if(a.schema_version!=b.schema_version||a.id!=b.id||
       a.nodes.size()!=b.nodes.size()||a.connections.size()!=b.connections.size())return false;
    for(std::size_t i=0;i<a.nodes.size();++i){
        const auto& x=a.nodes[i];const auto& y=b.nodes[i];
        if(x.id!=y.id||x.type_id!=y.type_id||x.pins.size()!=y.pins.size())return false;
        for(std::size_t p=0;p<x.pins.size();++p)if(!same_pin(x.pins[p],y.pins[p]))return false;
    }
    for(std::size_t i=0;i<a.connections.size();++i){
        const auto& x=a.connections[i];const auto& y=b.connections[i];
        if(x.from.node_id!=y.from.node_id||x.from.pin_id!=y.from.pin_id||
           x.to.node_id!=y.to.node_id||x.to.pin_id!=y.to.pin_id)return false;
    }
    return true;
}

template<class Layout>
struct BlueprintEditState {
    GraphDocument graph;
    Layout layout{};
};

template<class Layout>
bool same_state(const BlueprintEditState<Layout>& a,const BlueprintEditState<Layout>& b)
{
    return same_graph(a.graph,b.graph)&&a.layout==b.layout;
}

template<class Layout>
class BlueprintEditHistory {
public:
    using State=BlueprintEditState<Layout>;

    explicit BlueprintEditHistory(std::size_t limit=100):limit_(limit?limit:1){}

    // The state just before a change. Kept until commit() or cancel(); a
    // second call meanwhile is ignored (one drag, one step).
    void begin(State before)
    {
        if(!pending_)pending_.emplace(std::move(before));
    }
    bool pending()const{return pending_.has_value();}
    void cancel(){pending_.reset();}

    // The state just after the change. Returns true if an undo step was added.
    bool commit(const State& after)
    {
        if(!pending_)return false;
        State before=std::move(*pending_);
        pending_.reset();
        if(same_state(before,after))return false;
        undo_.push_back(std::move(before));
        if(undo_.size()>limit_)undo_.pop_front();
        redo_.clear();
        return true;
    }

    bool can_undo()const{return !undo_.empty();}
    bool can_redo()const{return !redo_.empty();}
    std::size_t undo_count()const{return undo_.size();}
    std::size_t redo_count()const{return redo_.size();}

    // Forget everything, for example when another graph is opened.
    void clear(){undo_.clear();redo_.clear();pending_.reset();}

    // `current` is the state on screen. On success `apply` receives the state
    // to show and must return true once it is shown.
    template<class Apply> bool undo(const State& current,Apply&& apply)
    {
        return move_step(undo_,redo_,current,apply);
    }
    template<class Apply> bool redo(const State& current,Apply&& apply)
    {
        return move_step(redo_,undo_,current,apply);
    }

private:
    template<class Apply>
    bool move_step(std::deque<State>& from,std::deque<State>& to,const State& current,Apply& apply)
    {
        // An unfinished edit (a drag still held) is dropped rather than
        // committed over the restored state.
        pending_.reset();
        if(from.empty())return false;
        // Copied first: `current` may refer to the very state apply replaces.
        State shown=current;
        State target=std::move(from.back());
        from.pop_back();
        if(!apply(static_cast<const State&>(target))){
            from.push_back(std::move(target));
            return false;
        }
        to.push_back(std::move(shown));
        if(to.size()>limit_)to.pop_front();
        return true;
    }

    std::deque<State> undo_,redo_;
    std::optional<State> pending_;
    std::size_t limit_;
};

} // namespace mtb::blueprint
