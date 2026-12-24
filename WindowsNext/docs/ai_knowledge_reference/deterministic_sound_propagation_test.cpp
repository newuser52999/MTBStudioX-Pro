#include <array>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

// Deterministic bounded acoustic propagation over a small grid.
// Integer attenuation and stable priority-queue tie-breaking aid replay consistency.
class SoundField {
public:
    static constexpr int W=12,H=12,N=W*H,INF=std::numeric_limits<int>::max()/4;
    enum class Material : std::uint8_t { Open, SoftCover, HardCover };
    struct Cell { int x=0,y=0; };
    struct Field { std::array<int,N> attenuation{}; std::uint32_t event_id=0; Cell source{}; int initial_intensity=0; };
    SoundField() { material_.fill(Material::Open); }
    bool set_material(Cell c,Material m) { if(!valid(c)) return false; material_[id(c)]=m; return true; }
    Field propagate(Cell source,int intensity,std::uint32_t event_id,int max_cost=100) const {
        Field out{}; out.attenuation.fill(INF); out.source=source; out.initial_intensity=intensity; out.event_id=event_id;
        if(!valid(source)||intensity<=0||max_cost<0) return out;
        using Node=std::pair<int,int>;
        struct Later { bool operator()(const Node&a,const Node&b) const { return a.first>b.first||(a.first==b.first&&a.second>b.second); } };
        std::priority_queue<Node,std::vector<Node>,Later> q;
        const int s=id(source); out.attenuation[s]=0; q.push({0,s});
        while(!q.empty()) {
            const auto [cost,u]=q.top(); q.pop();
            if(cost!=out.attenuation[u]||cost>max_cost) continue;
            for(int v:neighbors(u)) {
                if(v<0) continue;
                const int next=cost+step_cost(material_[v]);
                if(next<=max_cost&&next<out.attenuation[v]) { out.attenuation[v]=next; q.push({next,v}); }
            }
        }
        return out;
    }
    static int perceived_intensity(const Field& f,Cell listener) {
        if(!valid(listener)) return 0;
        const int loss=f.attenuation[id(listener)];
        return loss>=INF?0:(f.initial_intensity>loss?f.initial_intensity-loss:0);
    }
    static bool can_hear(const Field& f,Cell listener,int threshold) {
        return threshold>0&&perceived_intensity(f,listener)>=threshold;
    }
private:
    static bool valid(Cell c) { return c.x>=0&&c.x<W&&c.y>=0&&c.y<H; }
    static int id(Cell c) { return c.y*W+c.x; }
    static int step_cost(Material m) {
        switch(m) { case Material::Open:return 10; case Material::SoftCover:return 22; case Material::HardCover:return 45; }
        return 45;
    }
    static std::array<int,4> neighbors(int u) {
        const int x=u%W,y=u/W; return {y>0?u-W:-1,x+1<W?u+1:-1,y+1<H?u+W:-1,x>0?u-1:-1};
    }
    std::array<Material,N> material_{};
};

// Shares a heard event with squad members and prevents duplicate relays.
struct SquadAlert {
    std::uint32_t event_id=0;
    SoundField::Cell location{};
    std::uint16_t ticks_left=0;
    bool active=false;
    bool receive(const SoundField::Field& f,std::uint16_t ttl) {
        if(f.event_id==0||ttl==0||(active&&event_id==f.event_id)) return false;
        event_id=f.event_id; location=f.source; ticks_left=ttl; active=true; return true;
    }
    void tick() { if(active&&ticks_left>0&&--ticks_left==0) active=false; }
};

int main() {
    SoundField sound;
    for(int y=0;y<SoundField::H;++y) if(!sound.set_material({5,y},SoundField::Material::HardCover)) return EXIT_FAILURE;
    if(!sound.set_material({5,6},SoundField::Material::Open)) return EXIT_FAILURE; // doorway
    const auto field=sound.propagate({2,6},100,42,120);
    if(!SoundField::can_hear(field,{4,6},50)) return EXIT_FAILURE;
    if(!SoundField::can_hear(field,{6,6},50)) return EXIT_FAILURE;
    if(SoundField::can_hear(field,{8,0},90)) return EXIT_FAILURE;
    if(SoundField::perceived_intensity(field,{-1,0})!=0) return EXIT_FAILURE;
    const auto repeat=sound.propagate({2,6},100,42,120);
    if(repeat.attenuation!=field.attenuation) return EXIT_FAILURE;
    SquadAlert alert{};
    if(!alert.receive(field,120)||alert.receive(field,120)) return EXIT_FAILURE;
    for(int i=0;i<119;++i) alert.tick();
    if(!alert.active||alert.ticks_left!=1) return EXIT_FAILURE;
    alert.tick(); if(alert.active||alert.receive(field,0)) return EXIT_FAILURE;
}
