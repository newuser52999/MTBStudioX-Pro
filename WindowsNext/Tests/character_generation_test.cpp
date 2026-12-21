// © 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
#include "../Source/Core/character_badge.hpp"
#include "../Source/Core/character_generation.hpp"
#include <sstream>
#include <array>
#include <cstdint>
#include <iostream>
#include <limits>
#include <set>

namespace {
unsigned failures = 0;
unsigned checks = 0;
void check(bool value, const char* message) {
    ++checks;
    if (!value) { ++failures; if (failures <= 10u) std::cerr << message << '\n'; }
}
bool same(const mtb::RgbaImage& a, const mtb::RgbaImage& b) {
    return a.width == b.width && a.height == b.height && a.pixels == b.pixels;
}
std::array<std::uint8_t, 4> pixel(const mtb::RgbaImage& image, unsigned x, unsigned y) {
    const auto i = (static_cast<std::size_t>(y) * image.width + x) * 4u;
    return {image.pixels[i], image.pixels[i + 1u], image.pixels[i + 2u], image.pixels[i + 3u]};
}
}

// Preserve all previous character generation checks, including in NDEBUG.
static void generation_regressions() {
#define CHECK_GENERATION(expr) check(static_cast<bool>(expr), #expr)
 using namespace mtb::character;
 GenerationRequest request;request.seed=42;request.type=BodyType::Muscular;
 CharacterModel a,b;
 CHECK_GENERATION(generate_character(request,a));CHECK_GENERATION(generate_character(request,b));
 for(unsigned i=0;i<body_count;++i)CHECK_GENERATION(a.body(static_cast<Body>(i))==b.body(static_cast<Body>(i)));
 for(unsigned i=0;i<face_count;++i)CHECK_GENERATION(a.face(static_cast<Face>(i))==b.face(static_cast<Face>(i)));
 request.seed=43;CHECK_GENERATION(generate_character(request,b));CHECK_GENERATION(a.body(Body::Height)!=b.body(Body::Height));
 request.variation=0;CHECK_GENERATION(generate_character(request,b));CHECK_GENERATION(b.body(Body::Height)==1.7);
 std::stringstream stream;CHECK_GENERATION(b.save(stream));CharacterModel restored;CHECK_GENERATION(CharacterModel::load(stream,restored));
 CHECK_GENERATION(restored.body_type()==BodyType::Muscular);
 request.variation=std::numeric_limits<double>::quiet_NaN();CHECK_GENERATION(!generate_character(request,b));
 CHECK_GENERATION(b.body(Body::Height)==1.7);
 request.variation=0.2;request.name=L"";CHECK_GENERATION(!generate_character(request,b));
#undef CHECK_GENERATION
}

int main() {
    generation_regressions();
    using namespace mtb::character;
    // Expected values independently emitted by the pinned DiceBear TS
    // implementation in Node, with only types/export syntax removed.
    constexpr std::array<std::array<std::uint32_t, 4>, 5> vectors{{
        {0u, 1144304738u, 1416247u, 958946056u},
        {1u, 2693262067u, 11749833u, 2265367787u},
        {42u, 2581720956u, 1925393290u, 3661312704u},
        {305419896u, 455919406u, 4042750857u, 4036713555u},
        {4294967295u, 3850105811u, 813802916u, 3073704848u}
    }};
    for (const auto& v : vectors) {
        auto state = v[0];
        for (std::size_t i = 1; i < v.size(); ++i)
            check(badge_detail::next(state) == v[i], "upstream PRNG mismatch");
    }
    mtb::RgbaImage old{1, 1, {1, 2, 3, 4}};
    mtb::RgbaImage result = old;
    for (unsigned invalid : {0u, 1u, 8u, 15u, 17u, 129u, 136u,
                             (std::numeric_limits<unsigned>::max)()}) {
        check(character_badge_bytes(invalid) == 0u, "bad size byte count");
        check(!make_character_badge(1u, invalid, UINT64_MAX, result), "bad size accepted");
        check(same(old, result), "bad size mutated output");
    }
    check(!make_character_badge(0u, 16u, UINT64_MAX, result), "zero id accepted");
    check(same(old, result), "zero id mutated output");
    for (unsigned size = 16u; size <= 128u; size += 8u) {
        const auto bytes = character_badge_bytes(size);
        check(bytes == std::uint64_t{size} * size * 4u, "wrong byte count");
        result = old;
        check(!make_character_badge(42u, size, bytes - 1u, result), "insufficient budget");
        check(same(old, result), "budget failure mutated output");
        mtb::RgbaImage duplicate;
        const bool ok = make_character_badge(42u, size, bytes, result);
        check(ok, "valid badge rejected");
        if (!ok || result.pixels.size() != bytes) { check(false, "invalid buffer size"); continue; }
        check(make_character_badge(42u, size, bytes, duplicate) && same(result, duplicate),
              "determinism failed");
        check(result.width == size && result.height == size, "bad dimensions");
        const auto scale = size / 8u;
        check(pixel(result, 3u * scale, 4u * scale) == badge_detail::highlight,
              "center mark absent");
        check(pixel(result, 3u * scale, scale) != badge_detail::background, "crest absent");
        for (unsigned y = 0; y < size; ++y) {
            for (unsigned x = 0; x < size; ++x) {
                auto p = pixel(result, x, y);
                check(p[3] == 255u, "non-opaque pixel");
                check(p == pixel(result, size - x - 1u, y), "symmetry failed");
                check(p == pixel(result, (x / scale) * scale, (y / scale) * scale),
                      "bad cell replication");
                if (x < scale || x >= size - scale || y < scale || y >= size - scale)
                    check(p == badge_detail::background, "bad border");
            }
        }
    }
    // Full-width ID words must both influence output. Collisions remain possible;
    // this checks variety, not uniqueness or a cryptographic guarantee.
    mtb::RgbaImage low, high, max;
    check(make_character_badge(1u, 16, 1024u, low), "low id failed");
    check(make_character_badge(0x100000001ull, 16, 1024u, high), "high id failed");
    check(make_character_badge(UINT64_MAX, 16, 1024u, max), "max id failed");
    check(!same(low, high), "high ID word ignored");
    check(!same(low, max), "max ID not varied");
    const auto low_before = low;
    check(!make_character_badge(2u, 16, 0u, low), "zero budget accepted");
    check(same(low, low_before), "budget failure modified previous badge");
    std::set<std::vector<std::uint8_t>> distinct;
    for (std::uint64_t id = 1; id <= 256; ++id) {
        mtb::RgbaImage badge;
        if (make_character_badge(id, 16, 1024u, badge)) distinct.insert(std::move(badge.pixels));
        else check(false, "valid range id rejected");
    }
    check(distinct.size() > 240u, "insufficient variety across 256 IDs");
    std::cout << checks << " checks, " << failures << " failures\n";
    return failures ? 1 : 0;
}
