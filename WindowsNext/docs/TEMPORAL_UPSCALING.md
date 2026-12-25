# Temporal upscaling: PSSR 2, PSSR 3 and what MTBStudioX uses on DirectX 12

Researched 25 Dec 2026. Sources are at the end.

## Short answer

| Asked for | What it is | What this project uses instead |
| --- | --- | --- |
| PSSR 2 | Sony's upgraded PS5 Pro upscaler (Feb/Mar 2026). A neural network, PS5 Pro only. No public SDK, source or weights. Sony says it shares its core algorithm with AMD's FSR ML upscaler. | **FSR Upscaling 4.1.2** through `Core/mtb_fidelityfx_upscaler.*` (already in the repository, opt-in). |
| PSSR 3 | **Not a released product.** Sony has announced no such version. Press and leak reports expect it around 2027 with frame generation. | Nothing to integrate. The public counterpart of the frame generation part is FSR Frame Generation. |
| DirectX 12 | Public API. | New `Core/dx12_temporal_upscale.hpp` compute pass. |

Do not label anything in the app "PSSR". It is Sony's name and Sony's code, and
none of it is here.

## Correction: the target machine does support ML FSR

Earlier notes in `BUILD_CHECKLIST.md` said AMD had not shipped FSR 4.1 for the
Radeon 890M and that the honest path was analytical FSR 3.1.x. That is out of
date. FSR SDK 2.4.0 (28 Oct 2026, commit `7539ae8`, the one CI already pins)
adds the Ryzen AI 9 300 and 400 series with a lightweight INT8 model, and its
documentation lists the target chip by name:

| AMD's published figure, performance mode | 1920x1080 | 2560x1440 |
| --- | --- | --- |
| Ryzen AI 9 HX 470, Radeon 890M, DDR5-5600 | 3.187 ms | 5.311 ms |

Those are AMD's measurements at peak GPU clocks without sharpening. **They have
not been reproduced on the owner's machine.** Per AMD, APU support comes from
the DLLs shipped with the application and needs no specific driver version.
The code needs no change: it reports whichever provider the runtime says it
created.

Still true: FSR Ray Regeneration and ML Frame Generation 4.x are not offered on
this GPU. Frame generation falls back to the analytical 3.1.6.

## Three routes, best first

1. **FSR 4.1.2 (ML)**: `mtb_fidelityfx_upscaler.*`. Needs
   `-DMTB_ENABLE_FIDELITYFX_SDK=ON`, which no release workflow sets today, so
   shipped builds do not contain it.
2. **MTB LSR temporal upscaler (analytical, new)**: works on any DX12 GPU with
   no SDK or DLL. It is not a neural network and is not equal to FSR 4 or PSSR.
3. **CPU resize**: the existing fallback.

## The new upscaler

| File | Role |
| --- | --- |
| `Core/lsr_temporal_upscale.hpp` | Algorithm, conventions and CPU reference |
| `Shaders/lsr_temporal_upscale.hlsl` | The same algorithm, `cs_5_1` |
| `Core/dx12_temporal_upscale.hpp` | DX12 pass: owns history, previous depth, descriptors |
| `Tests/lsr_temporal_upscale_test.cpp` | Quality against ground truth; rejection, reset, bad input |
| `Tests/dx12_temporal_upscale_test.cpp` | DX12 pass against the CPU reference on WARP |

Steps: Halton(2,3) jitter; Lanczos-2 reconstruction weighted by distance to the
nearest sample; nearest-surface motion; Lanczos-3 history sampling; depth
disocclusion; YCoCg variance clamp; brightness-drift rejection; weighted blend.
These are published, general techniques written from scratch here.

Jitter, motion and depth conventions match the FSR API apart from depth, which
must be linear view depth here (FSR takes device depth).

### Measured quality (CPU reference, synthetic scene, 160x112 output)

PSNR in dB against a 16x supersampled truth, bilinear -> temporal:

| Scene | 1.5x | 2x | 3x |
| --- | --- | --- | --- |
| Still | 26.0 -> 35.0 | 23.2 -> 32.9 | 20.6 -> 31.1 |
| Slow pan | 25.8 -> 27.8 | 22.9 -> 26.9 | 20.4 -> 26.1 |
| Pan | 25.6 -> 28.7 | 22.9 -> 27.3 | 20.4 -> 25.3 |
| Fast pan | 27.3 -> 30.5 | 24.4 -> 28.1 | 21.4 -> 25.9 |
| Moving object | 22.6 -> 28.3 | 21.8 -> 26.7 | 19.6 -> 24.6 |
| 3 frames after light halves | 32.1 -> 36.5 | 29.2 -> 33.3 | 26.6 -> 29.4 |
| 8 frames after light halves | 32.0 -> 39.2 | 29.3 -> 37.1 | 26.7 -> 33.5 |

One synthetic scene, not game footage, and not compared with FSR or PSSR.

## Not done

- **Not wired into the app.** The app's scenes have no depth buffer or motion
  vectors, which every temporal upscaler (FSR 4 included) needs. That renderer
  output is the next piece of work, and it serves both routes 1 and 2.
- No timing on any GPU. No run on AMD hardware.
- No thin-feature locking, and no separate handling of transparency beyond the
  reactive mask.

## Sources

- Sony, upgraded PSSR rollout: https://blog.playstation.com/2026/03/16/upgraded-pssr-rolling-out-to-silent-hill-f-monster-hunter-wilds-final-fantasy-vii-rebirth-crimson-desert-and-more/
- Shared core algorithm (Mark Cerny, quoted by PC Gamer): https://www.pcgamer.com/hardware/graphics-cards/sony-reveals-that-its-new-pssr-upscaling-for-the-playstation-5-pro-has-the-same-core-as-amds-fsr-redstone-but-that-doesnt-necessarily-mean-older-amd-pc-graphics-cards-are-set-to-get-an-fsr-upgrade/
- "PSSR 3.0" claims against what Sony has said: https://www.techwalla.com/13780276/ps6-handheld-pssr-30-support-leak-claims-vs-sony-facts
- AMD FSR SDK 2.4.0, `Kits/FidelityFX/docs/whats-new/index.md`, `docs/getting-started/index.md` and `docs/techniques/super-resolution-ml.md`: https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/tree/v2.4.0
