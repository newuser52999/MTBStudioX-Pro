// Copyright 2026 MTBSTUDIOX
#include "mtb_npu_tensor_inference.hpp"

#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <utility>

namespace {
using namespace mtb::npu;
using Bytes = std::vector<std::uint8_t>;
int checks = 0;
int failures = 0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { ++failures; \
    std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #__VA_ARGS__); } } while (false)

Request request() {
    return {{"local-test-model@fixture-v1", {"input", Element::UInt8, {1, 4}},
             {"output", Element::UInt8, {1, 4}}}, Device::Npu, false, true, 8};
}

Session session(Device device, int& calls, unsigned add = 1) {
    // Test-only model: real CPU arithmetic on bytes for all fixture routes.
    // NPU/GPU reports are simulated, never hardware test evidence.
    Session s{device, Availability::Available, true, request().concrete, {}};
    s.execute = [device, &calls, add](
        const Model& model, const std::uint8_t* in, std::size_t n,
        std::uint8_t* out, std::size_t capacity) {
        ++calls;
        if (n != capacity) return RunReport{};
        for (std::size_t i = 0; i < n; ++i)
            out[i] = static_cast<std::uint8_t>((static_cast<unsigned>(in[i]) + add) % 256U);
        return RunReport{true, device, true, model.output, capacity};
    };
    return s;
}

void preflight() {
    const Bytes src{1, 2, 3, 255};
    const Bytes old{99, 98};
    int calls = 0;
    const auto n = session(Device::Npu, calls);
    const auto c = session(Device::Cpu, calls);
    auto r = request();
    const auto reject = [&](const Request& invalid, const Bytes& in) {
        Bytes dst = old;
        const auto x = infer(invalid, {&n, nullptr, &c}, in, dst);
        CHECK(x.status == Status::InvalidRequest);
        CHECK(x.executed_on == Device::None);
        CHECK(x.attempts == std::array<Attempt, 3>{Attempt::NotTried, Attempt::NotTried,
                                                  Attempt::NotTried});
        CHECK(dst == old);
        CHECK(calls == 0);
    };

    r.concrete.key.clear(); reject(r, src);
    r = request(); r.concrete.input.name.clear(); reject(r, src);
    r = request(); r.concrete.output.name.clear(); reject(r, src);
    r = request(); r.concrete.input.shape = {1, -1}; reject(r, src);
    r = request(); r.concrete.output.shape = {0, 4}; reject(r, src);
    r = request(); r.concrete.output.shape = {-2}; reject(r, src);
    r = request(); r.concrete.output.shape.assign(max_rank + 1, 1); reject(r, src);
    r = request(); r.concrete.output.shape = {(std::numeric_limits<std::int64_t>::max)(), 8};
    reject(r, src);
    r = request(); r.concrete.output.element = static_cast<Element>(99); reject(r, src);
    r = request(); r.concrete.input.element = Element::Float32; reject(r, src);
    r = request(); r.max_tensor_bytes = 0; reject(r, src);
    r = request(); r.max_tensor_bytes = 3; reject(r, src);
    r = request(); r.max_tensor_bytes = 7; reject(r, src);
    r = request(); r.preferred = Device::None; reject(r, src);
    r = request(); r.preferred = static_cast<Device>(99); reject(r, src);
    r = request(); reject(r, Bytes{1, 2, 3}); reject(r, Bytes{1, 2, 3, 4, 5});

    for (const auto type : {Element::Float32, Element::Float16, Element::Int8,
                            Element::UInt8, Element::Int32, Element::Int64}) {
        Tensor scalar{"scalar", type, {}};
        std::size_t bytes = 999;
        CHECK(concrete_bytes(scalar, bytes));
        CHECK(bytes == element_bytes(type));
    }
    std::size_t unchanged = 123;
    CHECK(!concrete_bytes({"bad", Element::Int8, {0}}, unchanged));
    CHECK(unchanged == 123);
    CHECK(element_bytes(static_cast<Element>(99)) == 0);
}

void availability_and_policy() {
    const Bytes src{1, 2, 3, 255};
    const Bytes expected{2, 3, 4, 0};
    const Bytes old{42};
    int nc = 0, gc = 0, cc = 0;
    auto n = session(Device::Npu, nc, 2);
    auto g = session(Device::Gpu, gc, 3);
    auto c = session(Device::Cpu, cc);
    Bytes dst = old;
    auto r = request();

    auto x = infer(r, {}, src, dst);
    CHECK(x.status == Status::NoValidatedExecution);
    CHECK(x.executed_on == Device::None);
    CHECK(x.attempts[0] == Attempt::Unavailable);
    CHECK(x.attempts[1] == Attempt::NotTried);
    CHECK(x.attempts[2] == Attempt::Unavailable);
    CHECK(dst == old);

    n.availability = Availability::Unknown;
    x = infer(r, {&n, &g, &c}, src, dst);
    CHECK(x.status == Status::Succeeded && x.executed_on == Device::Cpu);
    CHECK(x.attempts[0] == Attempt::Unavailable && x.attempts[2] == Attempt::Succeeded);
    CHECK(nc == 0 && gc == 0 && cc == 1);
    CHECK(dst == expected);

    dst = old;
    n.availability = Availability::NotDetected;
    r.allow_cpu_fallback = false;
    x = infer(r, {&n, &g, &c}, src, dst);
    CHECK(x.status == Status::NoValidatedExecution && dst == old);
    CHECK(x.attempts[2] == Attempt::NotTried && cc == 1);

    r.allow_gpu_fallback = true;
    x = infer(r, {&n, &g, &c}, src, dst);
    CHECK(x.status == Status::Succeeded && x.executed_on == Device::Gpu);
    CHECK(dst == Bytes({4, 5, 6, 2}));
    CHECK(nc == 0 && gc == 1 && cc == 1);

    n.availability = Availability::Available;
    r.allow_cpu_fallback = true;
    x = infer(r, {&n, &g, &c}, src, dst);
    CHECK(x.status == Status::Succeeded && x.executed_on == Device::Npu);
    CHECK(x.attempts[1] == Attempt::NotTried && x.attempts[2] == Attempt::NotTried);
    CHECK(dst == Bytes({3, 4, 5, 1}));
    CHECK(nc == 1 && gc == 1 && cc == 1);

    r.preferred = Device::Cpu;
    x = infer(r, {&n, &g, &c}, src, dst);
    CHECK(x.status == Status::Succeeded && x.executed_on == Device::Cpu);
    CHECK(nc == 1 && gc == 1 && cc == 2 && dst == expected);
    CHECK(x.attempts[0] == Attempt::NotTried && x.attempts[1] == Attempt::NotTried);

    r.preferred = Device::Gpu;
    g.availability = Availability::Unknown;
    x = infer(r, {&n, &g, &c}, src, dst);
    CHECK(x.status == Status::Succeeded && x.executed_on == Device::Cpu);
    CHECK(nc == 1 && gc == 1 && cc == 3 && dst == expected);
    CHECK(x.attempts[0] == Attempt::NotTried && x.attempts[1] == Attempt::Unavailable);
}

void metadata_validation() {
    const Bytes src{1, 2, 3, 255};
    const Bytes old{17, 20};
    auto r = request();
    r.allow_cpu_fallback = false;
    int calls = 0;
    const auto n = session(Device::Npu, calls);
    const auto reject = [&](const Session& invalid, Attempt error) {
        Bytes dst = old;
        const auto x = infer(r, {&invalid, nullptr, nullptr}, src, dst);
        CHECK(x.status == Status::NoValidatedExecution);
        CHECK(x.executed_on == Device::None && x.attempts[0] == error);
        CHECK(dst == old && calls == 0);
    };
    auto bad = n;
    bad.device = Device::Cpu; reject(bad, Attempt::InvalidSession);
    bad = n; bad.initialized = false; reject(bad, Attempt::InvalidSession);
    bad = n; bad.execute = {}; reject(bad, Attempt::InvalidSession);
    bad = n; bad.metadata.key += "-other"; reject(bad, Attempt::ModelMismatch);
    bad = n; bad.metadata.input.name = "other"; reject(bad, Attempt::ModelMismatch);
    bad = n; bad.metadata.output.name = "other"; reject(bad, Attempt::ModelMismatch);
    bad = n; bad.metadata.input.element = Element::Int8; reject(bad, Attempt::ModelMismatch);
    bad = n; bad.metadata.output.element = Element::Int8; reject(bad, Attempt::ModelMismatch);
    bad = n; bad.metadata.input.shape = {4}; reject(bad, Attempt::ModelMismatch);
    bad = n; bad.metadata.output.shape = {1, 3}; reject(bad, Attempt::ModelMismatch);
    bad = n; bad.metadata.output.shape = {1, -2}; reject(bad, Attempt::ModelMismatch);
    bad = n; bad.metadata.input.shape = {0, 4}; reject(bad, Attempt::ModelMismatch);

    auto dynamic = n;
    dynamic.metadata.input.shape = {-1, 4};
    dynamic.metadata.output.shape = {1, -1};
    Bytes dst = old;
    const auto x = infer(r, {&dynamic, nullptr, nullptr}, src, dst);
    CHECK(x.status == Status::Succeeded && x.executed_on == Device::Npu);
    CHECK(calls == 1 && dst == Bytes({2, 3, 4, 0}));
}

void transaction_and_fallback() {
    const Bytes src{1, 2, 3, 255};
    const Bytes old{7, 9};
    const Bytes expected{2, 3, 4, 0};
    auto r = request();
    int nc = 0, cc = 0;
    auto n = session(Device::Npu, nc);
    auto c = session(Device::Cpu, cc);
    for (int failure = 0; failure < 10; ++failure) {
        n.execute = [failure, &nc](const Model& model, const std::uint8_t*,
                                  std::size_t, std::uint8_t* out, std::size_t cap) {
            ++nc;
            std::fill_n(out, cap, std::uint8_t{222});
            RunReport report{true, Device::Npu, true, model.output, cap};
            switch (failure) {
                case 0: report.completed = false; break;
                case 1: report.executed_on = Device::Cpu; break;
                case 2: report.whole_model_placement_verified = false; break;
                case 3: report.bytes_written = cap - 1; break;
                case 4: report.output.shape = {4}; break;
                case 5: report.output.element = Element::Int8; break;
                case 6: report.output.name = "different"; break;
                case 7: throw std::runtime_error("provider failure");
                case 8: throw std::bad_alloc();
                case 9: report.bytes_written = cap + 1; break;
            }
            return report;
        };
        const Attempt codes[] = {Attempt::ExecutionFailed, Attempt::PlacementUnconfirmed,
            Attempt::PlacementUnconfirmed, Attempt::OutputMismatch, Attempt::OutputMismatch,
            Attempt::OutputMismatch, Attempt::OutputMismatch, Attempt::ExecutionFailed,
            Attempt::AllocationFailed, Attempt::OutputMismatch};
        Bytes dst = old;
        r.allow_cpu_fallback = false;
        auto x = infer(r, {&n, nullptr, &c}, src, dst);
        CHECK(x.status == Status::NoValidatedExecution);
        CHECK(x.executed_on == Device::None && x.attempts[0] == codes[failure]);
        CHECK(x.attempts[2] == Attempt::NotTried && dst == old);

        r.allow_cpu_fallback = true;
        x = infer(r, {&n, nullptr, &c}, src, dst);
        CHECK(x.status == Status::Succeeded && x.executed_on == Device::Cpu);
        CHECK(x.attempts[0] == codes[failure] && x.attempts[2] == Attempt::Succeeded);
        CHECK(dst == expected);

        // Input and output vectors may alias, even after a failed NPU write.
        dst = src;
        x = infer(r, {&n, nullptr, &c}, dst, dst);
        CHECK(x.executed_on == Device::Cpu && dst == expected);
    }
    CHECK(nc == 30 && cc == 20);

    // CPU session for a different artifact must not be used as fallback.
    c.metadata.key = "wrong-model";
    Bytes dst = old;
    auto x = infer(r, {&n, nullptr, &c}, src, dst);
    CHECK(x.status == Status::NoValidatedExecution && x.attempts[2] == Attempt::ModelMismatch);
    CHECK(dst == old && cc == 20);

    c.metadata = r.concrete;
    c.execute = [&cc](const Model&, const std::uint8_t*, std::size_t,
                       std::uint8_t* out, std::size_t capacity) {
        ++cc; std::fill_n(out, capacity, std::uint8_t{88}); return RunReport{};
    };
    x = infer(r, {&n, nullptr, &c}, src, dst);
    CHECK(x.status == Status::NoValidatedExecution && x.attempts[2] == Attempt::ExecutionFailed);
    CHECK(dst == old && cc == 21);
}

void scalar_and_distinct_sizes() {
    auto r = request();
    r.preferred = Device::Cpu;
    r.concrete.input = {"scalar", Element::UInt8, {}};
    r.concrete.output = {"expanded", Element::UInt8, {2, 2}};
    r.max_tensor_bytes = 5;
    Session cpu{Device::Cpu, Availability::Available, true, r.concrete, {}};
    cpu.execute = [](const Model& model, const std::uint8_t* in, std::size_t n,
                     std::uint8_t* out, std::size_t capacity) {
        if (n != 1 || capacity != 4) return RunReport{};
        std::fill_n(out, capacity, in[0]);
        return RunReport{true, Device::Cpu, true, model.output, capacity};
    };
    Bytes dst;
    const auto x = infer(r, {nullptr, nullptr, &cpu}, Bytes{73}, dst);
    CHECK(x.status == Status::Succeeded && x.executed_on == Device::Cpu);
    CHECK(dst == Bytes({73, 73, 73, 73}));
}
} // namespace
int main() {
    preflight();
    availability_and_policy();
    metadata_validation();
    transaction_and_fallback();
    scalar_and_distinct_sizes();
    std::printf("NPU tensor inference portable: %d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
