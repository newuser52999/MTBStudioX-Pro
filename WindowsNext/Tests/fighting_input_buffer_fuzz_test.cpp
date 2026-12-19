// Fuzz test for the fighting command buffer (InputBuffer::matches).
//
// 1. Random commands against random histories, compared with a brute-force
//    oracle that lists every way the steps can be fitted into the history:
//    the buffer must match exactly when some fitting exists, report a fitting
//    that exists, and prefer the newest last step.
// 2. Clean executions: each step held a legal time, at most max_gap empty
//    frames between steps, everything inside max_age, after random noise.
//    These must always match, with the expected first and last step frames.
// 3. CommandDispatch fed random pads: a held button never fires twice and a
//    fired action needs a newer sequence to fire again.
#include "../Source/Core/fighting_command_dispatch.hpp"
#include "../Source/Core/fighting_input_buffer.hpp"
#include <cstdio>
#include <random>
#include <set>
#include <utility>
#include <vector>

using namespace mtb::fighting;

namespace {

int failures = 0;
#define CHECK(cond, ...)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            if (++failures <= 10) {                                            \
                std::printf("FAIL line %d: %s | ", __LINE__, #cond);           \
                std::printf(__VA_ARGS__);                                      \
                std::printf("\n");                                             \
            }                                                                  \
        }                                                                      \
    } while (0)

struct Sample { std::uint64_t frame; std::uint64_t buttons; };

bool accepts(const InputStep& s, std::uint64_t b)
{
    if ((b & s.required) != s.required) return false;
    if (b & s.forbidden) return false;
    if (s.exact && (b & ~s.required)) return false;
    return true;
}

// One way to match a step: history samples [first, last], all accepted, frame
// numbers consecutive, and `first` is where the run of accepted consecutive
// frames really begins (holding longer counts as one longer hold).
struct Piece { std::size_t first, last; };

// Every (last-step start frame, first-step start frame) pair of a valid fitting.
std::set<std::pair<std::uint64_t, std::uint64_t>>
oracle(const InputCommand& c, const std::vector<Sample>& h)
{
    std::set<std::pair<std::uint64_t, std::uint64_t>> out;
    if (!valid_command(c) || h.empty()) return out;
    const auto latest = h.back().frame;
    std::vector<std::vector<Piece>> pieces(c.steps.size());
    for (std::size_t k = 0; k < c.steps.size(); ++k) {
        const auto& st = c.steps[k];
        for (std::size_t e = 0; e < h.size(); ++e) {
            if (!accepts(st, h[e].buttons)) continue;
            std::size_t f = e;
            while (f > 0 && accepts(st, h[f - 1].buttons) && h[f].frame == h[f - 1].frame + 1) --f;
            const auto hold = h[e].frame - h[f].frame + 1;
            if (hold < st.min_hold) continue;
            if (st.max_hold && hold > st.max_hold) continue;
            if (latest - h[f].frame > c.max_age) continue;
            pieces[k].push_back({f, e});
        }
    }
    // reach[k][i]: set of first-step start frames for fittings of steps 0..k
    // ending with pieces[k][i].
    std::vector<std::vector<std::set<std::uint64_t>>> reach(c.steps.size());
    for (std::size_t k = 0; k < c.steps.size(); ++k) {
        reach[k].resize(pieces[k].size());
        for (std::size_t i = 0; i < pieces[k].size(); ++i) {
            const auto& p = pieces[k][i];
            if (k == 0) { reach[k][i].insert(h[p.first].frame); continue; }
            for (std::size_t j = 0; j < pieces[k - 1].size(); ++j) {
                const auto& q = pieces[k - 1][j];
                if (h[q.last].frame >= h[p.first].frame) continue;
                const auto empty = h[p.first].frame - h[q.last].frame - 1;
                if (empty > c.max_gap) continue;
                reach[k][i].insert(reach[k - 1][j].begin(), reach[k - 1][j].end());
            }
        }
    }
    const auto n = c.steps.size() - 1;
    for (std::size_t i = 0; i < pieces[n].size(); ++i)
        for (auto f : reach[n][i]) out.insert({h[pieces[n][i].first].frame, f});
    return out;
}

std::uint64_t random_mask(std::mt19937_64& rng, int bits)
{
    std::uint64_t m = 0;
    while (!m) m = rng() & ((1ull << bits) - 1);
    return m;
}

InputCommand random_command(std::mt19937_64& rng, int bits)
{
    InputCommand c;
    const auto steps = 1 + rng() % 5;
    for (std::size_t i = 0; i < steps; ++i) {
        InputStep s;
        // Mostly one or two buttons, like a direction or direction + attack.
        s.required = 1ull << (rng() % bits);
        if (rng() % 3 == 0) s.required |= 1ull << (rng() % bits);
        if (rng() % 3 == 0) s.forbidden = random_mask(rng, bits) & ~s.required;
        s.exact = rng() % 2;
        s.min_hold = 1 + rng() % 3;
        s.max_hold = rng() % 2 ? 0 : s.min_hold + rng() % 4;
        c.steps.push_back(s);
    }
    c.max_age = 1 + rng() % 40;
    c.max_gap = 1 + rng() % 8;
    return c;
}

std::uint64_t random_buttons(std::mt19937_64& rng, const InputCommand& c, int bits)
{
    switch (rng() % 4) {
    case 0: return 0;
    case 1: return rng() & ((1ull << bits) - 1);
    default: {
        // Bias towards inputs the command cares about.
        const auto& s = c.steps[rng() % c.steps.size()];
        auto b = s.required;
        if (rng() % 4 == 0) b |= 1ull << (rng() % bits);
        return b;
    }
    }
}

void oracle_fuzz(std::mt19937_64& rng, int& matched)
{
    const int bits = 4;
    for (int run = 0; run < 20000; ++run) {
        const auto c = random_command(rng, bits);
        const std::size_t cap = 1 + rng() % 40;
        InputBuffer buf(cap);
        std::vector<Sample> kept;
        std::uint64_t frame = rng() % 3 == 0 ? (~0ull - 200) : rng() % 1000; // also near the top of uint64
        const int len = 1 + rng() % 40;
        bool repeat_last = rng() % 3 == 0;
        for (int i = 0; i < len; ++i) {
            frame += rng() % 5 == 0 ? 1 + rng() % 4 : 1;
            auto b = random_buttons(rng, c, bits);
            if (repeat_last && i + 1 == len) b = c.steps.back().required; // a late re-press
            CHECK(buf.push(frame, b), "push");
            CHECK(!buf.push(frame, b), "same frame twice");
            kept.push_back({frame, b});
            if (kept.size() > cap) kept.erase(kept.begin());
            CHECK(buf.size() == kept.size(), "size %zu vs %zu", buf.size(), kept.size());

            const auto want = oracle(c, kept);
            std::uint64_t last = 7, first = 7;
            const bool got = buf.matches(c, &last, &first);
            CHECK(got == !want.empty(), "run %d sample %d got %d oracle %zu", run, i, got, want.size());
            if (got && !want.empty()) {
                ++matched;
                CHECK(want.count({last, first}) == 1, "run %d reported a fitting that does not exist", run);
                CHECK(last == want.rbegin()->first, "run %d newest last step not preferred", run);
                std::uint64_t l2 = 0, f2 = 0;
                CHECK(buf.matches(c, &l2, &f2) && l2 == last && f2 == first, "not repeatable");
                CHECK(buf.matches(c), "null outputs");
            }
            if (!got) CHECK(last == 7 && first == 7, "outputs written on a miss");
        }
    }
}

void clean_execution(std::mt19937_64& rng, int& done)
{
    const int bits = 5;
    for (int run = 0; run < 20000; ++run) {
        auto c = random_command(rng, bits);
        // Plan the execution: holds and gaps, then make max_age fit it.
        std::vector<std::uint32_t> hold(c.steps.size()), gap(c.steps.size());
        std::uint64_t span = 0;
        for (std::size_t k = 0; k < c.steps.size(); ++k) {
            const auto& s = c.steps[k];
            const auto top = s.max_hold ? s.max_hold : s.min_hold + 5;
            hold[k] = s.min_hold + rng() % (top - s.min_hold + 1);
            // At least one frame between steps keeps neighbouring holds apart
            // (a step may accept the next step's buttons); up to max_gap.
            gap[k] = k ? 1 + rng() % c.max_gap : 0;
            span += hold[k] + gap[k];
        }
        const std::uint32_t trailing = rng() % 4;
        if (span - 1 + trailing > c.max_age) c.max_age = static_cast<std::uint32_t>(span - 1 + trailing + rng() % 3);

        InputBuffer buf(200);
        std::uint64_t frame = 1000;
        for (int i = 0, noise = rng() % 30; i < noise; ++i) buf.push(++frame, rng() & ((1ull << bits) - 1));
        frame += c.max_age + 2; // noise is out of reach
        std::uint64_t first_start = 0, last_start = 0;
        for (std::size_t k = 0; k < c.steps.size(); ++k) {
            // Empty frames: either no sample at all or neutral input.
            for (std::uint32_t g = 0; g < gap[k]; ++g) {
                ++frame;
                if (rng() % 2) buf.push(frame, 0);
            }
            const auto& s = c.steps[k];
            auto b = s.required;
            if (!s.exact) {
                const auto extra = (rng() & ((1ull << bits) - 1)) & ~s.forbidden;
                if (rng() % 3 == 0) b |= extra;
            }
            for (std::uint32_t f = 0; f < hold[k]; ++f) {
                ++frame;
                if (f == 0) (k == 0 ? first_start : last_start) = frame;
                if (f == 0 && k == 0 && c.steps.size() == 1) last_start = frame;
                CHECK(buf.push(frame, b), "push");
            }
        }
        for (std::uint32_t t = 0; t < trailing; ++t) buf.push(++frame, 0);
        std::uint64_t l = 0, f = 0;
        const bool ok = buf.matches(c, &l, &f);
        CHECK(ok, "run %d clean execution missed (steps %zu, max_gap %u, max_age %u)", run,
              c.steps.size(), c.max_gap, c.max_age);
        if (ok) {
            ++done;
            CHECK(l == last_start, "run %d last start %llu want %llu", run,
                  (unsigned long long)l, (unsigned long long)last_start);
            CHECK(f == first_start, "run %d first start %llu want %llu", run,
                  (unsigned long long)f, (unsigned long long)first_start);
        }
        // One frame too old: once the first step has aged out it must not match
        // through the clean frames (later noise is neutral).
        while (frame - first_start < c.max_age + 1ull) buf.push(++frame, 0);
        std::uint64_t l2 = 0, f2 = 0;
        if (buf.matches(c, &l2, &f2)) CHECK(f2 > first_start, "run %d aged command still matched", run);
    }
}

void the_documented_cases()
{
    constexpr std::uint64_t down = 1, fwd = 2, punch = 4;
    // max_gap is the number of empty frames allowed between steps.
    InputCommand two{{{down, 0, 1, 0, true}, {fwd, 0, 1, 0, true}}, 20, 1};
    InputBuffer b;
    b.push(10, down); b.push(12, fwd); // one empty frame (11)
    CHECK(b.matches(two), "one empty frame with max_gap 1");
    b.clear(); b.push(10, down); b.push(13, fwd); // two empty frames
    CHECK(!b.matches(two), "two empty frames with max_gap 1");
    b.clear(); b.push(10, down); b.push(11, fwd);
    CHECK(b.matches(two), "adjacent steps");

    // A buffered motion survives mashing its last button afterwards.
    InputCommand qcf{{{down, 0, 1, 0, true}, {down | fwd, 0, 1, 0, true}, {fwd | punch, 0, 1, 0, true}}, 15, 2};
    b.clear();
    b.push(1, down); b.push(2, down | fwd); b.push(3, fwd | punch);
    std::uint64_t last = 0, first = 0;
    CHECK(b.matches(qcf, &last, &first) && last == 3 && first == 1, "plain motion");
    b.push(4, 0); b.push(8, fwd | punch); // mashed again, far from the motion
    CHECK(b.matches(qcf, &last, &first) && last == 3 && first == 1, "motion lost to a re-press");
    b.push(20, 0); // now too old
    CHECK(!b.matches(qcf), "stale motion");
}

void dispatch_fuzz(std::mt19937_64& rng, int& fires)
{
    const int bits = 4;
    for (int run = 0; run < 2000; ++run) {
        CommandDispatch d;
        std::vector<InputCommand> cmds;
        for (int i = 0, n = 1 + rng() % 4; i < n; ++i) {
            cmds.push_back(random_command(rng, bits));
            CHECK(d.add({std::uint64_t(i + 1), int(rng() % 3), cmds.back()}), "add");
        }
        std::uint64_t frame = 0, prev_buttons = 0, prev_action = 0;
        for (int t = 0; t < 300; ++t) {
            const std::uint64_t step = rng() % 10 == 0 ? 2 : 1;
            frame += step;
            const auto b = rng() % 3 == 0 ? prev_buttons : random_buttons(rng, cmds[rng() % cmds.size()], bits);
            std::uint64_t action = 99;
            CHECK(d.tick(frame, b, action), "tick");
            CHECK(action <= cmds.size(), "action id %llu", (unsigned long long)action);
            // A single-step command held with unchanged buttons fires once.
            if (action && action == prev_action && b == prev_buttons && step == 1 && cmds[action - 1].steps.size() == 1 &&
                cmds[action - 1].steps[0].max_hold == 0 && cmds[action - 1].steps[0].min_hold == 1)
                CHECK(false, "held button fired twice (run %d tick %d)", run, t);
            if (action) ++fires;
            prev_buttons = b;
            prev_action = action;
            std::uint64_t ignored = 0;
            CHECK(!d.tick(frame, b, ignored) && ignored == 0, "old frame accepted");
        }
    }
}

} // namespace

int main()
{
    std::mt19937_64 rng(0x5eed1234);
    int matched = 0, clean = 0, fires = 0;
    the_documented_cases();
    oracle_fuzz(rng, matched);
    clean_execution(rng, clean);
    dispatch_fuzz(rng, fires);
    std::printf("matched %d, clean %d, dispatch fires %d, failures %d\n",
                matched, clean, fires, failures);
    // The fuzz must actually reach the interesting cases.
    if (matched < 5000 || clean < 19000 || fires < 1000) {
        std::printf("FAIL: too few interesting cases\n");
        return 1;
    }
    return failures ? 1 : 0;
}
