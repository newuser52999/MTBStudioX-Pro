// Copyright 2026 MTBSTUDIOX.
// Optional ONNX Runtime CPU backend. No GPU/NPU acceleration is advertised.
#pragma once

#include "mtb_npu_tensor_inference.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

namespace mtb::npu {

// The application must authenticate the exact bytes against its trusted model
// identity and verify the model is self-contained (no external-data weights,
// custom operators or remote dependencies). This is not a mere catalogue flag.
// The callback is synchronous and must not retain the supplied byte pointer.
using OnnxArtifactVerifier =
    std::function<bool(const std::uint8_t*, std::size_t, const std::string&)>;

struct OnnxCpuLoadOptions {
    std::string model_key{};
    std::filesystem::path model_path{};
    int intra_op_threads{0};
    OnnxArtifactVerifier verify_artifact{};
    std::size_t max_model_bytes{std::size_t{256} * 1024 * 1024};
    // Input plus output for a single call, not provider workspace.
    std::size_t max_tensor_bytes{std::size_t{256} * 1024 * 1024};
};

// Enable the implementation explicitly with MTB_ENABLE_ONNX_CPU=1 and link the
// SDK matching the deployed runtime. Without the SDK it fails closed. The
// verified model bytes are loaded from memory, not reopened by path. A failed
// session never exposes a callback; diagnostics are best effort (noexcept).
[[nodiscard]] Session create_onnx_cpu_session(
    const OnnxCpuLoadOptions& options, std::string* out_error = nullptr) noexcept;

} // namespace mtb::npu
