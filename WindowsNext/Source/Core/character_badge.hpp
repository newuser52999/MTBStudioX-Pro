#pragma once
// © 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// Mulberry32 adapted from DiceBear's MIT-licensed implementation, with
// attribution to Tommy Ettinger. See ThirdParty/DICEBEAR_MIT.txt and
// docs/CHARACTER_BADGE_HANDOFF.md. The badge design is original to MTB.
#include "image_budget.hpp"
#include "rgba_image.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <new>
#include <utility>

namespace mtb::character {
namespace badge_detail {
// Unsigned arithmetic intentionally wraps modulo 2^32. This is not a
// cryptographic generator or an authoritative identity/hash.
constexpr std::uint32_t next(std::uint32_t& state) noexcept {
    const std::uint32_t z = (state += 0x6d2b79f5u);
    std::uint32_t t = (z ^ (z >> 15u)) * (z | 1u);
    t ^= t + (t ^ (t >> 7u)) * (t | 61u);
    return t ^ (t >> 14u);
}
using Color = std::array<std::uint8_t, 4>;
inline constexpr Color background{22, 27, 39, 255};
inline constexpr Color highlight{237, 244, 252, 255};
inline constexpr std::array<Color, 8> palette{{
    {72, 185, 207, 255}, {241, 163, 78, 255},
    {157, 143, 255, 255}, {106, 213, 153, 255},
    {239, 119, 147, 255}, {114, 169, 255, 255},
    {231, 199, 103, 255}, {193, 154, 224, 255}
}};
} // namespace badge_detail

// Exactly one square, tightly packed RGBA buffer; no cache or hidden GPU
// allocation. Sizes are multiples of the eight-cell grid. Use this before
// reserving the caller's incremental staging bytes in the shared UMA ledger.
[[nodiscard]] constexpr bool valid_character_badge_size(unsigned size) noexcept {
    return size >= 16u && size <= 128u && size % 8u == 0u;
}
[[nodiscard]] inline std::uint64_t character_badge_bytes(unsigned size) noexcept {
    return valid_character_badge_size(size) ? mtb::image_bytes(size, size) : 0u;
}

// Local fallback when a character portrait is missing. stable_id is an
// existing AssetCatalog ID (or an explicit caller-owned nonzero identity),
// never a private name/email. Identity is not encoded uniquely in the image.
// admitted_bytes is the incremental CPU staging allowance the caller already
// reserved, not total free RAM. It must allow the new image while the old
// output is still retained. Caller owns the reservation and image lifetime.
// On invalid input or allocation failure, output is unchanged. No file
// format, CharacterModel, imported sprite or existing generation seed changes.
[[nodiscard]] inline bool make_character_badge(std::uint64_t stable_id,
                                                unsigned size,
                                                std::uint64_t admitted_bytes,
                                                mtb::RgbaImage& output) {
    const auto bytes = character_badge_bytes(size);
    if (!stable_id || !bytes || bytes > admitted_bytes) return false;

    // Domain-specific mix of both ID words. New badge generation is isolated
    // from the existing sequential body/face RNG.
    std::uint32_t state = static_cast<std::uint32_t>(stable_id) ^ 0x4d544231u;
    const auto mixed_low = badge_detail::next(state);
    state = static_cast<std::uint32_t>(stable_id >> 32u) ^ mixed_low;
    const auto color_index = badge_detail::next(state) >> 29u;
    const auto pattern = badge_detail::next(state);

    mtb::RgbaImage candidate;
    candidate.width = size;
    candidate.height = size;
    try {
        candidate.pixels.resize(static_cast<std::size_t>(bytes));
    } catch (const std::bad_alloc&) {
        return false;
    }

    const auto scale = size / 8u;
    for (unsigned y = 0; y < size; ++y) {
        const auto cy = y / scale;
        for (unsigned x = 0; x < size; ++x) {
            const auto cx = x / scale;
            auto color = badge_detail::background;
            if (cx >= 1u && cx <= 6u && cy >= 1u && cy <= 6u) {
                const auto mirror = cx <= 3u ? cx : 7u - cx;
                const auto bit = 3u * (cy - 1u) + mirror - 1u;
                if ((pattern & (1u << bit)) != 0u || (cy == 1u && mirror == 3u)) {
                    color = badge_detail::palette[color_index];
                }
                // A fixed two-cell center mark makes every badge legible.
                if (cy == 4u && mirror == 3u) color = badge_detail::highlight;
            }
            const std::size_t offset = (static_cast<std::size_t>(y) * size + x) * 4u;
            for (std::size_t channel = 0; channel < color.size(); ++channel) {
                candidate.pixels[offset + channel] = color[channel];
            }
        }
    }
    output = std::move(candidate);
    return true;
}
} // namespace mtb::character
