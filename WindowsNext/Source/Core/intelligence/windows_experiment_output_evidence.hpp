#pragma once
// Bounded Windows experiment log evidence collector.
// A pipe reader must feed chunks into this class and continue draining/discarding
// after the storage cap, otherwise a verbose child could block on a full pipe.
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <bcrypt.h>
#if defined(_MSC_VER)
#pragma comment(lib, "bcrypt.lib")
#endif

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace mtb::ai::v2::experiment::windows {

inline constexpr NTSTATUS kExperimentInvalidParameter = static_cast<NTSTATUS>(0xC000000Du);
inline constexpr NTSTATUS kExperimentInvalidHandle = static_cast<NTSTATUS>(0xC0000008u);
inline constexpr NTSTATUS kExperimentIntegerOverflow = static_cast<NTSTATUS>(0xC0000095u);

struct LogEvidence {
    std::string excerpt;
    std::string sha256_captured_bytes;
    std::uint64_t bytes_observed = 0;
    std::uint64_t bytes_captured = 0;
    bool truncated = false;
    bool hash_finalized = false;
    NTSTATUS hash_status = 0;
};

class Sha256Accumulator final {
public:
    Sha256Accumulator() = default;
    Sha256Accumulator(const Sha256Accumulator&) = delete;
    Sha256Accumulator& operator=(const Sha256Accumulator&) = delete;
    ~Sha256Accumulator() { reset(); }

    NTSTATUS initialize() {
        reset();
        NTSTATUS status = BCryptOpenAlgorithmProvider(
            &algorithm_, BCRYPT_SHA256_ALGORITHM, nullptr, 0);
        if (status < 0) return status;
        DWORD object_length = 0, result_length = 0;
        status = BCryptGetProperty(algorithm_, BCRYPT_OBJECT_LENGTH,
            reinterpret_cast<PUCHAR>(&object_length), sizeof(object_length),
            &result_length, 0);
        if (status < 0 || object_length == 0) { reset(); return status < 0 ? status : kExperimentInvalidParameter; }
        object_.resize(object_length);
        status = BCryptCreateHash(algorithm_, &hash_, object_.data(),
            object_length, nullptr, 0, 0);
        if (status < 0) reset();
        return status;
    }

    NTSTATUS update(const void* bytes, std::size_t size) {
        if (hash_ == nullptr || (bytes == nullptr && size != 0) ||
            size > static_cast<std::size_t>((std::numeric_limits<ULONG>::max)()))
            return STATUS_INVALID_PARAMETER;
        if (size == 0) return 0;
        return BCryptHashData(hash_, reinterpret_cast<PUCHAR>(
            const_cast<void*>(bytes)), static_cast<ULONG>(size), 0);
    }

    NTSTATUS finish(std::string& hex) {
        if (hash_ == nullptr) return kExperimentInvalidHandle;
        std::vector<UCHAR> digest(32);
        const NTSTATUS status = BCryptFinishHash(hash_, digest.data(),
            static_cast<ULONG>(digest.size()), 0);
        if (status < 0) return status;
        std::ostringstream stream;
        stream << std::hex << std::setfill('0');
        for (UCHAR byte : digest) stream << std::setw(2) << static_cast<unsigned>(byte);
        hex = stream.str();
        return 0;
    }

private:
    void reset() noexcept {
        if (hash_ != nullptr) BCryptDestroyHash(hash_);
        if (algorithm_ != nullptr) BCryptCloseAlgorithmProvider(algorithm_, 0);
        hash_ = nullptr;
        algorithm_ = nullptr;
        object_.clear();
    }
    BCRYPT_ALG_HANDLE algorithm_ = nullptr;
    BCRYPT_HASH_HANDLE hash_ = nullptr;
    std::vector<UCHAR> object_;
};

class BoundedLogEvidenceCollector final {
public:
    explicit BoundedLogEvidenceCollector(std::size_t maximum_capture_bytes)
        : maximum_capture_bytes_(maximum_capture_bytes) {}

    NTSTATUS initialize() { return hash_.initialize(); }

    // Feed raw bytes as read from a child stdout/stderr pipe. The SHA-256 is
    // over captured bytes only; bytes beyond the cap are counted but not stored.
    NTSTATUS append(const void* data, std::size_t size) {
        if (finalized_) return STATUS_INVALID_HANDLE;
        if (data == nullptr && size != 0) return STATUS_INVALID_PARAMETER;
        if (size > (std::numeric_limits<std::uint64_t>::max)() - evidence_.bytes_observed)
            return kExperimentIntegerOverflow;
        evidence_.bytes_observed += static_cast<std::uint64_t>(size);
        const std::size_t remaining = evidence_.excerpt.size() >= maximum_capture_bytes_
            ? 0 : maximum_capture_bytes_ - evidence_.excerpt.size();
        const std::size_t accepted = (std::min)(remaining, size);
        if (accepted != 0) {
            const NTSTATUS status = hash_.update(data, accepted);
            if (status < 0) return status;
            evidence_.excerpt.append(static_cast<const char*>(data), accepted);
            evidence_.bytes_captured += static_cast<std::uint64_t>(accepted);
        }
        if (accepted != size) evidence_.truncated = true;
        return 0;
    }

    NTSTATUS finalize() {
        if (finalized_) return STATUS_INVALID_HANDLE;
        const NTSTATUS status = hash_.finish(evidence_.sha256_captured_bytes);
        evidence_.hash_status = status;
        evidence_.hash_finalized = status >= 0;
        finalized_ = status >= 0;
        return status;
    }

    const LogEvidence& evidence() const noexcept { return evidence_; }

private:
    std::size_t maximum_capture_bytes_;
    Sha256Accumulator hash_;
    LogEvidence evidence_;
    bool finalized_ = false;
};

} // namespace mtb::ai::v2::experiment::windows
#endif // _WIN32
