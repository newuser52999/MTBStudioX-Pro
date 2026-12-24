#pragma once
#include <cstdint>
// The window's colours, taken from the MTBStudioX Pro design: a deep navy
// window, raised panels, cyan accents and light text.
namespace mtb::app::theme {
struct Colour { std::uint8_t r=0,g=0,b=0; };
inline constexpr Colour window{11,16,32};      // behind everything
inline constexpr Colour panel{15,22,41};       // a panel's own ground
inline constexpr Colour field{10,14,28};       // where text is typed or listed
inline constexpr Colour line{38,52,86};        // borders and separators
inline constexpr Colour text{226,235,247};
inline constexpr Colour muted{150,166,190};
inline constexpr Colour accent{34,211,238};    // cyan, for what is active
inline constexpr Colour accent_deep{27,122,168};
inline constexpr Colour pressed{14,20,38};
inline constexpr Colour disabled{116,131,158}; // a button that cannot be pressed, still readable
// A button's own colours, by what it is doing.
struct ButtonColours { Colour face,border,label; };
inline ButtonColours button_colours(bool enabled,bool is_pressed,bool hot,bool focused){
 if(!enabled)return {panel,line,disabled};
 if(is_pressed)return {pressed,accent,accent};
 if(hot)return {{28,40,72},accent,text};
 if(focused)return {{24,34,62},accent_deep,text};
 return {{22,31,56},line,text};
}
}
