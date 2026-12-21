// Copyright 2026 MTBSTUDIOX
// Optional reconciliation consumer for the existing single-input inference
// boundary. No new provider, routing, model authentication or ledger.
#pragma once
#include "image_tensor_prepare.hpp"
#include "mtb_npu_tensor_inference.hpp"

#include <string_view>

namespace mtb::images {

// Caller must authenticate the model, approve the exact preprocessing policy
// (RGB, bilinear containment, padding and normalization), and supply that
// model's key. Shape alone cannot identify semantic layout. The existing
// inference boundary still validates the actual runtime session and placement.
// This only prepares input; provider workspace, inference output and retained
// buffers must be separately accounted for by the shared UMA owner.
[[nodiscard]] inline ImageTensorStatus prepare_image_tensor_for_inference(
    const RgbaImage& source, const ImageTensorSpec& approved_spec,
    std::string_view approved_model_key, const npu::Request& request,
    std::uint64_t available_bytes, std::vector<std::uint8_t>& output,
    ImageTensorGeometry& geometry) noexcept {
    const auto& model = request.concrete;
    const auto& tensor = model.input;
    if (approved_model_key.empty() || model.key != approved_model_key ||
        tensor.element != npu::Element::Float32 || !approved_spec.side ||
        npu::index(request.preferred) >= 3U)
        return ImageTensorStatus::InvalidSpec;
    const auto side = static_cast<std::int64_t>(approved_spec.side);
    const auto& shape = tensor.shape;
    const bool chw = shape.size() == 3 && shape[0] == 3 &&
        shape[1] == side && shape[2] == side;
    const bool nchw = shape.size() == 4 && shape[0] == 1 && shape[1] == 3 &&
        shape[2] == side && shape[3] == side;
    std::size_t input_bytes = 0, output_bytes = 0;
    if ((!chw && !nchw) || !npu::concrete_bytes(tensor, input_bytes) ||
        !npu::concrete_bytes(model.output, output_bytes))
        return ImageTensorStatus::InvalidSpec;
    if (input_bytes > request.max_tensor_bytes ||
        output_bytes > request.max_tensor_bytes - input_bytes)
        return ImageTensorStatus::BudgetExceeded;
    return prepare_image_tensor_bytes(source, approved_spec, available_bytes, output, geometry);
}
} // namespace mtb::images
