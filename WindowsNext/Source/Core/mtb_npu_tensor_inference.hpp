// Copyright 2026 MTBSTUDIOX
// Portable, single-input/single-output inference boundary. No SDK or device
// detection is simulated here; bind independently verified runtime sessions.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <new>
#include <string>
#include <vector>

namespace mtb::npu {

enum class Device { None, Npu, Gpu, Cpu };
enum class Availability { Unknown, NotDetected, Available };
enum class Element { Float32, Float16, Int8, UInt8, Int32, Int64 };
enum class Attempt {
    NotTried, Unavailable, InvalidSession, ModelMismatch, AllocationFailed,
    ExecutionFailed, PlacementUnconfirmed, OutputMismatch, Succeeded
};
enum class Status { InvalidRequest, NoValidatedExecution, Succeeded };

struct Tensor {
    std::string name;
    Element element{Element::Float32};
    // Model metadata may use -1 for dynamic dimensions. Concrete requests and
    // runtime outputs must resolve every dimension to a strictly positive value.
    // Empty shape represents a scalar; zero-sized tensors are unsupported.
    std::vector<std::int64_t> shape;
};

struct Model {
    // Identity of the verified local artifact (e.g., registry ID + digest).
    // Equality does not itself authenticate a model file.
    std::string key;
    Tensor input;
    Tensor output;
};

struct Request {
    Model concrete;
    Device preferred{Device::Npu};
    bool allow_gpu_fallback{false};
    bool allow_cpu_fallback{false};
    // Input + one staged output only. Not global UMA, existing destination,
    // runtime workspace or model-weight accounting. Can be reduced by caller.
    std::size_t max_tensor_bytes{std::size_t{256} * 1024 * 1024};
};

struct RunReport {
    bool completed{false};
    Device executed_on{Device::None};
    // Must come from provider execution/placement evidence, never device
    // enumeration or preferred EP alone. Mixed or unknown placement is false.
    bool whole_model_placement_verified{false};
    Tensor output;
    std::size_t bytes_written{0};
};

// A synchronous trusted adapter may write ONLY within output_capacity bytes;
// it must not retain the request or either buffer. It must report actual,
// not requested, execution placement, concrete output metadata and bytes.
// Partial writes or provider errors are never published by this boundary.
using Execute = std::function<RunReport(
    const Model&, const std::uint8_t*, std::size_t,
    std::uint8_t*, std::size_t)>;

struct Session {
    Device device{Device::None};
    Availability availability{Availability::Unknown};
    bool initialized{false};
    // Read from the initialized runtime session, not the request/catalogue.
    Model metadata;
    Execute execute;
};

struct Sessions {
    const Session* npu{nullptr};
    const Session* gpu{nullptr};
    const Session* cpu{nullptr};
};

struct Result {
    Status status{Status::InvalidRequest};
    Device executed_on{Device::None};
    // Fixed indices: NPU, GPU, CPU. No speculative success labels.
    std::array<Attempt, 3> attempts{
        Attempt::NotTried, Attempt::NotTried, Attempt::NotTried};
};

constexpr std::size_t max_rank = 8;

constexpr std::size_t element_bytes(Element type) noexcept {
    switch (type) {
        case Element::Float32: case Element::Int32: return 4;
        case Element::Float16: return 2;
        case Element::Int8: case Element::UInt8: return 1;
        case Element::Int64: return 8;
    }
    return 0;
}

inline bool concrete_bytes(const Tensor& tensor, std::size_t& bytes) noexcept {
    if (tensor.name.empty() || tensor.shape.size() > max_rank) return false;
    std::size_t product = element_bytes(tensor.element);
    if (product == 0) return false;
    const auto maximum = (std::numeric_limits<std::size_t>::max)();
    for (const auto dim : tensor.shape) {
        if (dim <= 0 ||
            static_cast<std::uintmax_t>(dim) >
                static_cast<std::uintmax_t>(maximum)) return false;
        const auto extent = static_cast<std::size_t>(dim);
        if (product > maximum / extent) return false;
        product *= extent;
    }
    bytes = product;
    return true;
}

inline bool matches(const Tensor& metadata, const Tensor& concrete) noexcept {
    if (metadata.name != concrete.name || metadata.element != concrete.element ||
        metadata.shape.size() != concrete.shape.size()) return false;
    for (std::size_t i = 0; i < metadata.shape.size(); ++i) {
        const auto dim = metadata.shape[i];
        if (dim != -1 && dim != concrete.shape[i]) return false;
    }
    return true;
}

inline bool same_tensor(const Tensor& a, const Tensor& b) noexcept {
    return a.name == b.name && a.element == b.element && a.shape == b.shape;
}

inline std::size_t index(Device device) noexcept {
    switch (device) {
        case Device::Npu: return 0;
        case Device::Gpu: return 1;
        case Device::Cpu: return 2;
        default: return 3;
    }
}

namespace detail {
inline Attempt attempt(const Session* session, Device expected,
                       const Model& model, const std::vector<std::uint8_t>& input,
                       std::size_t output_bytes,
                       std::vector<std::uint8_t>& destination) noexcept {
    if (!session || session->availability != Availability::Available)
        return Attempt::Unavailable;
    if (session->device != expected || !session->initialized || !session->execute)
        return Attempt::InvalidSession;
    if (session->metadata.key != model.key ||
        !matches(session->metadata.input, model.input) ||
        !matches(session->metadata.output, model.output))
        return Attempt::ModelMismatch;
    try {
        // Fresh stage for every route. Failed or partial accelerator output
        // cannot pollute the fallback buffer or the caller's previous result.
        std::vector<std::uint8_t> staged(output_bytes);
        const auto report = session->execute(model, input.data(), input.size(),
                                             staged.data(), staged.size());
        if (!report.completed) return Attempt::ExecutionFailed;
        if (report.executed_on != expected || !report.whole_model_placement_verified)
            return Attempt::PlacementUnconfirmed;
        if (report.bytes_written != output_bytes ||
            !same_tensor(report.output, model.output))
            return Attempt::OutputMismatch;
        destination.swap(staged);
        return Attempt::Succeeded;
    } catch (const std::bad_alloc&) {
        return Attempt::AllocationFailed;
    } catch (...) {
        return Attempt::ExecutionFailed;
    }
}

} // namespace detail

// Serialized, local-only dispatch. NPU -> explicitly permitted GPU -> explicitly
// permitted CPU. CPU preference never attempts accelerators. No session is
// fabricated, no weights are downloaded, and no output is committed on failure.
// Input may alias destination because publication happens after execution.
inline Result infer(const Request& request, const Sessions& sessions,
                    const std::vector<std::uint8_t>& input,
                    std::vector<std::uint8_t>& destination) noexcept {
    Result result{};
    std::size_t input_bytes = 0, output_bytes = 0;
    const auto& model = request.concrete;
    const auto first = index(request.preferred);
    if (first >= result.attempts.size() || model.key.empty() ||
        !concrete_bytes(model.input, input_bytes) ||
        !concrete_bytes(model.output, output_bytes) ||
        input_bytes != input.size() || input_bytes > request.max_tensor_bytes ||
        output_bytes > request.max_tensor_bytes - input_bytes)
        return result;

    result.status = Status::NoValidatedExecution;
    const std::array<const Session*, 3> candidates{sessions.npu, sessions.gpu, sessions.cpu};
    constexpr std::array<Device, 3> devices{Device::Npu, Device::Gpu, Device::Cpu};
    for (std::size_t i = first; i < devices.size(); ++i) {
        if (i != first && ((i == 1 && !request.allow_gpu_fallback) ||
                           (i == 2 && !request.allow_cpu_fallback))) continue;
        const auto outcome = detail::attempt(candidates[i], devices[i], model, input,
                                     output_bytes, destination);
        result.attempts[i] = outcome;
        if (outcome == Attempt::Succeeded) {
            result.executed_on = devices[i];
            result.status = Status::Succeeded;
            return result;
        }
    }
    return result;
}
} // namespace mtb::npu
