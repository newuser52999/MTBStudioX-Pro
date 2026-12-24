#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <queue>
#include <vector>

// Small, deterministic D* Lite reference planner for grid navigation.
// Costs are integral (1 per cardinal edge); no floating-point tie ambiguity.
class DStarLite {
public:
    static constexpr int W=16, H=16, N=W*H;
    static constexpr int INF=std::numeric_limits<int>::max()/4;
    struct Cell { int x=0,y=0; };
    struct Result { std::array<Cell,N> path{}; int size=0; bool found=false; bool budget_exhausted=false; int expansions=0; };
    explicit DStarLite(Cell start, Cell goal): start_(id(start)), last_start_(id(start)), goal_(id(goal)) {
        g_.fill(INF); rhs_.fill(INF); blocked_.fill(false);
        rhs_[goal_]=0; push(goal_);
    }
    bool valid(Cell c) const { return c.x>=0&&c.x<W&&c.y>=0&&c.y<H; }
    bool set_blocked(Cell c,bool value) {
        if(!valid(c)) return false;
        const int u=id(c);
        if(u==start_||u==goal_) return false;
        if(blocked_[u]==value) return true;
        blocked_[u]=value; update_vertex(u);
        for(int v: neighbors(u)) update_vertex(v);
        return true;
    }
    bool move_start(Cell c) {
        if(!valid(c)||blocked_[id(c)]) return false;
        const int next=id(c);
        km_+=heuristic(last_start_,next);
        start_=next; last_start_=next;
        return true;
    }
    Result plan(int expansion_budget=1024) {
        Result out{};
        if(expansion_budget<0) return out;
        int steps=0;
        while(key_less(top_key(),calculate_key(start_))||rhs_[start_]!=g_[start_]) {
            if(steps>=expansion_budget) { out.budget_exhausted=true; out.expansions=steps; return out; }
            if(open_.empty()) break;
            Entry e=open_.top(); open_.pop();
            const Key new_key=calculate_key(e.node);
            if(key_less(e.key,new_key)) { push(e.node); continue; }
            if(g_[e.node]>rhs_[e.node]) {
                g_[e.node]=rhs_[e.node];
                for(int p: neighbors(e.node)) update_vertex(p);
            } else {
                g_[e.node]=INF;
                update_vertex(e.node);
                for(int p: neighbors(e.node)) update_vertex(p);
            }
            ++steps;
        }
        out.expansions=steps;
        if(g_[start_]>=INF) return out;
        int current=start_;
        out.path[out.size++]={current%W,current/W};
        while(current!=goal_&&out.size<N) {
            int best=-1,best_cost=INF;
            for(int v:neighbors(current)) {
                if(blocked_[v]||g_[v]>=INF) continue;
                const int c=1+g_[v];
                if(c<best_cost||(c==best_cost&&(best<0||v<best))) {best=v;best_cost=c;}
            }
            if(best<0) { out.size=0; return out; }
            current=best; out.path[out.size++]={current%W,current/W};
        }
        out.found=(current==goal_);
        if(!out.found) out.size=0;
        return out;
    }
private:
    struct Key { int a=INF,b=INF; };
    struct Entry { Key key; int node; };
    struct Later {
        bool operator()(const Entry& x,const Entry& y) const {
            if(x.key.a!=y.key.a) return x.key.a>y.key.a;
            if(x.key.b!=y.key.b) return x.key.b>y.key.b;
            return x.node>y.node;
        }
    };
    static int id(Cell c) { return c.y*W+c.x; }
    static int heuristic(int a,int b) {
        const int dx=std::abs(a%W-b%W),dy=std::abs(a/W-b/W); return dx+dy;
    }
    static bool key_less(Key x,Key y) { return x.a<y.a||(x.a==y.a&&x.b<y.b); }
    Key calculate_key(int u) const {
        const int m=std::min(g_[u],rhs_[u]);
        return {m>=INF?INF:m+heuristic(start_,u)+km_,m};
    }
    Key top_key() {
        while(!open_.empty()) {
            const Entry& e=open_.top();
            // Entries are lazily invalidated when their node becomes consistent.
            if(g_[e.node]==rhs_[e.node]) { open_.pop(); continue; }
            break;
        }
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
            if(!blocked_[u]) for(int s:neighbors(u)) if(s>=0&&!blocked_[s]&&g_[s]<INF) best=std::min(best,1+g_[s]);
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
    DStarLite p({0,0},{15,15});
    auto a=p.plan();
    if(!a.found||a.size!=31) return EXIT_FAILURE;
    for(int y=0;y<15;++y) if(!p.set_blocked({7,y},true)) return EXIT_FAILURE;
    auto b=p.plan();
    if(!b.found||b.size<=a.size) return EXIT_FAILURE;
    if(!p.set_blocked({7,14},true)) return EXIT_FAILURE;
    auto c=p.plan();
    if(!c.found) return EXIT_FAILURE; // gap at row 15 remains reachable
    if(!p.move_start({1,0})) return EXIT_FAILURE;
    auto d=p.plan();
    if(!d.found||d.path[0].x!=1||d.path[0].y!=0) return EXIT_FAILURE;
    if(p.set_blocked({1,0},true)) return EXIT_FAILURE;
    auto e=p.plan(0);
    if(!e.found||e.expansions!=0) return EXIT_FAILURE; // already-consistent query
    if(p.move_start({-1,0})) return EXIT_FAILURE;
}
