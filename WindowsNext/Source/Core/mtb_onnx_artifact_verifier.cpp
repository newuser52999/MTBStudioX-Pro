// Copyright 2026 MTBSTUDIOX.
// Use a platform crypto implementation, never a home-grown digest or a no-op.
#include "mtb_onnx_artifact_verifier.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <new>
#include <utility>

#if defined(MTB_ENABLE_MODEL_SHA256) && MTB_ENABLE_MODEL_SHA256
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <vector>
#else
#include <openssl/evp.h>
#endif
#endif

namespace mtb::npu {
namespace {
using Digest = std::array<std::uint8_t, 32>;

int hex_value(char c) noexcept {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool decode_sha256(const std::string& hex, Digest& result) noexcept {
    if (hex.size() != result.size() * 2U) return false;
    Digest decoded{};
    for (std::size_t i = 0; i < decoded.size(); ++i) {
        const int hi = hex_value(hex[i * 2U]);
        const int lo = hex_value(hex[i * 2U + 1U]);
        if (hi < 0 || lo < 0) return false;
        decoded[i] = static_cast<std::uint8_t>((hi << 4) | lo);
    }
    result = decoded;
    return true;
}

#if defined(MTB_ENABLE_MODEL_SHA256) && MTB_ENABLE_MODEL_SHA256
#if defined(_WIN32)
struct AlgorithmHandle {
    BCRYPT_ALG_HANDLE value{nullptr};
    ~AlgorithmHandle() { if (value) (void)BCryptCloseAlgorithmProvider(value, 0); }
    AlgorithmHandle() = default;
    AlgorithmHandle(const AlgorithmHandle&) = delete;
    AlgorithmHandle& operator=(const AlgorithmHandle&) = delete;
};
struct HashHandle {
    BCRYPT_HASH_HANDLE value{nullptr};
    ~HashHandle() { if (value) (void)BCryptDestroyHash(value); }
    HashHandle() = default;
    HashHandle(const HashHandle&) = delete;
    HashHandle& operator=(const HashHandle&) = delete;
};

bool sha256(const std::uint8_t* data, std::size_t size, Digest& out) noexcept {
    if (!data && size) return false;
    try {
        AlgorithmHandle algorithm;
        if (BCryptOpenAlgorithmProvider(&algorithm.value, BCRYPT_SHA256_ALGORITHM,
                                        nullptr, 0) < 0) return false;
        ULONG object_size = 0;
        ULONG returned = 0;
        if (BCryptGetProperty(algorithm.value, BCRYPT_OBJECT_LENGTH,
                reinterpret_cast<PUCHAR>(&object_size), static_cast<ULONG>(sizeof(object_size)), &returned, 0) < 0 ||
            returned != sizeof(object_size) || object_size == 0) return false;
        ULONG digest_size = 0;
        if (BCryptGetProperty(algorithm.value, BCRYPT_HASH_LENGTH,
                reinterpret_cast<PUCHAR>(&digest_size), static_cast<ULONG>(sizeof(digest_size)), &returned, 0) < 0 ||
            returned != sizeof(digest_size) || digest_size != out.size()) return false;
        // Storage stays live until the hash handle is destroyed.
        std::vector<UCHAR> object(object_size);
        HashHandle hash;
        if (BCryptCreateHash(algorithm.value, &hash.value, object.data(), object_size,
                             nullptr, 0, 0) < 0) return false;
        while (size != 0) {
            constexpr std::size_t chunk_limit = 1024U * 1024U;
            const auto chunk = (std::min)(size, chunk_limit);
            // CNG's legacy signature is non-const; the input is read-only.
            if (BCryptHashData(hash.value,
                    const_cast<PUCHAR>(reinterpret_cast<const UCHAR*>(data)),
                    static_cast<ULONG>(chunk), 0) < 0) return false;
            data += chunk;
            size -= chunk;
        }
        Digest temp{};
        if (BCryptFinishHash(hash.value, temp.data(), static_cast<ULONG>(temp.size()), 0) < 0)
            return false;
        out = temp;
        return true;
    } catch (...) {
        return false;
    }
}
#else
bool sha256(const std::uint8_t* data, std::size_t size, Digest& out) noexcept {
    if (!data && size) return false;
    static constexpr std::uint8_t empty = 0;
    std::array<unsigned char, EVP_MAX_MD_SIZE> temp{};
    unsigned int length = 0;
    if (EVP_Digest(data ? data : &empty, size, temp.data(), &length,
                   EVP_sha256(), nullptr) != 1 || length != out.size()) return false;
    std::copy_n(temp.begin(), out.size(), out.begin());
    return true;
}
#endif
#endif

bool reviewed(const ApprovedOnnxArtifact& a) noexcept {
    return a.local_inference_approved && a.self_contained_verified &&
           a.custom_ops_absent_verified && a.external_dependencies_absent_verified &&
           a.commercial_use_approved;
}
} // namespace

ArtifactVerifierResult make_approved_onnx_verifier(
    const ApprovedOnnxArtifact& approval) noexcept {
    Digest expected{};
    if (approval.model_key.empty() || approval.expected_bytes == 0 ||
        !decode_sha256(approval.sha256_hex, expected))
        return {ArtifactVerifierStatus::InvalidManifest, {}};
    if (!reviewed(approval)) return {ArtifactVerifierStatus::UnapprovedArtifact, {}};

#if defined(MTB_ENABLE_MODEL_SHA256) && MTB_ENABLE_MODEL_SHA256
    // Check the selected crypto backend using the published empty-message
    // SHA-256 vector, not just its compile-time presence. No optimistic ready.
    Digest empty_expected{}, empty_actual{};
    try {
        if (!decode_sha256("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
                           empty_expected) ||
            !sha256(nullptr, 0, empty_actual) || empty_actual != empty_expected)
            return {ArtifactVerifierStatus::CryptoUnavailable, {}};
        ArtifactVerifierResult result;
        result.verify = [key = approval.model_key, size = approval.expected_bytes, expected](
                const std::uint8_t* data, std::size_t n, const std::string& actual_key) noexcept {
            if (!data || n != size || actual_key != key) return false;
            Digest actual{};
            return sha256(data, n, actual) && actual == expected;
        };
        result.status = ArtifactVerifierStatus::Ready;
        return result;
    } catch (const std::bad_alloc&) {
        return {ArtifactVerifierStatus::AllocationFailed, {}};
    } catch (...) {
        return {ArtifactVerifierStatus::CryptoUnavailable, {}};
    }
#else
    return {ArtifactVerifierStatus::CryptoUnavailable, {}};
#endif
}
} // namespace mtb::npu
