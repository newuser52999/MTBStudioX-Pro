#pragma once
#include <cstdint>
namespace mtb::system {
// Microsoft Basic Render Driver (WARP): Windows can list it without the
// software flag (seen on GitHub runners), so identify it by its documented IDs.
inline bool is_basic_render_driver(std::uint32_t vendor,std::uint32_t device){return vendor==0x1414&&device==0x8c;}
}
