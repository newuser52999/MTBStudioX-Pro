#include <array>
#include <cstdint>
#include <cstdlib>

enum class AiState : std::uint8_t { Patrol, Investigate, Hunt, Recover };
enum class Event : std::uint8_t { None, HeardNoise, SawPlayer, LostPlayer, Stunned, Recovered };

struct EnemyAi {
    AiState state = AiState::Patrol;
    std::uint16_t state_ticks = 0;
    std::uint16_t investigate_timeout = 240;
    std::uint16_t recover_duration = 60;

    void step(Event event) {
        ++state_ticks;
        switch (state) {
        case AiState::Patrol:
            if (event == Event::SawPlayer) transition(AiState::Hunt);
            else if (event == Event::HeardNoise) transition(AiState::Investigate);
            else if (event == Event::Stunned) transition(AiState::Recover);
            break;
        case AiState::Investigate:
            if (event == Event::SawPlayer) transition(AiState::Hunt);
            else if (event == Event::Stunned) transition(AiState::Recover);
            else if (event == Event::LostPlayer || state_ticks >= investigate_timeout)
                transition(AiState::Patrol);
            break;
        case AiState::Hunt:
            if (event == Event::Stunned) transition(AiState::Recover);
            else if (event == Event::LostPlayer) transition(AiState::Investigate);
            break;
        case AiState::Recover:
            if (event == Event::SawPlayer) transition(AiState::Hunt);
            else if (event == Event::Recovered || state_ticks >= recover_duration)
                transition(AiState::Patrol);
            break;
        }
    }

private:
    void transition(AiState next) {
        state = next;
        state_ticks = 0;
    }
};

// Bounded deterministic behaviour-tree selector.
// Nodes are authored in priority order; first satisfied condition wins.
enum class Action : std::uint8_t { None, Attack, InvestigateNoise, Patrol };
struct Inputs { bool can_attack; bool sees_player; bool heard_noise; };

static Action select_action(const Inputs& in, std::uint32_t budget) {
    constexpr std::array<Action, 3> actions{Action::Attack, Action::InvestigateNoise, Action::Patrol};
    for (std::uint32_t i = 0; i < budget && i < actions.size(); ++i) {
        switch (actions[i]) {
        case Action::Attack: if (in.can_attack && in.sees_player) return Action::Attack; break;
        case Action::InvestigateNoise: if (in.heard_noise && !in.sees_player) return Action::InvestigateNoise; break;
        case Action::Patrol: return Action::Patrol;
        default: break;
        }
    }
    return Action::None;
}

int main() {
    EnemyAi ai{};
    ai.step(Event::HeardNoise);
    if (ai.state != AiState::Investigate || ai.state_ticks != 0) return EXIT_FAILURE;
    ai.step(Event::SawPlayer);
    if (ai.state != AiState::Hunt) return EXIT_FAILURE;
    ai.step(Event::LostPlayer);
    if (ai.state != AiState::Investigate) return EXIT_FAILURE;
    ai.step(Event::Stunned);
    if (ai.state != AiState::Recover) return EXIT_FAILURE;
    for (int i = 0; i < 60; ++i) ai.step(Event::None);
    if (ai.state != AiState::Patrol) return EXIT_FAILURE;

    if (select_action({true, true, true}, 3) != Action::Attack) return EXIT_FAILURE;
    if (select_action({false, false, true}, 3) != Action::InvestigateNoise) return EXIT_FAILURE;
    if (select_action({false, false, false}, 3) != Action::Patrol) return EXIT_FAILURE;
    if (select_action({true, true, true}, 0) != Action::None) return EXIT_FAILURE;
    if (select_action({false, false, true}, 1) != Action::None) return EXIT_FAILURE;
}
