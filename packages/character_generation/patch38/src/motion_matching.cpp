#include "mtbx/character/motion_matching.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace mtbx::character {
namespace {

constexpr std::size_t none = static_cast<std::size_t>(-1);
constexpr std::array<std::size_t, motion_group_count + 1> group_start{0, 6, 12, 18, 24, 27};

bool finite(const MotionFeatures& f) noexcept {
    return std::all_of(f.begin(), f.end(), [](float v) { return std::isfinite(v); });
}

float distance(const MotionFeatures& a, const MotionFeatures& b) noexcept {
    float sum = 0.0F;
    for (std::size_t i = 0; i < motion_feature_count; ++i) {
        const float d = a[i] - b[i];
        sum += d * d;
    }
    return sum;
}

}  // namespace

bool MotionDatabase::build(const std::vector<MotionSample>& samples,
                           const MotionDatabaseSettings& settings, std::string& error) {
    if (samples.empty() || samples.size() > settings.max_frames) {
        error = "frame count is zero or above the limit";
        return false;
    }
    for (const float w : settings.weights) {
        if (!std::isfinite(w) || w < 0.0F) {
            error = "weights must be finite and not negative";
            return false;
        }
    }
    std::vector<std::uint32_t> seen;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        if (!finite(samples[i].features)) {
            error = "frame " + std::to_string(i) + " has a non-finite feature";
            return false;
        }
        if (i == 0 || samples[i].clip != samples[i - 1].clip) seen.push_back(samples[i].clip);
    }
    std::sort(seen.begin(), seen.end());
    if (std::adjacent_find(seen.begin(), seen.end()) != seen.end()) {
        error = "frames of a clip are not contiguous";
        return false;
    }

    MotionDatabase next;
    const auto count = static_cast<double>(samples.size());
    for (std::size_t i = 0; i < motion_feature_count; ++i) {
        double sum = 0.0;
        for (const auto& s : samples) sum += static_cast<double>(s.features[i]);
        next.mean_[i] = static_cast<float>(sum / count);
    }
    // One deviation per group keeps the axes of a vector in proportion.
    for (std::size_t g = 0; g < motion_group_count; ++g) {
        double variance = 0.0;
        for (const auto& s : samples) {
            for (std::size_t i = group_start[g]; i < group_start[g + 1]; ++i) {
                const double d = static_cast<double>(s.features[i]) - static_cast<double>(next.mean_[i]);
                variance += d * d;
            }
        }
        const auto width = static_cast<double>(group_start[g + 1] - group_start[g]);
        const double deviation = std::sqrt(variance / (count * width));
        const double scale = deviation > 1e-6 ? static_cast<double>(settings.weights[g]) / deviation : 0.0;
        for (std::size_t i = group_start[g]; i < group_start[g + 1]; ++i)
            next.scale_[i] = static_cast<float>(scale);
    }

    next.data_.reserve(samples.size());
    next.clips_.reserve(samples.size());
    for (const auto& s : samples) {
        next.data_.push_back(next.normalise(s.features));
        next.clips_.push_back(s.clip);
    }
    next.usable_.assign(samples.size(), 0);
    std::size_t remaining = 0;
    for (std::size_t i = samples.size(); i-- > 0;) {
        remaining = (i + 1 == samples.size() || next.clips_[i] != next.clips_[i + 1]) ? 0 : remaining + 1;
        next.usable_[i] = remaining >= settings.tail_frames ? 1 : 0;
    }
    if (std::find(next.usable_.begin(), next.usable_.end(), std::uint8_t{1}) == next.usable_.end()) {
        error = "every clip is shorter than the tail that is excluded";
        return false;
    }
    next.small_boxes_ = next.make_boxes(small_block);
    next.large_boxes_ = next.make_boxes(large_block);
    *this = std::move(next);
    error.clear();
    return true;
}

MotionFeatures MotionDatabase::normalise(const MotionFeatures& raw) const noexcept {
    MotionFeatures out{};
    for (std::size_t i = 0; i < motion_feature_count; ++i) out[i] = (raw[i] - mean_[i]) * scale_[i];
    return out;
}

std::vector<MotionDatabase::Box> MotionDatabase::make_boxes(std::size_t block) const {
    std::vector<Box> boxes((data_.size() + block - 1) / block);
    for (std::size_t b = 0; b < boxes.size(); ++b) {
        boxes[b] = {data_[b * block], data_[b * block]};
        for (std::size_t f = b * block + 1; f < std::min(data_.size(), (b + 1) * block); ++f) {
            for (std::size_t i = 0; i < motion_feature_count; ++i) {
                boxes[b].low[i] = std::min(boxes[b].low[i], data_[f][i]);
                boxes[b].high[i] = std::max(boxes[b].high[i], data_[f][i]);
            }
        }
    }
    return boxes;
}

bool MotionDatabase::clip_ends_at(std::size_t frame) const noexcept {
    return frame + 1 >= clips_.size() || clips_[frame + 1] != clips_[frame];
}

bool MotionDatabase::selectable(std::size_t frame) const noexcept {
    return frame < usable_.size() && usable_[frame] != 0;
}

MotionSearchResult MotionDatabase::search(const MotionFeatures& query,
                                          const MotionSearchOptions& options) const {
    MotionSearchResult result;
    if (data_.empty() || !finite(query)) return result;
    const MotionFeatures q = normalise(query);
    const std::size_t current = options.current_frame < data_.size() ? options.current_frame : none;
    float best = std::numeric_limits<float>::max();
    if (current != none && selectable(current)) {
        result.found = true;
        result.frame = current;
        result.cost = distance(q, data_[current]);
        best = std::max(0.0F, result.cost - std::max(0.0F, options.continuation_bias));
    }
    const auto bound = [&q](const Box& box) {
        float sum = 0.0F;
        for (std::size_t i = 0; i < motion_feature_count; ++i) {
            const float d = q[i] - std::clamp(q[i], box.low[i], box.high[i]);
            sum += d * d;
        }
        return sum;
    };
    for (std::size_t f = 0; f < data_.size();) {
        if (f % large_block == 0 && bound(large_boxes_[f / large_block]) >= best) {
            f += large_block;
            continue;
        }
        if (f % small_block == 0 && bound(small_boxes_[f / small_block]) >= best) {
            f += small_block;
            continue;
        }
        const bool near_current =
            current != none && clips_[f] == clips_[current] &&
            (f > current ? f - current : current - f) <= options.ignore_radius;
        if (usable_[f] != 0 && !near_current) {
            ++result.frames_examined;
            const float cost = distance(q, data_[f]);
            if (cost < best) {
                best = cost;
                result = {true, f, cost, result.frames_examined};
            }
        }
        ++f;
    }
    return result;
}

namespace {
// Commit the pair together. Narrow only after checking both components.
void store_blend(Inertialization& blend, double x, double v) noexcept {
    constexpr double limit = (std::numeric_limits<float>::max)();
    if (std::abs(x) <= limit && std::abs(v) <= limit) {
        blend.offset = static_cast<float>(x);
        blend.velocity = static_cast<float>(v);
    }
}
}  // namespace

void Inertialization::transition(float old_value, float old_velocity, float new_value,
                                 float new_velocity) noexcept {
    store_blend(*this, offset + (static_cast<double>(old_value) - new_value),
                velocity + (static_cast<double>(old_velocity) - new_velocity));
}

float Inertialization::update(float dt, float halflife) noexcept {
    if (!std::isfinite(dt) || !std::isfinite(halflife) || dt <= 0.0F || halflife <= 0.0F) {
        return offset;
    }
    // With a short half-life the decay can be zero while j*damping
    // exceeds float range. Keep the polynomial finite until after decay.
    const double damping = 2.0 * 0.6931471805599453 / halflife;
    const double j = velocity + offset * damping;
    const double decay = std::exp(-damping * dt);
    store_blend(*this, decay * (offset + j * dt),
                decay * (velocity - j * damping * dt));
    return offset;
}

MotionMatcher::MotionMatcher(const MotionDatabase& database, float frame_rate,
                             float search_interval) noexcept
    : database_(&database),
      frame_rate_(frame_rate > 0.0F ? frame_rate : 60.0F),
      search_interval_(search_interval > 0.0F ? search_interval : 0.1F) {}

void MotionMatcher::reset() noexcept {
    frame_ = none;
    frame_time_ = since_search_ = 0.0F;
}

MotionMatchStep MotionMatcher::update(float dt, const MotionFeatures& query) {
    if (frame_ >= database_->size()) frame_ = none;
    const float step = std::isfinite(dt) && dt > 0.0F ? std::min(dt, 0.25F) : 0.0F;
    bool forced = frame_ == none;
    if (!forced) {
        frame_time_ += step * frame_rate_;
        since_search_ += step;
        while (frame_time_ >= 1.0F) {
            frame_time_ -= 1.0F;
            if (database_->clip_ends_at(frame_)) {
                forced = true;
                frame_time_ = 0.0F;
                break;
            }
            ++frame_;
        }
    }
    bool switched = false;
    if (forced || since_search_ >= search_interval_) {
        MotionSearchOptions options;
        if (!forced) options.current_frame = frame_;
        const auto found = database_->search(query, options);
        if (found.found) {
            switched = found.frame != frame_;
            frame_ = found.frame;
            since_search_ = 0.0F;
        }
    }
    if (frame_ == none) return {};
    return {true, switched, frame_};
}

}  // namespace mtbx::character
