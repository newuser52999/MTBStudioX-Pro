#include "mtbx/character/motion_matching.hpp"

#include <cmath>
#include <cstdio>
#include <limits>
#include <random>

using namespace mtbx::character;

static int failures = 0;
#define CHECK(c) \
    do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main() {
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> noise(-0.05F, 0.05F);
    std::vector<MotionSample> samples;
    for (std::uint32_t clip = 0; clip < 20; ++clip) {
        for (int f = 0; f < 500; ++f) {
            MotionSample s;
            s.clip = clip;
            for (std::size_t i = 0; i < motion_feature_count; ++i)
                s.features[i] = std::sin(0.02F * static_cast<float>(f) + static_cast<float>(i) +
                                         static_cast<float>(clip)) + noise(rng);
            samples.push_back(s);
        }
    }
    MotionDatabase db;
    std::string error;
    CHECK(db.build(samples, {}, error));
    CHECK(db.size() == 10000 && db.selectable(0) && !db.selectable(499) && db.selectable(500));
    CHECK(db.clip_ends_at(499) && !db.clip_ends_at(498));

    // No sampled frame may beat what the pruned search chose.
    std::uniform_int_distribution<std::size_t> pick(0, samples.size() - 1);
    double examined = 0.0;
    for (int n = 0; n < 200; ++n) {
        MotionFeatures q = samples[pick(rng)].features;
        for (auto& v : q) v += noise(rng);
        const auto fast = db.search(q);
        CHECK(fast.found && db.selectable(fast.frame));
        examined += static_cast<double>(fast.frames_examined);
        // Normalised cost of every selectable frame, read through the current-frame path.
        MotionSearchOptions only;
        only.ignore_radius = samples.size();
        only.continuation_bias = std::numeric_limits<float>::max();
        only.current_frame = fast.frame;
        const float best = db.search(q, only).cost;
        for (std::size_t f = 0; n % 10 == 0 && f < samples.size(); ++f) {
            if (!db.selectable(f)) continue;
            only.current_frame = f;
            CHECK(db.search(q, only).cost >= best);
        }
    }
    CHECK(examined / 200.0 < 5000.0);

    // An exact query finds its own frame.
    CHECK(db.search(samples[1234].features).frame == 1234);

    // Carrying on wins when the bias is large.
    MotionSearchOptions stay;
    stay.current_frame = 100;
    stay.continuation_bias = 1.0e9F;
    CHECK(db.search(samples[5000].features, stay).frame == 100);

    MotionMatcher matcher(db);
    auto step = matcher.update(1.0F / 60.0F, samples[40].features);
    CHECK(step.valid && step.switched && step.frame == 40);
    step = matcher.update(1.0F / 60.0F + 1.0e-5F, samples[40].features);
    CHECK(step.valid && !step.switched && step.frame == 41);
    matcher.reset();
    CHECK(matcher.update(0.0F, samples[470].features).frame == 470);
    bool left_tail = true;
    for (int i = 0; i < 600; ++i) {
        step = matcher.update(1.0F / 60.0F, samples[470].features);
        left_tail = left_tail && step.valid && step.frame < db.size();
    }
    CHECK(left_tail);

    // Inertialization is frame-rate independent and settles.
    Inertialization a, b;
    a.transition(1.0F, 0.0F, 0.0F, 0.0F);
    b.transition(1.0F, 0.0F, 0.0F, 0.0F);
    a.update(0.2F, 0.1F);
    for (int i = 0; i < 20; ++i) b.update(0.01F, 0.1F);
    CHECK(std::abs(a.offset - b.offset) < 1.0e-5F && a.offset > 0.0F && a.offset < 1.0F);
    for (int i = 0; i < 300; ++i) a.update(1.0F / 60.0F, 0.1F);
    CHECK(std::abs(a.offset) < 1.0e-4F);

    // A very short blend must settle in one 120 Hz tick. The velocity
    // intermediate used to overflow before multiplication by the decay.
    constexpr float tick = 1.0F / 120.0F;
    Inertialization fast;
    fast.transition(1.0F, 0.0F, 0.0F, 0.0F);
    CHECK(fast.update(tick, 1.0e-21F) == 0.0F && fast.velocity == 0.0F);
    fast.transition(1.0F, 0.0F, 0.0F, 0.0F);
    const float resumed = fast.update(tick, 0.1F);
    CHECK(resumed > 0.0F && resumed < 1.0F && std::isfinite(fast.velocity));

    // Reject the entire transition if either component cannot be stored.
    const float limit = (std::numeric_limits<float>::max)();
    const float inf = std::numeric_limits<float>::infinity();
    Inertialization stable{2.0F, -1.0F};
    stable.transition(3.0F, limit, 0.0F, -limit);
    CHECK(stable.offset == 2.0F && stable.velocity == -1.0F);
    stable.transition(inf, 2.0F, 0.0F, 0.0F);
    CHECK(stable.offset == 2.0F && stable.velocity == -1.0F);
    CHECK(stable.update(tick, inf) == 2.0F && stable.velocity == -1.0F);
    CHECK(stable.update(inf, 0.1F) == 2.0F && stable.velocity == -1.0F);
    Inertialization wide{limit, limit};
    CHECK(wide.update(1.0F, 0.1F) < limit && std::isfinite(wide.velocity));
    Inertialization unrepresentable{limit, 0.0F};
    CHECK(unrepresentable.update(tick, 0.01F) == limit && unrepresentable.velocity == 0.0F);

    // Bad input is refused and the database kept.
    CHECK(!db.build({}, {}, error) && db.size() == 10000);
    auto bad = samples;
    bad[3].features[2] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!db.build(bad, {}, error) && db.size() == 10000);
    bad = samples;
    bad[700].clip = 0;
    CHECK(!db.build(bad, {}, error));
    CHECK(!db.build({samples.begin(), samples.begin() + 10}, {}, error));
    MotionFeatures nan_query{};
    nan_query[0] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!db.search(nan_query).found);

    if (failures == 0) std::printf("motion matching: all checks passed\n");
    return failures == 0 ? 0 : 1;
}
