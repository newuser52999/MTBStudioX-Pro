#pragma once
#include "mtbx/production/stage_draw.hpp"
#include "stage_recipe.hpp"
#include <charconv>
#include <limits>

// Share the exact V9E writer and float-domain checks with the saved-mesh
// reader so a new layout cannot silently change a view's interpretation.
namespace mtbx::production::detail::stream {
using Bytes=std::vector<unsigned char>;
constexpr auto largest=static_cast<double>(std::numeric_limits<float>::max());
constexpr auto smallest=static_cast<double>(std::numeric_limits<float>::min());
inline bool in_range(double v) noexcept { return std::abs(v)<=largest; }
inline bool safe_bounds(double minimum,double maximum) noexcept {
 if(!in_range(minimum)||!in_range(maximum)) return false;
 const double low=static_cast<float>(minimum);
 const double high=static_cast<float>(maximum);
 return in_range(low+high)&&in_range(high-low);
}

template<class Read>
bool safe_cell(std::size_t i,std::size_t width,Read read) noexcept {
  // Check the projected triangle area after conversion. Subnormal spacing
  // can be flushed to zero on a GPU even when CPU coordinates are distinct.
  if(i>=width&&i%width!=0U) {
   const auto p=read(i);
   const double dx=static_cast<double>(static_cast<float>(p.x))-
                   static_cast<float>(read(i-1U).x);
   const double dz=static_cast<double>(static_cast<float>(p.z))-
                   static_cast<float>(read(i-width).z);
   if(dx<smallest||dz<smallest||dx*dz<smallest||dx*dz>largest) return false;
   // All four corners have passed the range test in row-major order.
   // Evaluate differences in double after rounding endpoints to float.
   const auto y=[&](std::size_t k)->double {
    return static_cast<float>(read(k).y);
   };
   const auto a=y(i-width-1U),left=y(i-1U),above=y(i-width),d=y(i);
   const auto edge_ok=[](double dy,double span) {
    return in_range(dy)&&in_range(dy*span);
   };
   if(!in_range(left-above)||!edge_ok(a-left,dx)||!edge_ok(above-d,dx)||
      !edge_ok(a-above,dz)||!edge_ok(left-d,dz)) return false;
  }
 return true;
}

struct Sink {
 Bytes* output{};
 const Bytes* expected{};
 std::size_t offset{};
 bool match{true};
 void byte(unsigned char value) {
  if(output) output->push_back(value);
  if(expected&&(offset>=expected->size()||(*expected)[offset]!=value)) match=false;
  ++offset;
 }
};
struct Json {
 Sink* out{};
 std::size_t count{};
 bool valid{true};
 void text(std::string_view part) {
  if(out) for(char c:part) out->byte(static_cast<unsigned char>(c));
  count+=part.size();
 }
 template<class T> void number(T value) {
  char data[64];
  const auto result=std::to_chars(data,data+sizeof(data),value);
  if(result.ec!=std::errc{}) { valid=false; return; }
  text({data,static_cast<std::size_t>(result.ptr-data)});
 }
 void xyz(const procgen::Vec3& v) {
  text("["); number(static_cast<float>(v.x)); text(",");
  number(static_cast<float>(v.y)); text(","); number(static_cast<float>(v.z)); text("]");
 }
};
inline void metadata_start(Json& j,const StageBuildSettings* recipe) {
 j.text(detail::glb_start);
 if(recipe) {
  j.text(detail::recipe_key);
  for(auto w:detail::recipe_words(*recipe)) {
   char field[16];
   for(unsigned i=0;i<16U;++i)
    field[i]="0123456789abcdef"[(w>>(60U-4U*i))&15U];
   j.text({field,sizeof(field)});
  }
  j.text(R"("})");
 }
 j.text(R"(},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0,"extras":{"mtbxPlacements":[)");
}

template<class Scalar=double>
inline void metadata_marker(Json& j,const StageDrawMarker& marker) {
  // Decimal strings keep 64-bit identifiers exact for JavaScript readers.
  j.text(R"({"id":")"); j.number(marker.stable_id);
  const Scalar x=marker.x,y=marker.y,z=marker.z;
  // Current files use double formatting. Old compact previews used float.
  j.text(R"(","position":[)"); j.number(x); j.text(","); j.number(y);
  j.text(","); j.number(z); j.text("]}");
}

inline void metadata_end(Json& j,std::size_t n,std::size_t k,
 const procgen::Vec3& minimum,const procgen::Vec3& maximum) {
 j.text(R"(]}}],"meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3}]}],)");
 j.text(R"("buffers":[{"byteLength":)"); j.number(n*32U+k*4U);
 j.text(R"(}],"bufferViews":[{"buffer":0,"byteStride":32,"target":34962,"byteLength":)"); j.number(n*32U);
 j.text(R"(},{"buffer":0,"target":34963,"byteOffset":)"); j.number(n*32U);
 j.text(R"(,"byteLength":)"); j.number(k*4U);
 j.text(R"(}],"accessors":[{"bufferView":0,"componentType":5126,"type":"VEC3","count":)"); j.number(n);
 j.text(R"(,"min":)"); j.xyz(minimum);
 j.text(R"(,"max":)"); j.xyz(maximum);
 j.text(R"(},{"bufferView":0,"byteOffset":12,"componentType":5126,"type":"VEC3","count":)"); j.number(n);
 j.text(R"(},{"bufferView":0,"byteOffset":24,"componentType":5126,"type":"VEC2","count":)"); j.number(n);
 j.text(R"(},{"bufferView":1,"componentType":5125,"type":"SCALAR","count":)"); j.number(k);
 j.text("}]}");
 while(j.count%4U) j.text(" ");
}
} // namespace mtbx::production::detail::stream
