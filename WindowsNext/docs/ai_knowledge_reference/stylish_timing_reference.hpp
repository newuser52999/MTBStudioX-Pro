#pragma once
#include <array>
#include <cstdint>
namespace mtb::knowledge {
// Original reference implementation; user-supplied gameplay parameters,
// not verified DMC mechanics. Half-open centered window.
constexpr bool precision_window(std::int32_t tick, std::int32_t target,
                                std::int32_t half_width) noexcept {
    const auto delta = std::int64_t{tick} - target;
    return half_width > 0 && delta >= -std::int64_t{half_width}
        && delta < half_width;
}
// 0.45^n rounded to millionths, bounded eight-entry history.
inline constexpr std::array<std::uint32_t,9> style_ppm{
    1000000,450000,202500,91125,41006,18453,8304,3737,1682
};
constexpr std::uint32_t repetition_multiplier(std::uint32_t count) noexcept {
    return style_ppm[count < 8 ? count : 8];
}
static_assert(precision_window(94,100,6));
static_assert(precision_window(105,100,6));
static_assert(!precision_window(106,100,6));
static_assert(!precision_window(93,100,6));
static_assert(!precision_window(100,100,0));
static_assert(repetition_multiplier(0)==1000000);
static_assert(repetition_multiplier(9)==1682);
} // namespace mtb::knowledge
