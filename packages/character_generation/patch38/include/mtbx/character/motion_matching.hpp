#pragma once
// Motion matching: pick the animation frame whose pose and future path best fit
// what the player is asking for, then blend into it by inertialization.
// Original code, standard library only. Feature layout, in character space:
//   [0,6)   future root positions, 3 samples of (x,z)
//   [6,12)  future facing directions, 3 samples of (x,z)
//   [12,18) left and right foot positions
//   [18,24) left and right foot velocities
//   [24,27) hip velocity
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtbx::character {

inline constexpr std::size_t motion_feature_count = 27;
inline constexpr std::size_t motion_group_count = 5;
using MotionFeatures = std::array<float, motion_feature_count>;

struct MotionSample {
    MotionFeatures features{};
    std::uint32_t clip{0};  // frames of one clip must be contiguous
};

struct MotionDatabaseSettings {
    // Weights for the five groups listed above, in order.
    std::array<float, motion_group_count> weights{1.0F, 1.5F, 0.75F, 1.0F, 1.0F};
    // The last frames of each clip are never chosen: there is nothing to play on into.
    std::size_t tail_frames{20};
    std::size_t max_frames{2'000'000};
};

struct MotionSearchResult {
    bool found{false};
    std::size_t frame{0};
    float cost{0.0F};
    std::size_t frames_examined{0};
};

struct MotionSearchOptions {
    std::size_t current_frame{static_cast<std::size_t>(-1)};
    // A new frame must beat carrying on by more than this.
    float continuation_bias{0.05F};
    // Skip near neighbours of the current frame, which would only cause jitter.
    std::size_t ignore_radius{10};
};

class MotionDatabase {
public:
    // Replaces the contents. On failure the database is left unchanged.
    bool build(const std::vector<MotionSample>& samples, const MotionDatabaseSettings& settings,
               std::string& error);

    [[nodiscard]] std::size_t size() const noexcept { return clips_.size(); }
    [[nodiscard]] bool clip_ends_at(std::size_t frame) const noexcept;
    [[nodiscard]] bool selectable(std::size_t frame) const noexcept;

    // Exact nearest neighbour. Bounding boxes skip blocks that cannot win.
    [[nodiscard]] MotionSearchResult search(const MotionFeatures& query,
                                            const MotionSearchOptions& options = {}) const;

private:
    static constexpr std::size_t small_block = 16;
    static constexpr std::size_t large_block = 64;
    struct Box { MotionFeatures low{}, high{}; };

    [[nodiscard]] MotionFeatures normalise(const MotionFeatures& raw) const noexcept;
    [[nodiscard]] std::vector<Box> make_boxes(std::size_t block) const;

    std::vector<MotionFeatures> data_;
    std::vector<std::uint32_t> clips_;
    std::vector<std::uint8_t> usable_;
    std::vector<Box> small_boxes_, large_boxes_;
    MotionFeatures mean_{}, scale_{};
};

// Offset left over after a transition, decayed by a critically damped spring.
struct Inertialization {
    float offset{0.0F};
    float velocity{0.0F};

    void transition(float old_value, float old_velocity, float new_value, float new_velocity) noexcept;
    // halflife is in seconds. Returns the offset to add to the new animation.
    float update(float dt, float halflife) noexcept;
};

struct MotionMatchStep {
    bool valid{false};
    bool switched{false};
    std::size_t frame{0};
};

// Plays the database forward and searches again at a fixed interval.
class MotionMatcher {
public:
    explicit MotionMatcher(const MotionDatabase& database, float frame_rate = 60.0F,
                           float search_interval = 0.1F) noexcept;
    MotionMatchStep update(float dt, const MotionFeatures& query);
    void reset() noexcept;

private:
    const MotionDatabase* database_;
    float frame_rate_, search_interval_;
    float frame_time_{0.0F}, since_search_{0.0F};
    std::size_t frame_{static_cast<std::size_t>(-1)};
};

}  // namespace mtbx::character
