#pragma once
#include <array>
#include <cstddef>

namespace mtb::editor::cinema {
// The mesh stores the index in surface.x and perceptual roughness in surface.y.
// Keep the GPU and glTF defaults together. The visor is a mirrored coating,
// not a transparent window into an empty helmet.
enum class Finish : unsigned { Enamel, Visor, Alloy, Fabric, Rubber, Lamp, Brass, Skin, Eye, Hair, Studio, Count };
struct Surface {
 const char* name;
 float metal,roughness;
};
inline constexpr std::array<Surface,std::size_t(Finish::Count)> surfaces{{
 {"Ceramic enamel",.12f,.32f},
 {"Solar visor",.88f,.105f},
 {"Brushed titanium",.92f,.29f},
 {"Woven pressure suit",0.f,.76f},
 {"Elastomer",0.f,.57f},
 {"Instrument light",0.f,.24f},
 {"Anodized brass",.85f,.26f},
 {"Skin",0.f,.52f},
 {"Cornea",0.f,.16f},
 {"Hair",0.f,.48f},
 {"Studio character",.15f,.45f}
}};
}
