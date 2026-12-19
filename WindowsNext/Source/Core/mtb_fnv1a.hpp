#pragma once
// One FNV-1a 64-bit implementation for the whole engine.
//
// FNV-1a is a fast fingerprint for catalog identity and accidental corruption.
// It is NOT a security hash: anything that must resist deliberate tampering
// uses SHA-256 (see mtb_onnx_artifact_verifier.hpp).
//
// The values and the "fnv1a64:%016llx" text form are part of saved projects,
// asset catalogs and checkpoints. Changing either breaks existing files.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>

namespace mtb::hash {

inline constexpr std::uint64_t fnv1a64_offset = 14695981039346656037ULL;
inline constexpr std::uint64_t fnv1a64_prime = 1099511628211ULL;

// Feeds bytes in pieces; the result equals hashing them all at once.
class Fnv1a64 {
public:
    constexpr void add(std::uint8_t byte) noexcept {
        value_ ^= byte;
        value_ *= fnv1a64_prime;
    }
    constexpr void add(std::span<const std::uint8_t> bytes) noexcept {
        for (const auto byte : bytes) add(byte);
    }
    void add(std::span<const char> bytes) noexcept {
        for (const char c : bytes) add(static_cast<std::uint8_t>(static_cast<unsigned char>(c)));
    }
    constexpr void add(std::string_view text) noexcept {
        for (const char c : text) add(static_cast<std::uint8_t>(static_cast<unsigned char>(c)));
    }
    [[nodiscard]] constexpr std::uint64_t value() const noexcept { return value_; }

private:
    std::uint64_t value_ = fnv1a64_offset;
};

[[nodiscard]] constexpr std::uint64_t fnv1a64(std::span<const std::uint8_t> bytes) noexcept {
    Fnv1a64 h;
    h.add(bytes);
    return h.value();
}

[[nodiscard]] constexpr std::uint64_t fnv1a64(std::string_view text) noexcept {
    Fnv1a64 h;
    h.add(text);
    return h.value();
}

// "fnv1a64:" followed by 16 lower-case hex digits, as stored in catalogs.
[[nodiscard]] inline std::string fnv1a64_text(std::uint64_t value) {
    char text[32]{};
    std::snprintf(text, sizeof(text), "fnv1a64:%016llx",
                  static_cast<unsigned long long>(value));
    return text;
}

} // namespace mtb::hash
