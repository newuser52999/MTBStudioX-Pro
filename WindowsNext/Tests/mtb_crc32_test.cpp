// Copyright (c) 2026 MTBSTUDIOX. All rights reserved.
// Shared CRC-32 (Core/mtb_crc32.hpp): published check values, chaining, and
// equality with the bit-by-bit loop stage_zip.hpp used before (so existing
// stage ZIP files verify the same way).
#include "../Source/Core/mtb_crc32.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <random>
#include <span>
#include <string>
#include <vector>

namespace {
int failures = 0;
void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAILED: %s\n", what); ++failures; }
}
std::uint32_t bitwise_reference(const std::vector<char>& data) {
    std::uint32_t crc = 0xffffffffU;
    for (char ch : data) {
        crc ^= static_cast<unsigned char>(ch);
        for (unsigned bit = 0; bit < 8U; ++bit) crc = (crc >> 1U) ^ (0xedb88320U & (0U - (crc & 1U)));
    }
    return crc ^ 0xffffffffU;
}
constexpr unsigned char check_bytes[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
static_assert(mtb::hash::crc32_update(0, check_bytes, sizeof(check_bytes)) == 0xCBF43926U, "CRC-32 check value");
} // namespace

int main() {
    using mtb::hash::crc32;
    using mtb::hash::crc32_update;
    check(crc32("") == 0U, "empty input is 0");
    check(crc32("123456789") == 0xCBF43926U, "CRC-32 check value");
    check(crc32("The quick brown fox jumps over the lazy dog") == 0x414FA339U, "pangram");
    check(crc32("a") == 0xE8B7BE43U, "single byte");

    // Chaining in any split gives the one-shot result.
    const std::string text = "MTBStudioX Pro stage package";
    for (std::size_t cut = 0; cut <= text.size(); ++cut) {
        const auto a = crc32_update(0, std::span<const char>(text.data(), cut));
        const auto b = crc32_update(a, std::span<const char>(text.data() + cut, text.size() - cut));
        check(b == crc32(text), "split at every position");
    }

    // Same answer as the old stage_zip loop on random buffers, including
    // bytes >= 0x80 through a signed char span.
    std::mt19937 rng(20261218U);
    for (int round = 0; round < 64; ++round) {
        std::vector<char> data(static_cast<std::size_t>(rng() % 70000U));
        for (auto& c : data) c = static_cast<char>(rng() & 0xFFU);
        std::uint32_t chained = 0;
        for (std::size_t at = 0; at < data.size(); at += 65536U) {
            const auto n = std::min<std::size_t>(65536U, data.size() - at);
            chained = crc32_update(chained, std::span<const char>(data.data() + at, n));
        }
        check(chained == bitwise_reference(data), "matches the previous bitwise CRC");
    }
    const std::vector<std::uint8_t> u8{0xFF, 0x00, 0x80, 0x7F};
    const std::vector<char> s8{'\xFF', '\x00', '\x80', '\x7F'};
    check(crc32_update(0, std::span<const std::uint8_t>(u8)) == crc32_update(0, std::span<const char>(s8)), "signed and unsigned bytes agree");

    if (failures) return 1;
    std::printf("mtb_crc32_test passed\n");
    return 0;
}
