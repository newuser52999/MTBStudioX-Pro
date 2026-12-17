# Ryzen AI provider preflight — 17 December 2026, Perth

Independent bounded follow-up stacked only on #88
`22da21726ac379f5ca45c9506d2a647aa390512e`. Does not modify #86 inference,
#87 ONNX CPU, #88 SHA-256, main or any previous branch. No AppShell, Editor,
CMake, CI, packaging, physics or LSR changes. No new SDK or model binaries.

## Actual implementation

Enable `MTB_ENABLE_ONNX_CPU=1` and link the matching ONNX Runtime SDK. The
new `probe_runtime_providers()` calls actual ORT version/provider APIs; it
does not create a session or install providers. SDK-disabled, failed query,
and a queried inventory are distinct. In the actual host the providers are
DNNL, XNNPACK, and CPU; no AMD Vitis AI EP advertised. AMD's documentation
identifies `VitisAIExecutionProvider` as the Ryzen AI NPU EP:
https://ryzenai.docs.amd.com/projects/WinML/en/latest/model_deployment.html .
An exact EP-name match is only a capability hint, never verified placement.

`evaluate_ryzen_ai()` requires separately confirmed actual Ryzen AI hardware
and an approved compatible authenticated local model, otherwise rejects the
NPU route. The best preflight decision is deliberately `CandidateOnly`,
not an initialized/ready session. Host supplies device-specific evidence;
this helper doesn't implement DXCore or Ryzen AI SDK device enumeration
and a generic ML adapter or hardware marketing name is not confirmation.

`infer_with_ryzen_preflight()` additionally requires the approval key to
match the requested model key exactly. It masks the NPU session (doesn't
fabricate it) if any prerequisite fails and delegates to original #86
transactional policy. CPU/GPU routes remain independently permitted only by
the existing caller flags; if NPU is a candidate, its actual initialized
session still must validate metadata and report real execution placement and
output. This is not a second runtime, a provider loader, an automatic SDK
installer, a model parser or a performance claim.

## Evidence

Strict C++17/C++20 in each: SDK disabled 29/29, actual host provider query
30/30, actual ORT 1.21 model execution through the preflight with #88
digest verification 36/36. ASan/UBSan 36/36, leaks disabled and
third-party runtime libraries uninstrumented. The actual approved fixture
returns numerical CPU data; disabling fallback preserves output. NPU/GPU
reports and hardware-evidence cases are simulated tests only. Same known
system runtime 567 duplicate schema diagnostics seen in #87, production
SDK needs clean validation. Source patch applied and files exactly compared.

Native Vitis AI EP, AMD Ryzen AI 9 HX 470 and Radeon 890M, MSVC, native
driver/device detection, actual NPU placement, real SDK session creation,
model-specific compatibility/partitioning, UMA workspace accounting and
full app integration all still pending. Next: acquire owner-installed
supported Ryzen AI SDK and actual device/placement evidence, bind genuine
NPU session on the same verified model, compare against #87/88 CPU path.
No claims of hardware acceleration, no merges.
