// The shared FNV-1a must keep producing exactly what saved projects, asset
// catalogs and checkpoints already contain.
#include "../Source/Core/mtb_fnv1a.hpp"
#include <array>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

namespace {
std::uint64_t reference(std::span<const std::uint8_t> bytes) {
    std::uint64_t h = 0xcbf29ce484222325ULL;
    for (const auto b : bytes) { h ^= b; h *= 0x100000001b3ULL; }
    return h;
}
int fail(int code) { std::fprintf(stderr, "mtb_fnv1a_test failed: %d\n", code); return code; }
} // namespace

int main() {
    using namespace mtb::hash;
    // Published test vectors.
    if (fnv1a64(std::string_view{}) != 0xcbf29ce484222325ULL) return fail(1);
    if (fnv1a64(std::string_view{"a"}) != 0xaf63dc4c8601ec8cULL) return fail(2);
    if (fnv1a64(std::string_view{"foobar"}) != 0x85944171f73967e8ULL) return fail(3);
    static_assert(fnv1a64(std::string_view{"a"}) == 0xaf63dc4c8601ec8cULL);
    // Pieces give the same value as one call, for every split point.
    std::vector<std::uint8_t> data(1000);
    for (std::size_t i = 0; i < data.size(); ++i) data[i] = static_cast<std::uint8_t>(i * 131U + 7U);
    const auto whole = fnv1a64(data);
    if (whole != reference(data)) return fail(4);
    for (std::size_t cut = 0; cut <= data.size(); cut += 37) {
        Fnv1a64 h;
        h.add(std::span<const std::uint8_t>(data.data(), cut));
        h.add(std::span<const std::uint8_t>(data.data() + cut, data.size() - cut));
        if (h.value() != whole) return fail(5);
    }
    // Bytes above 127 arrive as negative char on most compilers.
    const std::array<char, 3> signed_bytes{static_cast<char>(0xff), static_cast<char>(0x80), 'x'};
    const std::array<std::uint8_t, 3> unsigned_bytes{0xff, 0x80, 'x'};
    Fnv1a64 from_chars;
    from_chars.add(std::span<const char>(signed_bytes));
    if (from_chars.value() != fnv1a64(unsigned_bytes)) return fail(6);
    // Stored text form.
    if (fnv1a64_text(0xaf63dc4c8601ec8cULL) != "fnv1a64:af63dc4c8601ec8c") return fail(7);
    if (fnv1a64_text(1) != "fnv1a64:0000000000000001") return fail(8);
    std::puts("mtb_fnv1a_test passed");
    return 0;
}
