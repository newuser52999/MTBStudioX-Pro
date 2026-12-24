#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

struct Vec2f {
    float x = 0.0F;
    float y = 0.0F;
};

static float dot(Vec2f a, Vec2f b) noexcept { return a.x * b.x + a.y * b.y; }
static float length_sq(Vec2f v) noexcept { return dot(v, v); }
static Vec2f subtract(Vec2f a, Vec2f b) noexcept { return {a.x - b.x, a.y - b.y}; }

struct PerceptionAgent {
    Vec2f position{};
    Vec2f forward{1.0F, 0.0F};
    float vision_range = 25.0F;
    float vision_cos_half_fov = 0.5F;
    float hearing_range = 18.0F;
};

struct PerceptionTarget {
    std::uint32_t id = 0;
    Vec2f position{};
    bool world_line_of_sight_clear = false; // Supplied by the world/physics occlusion query.
};

struct SoundStimulus {
    std::uint32_t source_id = 0;
    Vec2f position{};
    float loudness = 1.0F;       // [0, 1]
    std::uint32_t emitted_tick = 0;
};

struct PerceptionMemory {
    bool has_visual_contact = false;
    bool has_heard_contact = false;
    bool has_last_known_position = false;
    std::uint32_t target_id = 0;
    Vec2f last_known_position{};
    std::uint32_t last_seen_tick = 0;
    std::uint32_t last_heard_tick = 0;
    std::uint32_t last_contact_tick = 0;
    float confidence = 0.0F;     // [0, 1], deterministic tick-based decay.
};

class EnemyPerception120Hz {
public:
    static constexpr std::uint32_t kHz = 120;
    static constexpr std::uint32_t kMemoryTicks = 120 * 8; // Eight seconds.
    static constexpr float kEpsilon = 1.0e-6F;

    // Inputs must be finite and ranges/cosines valid. Occlusion is deliberately
    // delegated to the engine's collision/visibility system, not guessed here.
    PerceptionMemory update(const PerceptionAgent& agent,
                            const PerceptionTarget& target,
                            const SoundStimulus* sounds,
                            std::size_t sound_count,
                            std::uint32_t tick,
                            PerceptionMemory memory) const noexcept {
        if (!valid_agent(agent) || target.id == 0 || !finite(target.position) ||
            (sound_count != 0 && sounds == nullptr) || sound_count > kMaxSounds) {
            return {};
        }

        memory.has_visual_contact = false;
        memory.has_heard_contact = false;
        memory.confidence = decay(memory, tick);

        const Vec2f to_target = subtract(target.position, agent.position);
        const float target_d2 = length_sq(to_target);
        const float range2 = agent.vision_range * agent.vision_range;
        const float forward_d2 = length_sq(agent.forward);
        const float target_d = std::sqrt(std::max(0.0F, target_d2));
        const float forward_d = std::sqrt(std::max(0.0F, forward_d2));

        bool in_cone = false;
        if (target_d2 <= range2 && target_d > kEpsilon && forward_d > kEpsilon) {
            const float cosine = dot(agent.forward, to_target) / (forward_d * target_d);
            in_cone = cosine >= agent.vision_cos_half_fov;
        }

        if (in_cone && target.world_line_of_sight_clear) {
            memory.has_visual_contact = true;
            memory.has_last_known_position = true;
            memory.target_id = target.id;
            memory.last_known_position = target.position;
            memory.last_seen_tick = tick;
            memory.last_contact_tick = tick;
            memory.confidence = 1.0F;
        }

        // Select the strongest audible event. Deterministic tie-break: lower source ID.
        bool heard = false;
        float best_strength = 0.0F;
        std::uint32_t best_source = 0;
        Vec2f best_position{};
        for (std::size_t i = 0; i < sound_count; ++i) {
            const auto& s = sounds[i];
            if (!finite(s.position) || !std::isfinite(s.loudness) ||
                s.loudness < 0.0F || s.loudness > 1.0F || s.source_id == 0 ||
                s.emitted_tick > tick) {
                continue;
            }
            const float d2 = length_sq(subtract(s.position, agent.position));
            const float max_range = agent.hearing_range * s.loudness;
            if (d2 > max_range * max_range) continue;
            const float distance = std::sqrt(std::max(0.0F, d2));
            const float strength = s.loudness * (1.0F - distance / std::max(kEpsilon, agent.hearing_range));
            if (strength > best_strength ||
                (strength == best_strength && (!heard || s.source_id < best_source))) {
                heard = true;
                best_strength = strength;
                best_source = s.source_id;
                best_position = s.position;
            }
        }

        if (heard) {
            memory.has_heard_contact = true;
            // A visual observation is stronger than a sound estimate.
            if (!memory.has_visual_contact) {
                memory.has_last_known_position = true;
                memory.target_id = best_source;
                memory.last_known_position = best_position;
                memory.last_heard_tick = tick;
                memory.last_contact_tick = tick;
                memory.confidence = std::max(memory.confidence, std::clamp(best_strength, 0.0F, 1.0F));
            } else {
                memory.last_heard_tick = tick;
                memory.last_contact_tick = tick;
            }
        }

        if (memory.has_last_known_position && tick >= memory.last_contact_tick &&
            tick - memory.last_contact_tick > kMemoryTicks) {
            memory.has_last_known_position = false;
            memory.confidence = 0.0F;
        }
        return memory;
    }

private:
    static constexpr std::size_t kMaxSounds = 64;

    static bool finite(Vec2f v) noexcept {
        return std::isfinite(v.x) && std::isfinite(v.y);
    }
    static bool valid_agent(const PerceptionAgent& a) noexcept {
        return finite(a.position) && finite(a.forward) &&
               std::isfinite(a.vision_range) && a.vision_range >= 0.0F &&
               std::isfinite(a.hearing_range) && a.hearing_range >= 0.0F &&
               std::isfinite(a.vision_cos_half_fov) &&
               a.vision_cos_half_fov >= -1.0F && a.vision_cos_half_fov <= 1.0F;
    }
    static float decay(const PerceptionMemory& m, std::uint32_t tick) noexcept {
        if (!m.has_last_known_position || tick < m.last_contact_tick) return 0.0F;
        const std::uint32_t age = tick - m.last_contact_tick;
        if (age >= kMemoryTicks) return 0.0F;
        return std::clamp(m.confidence * (1.0F - static_cast<float>(age) /
                                           static_cast<float>(kMemoryTicks)), 0.0F, 1.0F);
    }
};

int main() {
    EnemyPerception120Hz system{};
    PerceptionAgent guard{{0.0F, 0.0F}, {1.0F, 0.0F}, 20.0F, 0.5F, 15.0F};
    PerceptionTarget player{7, {8.0F, 2.0F}, true};
    PerceptionMemory memory{};

    memory = system.update(guard, player, nullptr, 0, 120, memory);
    if (!memory.has_visual_contact || !memory.has_last_known_position ||
        memory.target_id != 7 || memory.confidence != 1.0F) return EXIT_FAILURE;

    // Occlusion removes current visual contact but preserves a decaying memory.
    player.world_line_of_sight_clear = false;
    memory = system.update(guard, player, nullptr, 0, 180, memory);
    if (memory.has_visual_contact || !memory.has_last_known_position ||
        !(memory.confidence < 1.0F && memory.confidence > 0.0F)) return EXIT_FAILURE;

    const std::array<SoundStimulus, 2> sounds{{
        {9, {0.0F, 6.0F}, 0.9F, 181},
        {8, {0.0F, 5.0F}, 0.9F, 181}
    }};
    memory = system.update(guard, player, sounds.data(), sounds.size(), 181, memory);
    if (!memory.has_heard_contact || memory.target_id != 8 ||
        memory.last_known_position.y != 5.0F) return EXIT_FAILURE;

    // A visible target refreshes memory and takes precedence over sound estimates.
    player.world_line_of_sight_clear = true;
    memory = system.update(guard, player, sounds.data(), sounds.size(), 182, memory);
    if (!memory.has_visual_contact || memory.target_id != 7 ||
        memory.last_known_position.x != 8.0F) return EXIT_FAILURE;

    // Invalid sound count and malformed agent are rejected safely.
    if (system.update(guard, player, nullptr, 65, 183, memory).has_visual_contact) return EXIT_FAILURE;
    guard.vision_cos_half_fov = 2.0F;
    if (system.update(guard, player, nullptr, 0, 184, memory).has_last_known_position) return EXIT_FAILURE;
    return EXIT_SUCCESS;
}
