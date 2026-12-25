// The play window's hurt feedback: the screen shake and red edge after a hit
// last exactly their quarter second at every frame rate, and restarting or
// recovering the stage clears them.
#include "../Source/AppShell/play_camera.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>

using namespace mtb::app::play_camera;

namespace {
int failures = 0;
void check(bool ok, const char* what, int line) {
 if (!ok) { ++failures; if (failures <= 40) std::fprintf(stderr, "check %d failed: %s\n", line, what); }
}
#define CHECK(x) check((x), #x, __LINE__)

// Frames a timer of `length` seconds stays on at `rate` frames a second,
// counted from the frame it starts on (which already shows it).
int frames_on_shake(double length, double rate) {
 Shake s;
 s.start(5, length);
 int frames = 0;
 while (s.active() && frames < 100000) { ++frames; s.advance(1.0 / rate); }
 return frames;
}
} // namespace

int main() {
 const double rates[] = {24, 25, 30, 48, 50, 59.94, 60, 72, 75, 90, 100, 120, 144, 165, 240};

 // 1. A shake set to a whole number of frames lasts exactly that many, at
 //    every rate: before count_down, 0.25 s at 60 Hz ran a 16th frame.
 int shake_misses = 0;
 for (double rate : rates)
  for (int n = 1; n <= 60; ++n) {
   const double length = n / rate;
   if (frames_on_shake(length, rate) != n) ++shake_misses;
  }
 CHECK(shake_misses == 0);
 if (shake_misses) std::fprintf(stderr, "  %d rate/length pairs ran over\n", shake_misses);
 CHECK(frames_on_shake(.25, 60) == 15);
 CHECK(frames_on_shake(.25, 30) == 8); // 7.5 frames: on for 8

 // 2. Once over, the shake is still and its amount is exactly 0.
 {
  Shake s; s.start(6, .25);
  for (int i = 0; i < 15; ++i) s.advance(1.0 / 60);
  CHECK(!s.active());
  CHECK(s.amount() == 0 && s.offset_x() == 0 && s.offset_y() == 0);
 }

 // 3. After five hours of frames a new shake still starts at full strength,
 //    stays within it and dies away on its frame.
 {
  Shake a;
  for (int i = 0; i < 60 * 60 * 60 * 5; ++i) a.advance(1.0 / 60);
  a.start(6, .25);
  CHECK(std::abs(a.amount() - 6) < 1e-12);
  int frames = 0;
  while (a.active() && frames < 100) {
   CHECK(std::abs(a.offset_x()) <= 6 && std::abs(a.offset_y()) <= 6);
   a.advance(1.0 / 60); ++frames;
  }
  CHECK(frames == 15);
 }

 // 4. stop() ends a shake at once; a later start works as new.
 {
  Shake s; s.start(6, 1); s.advance(.1); s.stop();
  CHECK(!s.active() && s.amount() == 0);
  s.start(1, .5);
  CHECK(s.active() && std::abs(s.amount() - 1) < 1e-12);
 }

 // 5. HurtFeedback: a drop of more than half a point shakes and flashes for
 //    exactly 0.25 s at 60 Hz (15 frames, counting the hit frame).
 {
  HurtFeedback h;
  h.advance(1.0 / 60, 100); // first frame only notes health
  CHECK(h.flash() == 0 && !h.shake().active());
  h.advance(1.0 / 60, 90);  // hurt
  CHECK(h.flash() == HurtFeedback::length && h.shake().active());
  CHECK(h.flash_amount() == 1);
  int frames = 0; // frames that show the flash, the hit frame first
  while (h.flash() > 0 && frames < 1000) { ++frames; h.advance(1.0 / 60, 90); }
  CHECK(frames == 15);
  CHECK(!h.shake().active() && h.flash_amount() == 0);
 }

 // 6. Small losses (half a point or less) and gains do nothing; the first
 //    frame after a reset never flashes, even if health is far below before.
 {
  HurtFeedback h;
  h.advance(.016, 100); h.advance(.016, 99.5); h.advance(.016, 99.0);
  CHECK(h.flash() == 0);
  h.advance(.016, 100);
  CHECK(h.flash() == 0);
  h.reset();
  h.advance(.016, 10);
  CHECK(h.flash() == 0 && !h.shake().active());
 }

 // 7. Restarting mid-flash clears both at once: the window calls reset() on
 //    restart, recovery and reopen. A respawn back to full health after the
 //    reset is not a hurt, and the next real hit still is.
 {
  HurtFeedback h;
  h.advance(.016, 100); h.advance(.016, 50);
  CHECK(h.flash() > 0 && h.shake().active());
  h.reset();
  CHECK(h.flash() == 0 && !h.shake().active() && h.shake().amount() == 0);
  h.advance(.016, 100);
  CHECK(h.flash() == 0);
  h.advance(.016, 80);
  CHECK(h.flash() == HurtFeedback::length);
 }

 // 8. Bad frame times are refused and change nothing; bad health forgets
 //    the last value so the next good one does not count as a hit.
 {
  const double nan = std::numeric_limits<double>::quiet_NaN(), inf = std::numeric_limits<double>::infinity();
  HurtFeedback h;
  h.advance(.016, 100); h.advance(.016, 80);
  const double f = h.flash(), a = h.shake().amount();
  h.advance(nan, 0); h.advance(-1, 0); h.advance(inf, 0);
  CHECK(h.flash() == f && h.shake().amount() == a);
  h.reset();
  h.advance(.016, 100); h.advance(.016, nan); h.advance(.016, 40);
  CHECK(h.flash() == 0);
 }

 // 9. Uneven frame times: the flash ends once its quarter second has passed
 //    (within a microsecond) and never before; each frame's amount only falls.
 {
  std::mt19937 rng(7);
  std::uniform_int_distribution<int> ticks(1, 12); // 1/240 s ticks
  int bad = 0;
  for (int run = 0; run < 500; ++run) {
   HurtFeedback h;
   h.advance(.01, 100); h.advance(.01, 90);
   long long elapsed = 0; // in 1/240 s
   double last = h.flash_amount();
   while (h.flash() > 0) {
    const int t = ticks(rng);
    elapsed += t;
    h.advance(t / 240.0, 90);
    if (h.flash_amount() > last) ++bad;
    last = h.flash_amount();
    const bool over = elapsed >= 60; // 0.25 s = 60 ticks
    if (over != (h.flash() == 0)) ++bad;
    if (over != !h.shake().active()) ++bad;
   }
  }
  CHECK(bad == 0);
 }

 if (failures) { std::fprintf(stderr, "%d checks failed\n", failures); return 1; }
 std::puts("play_hurt_feedback_test passed");
 return 0;
}
