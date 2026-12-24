#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

enum class PlayerAction : std::uint8_t { Melee, Ranged, Dodge, Guard, Retreat, Count };
enum class CounterTactic : std::uint8_t { Balanced, KeepDistance, CloseGap, BaitDodge, BreakGuard, PressureRetreat };

struct ActionWindow {
    std::array<std::uint16_t, static_cast<std::size_t>(PlayerAction::Count)> counts{};
    std::uint16_t samples=0;
    static constexpr std::uint16_t Capacity=120; // one second at 120 Hz, one classified action per tick

    void observe(PlayerAction a) {
        const auto i=static_cast<std::size_t>(a);
        if(i>=counts.size()) return;
        if(samples==Capacity) {
            // Deterministic bounded decay: halve all accumulated counts before adding the new sample.
            for(auto& n:counts) n=static_cast<std::uint16_t>(n/2);
            samples=0;
            for(auto n:counts) samples=static_cast<std::uint16_t>(samples+n);
        }
        ++counts[i];
        ++samples;
    }
    std::uint16_t count(PlayerAction a) const {
        const auto i=static_cast<std::size_t>(a);
        return i<counts.size()?counts[i]:0;
    }
};

struct AdaptationConfig {
    std::uint16_t min_samples=12;
    std::uint16_t dominance_percent=45;
    std::uint16_t retreat_percent=25;
};

class DeterministicTacticsAdapter {
public:
    explicit DeterministicTacticsAdapter(AdaptationConfig c={}) : config_(c) {}
    CounterTactic choose(const ActionWindow& w) const {
        if(w.samples<config_.min_samples) return CounterTactic::Balanced;
        const auto pct=[&](PlayerAction a) -> std::uint32_t {
            return static_cast<std::uint32_t>(w.count(a))*100u/w.samples;
        };
        // Priority order is explicit to keep decisions reproducible.
        if(pct(PlayerAction::Retreat)>=config_.retreat_percent) return CounterTactic::PressureRetreat;
        if(pct(PlayerAction::Guard)>=config_.dominance_percent) return CounterTactic::BreakGuard;
        if(pct(PlayerAction::Dodge)>=config_.dominance_percent) return CounterTactic::BaitDodge;
        if(pct(PlayerAction::Ranged)>=config_.dominance_percent) return CounterTactic::CloseGap;
        if(pct(PlayerAction::Melee)>=config_.dominance_percent) return CounterTactic::KeepDistance;
        return CounterTactic::Balanced;
    }
private:
    AdaptationConfig config_;
};

int main() {
    DeterministicTacticsAdapter adapter{};
    ActionWindow w{};
    for(int i=0;i<11;++i) w.observe(PlayerAction::Guard);
    if(adapter.choose(w)!=CounterTactic::Balanced) return EXIT_FAILURE; // insufficient evidence
    w.observe(PlayerAction::Guard);
    if(adapter.choose(w)!=CounterTactic::BreakGuard) return EXIT_FAILURE;

    ActionWindow ranged{};
    for(int i=0;i<18;++i) ranged.observe(PlayerAction::Ranged);
    for(int i=0;i<12;++i) ranged.observe(PlayerAction::Melee);
    if(adapter.choose(ranged)!=CounterTactic::CloseGap) return EXIT_FAILURE;

    ActionWindow retreat{};
    for(int i=0;i<9;++i) retreat.observe(PlayerAction::Retreat);
    for(int i=0;i<15;++i) retreat.observe(PlayerAction::Melee);
    if(adapter.choose(retreat)!=CounterTactic::PressureRetreat) return EXIT_FAILURE;

    ActionWindow bounded{};
    for(int i=0;i<1000;++i) bounded.observe(PlayerAction::Dodge);
    if(bounded.samples>ActionWindow::Capacity) return EXIT_FAILURE;
    if(bounded.count(PlayerAction::Dodge)==0) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
