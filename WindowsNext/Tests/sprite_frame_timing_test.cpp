// Sprite animation frames flip on the frame their time says, at any frame rate.
// Playback added delta*speed a frame, so 1000/60 ms steps left rounding
// residue: a frame boundary reached as 99.99999999999999 ms showed the old
// frame one frame longer, and a one-shot attack ended a frame late. Fails on
// the old sprite_playback.hpp (1,737 late frames, 33 late ends).
#include "../Source/Core/sprite_animation_binding.hpp"
#include <cstdio>

using namespace mtb::sprites;

static int failures = 0;
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL: %s\n", what); ++failures; }
}

int main() {
    const int rates[] = {24, 25, 30, 48, 50, 60, 72, 75, 90, 100, 120, 144, 165, 180, 240};
    const int durations[] = {10, 16, 20, 25, 33, 40, 50, 60, 66, 75, 80, 83, 100, 120, 125, 150, 200, 250};

    // Looping: the frame shown matches whole-millisecond time, every frame.
    int wrong = 0, total = 0;
    for (int rate : rates) for (int d : durations) {
        Atlas atlas;
        if (!grid_atlas(64, 16, 4, 1, static_cast<std::uint32_t>(d), atlas)) return 90;
        SpriteBinding binding{1, &atlas, 0, 0};
        Playback playback;
        playback.play();
        const double dt = 1000.0 / rate;
        for (int n = 1; n <= 4 * rate; ++n) {
            if (!advance_binding(binding, playback, dt)) return 91;
            const long long ms = static_cast<long long>(n) * 1000 / rate;
            const long long want = (ms % (4LL * d)) / d;
            ++total;
            if (static_cast<long long>(atlas.frame_for(0, binding.time_ms)) != want) ++wrong;
        }
    }
    check(wrong == 0, "looping frames flip on their frame");
    check(total == 102456, "every rate/duration pair checked");

    // One shot: ends on the first frame at or past its length.
    wrong = 0;
    for (int rate : rates) for (int d : durations) {
        Playback p;
        p.set_loop(false);
        p.play();
        int n = 0;
        while (p.playing() && n < 10000) { if (!p.tick(1000.0 / rate, 4.0 * d)) return 92; ++n; }
        if (n != (4LL * d * rate + 999) / 1000 || p.time_ms() != 4.0 * d) ++wrong;
    }
    check(wrong == 0, "one-shot playback ends on its frame");

    // A 100 ms attack at 60 Hz completes on frame 6, not 7, and returns to idle.
    {
        Atlas idle, attack;
        if (!grid_atlas(32, 16, 2, 1, 100, idle) || !grid_atlas(32, 16, 2, 1, 50, attack)) return 93;
        AnimationSet set{&idle, &idle, &idle, &attack};
        SpriteBinding binding{1, nullptr, 0, 0};
        AnimationController controller;
        Playback playback;
        playback.play();
        if (!update_character_animation(binding, set, controller, playback, false, false, 0, 0)) return 94;
        controller.begin_attack();
        int frames = 0;
        bool completed = false;
        while (!completed && frames < 20) {
            if (!tick_attack_completion(binding, set, controller, playback, false, false, 0, 1000.0 / 60, completed)) return 95;
            ++frames;
        }
        check(frames == 6, "attack completes on frame 6 at 60 Hz");
        check(binding.atlas == &idle && !controller.attack_active(), "back to idle");
        check(playback.playing() && playback.looping() && playback.time_ms() == 0, "idle restarts from 0");
    }

    // Times that are not near a whole millisecond are left alone, and the
    // residue does not build up over a long loop.
    {
        Playback p;
        p.play();
        if (!p.step(0.25, 1000) || p.time_ms() != 0.25) check(false, "quarter millisecond kept");
        if (!p.step(0.25, 1000) || p.time_ms() != 0.5) check(false, "half millisecond kept");
        Playback q;
        q.play();
        for (int n = 0; n < 60 * 60 * 10; ++n) q.tick(1000.0 / 60, 1000);
        check(q.time_ms() == 0, "ten minutes at 60 Hz lands back on 0 exactly");
        Playback r;
        r.play();
        if (!r.set_speed(0.5)) return 96;
        for (int n = 0; n < 6; ++n) r.tick(1000.0 / 60, 1000);
        check(r.time_ms() == 50, "half speed: six 60 Hz frames are 50 ms");
        Playback z;
        z.play();
        if (!z.step(0, 100) || z.time_ms() != 0) check(false, "zero step stays put");
        if (!z.seek(42.5, 100) || !z.step(0, 100) || z.time_ms() != 42.5) check(false, "zero step keeps a seek");
    }

    // Old checks still hold.
    {
        Playback p;
        check(!p.step(-1, 100) && !p.step(1, 0), "bad steps refused");
        p.set_loop(false);
        p.play();
        check(p.tick(100, 100) && !p.playing() && p.time_ms() == 100, "exact end stops");
    }

    if (failures) return 1;
    std::printf("sprite_frame_timing_test passed\n");
    return 0;
}
