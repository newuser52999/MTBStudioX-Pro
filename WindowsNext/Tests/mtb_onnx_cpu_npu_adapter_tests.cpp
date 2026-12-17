// Copyright 2026 MTBSTUDIOX.
// Test real CPU inference using original, tiny generated ONNX Neg fixtures.
// No external model download. The default/disabled path also builds without SDK.
#include "mtb_onnx_cpu_npu_adapter.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {
using namespace mtb::npu;
using Bytes = std::vector<std::uint8_t>;
int checks = 0;
int failures = 0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { ++failures; \
    std::cerr << "FAIL " << __LINE__ << ": " << #__VA_ARGS__ << '\n'; } } while (false)

// Minimal protobuf encoder for our own ONNX test graph. Field numbers follow
// public ONNX ModelProto/GraphProto/NodeProto/ValueInfoProto definitions.
void varint(Bytes& b, std::uint64_t v) {
    while (v >= 128) {
        b.push_back(static_cast<std::uint8_t>((v & 127U) | 128U));
        v >>= 7U;
    }
    b.push_back(static_cast<std::uint8_t>(v));
}
void integer(Bytes& b, unsigned field, std::uint64_t v) {
    varint(b, std::uint64_t{field} << 3); varint(b, v);
}
void message(Bytes& b, unsigned field, const Bytes& payload) {
    varint(b, (std::uint64_t{field} << 3) | 2U);
    varint(b, payload.size()); b.insert(b.end(), payload.begin(), payload.end());
}
void string_field(Bytes& b, unsigned field, const std::string& s) {
    message(b, field, Bytes(s.begin(), s.end()));
}
Bytes info(const std::string& name, bool dynamic, unsigned element = 1) {
    Bytes d1, d2, shape, tensor, type, result;
    if (dynamic) string_field(d1, 2, "batch"); else integer(d1, 1, 2);
    integer(d2, 1, 2);
    message(shape, 1, d1); message(shape, 1, d2);
    integer(tensor, 1, element); message(tensor, 2, shape);
    message(type, 1, tensor); string_field(result, 1, name); message(result, 2, type);
    return result;
}
Bytes neg_model(bool dynamic, unsigned element = 1, bool two_outputs = false) {
    Bytes node, node2, graph, opset, model;
    string_field(node, 1, "input"); string_field(node, 2, "output");
    string_field(node, 4, element == 9 ? "Identity" : "Neg");
    message(graph, 1, node); string_field(graph, 2, "mtb_test");
    message(graph, 11, info("input", dynamic, element));
    message(graph, 12, info("output", dynamic, element));
    if (two_outputs) {
        string_field(node2, 1, "output"); string_field(node2, 2, "output2");
        string_field(node2, 4, "Identity");
        message(graph, 1, node2); message(graph, 12, info("output2", dynamic, element));
    }
    integer(opset, 2, 13);
    integer(model, 1, 8); string_field(model, 2, "MTBSTUDIOX");
    message(model, 7, graph); message(model, 8, opset);
    return model;
}

void write_fixture(const std::filesystem::path& p, const Bytes& data) {
    std::ofstream file(p, std::ios::binary | std::ios::trunc);
    file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!file) throw std::runtime_error("Cannot write test fixture");
}

OnnxCpuLoadOptions options(const std::filesystem::path& p, const Bytes& exact) {
    OnnxCpuLoadOptions o{};
    o.model_key = "mtb-original-neg-fixture";
    o.model_path = p;
    o.intra_op_threads = 1;
    // Exact byte comparison to our known, self-contained fixture. Production
    // must use a real trusted artifact verification policy, not this fixture.
    o.verify_artifact = [exact](const std::uint8_t* data, std::size_t n,
                               const std::string& key) {
        return key == "mtb-original-neg-fixture" && n == exact.size() &&
            std::equal(exact.begin(), exact.end(), data);
    };
    return o;
}

template<class T, std::size_t N>
Bytes byte_copy(const std::array<T, N>& values) {
    Bytes bytes(sizeof(T) * N);
    std::memcpy(bytes.data(), values.data(), bytes.size());
    return bytes;
}

void failed_loads(const std::filesystem::path& p, const Bytes& bytes) {
    const auto expect_failed = [](const OnnxCpuLoadOptions& o) {
        std::string error;
        const auto s = create_onnx_cpu_session(o, &error);
        CHECK(!s.initialized);
        CHECK(s.device == Device::Cpu);
        CHECK(!s.execute);
        CHECK(!error.empty());
    };
    expect_failed({});
    auto o = options(p, bytes);
    o.model_path.clear(); expect_failed(o);
    o = options(p, bytes); o.model_path += ".missing"; expect_failed(o);
    o = options(p, bytes); o.verify_artifact = {}; expect_failed(o);
    o = options(p, bytes); o.model_key.clear(); expect_failed(o);
    o = options(p, bytes); o.model_key += "-wrong"; expect_failed(o);
    o = options(p, bytes); o.intra_op_threads = -1; expect_failed(o);
    o = options(p, bytes); o.max_model_bytes = bytes.size() - 1; expect_failed(o);
    o = options(p, bytes); o.max_tensor_bytes = 0; expect_failed(o);
    o = options(p, bytes); o.verify_artifact = [](const std::uint8_t*, std::size_t,
                                               const std::string&) -> bool {
        throw std::runtime_error("verifier rejected");
    }; expect_failed(o);
}

#if defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU
void run_tests(const std::filesystem::path& path, const Bytes& bytes, bool dynamic) {
    std::string error;
    auto s = create_onnx_cpu_session(options(path, bytes), &error);
    CHECK(s.initialized && s.execute && error.empty());
    if (!s.initialized) { std::cerr << error << '\n'; return; }
    CHECK(s.device == Device::Cpu && s.availability == Availability::Available);
    CHECK(s.metadata.input.name == "input" && s.metadata.output.name == "output");
    CHECK(s.metadata.input.element == Element::Float32 && s.metadata.output.element == Element::Float32);
    const std::vector<std::int64_t> expected_shape{dynamic ? -1 : 2, 2};
    CHECK(s.metadata.input.shape == expected_shape && s.metadata.output.shape == expected_shape);

    Request r;
    r.concrete = s.metadata;
    r.concrete.input.shape = {2, 2}; r.concrete.output.shape = {2, 2};
    r.preferred = Device::Cpu;
    r.max_tensor_bytes = 32;
    const auto input = byte_copy(std::array<float, 4>{1.5F, -2.25F, 3.0F, -4.5F});
    const auto expected = byte_copy(std::array<float, 4>{-1.5F, 2.25F, -3.0F, 4.5F});
    const Bytes old{33, 44};
    Bytes result = old;
    auto x = infer(r, {nullptr, nullptr, &s}, input, result);
    CHECK(x.status == Status::Succeeded && x.executed_on == Device::Cpu);
    CHECK(x.attempts[2] == Attempt::Succeeded && result == expected);
    CHECK(x.attempts[0] == Attempt::NotTried && x.attempts[1] == Attempt::NotTried);

    // Actual fallback execution, not a metadata-only status.
    r.preferred = Device::Npu;
    r.allow_cpu_fallback = true;
    result = old;
    x = infer(r, {nullptr, nullptr, &s}, input, result);
    CHECK(x.status == Status::Succeeded && x.executed_on == Device::Cpu);
    CHECK(x.attempts[0] == Attempt::Unavailable && x.attempts[2] == Attempt::Succeeded);
    CHECK(result == expected);
    r.allow_cpu_fallback = false;
    result = old;
    x = infer(r, {nullptr, nullptr, &s}, input, result);
    CHECK(x.status == Status::NoValidatedExecution && result == old);
    CHECK(x.attempts[2] == Attempt::NotTried);

    r.preferred = Device::Cpu;
    result = input;
    x = infer(r, {nullptr, nullptr, &s}, result, result);
    CHECK(x.status == Status::Succeeded && result == expected);

    // Exercise the adapter directly as well as the public infer boundary.
    auto reject = [&](const Model& model, const std::uint8_t* in, std::size_t n,
                      std::size_t cap) {
        Bytes dst(64, 0xA5);
        const auto report = s.execute(model, in, n, dst.data(), cap);
        CHECK(!report.completed && report.executed_on == Device::None);
        CHECK(!report.whole_model_placement_verified && report.bytes_written == 0);
        CHECK(std::all_of(dst.begin(), dst.end(), [](std::uint8_t c) { return c == 0xA5; }));
    };
    reject(r.concrete, nullptr, 0, 16);
    reject(r.concrete, input.data(), 15, 16);
    reject(r.concrete, input.data(), 16, 15);
    reject(r.concrete, input.data(), 16, 17);
    auto wrong = r.concrete; wrong.key += "-other";
    reject(wrong, input.data(), 16, 16);
    wrong = r.concrete; wrong.input.element = Element::Int32;
    reject(wrong, input.data(), 16, 16);
    wrong = r.concrete; wrong.output.name = "other";
    reject(wrong, input.data(), 16, 16);
    wrong = r.concrete; wrong.output.shape = {3, 2};
    reject(wrong, input.data(), 16, 24); // Dynamic fixture: real runtime rejects shape mismatch.
    wrong = r.concrete; wrong.input.shape = {(std::numeric_limits<std::int64_t>::max)(), 2};
    reject(wrong, input.data(), 16, 16);

    auto small = options(path, bytes);
    small.max_tensor_bytes = 31;
    auto small_session = create_onnx_cpu_session(small);
    CHECK(small_session.initialized);
    result = old;
    x = infer(r, {nullptr, nullptr, &small_session}, input, result);
    CHECK(x.status == Status::NoValidatedExecution && x.attempts[2] == Attempt::ExecutionFailed);
    CHECK(result == old);

    // The executable owns the initialized ORT state through shared ownership.
    auto execute_copy = s.execute;
    s = Session{};
    Bytes direct(16, 0xA5);
    const auto report = execute_copy(r.concrete, input.data(), input.size(),
                                     direct.data(), direct.size());
    CHECK(report.completed && report.executed_on == Device::Cpu &&
          report.whole_model_placement_verified);
    CHECK(report.bytes_written == direct.size() && same_tensor(report.output, r.concrete.output));
    CHECK(direct == expected);
}

void int64_and_unaligned(const std::filesystem::path& directory) {
    const auto bytes = neg_model(false, 7); // ONNX INT64
    const auto file = directory / "mtb_int64_neg.onnx";
    write_fixture(file, bytes);
    std::string error;
    const auto s = create_onnx_cpu_session(options(file, bytes), &error);
    CHECK(s.initialized && s.execute && error.empty());
    if (!s.initialized) return;
    CHECK(s.metadata.input.element == Element::Int64 && s.metadata.output.element == Element::Int64);
    const auto src = byte_copy(std::array<std::int64_t, 4>{-5, 100, -32, 20000000000LL});
    const auto expected = byte_copy(std::array<std::int64_t, 4>{5, -100, 32, -20000000000LL});
    Bytes in(src.size() + 1, 0xA5);
    Bytes out(src.size() + 2, 0xA5);
    std::copy(src.begin(), src.end(), in.begin() + 1);
    const auto report = s.execute(s.metadata, in.data() + 1, src.size(),
                                  out.data() + 1, src.size());
    CHECK(report.completed && report.executed_on == Device::Cpu && report.whole_model_placement_verified);
    CHECK(report.bytes_written == src.size());
    CHECK(std::equal(expected.begin(), expected.end(), out.begin() + 1));
    CHECK(out.front() == 0xA5 && out.back() == 0xA5);
}

void invalid_models(const std::filesystem::path& directory) {
    const std::array<Bytes, 3> invalid{Bytes{0, 1, 2, 3}, neg_model(false, 9),
                                       neg_model(false, 1, true)};
    for (std::size_t i = 0; i < invalid.size(); ++i) {
        const auto file = directory / ("invalid_" + std::to_string(i) + ".onnx");
        write_fixture(file, invalid[i]);
        std::string error;
        const auto s = create_onnx_cpu_session(options(file, invalid[i]), &error);
        CHECK(!s.initialized && !s.execute && !error.empty());
        CHECK(s.device == Device::Cpu && s.availability == Availability::Available);
    }
}
#endif
} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::cerr << "Supply an isolated writable test fixture directory\n";
        return 2;
    }
    try {
        const std::filesystem::path dir(argv[1]);
        std::filesystem::create_directories(dir);
        auto bytes = neg_model(false);
        const auto static_path = dir / "mtb_cpu_test_static.onnx";
        write_fixture(static_path, bytes);
        failed_loads(static_path, bytes);
#if defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU
        run_tests(static_path, bytes, false);
        auto dynamic = neg_model(true);
        const auto dynamic_path = dir / "mtb_cpu_test_dynamic.onnx";
        write_fixture(dynamic_path, dynamic);
        run_tests(dynamic_path, dynamic, true);
        int64_and_unaligned(dir);
        invalid_models(dir);
        std::cout << "Real ONNX Runtime CPU tests: ";
#else
        std::string error;
        const auto s = create_onnx_cpu_session(options(static_path, bytes), &error);
        CHECK(!s.initialized && !s.execute && s.availability == Availability::Unknown);
        CHECK(!error.empty());
        std::cout << "Disabled SDK fallback tests (no inference): ";
#endif
        std::cout << checks - failures << '/' << checks << " checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n'; return 2;
    }
    return failures == 0 ? 0 : 1;
}
