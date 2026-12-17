# Approved ONNX artifact verifier — 17 December 2026

## Scope

Independent follow-up stacked on #87 head
`436a6e17794f06239027d8b2821241dce8e5d783`, which requires an
`OnnxArtifactVerifier` callback before loading a local model. #86 tensor
contract and #87 CPU adapter remain unchanged. No competing artifact verifier
branch found. Only three new source/test files and supporting patch/evidence
are included, no changes to main, prior branches, AppShell, Editor, CMake, CI,
packaging, MTBX physics or LSR. No merge.

## Contract

`make_approved_onnx_verifier` consumes a **trusted, previously reviewed**
manifest: application model key, exact byte length, strict 64-character
ASCII hexadecimal SHA-256 digest, explicit local-inference, self-contained,
custom-op absence, external-dependency absence and commercial-use approval.
The manifest is supplied by an independently authorized, trusted registry.
This helper does not authenticate/sign the manifest, parse ONNX for external
data/custom operators, review the license or prove NPU placement. A digest
from an untrusted model or sidecar does not establish trust; do not accept one
without review. Model verification comes before actual runtime loading. No
network access, file re-open or synthetic success in this verifier.

Explicit build macro `MTB_ENABLE_MODEL_SHA256=1` uses Windows CNG
(`bcrypt.lib`) on Windows, or OpenSSL EVP SHA-256 (`libcrypto`) on other
systems. No custom digest implementation, and no dependency when disabled.
An empty SHA-256 known-vector self-test confirms the selected backend before
producing a ready callback. Invalid, unapproved or unavailable crypto fails
closed. Approved identity is copied into the callback; on each call, key and
exact size are checked before native hashing; mutated bytes never match.
The hash is not a signature or secret and is not intended as a password
verifier. Input pointer validity belongs to the synchronous trusted caller.

Example integration (the approval below must be obtained from the trusted
registry; never generate its expected digest from the just-loaded model):

```cpp
// ApprovedOnnxArtifact approval = trusted_registry.lookup(model_id);
auto approved = mtb::npu::make_approved_onnx_verifier(approval);
if (approved.status != mtb::npu::ArtifactVerifierStatus::Ready)
    return false;
mtb::npu::OnnxCpuLoadOptions options;
options.model_key = approval.model_key;
options.model_path = authorized_local_path;
options.max_model_bytes = approval.expected_bytes;
options.verify_artifact = std::move(approved.verify);
auto cpu = mtb::npu::create_onnx_cpu_session(options);
if (!cpu.initialized) return false;
```

The exact same approval can later be supplied to the genuine NPU runtime
adapter, so fallback cannot silently substitute a different artifact.

## Verification and limits

Real OpenSSL SHA-256 on Linux x86-64 (3.5.10): strict GCC14.2 C++17 and
C++20 42/42 each, C++20 ASan/UBSan 42/42. Disabled crypto path 28/28 each,
SDK-free. Real ONNX Runtime 1.21 integration (unchanged #87 implementation):
54/54 both standards plus sanitizer; known approved project-owned 103-byte
Neg model produced expected CPU arithmetic via NPU-unavailable fallback.
Tampered file of the same length and different key rejected before model
parsing; existing loaded verified session remains usable. Inherited #87
strict real CPU suite 146/146 each. Leak detection disabled; instrumented
adapter/tests but not precompiled third-party libraries. Prior runtime
schema diagnostics reproduced, not a clean SDK release validation.

Windows CNG path is implemented against platform APIs but uncompiled and
unverified (no MSVC/MinGW in this host). Verify on Windows with real SDK
and link `bcrypt.lib`; Linux validation uses OpenSSL and `-lcrypto`.
References: https://learn.microsoft.com/en-us/windows/win32/seccng/cng-cryptographic-primitive-functions
and https://docs.openssl.org/3.4/man3/EVP_DigestInit/ .
No native NPU/AMD GPU, Ryzen AI hardware, performance, global UMA accounting
or full application build claim. Next: trusted registry onboarding and genuine
Ryzen AI SDK session/placement validation, compare against existing CPU path.
