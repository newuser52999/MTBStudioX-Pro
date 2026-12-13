#pragma once
#include <cstdint>
#include <vector>
// Decoded 8-bit RGBA pixels, row-major and tightly packed. Kept apart from the
// WIC loader so code that only moves images around stays platform neutral.
namespace mtb {
struct RgbaImage {unsigned width=0,height=0;std::vector<std::uint8_t> pixels;};
}
