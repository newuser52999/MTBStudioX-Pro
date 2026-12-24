#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>

enum class SquadRole : std::uint8_t { Leader, Flanker, Suppressor, Support };
enum class SquadOrder : std::uint8_t { Hold, Advance, FlankLeft, FlankRight, Suppress, TakeCover, Regroup };
static constexpr std::size_t kMaxSquadMembers = 9;

struct SquadMember {
    std::uint8_t slot = 0;
    SquadRole role = SquadRole::Support;
    bool alive = true;
    bool has_cover = false;
    bool line_of_fire_clear = true;
    std::uint16_t health_permille = 1000;
    std::uint16_t distance_to_target_cm = 0;
    std::uint16_t suppression_permille = 0;
};

struct SquadContext {
    std::uint32_t tick = 0;
    std::uint32_t target_id = 0;
    std::uint8_t member_count = 0;
    std::uint8_t leader_slot = 0;
    bool target_visible = false;
    bool objective_under_threat = false;
    std::array<SquadMember, kMaxSquadMembers> members{};
};

struct SquadOrderSet {
    std::uint32_t tick = 0;
    std::uint32_t target_id = 0;
    std::array<SquadOrder, kMaxSquadMembers> orders{};
    std::uint8_t issued_count = 0;
    bool valid = false;
};

// Deterministic, bounded squad-order allocator. It issues tactical intent only;
// navigation, weapon firing, friendly-fire ray tests and animation remain downstream systems.
class SquadTactics {
public:
    SquadOrderSet update(const SquadContext& c) const {
        SquadOrderSet out{};
        out.tick = c.tick;
        out.target_id = c.target_id;
        if (c.member_count == 0 || c.member_count > kMaxSquadMembers ||
            c.leader_slot >= c.member_count || c.target_id == 0) return out;

        std::uint8_t alive_count = 0;
        bool leader_alive = false;
        for (std::uint8_t i = 0; i < c.member_count; ++i) {
            const auto& m = c.members[i];
            if (m.slot != i || m.suppression_permille > 1000 ||
                m.health_permille > 1000) return out;
            if (m.alive) {
                ++alive_count;
                if (i == c.leader_slot) leader_alive = true;
            }
        }
        if (!leader_alive || alive_count == 0) return out;

        std::uint8_t flank_index = 0;
        for (std::uint8_t i = 0; i < c.member_count; ++i) {
            const auto& m = c.members[i];
            if (!m.alive) continue;

            SquadOrder order = SquadOrder::Hold;
            if (m.health_permille < 250 || m.suppression_permille >= 800) {
                order = m.has_cover ? SquadOrder::TakeCover : SquadOrder::Regroup;
            } else if (!c.target_visible) {
                order = c.objective_under_threat ? SquadOrder::Regroup : SquadOrder::Hold;
            } else if (i == c.leader_slot) {
                order = SquadOrder::Advance;
            } else if (m.role == SquadRole::Suppressor) {
                order = (m.line_of_fire_clear && m.distance_to_target_cm > 0)
                    ? SquadOrder::Suppress
                    : (m.has_cover ? SquadOrder::TakeCover : SquadOrder::Hold);
            } else if (m.role == SquadRole::Flanker) {
                order = (flank_index++ % 2 == 0)
                    ? SquadOrder::FlankLeft : SquadOrder::FlankRight;
            } else if (m.role == SquadRole::Support) {
                order = m.has_cover ? SquadOrder::TakeCover : SquadOrder::Regroup;
            }
            out.orders[i] = order;
            ++out.issued_count;
        }
        out.valid = true;
        return out;
    }
};

int main() {
    SquadTactics tactics{};
    SquadContext c{};
    c.tick = 120;
    c.target_id = 42;
    c.member_count = 5;
    c.leader_slot = 0;
    c.target_visible = true;

    c.members[0] = SquadMember{0, SquadRole::Leader, true, false, true, 1000, 900, 0};
    c.members[1] = SquadMember{1, SquadRole::Flanker, true, false, true, 900, 1200, 0};
    c.members[2] = SquadMember{2, SquadRole::Flanker, true, false, true, 900, 1300, 0};
    c.members[3] = SquadMember{3, SquadRole::Suppressor, true, true, true, 850, 1800, 100};
    c.members[4] = SquadMember{4, SquadRole::Support, true, true, true, 900, 700, 0};

    const auto orders = tactics.update(c);
    if (!orders.valid || orders.issued_count != 5 || orders.target_id != 42) return EXIT_FAILURE;
    if (orders.orders[0] != SquadOrder::Advance) return EXIT_FAILURE;
    if (orders.orders[1] != SquadOrder::FlankLeft ||
        orders.orders[2] != SquadOrder::FlankRight) return EXIT_FAILURE;
    if (orders.orders[3] != SquadOrder::Suppress ||
        orders.orders[4] != SquadOrder::TakeCover) return EXIT_FAILURE;

    c.members[3].line_of_fire_clear = false;
    const auto no_shot = tactics.update(c);
    if (no_shot.orders[3] != SquadOrder::TakeCover) return EXIT_FAILURE;

    c.members[2].alive = false;
    const auto reduced = tactics.update(c);
    if (!reduced.valid || reduced.issued_count != 4) return EXIT_FAILURE;

    c.leader_slot = 4;
    c.members[4].alive = false;
    if (tactics.update(c).valid) return EXIT_FAILURE;

    c.member_count = static_cast<std::uint8_t>(kMaxSquadMembers + 1);
    if (tactics.update(c).valid) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
