#pragma once
// Copyright (c) 2026 MTBSTUDIOX. All rights reserved.
//
// The engine's one CRC-32 (ISO-HDLC / ZIP / PNG: reflected polynomial
// 0xEDB88320, initial and final value 0xFFFFFFFF). Replaces the bit-by-bit
// loop in stage_zip.hpp and the private table in the editor's zip_writer.cpp.
// Table driven: one lookup per byte instead of eight shift-and-mask steps.
// The table is built at compile time, so there is no start-up cost and no
// shared mutable state.
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace mtb::hash {

namespace crc32_detail {
inline constexpr std::array<std::uint32_t, 256> table = [] {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256U; ++i) {
        std::uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1U) ? 0xEDB88320U ^ (c >> 1U) : c >> 1U;
        t[i] = c;
    }
    return t;
}();
} // namespace crc32_detail

// zlib-style running update: pass 0 to start, then the previous result to
// continue. crc32_update(crc32_update(0, a), b) == crc32_update(0, a + b).
[[nodiscard]] constexpr std::uint32_t crc32_update(std::uint32_t crc, const unsigned char* data, std::size_t size) noexcept {
    crc = ~crc;
    for (std::size_t i = 0; i < size; ++i) crc = crc32_detail::table[(crc ^ data[i]) & 0xFFU] ^ (crc >> 8U);
    return ~crc;
}
[[nodiscard]] inline std::uint32_t crc32_update(std::uint32_t crc, std::span<const char> bytes) noexcept {
    return crc32_update(crc, reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size());
}
[[nodiscard]] inline std::uint32_t crc32_update(std::uint32_t crc, std::span<const std::uint8_t> bytes) noexcept {
    return crc32_update(crc, bytes.data(), bytes.size());
}
[[nodiscard]] inline std::uint32_t crc32(std::string_view text) noexcept {
    return crc32_update(0, std::span<const char>(text.data(), text.size()));
}

} // namespace mtb::hash
