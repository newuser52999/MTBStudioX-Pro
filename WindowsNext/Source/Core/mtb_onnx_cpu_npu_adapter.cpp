// Copyright 2026 MTBSTUDIOX.
// Implemented against the ONNX Runtime 1.21 C++ API. Opt-in SDK dependency.
#include "mtb_onnx_cpu_npu_adapter.hpp"

#include <stdexcept>
#include <utility>

#if defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU
#include <onnxruntime_cxx_api.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <type_traits>
#include <variant>
#include <vector>
#endif

namespace mtb::npu {
namespace {

void set_error(std::string* error, const char* message) noexcept {
    if (error) {
        try { *error = message; } catch (...) { error->clear(); }
    }
}

#if defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU

Element from_onnx(ONNXTensorElementDataType type) {
    switch (type) {
        case ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT: return Element::Float32;
        case ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16: return Element::Float16;
        case ONNX_TENSOR_ELEMENT_DATA_TYPE_INT8: return Element::Int8;
        case ONNX_TENSOR_ELEMENT_DATA_TYPE_UINT8: return Element::UInt8;
        case ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32: return Element::Int32;
        case ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64: return Element::Int64;
        default: throw std::runtime_error("Unsupported ONNX tensor element type");
    }
}

ONNXTensorElementDataType to_onnx(Element type) {
    switch (type) {
        case Element::Float32: return ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT;
        case Element::Float16: return ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT16;
        case Element::Int8: return ONNX_TENSOR_ELEMENT_DATA_TYPE_INT8;
        case Element::UInt8: return ONNX_TENSOR_ELEMENT_DATA_TYPE_UINT8;
        case Element::Int32: return ONNX_TENSOR_ELEMENT_DATA_TYPE_INT32;
        case Element::Int64: return ONNX_TENSOR_ELEMENT_DATA_TYPE_INT64;
    }
    throw std::runtime_error("Unsupported requested tensor element type");
}

std::vector<std::uint8_t> load_verified_bytes(const OnnxCpuLoadOptions& options) {
    if (options.model_key.empty() || options.model_path.empty() ||
        !options.verify_artifact || options.max_model_bytes == 0 ||
        options.max_tensor_bytes == 0 || options.intra_op_threads < 0)
        throw std::runtime_error("Invalid model identity/path/verifier/budget/thread policy");
    // Reject conventional UNC/network path syntax. The application remains
    // responsible for allowing only approved local storage (including mounts).
    const auto native = options.model_path.native();
    using Char = std::filesystem::path::value_type;
    const auto slash = [](Char c) { return c == Char('/') || c == Char('\\'); };
    if (native.size() >= 2 && slash(native[0]) && slash(native[1]))
        throw std::runtime_error("Network model path is unsupported");
    if (!std::filesystem::is_regular_file(options.model_path))
        throw std::runtime_error("Model is not a regular local file");
    std::ifstream file(options.model_path, std::ios::binary | std::ios::ate);
    if (!file) throw std::runtime_error("Cannot open model file");
    const auto end = file.tellg();
    if (end <= std::streampos(0))
        throw std::runtime_error("Empty or unreadable model file");
    const auto size = static_cast<std::uintmax_t>(static_cast<std::streamoff>(end));
    if (size > options.max_model_bytes ||
        size > static_cast<std::uintmax_t>((std::numeric_limits<std::size_t>::max)()) ||
        size > static_cast<std::uintmax_t>((std::numeric_limits<std::streamsize>::max)()))
        throw std::runtime_error("Model exceeds configured byte limit");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.seekg(0, std::ios::beg);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size));
    if (!file || file.gcount() != static_cast<std::streamsize>(size) ||
        file.peek() != std::char_traits<char>::eof() || file.bad())
        throw std::runtime_error("Model changed or could not be read");
    if (!options.verify_artifact(bytes.data(), bytes.size(), options.model_key))
        throw std::runtime_error("Model artifact verification rejected");
    return bytes;
}

Ort::SessionOptions make_options(int threads) {
    Ort::SessionOptions options;
    // No EP is appended: this session uses the built-in CPU execution provider.
    // Never append an accelerator, register custom ops or accept provider options.
    if (threads > 0) options.SetIntraOpNumThreads(threads);
    options.SetInterOpNumThreads(1);
    options.SetExecutionMode(ExecutionMode::ORT_SEQUENTIAL);
    return options;
}

Tensor read_descriptor(const Ort::Session& session, bool input) {
    Ort::AllocatorWithDefaultOptions allocator;
    auto name = input ? session.GetInputNameAllocated(0, allocator)
                      : session.GetOutputNameAllocated(0, allocator);
    auto type = input ? session.GetInputTypeInfo(0) : session.GetOutputTypeInfo(0);
    if (!name || !*name || type.GetONNXType() != ONNX_TYPE_TENSOR)
        throw std::runtime_error("Model must expose ordinary named tensors");
    const auto info = type.GetTensorTypeAndShapeInfo();
    Tensor tensor{name.get(), from_onnx(info.GetElementType()), info.GetShape()};
    if (tensor.shape.size() > max_rank)
        throw std::runtime_error("Model tensor rank exceeds contract");
    for (const auto dim : tensor.shape)
        if (dim != -1 && dim <= 0)
            throw std::runtime_error("Unsupported model tensor extent");
    return tensor;
}

std::shared_ptr<Ort::Env> shared_cpu_environment() {
    // One environment per process: repeated load/unload must not repeatedly
    // initialize the runtime's global operator registries. Sessions retain it.
    static const auto env = std::make_shared<Ort::Env>(ORT_LOGGING_LEVEL_WARNING,
                                                        "mtb_onnx_cpu");
    return env;
}

struct CpuState {
    // The verified byte buffer and environment outlive the runtime session.
    // Session is destroyed first, prior to releasing the environmental resources.
    std::vector<std::uint8_t> artifact;
    std::shared_ptr<Ort::Env> env;
    Ort::Session session;
    Model metadata;
    const std::size_t max_tensor_bytes;
    std::mutex mutex;

    CpuState(std::vector<std::uint8_t> bytes, const OnnxCpuLoadOptions& options)
        : artifact(std::move(bytes)), env(shared_cpu_environment()),
          session(*env, artifact.data(), artifact.size(), make_options(options.intra_op_threads)),
          max_tensor_bytes(options.max_tensor_bytes) {
        if (session.GetInputCount() != 1 || session.GetOutputCount() != 1 ||
            session.GetOverridableInitializerCount() != 0)
            throw std::runtime_error("Only one input/output and no overridable weights supported");
        metadata = {options.model_key, read_descriptor(session, true),
                    read_descriptor(session, false)};
    }
};

// Allocate objects of the actual tensor element type. Raw caller bytes may
// be unaligned, and using a uint64_t array as float storage would unnecessarily
// rely on aliasing assumptions. ONNX Runtime's float16 wrapper is 16 bits.
using TensorStorage = std::variant<std::vector<float>, std::vector<Ort::Float16_t>,
    std::vector<std::int8_t>, std::vector<std::uint8_t>,
    std::vector<std::int32_t>, std::vector<std::int64_t>>;
static_assert(sizeof(float) == 4 && sizeof(Ort::Float16_t) == 2,
              "ONNX float tensor element sizes must match the contract");

template<class T>
TensorStorage typed_storage(std::size_t bytes) {
    static_assert(std::is_trivially_copyable<T>::value, "tensor elements must be byte-copyable");
    if (bytes % sizeof(T) != 0) throw std::runtime_error("Mis-sized tensor storage");
    return std::vector<T>(bytes / sizeof(T));
}
TensorStorage tensor_storage(Element element, std::size_t bytes) {
    switch (element) {
        case Element::Float32: return typed_storage<float>(bytes);
        case Element::Float16: return typed_storage<Ort::Float16_t>(bytes);
        case Element::Int8: return typed_storage<std::int8_t>(bytes);
        case Element::UInt8: return typed_storage<std::uint8_t>(bytes);
        case Element::Int32: return typed_storage<std::int32_t>(bytes);
        case Element::Int64: return typed_storage<std::int64_t>(bytes);
    }
    throw std::runtime_error("Unsupported tensor storage");
}
void* storage_data(TensorStorage& storage) noexcept {
    return std::visit([](auto& v) -> void* { return v.data(); }, storage);
}

RunReport run_cpu(CpuState& state, const Model& concrete,
                  const std::uint8_t* input, std::size_t input_bytes,
                  std::uint8_t* output, std::size_t output_capacity) noexcept {
    try {
        std::size_t expected_input = 0, expected_output = 0;
        if (!input || !output || concrete.key != state.metadata.key ||
            !concrete_bytes(concrete.input, expected_input) ||
            !concrete_bytes(concrete.output, expected_output) ||
            !matches(state.metadata.input, concrete.input) ||
            !matches(state.metadata.output, concrete.output) ||
            input_bytes != expected_input || output_capacity != expected_output ||
            expected_input > state.max_tensor_bytes ||
            expected_output > state.max_tensor_bytes - expected_input)
            return {};

        std::lock_guard<std::mutex> lock(state.mutex);
        // The raw byte interface need not be aligned. Use private aligned
        // buffers and preallocate the exact expected result; never hand the
        // caller's destination to ORT. Failed shape/Run leaves it untouched.
        auto in = tensor_storage(concrete.input.element, input_bytes);
        auto out = tensor_storage(concrete.output.element, expected_output);
        void* const in_data = storage_data(in);
        void* const out_data = storage_data(out);
        std::memcpy(in_data, input, input_bytes);
        const auto memory = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        auto in_value = Ort::Value::CreateTensor(memory, in_data, input_bytes,
            concrete.input.shape.data(), concrete.input.shape.size(),
            to_onnx(concrete.input.element));
        auto out_value = Ort::Value::CreateTensor(memory, out_data, expected_output,
            concrete.output.shape.data(), concrete.output.shape.size(),
            to_onnx(concrete.output.element));
        const char* in_name = concrete.input.name.c_str();
        const char* out_name = concrete.output.name.c_str();
        state.session.Run(Ort::RunOptions{nullptr}, &in_name, &in_value, 1,
                          &out_name, &out_value, 1);
        if (!out_value.IsTensor() || out_value.GetTensorRawData() != out_data ||
            out_value.GetTensorMemoryInfo().GetDeviceType() != OrtMemoryInfoDeviceType_CPU)
            return {};
        const auto actual_info = out_value.GetTensorTypeAndShapeInfo();
        Tensor actual{concrete.output.name, from_onnx(actual_info.GetElementType()),
                      actual_info.GetShape()};
        std::size_t actual_bytes = 0;
        if (!same_tensor(actual, concrete.output) ||
            !concrete_bytes(actual, actual_bytes) || actual_bytes != expected_output)
            return {};
        RunReport report{true, Device::Cpu, true, std::move(actual), actual_bytes};
        // All potentially throwing checks/metadata work precede publication.
        std::memcpy(output, out_data, actual_bytes);
        return report;
    } catch (...) {
        return {};
    }
}

#endif
} // namespace

Session create_onnx_cpu_session(const OnnxCpuLoadOptions& options,
                                std::string* out_error) noexcept {
    Session failed;
    failed.device = Device::Cpu;
    if (out_error) out_error->clear();
#if defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU
    try {
        const auto providers = Ort::GetAvailableProviders();
        if (std::find(providers.cbegin(), providers.cend(), "CPUExecutionProvider") ==
            providers.cend()) {
            failed.availability = Availability::NotDetected;
            set_error(out_error, "ONNX Runtime CPU provider unavailable");
            return failed;
        }
        // A missing/invalid model does not mean CPU hardware was not detected.
        failed.availability = Availability::Available;
        auto state = std::make_shared<CpuState>(load_verified_bytes(options), options);
        Session loaded;
        loaded.device = Device::Cpu;
        loaded.availability = Availability::Available;
        loaded.metadata = state->metadata;
        loaded.execute = [state](const Model& concrete, const std::uint8_t* input,
                                std::size_t input_size, std::uint8_t* output,
                                std::size_t output_size) {
            return run_cpu(*state, concrete, input, input_size, output, output_size);
        };
        loaded.initialized = true;
        return loaded;
    } catch (const std::exception& error) {
        set_error(out_error, error.what());
    } catch (...) {
        set_error(out_error, "ONNX CPU session initialization failed");
    }
#else
    (void)options;
    set_error(out_error, "ONNX CPU adapter was not enabled at build time");
#endif
    return failed;
}

} // namespace mtb::npu
