# MTB LSR SDR CPU image-buffer bridge — 2026-12-17 Perth

## Source provenance and scope
New bridging code and tests developed against draft PR #74 head
5ee6439a8f005c087b9649f69ff59af03f2d7d8d. Its existing cpu_upscale.hpp blob
1cdef15399b303ca55f47c622966363f7b888fb5 is identical to PR #43 head
e3e0a6d2d6066dde9e9e4c1426c8ec6f69894337. Both are reused unchanged. The
existing provider header/cpp/test blobs were checked against the published
PR #74. No copied dependency code is added to this draft.
Reviewed PARALLEL_WORK.md, recent PR list and branch search; proposed new
file paths absent on main and pinned PR #74 head. This was not an exhaustive
all-branch search. No changes to main, Claude-owned AppShell, Editor, CMake,
CI or packaging. No edits to the original CPU upscaler, provider or AMD work.

## Integration contract
- CpuRgba8Bridge wraps MtbLsrProProvider's host callback with the existing
  mtb::upscale::resize_rgba implementation, actually replacing caller-owned
  tightly packed SDR RGBA8 output on success. No duplicate resizer.
- Configure hdr_input_linear=false and sharpness=0.0f. Pass unjittered,
  pre-exposed SDR bytes, no GPU handles, exact render width*height*4
  input size. Byte-domain interpolation is not HDR, temporal reconstruction
  or color-managed linear-light sampling. The provider's reset counters are
  routing telemetry; this spatial path maintains no history.
- Uses single render thread, synchronous buffers, no externally injectable
  callbacks and noncopyable/nonmovable bridge. Local frame references are
  cleared on every return. Existing resize preserves output on failure and
  supports source/destination aliasing. Provider only records success after
  successful output production.
- Maximum dimension matches existing resizer: 16384 each axis. Default
  combined logical source and new destination byte cap 256 MiB; constructor
  permits explicit override. This is not a UMA or process memory ledger:
  old output capacity, host allocations and resizer temporary column
  storage are additional. Ensure caller uses suitable budgets.
- Example sequence:
  ```cpp
  mtb::lsr::CpuRgba8Bridge bridge;
  mtb::lsr::ProviderConfig config{};
  config.hdr_input_linear = false;
  config.sharpness = 0.0f;
  // Check the result of initialize, resize/mode changes and dispatch.
  auto init = bridge.initialize(profile, config);
  // Host provides populated tightly packed source bytes and destination.
  mtb::lsr::FrameDispatchParams params{};
  params.render_resolution = {2560, 1440};
  params.output_resolution = {3840, 2160};
  if (init) {
      auto result = bridge.dispatch(params, source_rgba8, output_rgba8);
      // Only consume output on success.
  }
  ```

## Validation
GCC 14.2.0 Linux, strict C++17/C++20 Release with NDEBUG and warnings as
errors: 28/28 new bridge tests in each build. Existing provider regression
37/37 in each and existing CPU resize regression (3,960 dimension
combinations plus bounds and alias checks) exit 0 in each. C++20 ASan/UBSan
bridge 28/28, leak detection disabled. See test results and source patch.
No native Windows or AMD device run, no GPU resource state transition,
readback, upload, render-loop integration, FSR SDK dispatch or NPU
acceleration. This is a usable standalone CPU buffer path, not a finished
graphics runtime. Coordinate with the other draft integration task and
issue #14; Claude can wire the bridge after review and Windows tests.
