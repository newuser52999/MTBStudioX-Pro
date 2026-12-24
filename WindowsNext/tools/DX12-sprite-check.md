# DX12 sprite benchmark

From the repository root in Windows PowerShell with Visual Studio C++ and CMake installed, run

```powershell
cmake -S WindowsNext -B build-dx12 -A x64 -DBUILD_TESTING=OFF
cmake --build build-dx12 --config Release --target dx12_sprite_buffer_test
.\build-dx12\Release\dx12_sprite_buffer_test.exe --hardware
```

The hardware check requires a DX12 adapter and complete, positive timestamp samples.
Without arguments the executable uses Microsoft WARP software rendering.
CI also uses `--probe-hardware` to skip machines without a hardware device.
Only a completed hardware run with 120 timestamp samples measures hardware performance.

The check alternates 1,024 textured sprites between screen halves at 640 × 360.
It checks buffer growth, reuse, active size and two captured pixels per frame.
After six warm-up frames it compares median CPU upload times in microseconds
for a fresh allocation and a reused allocation. The fresh control is never drawn.
Queue median and p95 in milliseconds cover the clear, sprite draw, transitions
and frame capture on the reused path. They exclude presentation and CPU work.
These are synthetic timings. They cannot predict editor frame rate or establish
a GPU speedup over an earlier build. Compare repeated runs on the same adapter.
