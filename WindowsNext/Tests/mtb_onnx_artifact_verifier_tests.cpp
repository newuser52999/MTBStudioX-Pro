// Copyright 2026 MTBSTUDIOX.
// Real SHA-256 known-vector checks and optional live #87 CPU adapter integration.
#include "mtb_onnx_artifact_verifier.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <utility>
#include <vector>

namespace {
using namespace mtb::npu;
using Bytes = std::vector<std::uint8_t>;
int checks = 0, failures = 0;
#define CHECK(...) do { ++checks; if (!(__VA_ARGS__)) { ++failures; \
    std::cerr << "FAIL " << __LINE__ << ": " << #__VA_ARGS__ << '\n'; } } while(false)

ApprovedOnnxArtifact approved(const std::string& key, const std::string& hash,
                              std::size_t size) {
    return {key, hash, size, true, true, true, true, true};
}

constexpr const char* abc_sha =
    "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
constexpr const char* million_sha =
    "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0";

void invalid_manifest_and_policy() {
    const auto reject = [](const ApprovedOnnxArtifact& a, ArtifactVerifierStatus status) {
        const auto result = make_approved_onnx_verifier(a);
        CHECK(result.status == status);
        CHECK(!result.verify);
    };
    reject({}, ArtifactVerifierStatus::InvalidManifest);
    const auto valid = approved("key", abc_sha, 3);
    auto bad = valid;
    bad.expected_bytes = 0; reject(bad, ArtifactVerifierStatus::InvalidManifest);
    bad = valid; bad.model_key.clear(); reject(bad, ArtifactVerifierStatus::InvalidManifest);
    bad = valid; bad.sha256_hex.pop_back(); reject(bad, ArtifactVerifierStatus::InvalidManifest);
    bad = valid; bad.sha256_hex += "0"; reject(bad, ArtifactVerifierStatus::InvalidManifest);
    bad = valid; bad.sha256_hex[0] = 'g'; reject(bad, ArtifactVerifierStatus::InvalidManifest);
    bad = valid; bad.sha256_hex[1] = ' '; reject(bad, ArtifactVerifierStatus::InvalidManifest);
    bad = valid; bad.sha256_hex[1] = '\0'; reject(bad, ArtifactVerifierStatus::InvalidManifest);
    bad = valid; bad.local_inference_approved = false; reject(bad, ArtifactVerifierStatus::UnapprovedArtifact);
    bad = valid; bad.self_contained_verified = false; reject(bad, ArtifactVerifierStatus::UnapprovedArtifact);
    bad = valid; bad.custom_ops_absent_verified = false; reject(bad, ArtifactVerifierStatus::UnapprovedArtifact);
    bad = valid; bad.external_dependencies_absent_verified = false; reject(bad, ArtifactVerifierStatus::UnapprovedArtifact);
    bad = valid; bad.commercial_use_approved = false; reject(bad, ArtifactVerifierStatus::UnapprovedArtifact);
}

#if defined(MTB_ENABLE_MODEL_SHA256) && MTB_ENABLE_MODEL_SHA256
void known_vectors() {
    auto a = approved("fixture-abc", abc_sha, 3);
    auto result = make_approved_onnx_verifier(a);
    CHECK(result.status == ArtifactVerifierStatus::Ready && result.verify);
    if (!result.verify) return;
    const Bytes src{'a', 'b', 'c'};
    Bytes altered = src;
    altered[1] = 'd';
    CHECK(result.verify(src.data(), src.size(), a.model_key));
    CHECK(!result.verify(altered.data(), altered.size(), a.model_key));
    CHECK(!result.verify(src.data(), 2, a.model_key));
    CHECK(!result.verify(src.data(), 4, a.model_key)); // preflight rejects before dereference
    CHECK(!result.verify(nullptr, 3, a.model_key));
    CHECK(!result.verify(src.data(), src.size(), "fixture-other"));
    // Approval is captured, not referenced; later mutation/destruction of the
    // input descriptor cannot substitute the artifact approved by the caller.
    a.model_key = "changed"; a.sha256_hex.assign(64, '0');
    a.expected_bytes = 1; a.local_inference_approved = false;
    CHECK(result.verify(src.data(), 3, "fixture-abc"));
    CHECK(!result.verify(src.data(), 3, "changed"));

    auto upper = approved("key", abc_sha, 3);
    for (auto& c : upper.sha256_hex)
        if (c >= 'a' && c <= 'f') c = static_cast<char>(c - 'a' + 'A');
    auto upper_result = make_approved_onnx_verifier(upper);
    CHECK(upper_result.status == ArtifactVerifierStatus::Ready && upper_result.verify);
    CHECK(upper_result.verify && upper_result.verify(src.data(), 3, "key"));

    const auto long_approval = approved("million-a", million_sha, 1000000);
    auto long_hash = make_approved_onnx_verifier(long_approval);
    CHECK(long_hash.status == ArtifactVerifierStatus::Ready && long_hash.verify);
    Bytes million(long_approval.expected_bytes, static_cast<std::uint8_t>('a'));
    CHECK(long_hash.verify && long_hash.verify(million.data(), million.size(), "million-a"));
    million.back() = static_cast<std::uint8_t>('b');
    CHECK(long_hash.verify && !long_hash.verify(million.data(), million.size(), "million-a"));

    auto wrong_digest = approved("wrong", std::string(64, '0'), 3);
    auto wrong = make_approved_onnx_verifier(wrong_digest);
    CHECK(wrong.status == ArtifactVerifierStatus::Ready && wrong.verify);
    CHECK(wrong.verify && !wrong.verify(src.data(), 3, "wrong"));
}
#endif

#if defined(MTB_ENABLE_MODEL_SHA256) && MTB_ENABLE_MODEL_SHA256 && \
    defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU
// Exact original self-contained float32 Neg graph generated by PR #87 tests.
// It is the project's own 103-byte fixture, not a downloaded model. Known
// digest was independently calculated from the original fixture with sha256sum.
constexpr std::array<std::uint8_t, 103> fixture{
    0x08, 0x08, 0x12, 0x0a, 0x4d, 0x54, 0x42, 0x53, 0x54, 0x55, 0x44, 0x49,
    0x4f, 0x58, 0x3a, 0x53, 0x0a, 0x14, 0x0a, 0x05, 0x69, 0x6e, 0x70, 0x75,
    0x74, 0x12, 0x06, 0x6f, 0x75, 0x74, 0x70, 0x75, 0x74, 0x22, 0x03, 0x4e,
    0x65, 0x67, 0x12, 0x08, 0x6d, 0x74, 0x62, 0x5f, 0x74, 0x65, 0x73, 0x74,
    0x5a, 0x17, 0x0a, 0x05, 0x69, 0x6e, 0x70, 0x75, 0x74, 0x12, 0x0e, 0x0a,
    0x0c, 0x08, 0x01, 0x12, 0x08, 0x0a, 0x02, 0x08, 0x02, 0x0a, 0x02, 0x08,
    0x02, 0x62, 0x18, 0x0a, 0x06, 0x6f, 0x75, 0x74, 0x70, 0x75, 0x74, 0x12,
    0x0e, 0x0a, 0x0c, 0x08, 0x01, 0x12, 0x08, 0x0a, 0x02, 0x08, 0x02, 0x0a,
    0x02, 0x08, 0x02, 0x42, 0x02, 0x10, 0x0d,
};
constexpr const char* fixture_sha =
    "085af629eb9a840204388a3fc291c34e7735c2c90f7c8e8ccc177b31ea35d39c";

void write_bytes(const std::filesystem::path& file, const Bytes& bytes) {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    if (!out) throw std::runtime_error("Could not write model fixture");
}

template<class T, std::size_t N>
Bytes byte_copy(const std::array<T, N>& values) {
    Bytes b(sizeof(T) * N);
    std::memcpy(b.data(), values.data(), b.size());
    return b;
}

void actual_cpu_integration(const std::filesystem::path& dir) {
    std::filesystem::create_directories(dir);
    const auto file = dir / "approved_neg.onnx";
    const Bytes original(fixture.begin(), fixture.end());
    write_bytes(file, original);
    const auto a = approved("reviewed-mtb-neg", fixture_sha, original.size());
    auto v = make_approved_onnx_verifier(a);
    CHECK(v.status == ArtifactVerifierStatus::Ready && v.verify);
    if (!v.verify) return;
    CHECK(v.verify(original.data(), original.size(), a.model_key));
    OnnxCpuLoadOptions o;
    o.model_key = a.model_key;
    o.model_path = file;
    o.intra_op_threads = 1;
    o.max_model_bytes = original.size();
    o.verify_artifact = v.verify;
    std::string error;
    auto s = create_onnx_cpu_session(o, &error);
    CHECK(s.initialized && s.execute && error.empty());
    if (!s.initialized) {
        std::cerr << "Live session: " << error << '\n'; return;
    }
    const auto input = byte_copy(std::array<float, 4>{1, 2, -3, 4});
    const auto expected = byte_copy(std::array<float, 4>{-1, -2, 3, -4});
    Request request;
    request.concrete = s.metadata;
    request.preferred = Device::Npu;
    request.allow_cpu_fallback = true;
    Bytes output{0xA5};
    const auto x = infer(request, {nullptr, nullptr, &s}, input, output);
    CHECK(x.status == Status::Succeeded && x.executed_on == Device::Cpu);
    CHECK(x.attempts[0] == Attempt::Unavailable && x.attempts[2] == Attempt::Succeeded);
    CHECK(output == expected);
    // Same-length modified file and wrong model key must be rejected before
    // model parsing. The already-loaded approved byte buffer remains usable.
    auto modified = original;
    modified.back() ^= 1U;
    write_bytes(file, modified);
    const auto tampered = create_onnx_cpu_session(o, &error);
    CHECK(!tampered.initialized && !tampered.execute);
    CHECK(error.find("verification rejected") != std::string::npos);
    output.clear();
    CHECK(infer(request, {nullptr, nullptr, &s}, input, output).status == Status::Succeeded);
    CHECK(output == expected);
    write_bytes(file, original);
    o.model_key = "different-key";
    const auto wrong = create_onnx_cpu_session(o, &error);
    CHECK(!wrong.initialized && !wrong.execute);
    CHECK(error.find("verification rejected") != std::string::npos);
}
#endif
} // namespace

int main(int argc, char** argv) {
    invalid_manifest_and_policy();
#if defined(MTB_ENABLE_MODEL_SHA256) && MTB_ENABLE_MODEL_SHA256
    known_vectors();
#if defined(MTB_ENABLE_ONNX_CPU) && MTB_ENABLE_ONNX_CPU
    if (argc != 2) { std::cerr << "Supply test fixture directory\n"; return 2; }
    try { actual_cpu_integration(argv[1]); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 2; }
    std::cout << "SHA-256 + real ONNX Runtime CPU integration: ";
#else
    (void)argc; (void)argv;
    std::cout << "Real SHA-256 verifier (no inference): ";
#endif
#else
    (void)argc; (void)argv;
    const auto unavailable = make_approved_onnx_verifier(approved("key", abc_sha, 3));
    CHECK(unavailable.status == ArtifactVerifierStatus::CryptoUnavailable);
    CHECK(!unavailable.verify);
    std::cout << "Crypto-disabled fail-closed verifier: ";
#endif
    std::cout << checks - failures << '/' << checks << " checks passed\n";
    return failures ? 1 : 0;
}
