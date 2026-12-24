#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <queue>
#include <vector>

// Bounded deterministic D* Lite reference planner.
// Integer edge costs and deterministic queue tie-breaking avoid float-order drift.
class DStarLite {
public:
    static constexpr int W=16,H=16,N=W*H,INF=std::numeric_limits<int>::max()/4;
    struct Cell { int x=0,y=0; };
    struct Result { std::array<Cell,N> path{}; int size=0; bool found=false,budget_exhausted=false; int expansions=0; };
    explicit DStarLite(Cell s,Cell goal):start_(id(s)),last_start_(id(s)),goal_(id(goal)) {
        g_.fill(INF); rhs_.fill(INF); blocked_.fill(false); rhs_[goal_]=0; push(goal_);
    }
    bool valid(Cell c) const { return c.x>=0&&c.x<W&&c.y>=0&&c.y<H; }
    bool set_blocked(Cell c,bool value) {
        if(!valid(c)) return false;
        const int u=id(c);
        if(u==start_||u==goal_) return false;
        if(blocked_[u]==value) return true;
        blocked_[u]=value; update_vertex(u);
        for(int v:neighbors(u)) if(v>=0) update_vertex(v);
        return true;
    }
    bool move_start(Cell c) {
        if(!valid(c)||blocked_[id(c)]) return false;
        const int n=id(c); km_+=heuristic(last_start_,n); start_=n; last_start_=n; return true;
    }
    Result plan(int budget=1024) {
        Result out{}; if(budget<0) return out;
        int steps=0;
        while(key_less(top_key(),calculate_key(start_))||rhs_[start_]!=g_[start_]) {
            if(steps>=budget) { out.budget_exhausted=true; out.expansions=steps; return out; }
            if(open_.empty()) break;
            const Entry e=open_.top(); open_.pop();
            const Key new_key=calculate_key(e.node);
            if(key_less(e.key,new_key)) { push(e.node); continue; }
            if(g_[e.node]>rhs_[e.node]) {
                g_[e.node]=rhs_[e.node];
                for(int v:neighbors(e.node)) if(v>=0) update_vertex(v);
            } else {
                g_[e.node]=INF; update_vertex(e.node);
                for(int v:neighbors(e.node)) if(v>=0) update_vertex(v);
            }
            ++steps;
        }
        out.expansions=steps;
        if(g_[start_]>=INF) return out;
        int cur=start_; out.path[out.size++]={cur%W,cur/W};
        while(cur!=goal_&&out.size<N) {
            int best=-1,best_cost=INF;
            for(int v:neighbors(cur)) {
                if(v<0||blocked_[v]||g_[v]>=INF) continue;
                const int c=1+g_[v];
                if(c<best_cost||(c==best_cost&&(best<0||v<best))) { best=v; best_cost=c; }
            }
            if(best<0) { out.size=0; return out; }
            cur=best; out.path[out.size++]={cur%W,cur/W};
        }
        out.found=cur==goal_; if(!out.found) out.size=0; return out;
    }
private:
    struct Key { int a=INF,b=INF; };
    struct Entry { Key key; int node; };
    struct Later { bool operator()(const Entry&x,const Entry&y) const {
        if(x.key.a!=y.key.a) return x.key.a>y.key.a;
        if(x.key.b!=y.key.b) return x.key.b>y.key.b;
        return x.node>y.node;
    }};
    static int id(Cell c) { return c.y*W+c.x; }
    static int heuristic(int a,int b) { return std::abs(a%W-b%W)+std::abs(a/W-b/W); }
    static bool key_less(Key x,Key y) { return x.a<y.a||(x.a==y.a&&x.b<y.b); }
    Key calculate_key(int u) const {
        const int m=std::min(g_[u],rhs_[u]);
        return {m>=INF?INF:m+heuristic(start_,u)+km_,m};
    }
    Key top_key() {
        while(!open_.empty()&&g_[open_.top().node]==rhs_[open_.top().node]) open_.pop();
        return open_.empty()?Key{}:open_.top().key;
    }
    void push(int u) { open_.push({calculate_key(u),u}); }
    std::array<int,4> neighbors(int u) const {
        const int x=u%W,y=u/W;
        return {y>0?u-W:-1,x+1<W?u+1:-1,y+1<H?u+W:-1,x>0?u-1:-1};
    }
    void update_vertex(int u) {
        if(u!=goal_) {
            int best=INF;
            if(!blocked_[u]) for(int v:neighbors(u))
                if(v>=0&&!blocked_[v]&&g_[v]<INF) best=std::min(best,1+g_[v]);
            rhs_[u]=best;
        }
        if(g_[u]!=rhs_[u]) push(u);
    }
    int start_,last_start_,goal_,km_=0;
    std::array<int,N> g_{},rhs_{};
    std::array<bool,N> blocked_{};
    std::priority_queue<Entry,std::vector<Entry>,Later> open_;
};

int main() {
    DStarLite planner({0,0},{15,15});
    const auto initial=planner.plan();
    if(!initial.found||initial.size!=31) return EXIT_FAILURE;
    for(int y=0;y<15;++y) if(!planner.set_blocked({7,y},true)) return EXIT_FAILURE;
    const auto rerouted=planner.plan();
    if(!rerouted.found) return EXIT_FAILURE;
    for(int i=0;i<rerouted.size;++i)
        if(rerouted.path[i].x==7&&rerouted.path[i].y<15) return EXIT_FAILURE;
    if(!planner.set_blocked({7,14},true)) return EXIT_FAILURE;
    if(!planner.plan().found) return EXIT_FAILURE; // still reachable around the lower edge
    if(!planner.move_start({1,0})) return EXIT_FAILURE;
    const auto moved=planner.plan();
    if(!moved.found||moved.path[0].x!=1||moved.path[0].y!=0) return EXIT_FAILURE;
    if(planner.set_blocked({1,0},true)) return EXIT_FAILURE; // current start is protected
    if(!planner.move_start({-1,0})) return EXIT_FAILURE;
}
