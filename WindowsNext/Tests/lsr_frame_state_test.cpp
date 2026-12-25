// Jitter, projection offset and history-reset reasons (Core/lsr_frame_state.hpp).
#include "../Source/Core/lsr_frame_state.hpp"
#include <cstdio>

using namespace mtb::lsr;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main() {
 FrameState state;
 FrameRequest r{960, 540, 1920, 1080, false, false, 1.0f};
 auto f = state.peek(r);
 CHECK(f && f->reset == kResetFirstFrame && f->index == 0);
 CHECK(state.peek(r)->index == 0);                    // peek does not advance
 CHECK(f->jitter.x >= -0.5f && f->jitter.x <= 0.5f);
 CHECK(f->projection_x == 2.0f * f->jitter.x / 960.0f && f->projection_y == -2.0f * f->jitter.y / 540.0f);
 CHECK(f->mip_bias == -2.0f);
 state.commit(r);
 CHECK(state.peek(r)->reset == kResetNone && state.peek(r)->index == 1);
 r.camera_cut = true;
 CHECK(state.peek(r)->reset == kResetCameraCut);
 r.camera_cut = false; r.hdr = true;
 CHECK(state.peek(r)->reset == kResetHdrChange);
 r.hdr = false; r.render_width = 640;
 CHECK(state.peek(r)->reset == kResetResize);
 state.commit(r);
 state.request_reset(kResetDeviceRecovery);
 CHECK(state.peek(r)->reset == kResetDeviceRecovery);
 state.commit(r);
 CHECK(state.peek(r)->reset == kResetNone);
 auto bad = r; bad.exposure = 0; CHECK(!state.peek(bad));
 bad = r; bad.output_width = 100; CHECK(!state.peek(bad));
 bad = r; bad.render_height = 0; CHECK(!state.peek(bad));
 std::printf("lsr_frame_state failures=%d\n", failures);
 return failures ? 1 : 0;
}
