// Copyright 2026 MTBSTUDIOX.
// Trusted manifest -> same-byte model verification for the optional ONNX adapter.
#pragma once

#include "mtb_onnx_cpu_npu_adapter.hpp"

#include <cstddef>
#include <string>

namespace mtb::npu {

// These facts must come from a trusted, previously reviewed local manifest,
// not from a model's embedded metadata, its filename or an untrusted download.
// This verifier checks bytes against that manifest; it does not authenticate the
// manifest, review a license, parse external-data records or scan custom ops.
struct ApprovedOnnxArtifact {
    std::string model_key;
    std::string sha256_hex;
    std::size_t expected_bytes{0};
    bool local_inference_approved{false};
    bool self_contained_verified{false};
    bool custom_ops_absent_verified{false};
    bool external_dependencies_absent_verified{false};
    bool commercial_use_approved{false};
};

enum class ArtifactVerifierStatus {
    InvalidManifest, UnapprovedArtifact, CryptoUnavailable, AllocationFailed,
    Ready
};

struct ArtifactVerifierResult {
    ArtifactVerifierStatus status{ArtifactVerifierStatus::InvalidManifest};
    OnnxArtifactVerifier verify;
};

// Enable MTB_ENABLE_MODEL_SHA256=1 to use Windows CNG (bcrypt.lib) or OpenSSL
// libcrypto on non-Windows. Without a crypto backend, fail closed. Expected
// digest: exactly 64 ASCII hex characters; model size and key must match.
// The callback captures a copy of the approved identity and authenticates only
// the exact synchronous byte range supplied by the existing ONNX adapter.
[[nodiscard]] ArtifactVerifierResult make_approved_onnx_verifier(
    const ApprovedOnnxArtifact& approval) noexcept;

} // namespace mtb::npu
