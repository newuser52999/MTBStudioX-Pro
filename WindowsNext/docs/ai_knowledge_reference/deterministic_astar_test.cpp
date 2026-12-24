#include <array>
#include <cstdint>
#include <cstdlib>
#include <limits>

struct Cell { std::uint8_t x, y; };
struct Grid {
    static constexpr int W = 8, H = 8, N = W * H;
    std::array<bool, N> blocked{};
    static constexpr int id(int x, int y) { return y * W + x; }
    static constexpr int heuristic(int a, int b) {
        const int ax=a%W, ay=a/W, bx=b%W, by=b/W;
        const int dx=ax>bx?ax-bx:bx-ax, dy=ay>by?ay-by:by-ay;
        return dx+dy;
    }
};
struct Path { std::array<Cell, Grid::N> cells{}; std::uint8_t size=0; bool found=false; bool budget_exhausted=false; };

static Path astar(const Grid& g, Cell start, Cell goal, std::uint16_t budget) {
    Path out{};
    if(start.x>=Grid::W||start.y>=Grid::H||goal.x>=Grid::W||goal.y>=Grid::H) return out;
    const int s=Grid::id(start.x,start.y), t=Grid::id(goal.x,goal.y);
    if(g.blocked[s]||g.blocked[t]) return out;
    std::array<int,Grid::N> cost,parent;
    std::array<bool,Grid::N> closed{};
    cost.fill(std::numeric_limits<int>::max()); parent.fill(-1); cost[s]=0;
    constexpr std::array<int,4> dx{0,1,0,-1}, dy{-1,0,1,0};
    std::uint16_t expansions=0;
    while(expansions<budget) {
        int best=-1, best_f=std::numeric_limits<int>::max();
        for(int i=0;i<Grid::N;++i) {
            if(closed[i]||cost[i]==std::numeric_limits<int>::max()) continue;
            const int f=cost[i]+Grid::heuristic(i,t);
            if(f<best_f||(f==best_f&&(best<0||i<best))) { best=i; best_f=f; }
        }
        if(best<0) return out;
        if(best==t) {
            std::array<int,Grid::N> reverse{}; int count=0;
            for(int p=t;p!=-1&&count<Grid::N;p=parent[p]) reverse[count++]=p;
            if(count==0||reverse[count-1]!=s) return out;
            for(int i=count-1;i>=0;--i) out.cells[out.size++]=Cell{static_cast<std::uint8_t>(reverse[i]%Grid::W),static_cast<std::uint8_t>(reverse[i]/Grid::W)};
            out.found=true; return out;
        }
        closed[best]=true; ++expansions;
        const int x=best%Grid::W, y=best/Grid::W;
        for(int d=0;d<4;++d) {
            const int nx=x+dx[d], ny=y+dy[d];
            if(nx<0||nx>=Grid::W||ny<0||ny>=Grid::H) continue;
            const int ni=Grid::id(nx,ny);
            if(g.blocked[ni]||closed[ni]) continue;
            const int tentative=cost[best]+1;
            if(tentative<cost[ni]) { cost[ni]=tentative; parent[ni]=best; }
        }
    }
    out.budget_exhausted=true; return out;
}
int main() {
    Grid g{};
    auto p=astar(g,{0,0},{7,7},64);
    if(!p.found||p.size!=15||p.cells[0].x!=0||p.cells[0].y!=0||p.cells[p.size-1].x!=7||p.cells[p.size-1].y!=7) return EXIT_FAILURE;
    for(int y=0;y<Grid::H;++y) g.blocked[Grid::id(3,y)]=true;
    if(astar(g,{0,0},{7,7},64).found) return EXIT_FAILURE;
    g.blocked[Grid::id(3,4)]=false;
    p=astar(g,{0,0},{7,7},64);
    if(!p.found) return EXIT_FAILURE;
    if(!astar(g,{0,0},{7,7},1).budget_exhausted) return EXIT_FAILURE;
    if(astar(g,{0,0},{7,7},0).found) return EXIT_FAILURE;
    if(astar(g,{0,0},{7,7},64).size>Grid::N) return EXIT_FAILURE;
    if(astar(g,{0,0},{7,7},64).cells[0].x!=0||astar(g,{0,0},{7,7},64).cells[0].y!=0) return EXIT_FAILURE;
    const auto q=astar(g,{0,0},{7,7},64);
    if(q.cells[q.size-1].x!=7||q.cells[q.size-1].y!=7) return EXIT_FAILURE;
}
