# Learning record: half-float history truncation (25 December 2026)

**Original algorithm.** `lsr_temporal_upscale.hlsl` stored each frame's blend into R16G16B16A16_FLOAT history:
`h_n = store16(lerp(h_(n-1), current, a))`, with HDR colour held as `t = c / (1 + max(c))`.

**Failure condition.** The store may round toward zero. History is fed back, so the loss repeats every frame.
Near t = 1 (bright HDR) the inverse `c = t / (1 - max(t))` magnifies it: dc/dt = 1 / (1 - t)^2.

**Root cause.** Float32 to float16 rounding on store is not guaranteed to be to-nearest.

**Detection.** A new WARP case (HDR x6, exposure changes, turning normals) differed from the CPU reference by
mean 0.002380 (limit 0.001961), 16,037 of 286,720 pixels over 2/255. A CPU model with round-toward-zero history
gave 0.002379 and 16,003; round-to-nearest gave 0.000486.

**Replacement.** Round to half precision in the shader, so the store is exact:
`asfloat((asuint(v) + 0x1000) & 0xffffe000)` for v >= 0.

**Why better (WARP, mean / pixels over 2/255).**
- HDR lighting: 0.001040 / 278 -> 0.000262 / 0
- HDR exposure + normals: 0.002380 / 16,037 -> 0.000486 / 17

**Cost.** One integer add and mask per output pixel. No extra memory; RGBA32F history would double it.
GPU time was not measured.

**Regression evidence.** `dx12_temporal_upscale_test`, Windows smoke run 51742998554 (failure: 51741592302).

**Source.** `WindowsNext/Source/Shaders/lsr_temporal_upscale.hlsl`, commit a42a2fd1.

**Provenance.** Original project code; standard IEEE 754 rounding. No third-party source.

**Limitations.** Values below the half-float normal range are not covered. Branch #306 alone still has the defect.
Not verified on AMD hardware. No learning recorder was found by name search, so persistent AI retrieval of
this record is not verified.
