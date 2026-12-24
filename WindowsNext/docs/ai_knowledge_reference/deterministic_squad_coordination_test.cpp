#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

struct Vec2i { std::int32_t x=0, y=0; };
struct TargetReport {
    std::uint32_t event_id=0;
    std::uint32_t observed_tick=0;
    std::uint16_t reporter_id=0;
    Vec2i position{};
    bool valid=false;
};
enum class SquadRole : std::uint8_t { Leader, FlankerLeft, FlankerRight, Suppressor, Searcher };
struct Assignment { std::uint16_t agent_id=0; SquadRole role=SquadRole::Searcher; Vec2i goal{}; };

class SquadCoordinator {
public:
    static constexpr std::size_t MaxAgents=8;
    static constexpr std::uint32_t MaxReportAge=180; // 1.5 s at 120 Hz
    bool submit(TargetReport r, std::uint32_t now) {
        if(!r.valid || r.event_id==0 || r.observed_tick>now || now-r.observed_tick>MaxReportAge) return false;
        if(!best_.valid || r.observed_tick>best_.observed_tick ||
           (r.observed_tick==best_.observed_tick && r.reporter_id<best_.reporter_id)) {
            best_=r; return true;
        }
        return false;
    }
    bool build(std::uint32_t now, const std::array<std::uint16_t,MaxAgents>& ids,
               std::size_t count, std::array<Assignment,MaxAgents>& out) const {
        if(count>MaxAgents || !best_.valid || now<best_.observed_tick || now-best_.observed_tick>MaxReportAge) return false;
        std::array<std::uint16_t,MaxAgents> sorted=ids;
        std::sort(sorted.begin(),sorted.begin()+static_cast<std::ptrdiff_t>(count));
        for(std::size_t i=0;i<count;++i) {
            if(i>0 && sorted[i]==sorted[i-1]) return false;
            const SquadRole role=role_for(i,count);
            out[i]={sorted[i],role,offset_goal(best_.position,role)};
        }
        return true;
    }
    void clear() { best_=TargetReport{}; }
    const TargetReport& best_report() const { return best_; }
private:
    static SquadRole role_for(std::size_t rank,std::size_t count) {
        if(rank==0) return SquadRole::Leader;
        if(count<=2) return SquadRole::FlankerLeft;
        switch((rank-1)%4) {
        case 0:return SquadRole::FlankerLeft;
        case 1:return SquadRole::FlankerRight;
        case 2:return SquadRole::Suppressor;
        default:return SquadRole::Searcher;
        }
    }
    static Vec2i offset_goal(Vec2i p,SquadRole r) {
        switch(r) {
        case SquadRole::Leader:return p;
        case SquadRole::FlankerLeft:return {p.x-2,p.y-2};
        case SquadRole::FlankerRight:return {p.x+2,p.y-2};
        case SquadRole::Suppressor:return {p.x,p.y+3};
        case SquadRole::Searcher:return {p.x-3,p.y+2};
        }
        return p;
    }
    TargetReport best_{};
};

int main() {
    SquadCoordinator c{};
    if(!c.submit({1,100,4,{20,30},true},100)) return EXIT_FAILURE;
    if(c.submit({2,99,1,{80,90},true},100)) return EXIT_FAILURE;
    if(!c.submit({3,101,5,{21,31},true},101)) return EXIT_FAILURE;
    if(!c.submit({4,101,2,{22,32},true},101)) return EXIT_FAILURE;
    if(c.best_report().reporter_id!=2) return EXIT_FAILURE;
    std::array<std::uint16_t,SquadCoordinator::MaxAgents> ids{7,2,9,4,0,0,0,0};
    std::array<Assignment,SquadCoordinator::MaxAgents> out{};
    if(!c.build(110,ids,4,out)) return EXIT_FAILURE;
    if(out[0].agent_id!=2 || out[0].role!=SquadRole::Leader || out[0].goal.x!=22) return EXIT_FAILURE;
    if(out[1].agent_id!=4 || out[1].role!=SquadRole::FlankerLeft) return EXIT_FAILURE;
    if(c.build(300,ids,4,out)) return EXIT_FAILURE;
    if(c.build(110,ids,9,out)) return EXIT_FAILURE;
    std::array<std::uint16_t,SquadCoordinator::MaxAgents> duplicate{1,1,2,3,0,0,0,0};
    if(c.build(110,duplicate,4,out)) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
