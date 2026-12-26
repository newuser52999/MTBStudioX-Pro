#include "stage_stream.hpp"
#include "stage_surface.hpp"
#include "stage_arithmetic.hpp"
#include "integrations/GeometryProviderRegistry/glb.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <string_view>

namespace mtbx::production {
namespace {
using namespace detail::stream;
using mtb::geometry::glb_u32;
using Point=procgen::Vec3;

struct StoredGrid {
 const Bytes& file;
 std::size_t start,vertices;
 std::uint32_t width,depth;
 double field(std::size_t i,std::size_t offset) const noexcept {
  return std::bit_cast<float>(glb_u32(file,start+i*32U+offset));
 }
 Point position(std::size_t i) const noexcept {
  return {field(i,0),field(i,4),field(i,8)};
 }
 bool validate(Point& low,Point& high) const noexcept {
  low=high=position(0);
  const auto read=[&](std::size_t i){ return position(i); };
  for(std::size_t i=0;i<vertices;++i) {
   const auto v=position(i);
   const auto x=i%width,z=i/width;
   if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.z)||
      (x==0U&&v.x!=0.0)||(z==0U&&v.z!=0.0)||
      v.x!=field(x,0)||v.z!=field(z*width,8)||
      field(i,24)!=static_cast<float>(static_cast<double>(x)/(width-1U))||
      field(i,28)!=static_cast<float>(static_cast<double>(z)/(depth-1U))||
      !safe_cell(i,width,read)) return false;
   const auto nx=field(i,12),ny=field(i,16),nz=field(i,20);
   const auto length2=nx*nx+ny*ny+nz*nz;
   if(!(ny>=smallest)||!std::isfinite(length2)||
      std::abs(length2-1.0)>4.0*std::numeric_limits<float>::epsilon()) return false;
   low.y=std::min(low.y,v.y);
   high.y=std::max(high.y,v.y);
  }
  high.x=position(vertices-1U).x;
  high.z=position(vertices-1U).z;
  if(!safe_bounds(low.y,high.y)) return false;
  auto pos=start+vertices*32U;
  for(std::uint32_t z=0;z+1U<depth;++z) {
   for(std::uint32_t x=0;x+1U<width;++x) {
    const auto a=z*width+x,b=a+width,c=a+1U,d=b+1U;
    for(auto expected:{a,b,c,c,b,d}) {
     if(glb_u32(file,pos)!=expected) return false;
     pos+=4U;
    }
   }
  }
  return pos==file.size();
 }
 float height(const StageDrawMarker& m) const noexcept {
  const auto at=[&](std::uint32_t x,std::uint32_t z){return position(z*width+x);};
  return static_cast<float>(detail::grid_height(width,depth,m.x,m.z,at));
 }
};

// Parse only the marker fields. The existing writer compares the complete
// JSON, including counts, offsets, bounds and padding, against the source.
bool consume(std::string_view& text,std::string_view part) noexcept {
 if(!text.starts_with(part)) return false;
 text.remove_prefix(part.size());
 return true;
}
template<class T>
bool number(std::string_view& text,T& value) noexcept {
 if(text.empty()) return false;
 const char* first=text.data();
 const auto parsed=std::from_chars(first,first+std::min<std::size_t>(text.size(),64U),value);
 if(parsed.ec!=std::errc{}) return false;
 text.remove_prefix(static_cast<std::size_t>(parsed.ptr-first));
 return true;
}
bool marker(std::string_view& text,StageDrawMarker& m) noexcept {
 double x{},y{},z{};
 if(!consume(text,R"({"id":")")||!number(text,m.stable_id)||!consume(text,R"(","position":[)")||
    !number(text,x)||!consume(text,",")||!number(text,y)||!consume(text,",")||
    !number(text,z)||!consume(text,"]}")||!in_range(x)||!in_range(y)||!in_range(z)) return false;
 m.x=static_cast<float>(x); m.y=static_cast<float>(y); m.z=static_cast<float>(z);
 return true;
}
} // namespace

StageDrawResult prepare_saved_stage_draw(const StagedGlb& asset,const creative::Budget& budget,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,StagePreviewMode mode) {
 using namespace detail::stream;
 const auto invalid=[]()->StageDrawResult {
  return {{Error::InvalidBundle,"invalid stored V9E terrain or marker data"},{}};
 };
 const detail::StageArithmetic arithmetic;
 if(!arithmetic||!asset.status||!asset.bytes||!mtb::geometry::glb_container_valid(*asset.bytes))
  return invalid();
 if(mode!=StagePreviewMode::Exact&&mode!=StagePreviewMode::RecoverCompactMarkers) return invalid();
 if(!manager) return {{Error::SharedMemoryDenied,"missing shared UMA manager"},{}};
 const auto& file=*asset.bytes;
 const auto length=glb_u32(file,12U);
 const auto start=28U+length;
 if(length>1024U*1024U||start>file.size()||file.size()-start<24U) return invalid();
 const std::string_view json(reinterpret_cast<const char*>(file.data()+20U),length);
 if(!json.starts_with(detail::glb_start)) return invalid();
 const bool has_recipe=json.substr(detail::glb_start.size()).starts_with(detail::recipe_key);
 StageBuildSettings settings;
 if(has_recipe&&!detail::read_recipe(json,settings)) return invalid();
 Sink sink{nullptr,&file,20U};
 Json canonical{&sink};
 metadata_start(canonical,has_recipe?&settings:nullptr);
 if(!sink.match||canonical.count>=length) return invalid();

 // The header sizes are hints only. Bound both spans before reading the
 // first triangle, then require every cell to use the canonical topology.
 auto text=json.substr(canonical.count);
 const auto end=text.find(R"(]}}],"meshes":[)");
 if(end==text.npos) return invalid();
 const auto list=text.substr(0,end);
 const auto count=static_cast<std::size_t>(std::count(list.begin(),list.end(),'{'));
 if(count>4096U) return invalid();
 constexpr std::string_view key=R"("byteStride":32,"target":34962,"byteLength":)";
 const auto offset=text.find(key,end);
 if(offset==text.npos) return invalid();
 auto size_text=text.substr(offset+key.size());
 std::uint32_t bytes{};
 if(!number(size_text,bytes)||bytes%32U||bytes<128U||bytes>32U*1048576U||
    bytes>file.size()-start-24U) return invalid();
 const auto n=bytes/32U;
 const auto width=glb_u32(file,start+bytes+4U);
 if(width<2U||width>n/2U||n%width) return invalid();
 const auto depth=n/width;
 const auto k=6U*(width-1U)*(depth-1U);
 if(file.size()-start-bytes!=4U*k||
    (has_recipe&&(settings.terrain.samples_x!=width||settings.terrain.samples_z!=depth))) return invalid();
 if(n>budget.max_vertices) return {{Error::VertexBudgetExceeded,"stored vertex budget exceeded"},{}};
 if(k/3U>budget.max_triangles) return {{Error::TriangleBudgetExceeded,"stored triangle budget exceeded"},{}};
 const auto charge=count*sizeof(StageDrawMarker);
 if(file.size()+charge>budget.max_memory_bytes)
  return {{Error::MemoryBudgetExceeded,"stored preview exceeds budget"},{}};
 StoredGrid grid{file,start,n,width,depth};
 Point low,high;
 if(!grid.validate(low,high)) return invalid();
 using Storage=detail::StageStorage<StageDrawPacket>;
 auto owner=count?Storage::reserve(std::move(manager),"V9E-saved-markers",charge):
                   std::make_shared<Storage>();
 if(!owner) return {{Error::SharedMemoryDenied,"stored marker reservation denied"},{}};
 auto& packet=owner->data;
 packet.markers.reserve(count);
 if(packet.markers.capacity()>count)
  return {{Error::MemoryBudgetExceeded,"marker capacity exceeds reservation"},{}};
 // A legacy file has no recipe and formats every coordinate as binary32.
 // Recreate both encodings. Never repair an off-surface modern document,
 // even when compact compatibility was requested.
 const bool legacy=!has_recipe&&mode==StagePreviewMode::RecoverCompactMarkers;
 auto compact_sink=sink;
 Json compact{&compact_sink,canonical.count};
 std::array<std::uint64_t,4096> ids;
 auto last=ids.begin();
 for(std::size_t i=0;i<count;++i) {
  if(i) {
   if(!consume(text,",")) return invalid();
   canonical.text(",");
   if(legacy) compact.text(",");
  }
  StageDrawMarker m{};
  if(!marker(text,m)||m.x<0.0F||m.z<0.0F||m.x>high.x||m.z>high.z||
     m.y<low.y||m.y>high.y) return invalid();
  metadata_marker(canonical,m);
  if(legacy) metadata_marker<float>(compact,m);
  if(!sink.match&&(!legacy||!compact_sink.match)) return invalid();
  const auto y=grid.height(m);
  if(y!=m.y) {
   if(!legacy||!compact_sink.match) return invalid();
   ++packet.corrected_heights;
   m.y=y;
  }
  *last++=m.stable_id;
  packet.markers.push_back(m);
 }
 std::sort(ids.begin(),last);
 if(std::adjacent_find(ids.begin(),last)!=last) return invalid();
 metadata_end(canonical,n,k,low,high);
 if(canonical.valid&&sink.match&&canonical.count==length) {
  if(packet.corrected_heights) return invalid();
 } else {
  if(!legacy) return invalid();
  metadata_end(compact,n,k,low,high);
  if(!compact.valid||!compact_sink.match||compact.count!=length) return invalid();
 }
 packet.samples_x=width; packet.samples_z=depth;
 packet.backing=asset.bytes;
 packet.vertices=std::span<const unsigned char>(file).subspan(start,bytes);
 packet.indices=std::span<const unsigned char>(file).subspan(start+bytes);
 packet.minimum={0.0F,static_cast<float>(low.y),0.0F};
 packet.maximum={static_cast<float>(high.x),static_cast<float>(high.y),static_cast<float>(high.z)};
 return {{},std::shared_ptr<const StageDrawPacket>(owner,&packet)};
}
} // namespace mtbx::production
