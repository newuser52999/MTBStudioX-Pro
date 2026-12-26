#include "mtbx/production/stage_draw.hpp"
#include "integrations/GeometryProviderRegistry/glb.hpp"
#include "stage_surface.hpp"
#include "stage_arithmetic.hpp"
#include "stage_stream.hpp"
#include <bit>
#include <charconv>
#include <cmath>
#include <limits>
#include <string_view>

namespace mtbx::production {
namespace {
using Bytes=std::vector<unsigned char>;
static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
using namespace detail::stream;
bool renderable(const StageBundle& b) noexcept {
 const auto& bounds=b.terrain_mesh.bounds;
 if(!safe_bounds(bounds.minimum.y,bounds.maximum.y)) return false;
 // Placement surface agreement is tolerant in double precision. Check
 // the actual metadata values separately before any narrowing conversion.
 for(const auto& placement:b.placements) {
  const auto& v=placement.position;
  if(!in_range(v.x)||!in_range(v.y)||!in_range(v.z)) return false;
 }
 const auto& vertices=b.terrain_mesh.vertices;
 const auto width=b.terrain.samples_x;
 for(std::size_t i=0;i<vertices.size();++i) {
  const auto& v=vertices[i];
  const auto& p=v.position;
  if(!in_range(p.x)||!in_range(p.y)||!in_range(p.z)||v.normal.y<smallest) return false;
  if(!safe_cell(i,width,[&](std::size_t k){return vertices[k].position;})) return false;
 }
 return true;
}

StageDrawMarker draw_marker(const StageBundle& stage,const procgen::Placement& p) {
 // Re-project after rounding X/Z. Rounding the original Y separately can
 // float a marker above a steep, narrow cell.
 const auto x=static_cast<float>(p.position.x),z=static_cast<float>(p.position.z);
 const auto y=detail::sample_height<float>(stage.terrain,stage.terrain_mesh,x,z);
 return {p.stable_id,x,static_cast<float>(y),z};
}
void metadata(Json& j,const StageBundle& stage,const StageBuildSettings* recipe) {
 const auto& m=stage.terrain_mesh;
 const auto n=m.vertices.size(),k=m.indices.size();
 metadata_start(j,recipe);
 bool first=true;
 for(const auto& p:stage.placements) {
  if(!first) j.text(",");
  first=false;
  metadata_marker(j,draw_marker(stage,p));
 }
 metadata_end(j,n,k,m.bounds.minimum,m.bounds.maximum);
}
void word(Sink& bytes,std::uint32_t value) {
 for(unsigned shift=0;shift<32;shift+=8) bytes.byte(static_cast<unsigned char>(value>>shift));
}
StagedGlb encode(const StageBundle& b,const StageBuildSettings* recipe,
 const StagedGlb* original,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,std::uint64_t max_output_bytes) {
 const detail::StageArithmetic arithmetic;
 if(!arithmetic) return {{Error::InvalidBundle,"stage arithmetic unavailable"},{}};
 if(!validate_stage_bundle(b)||!renderable(b))
  return {{Error::InvalidBundle,"stage cannot be represented as a float terrain mesh"},{}};
 const auto& m=b.terrain_mesh;
 Json size;
 metadata(size,b,recipe);
 // Counts are bounded by validate_stage_bundle before any size arithmetic.
 const auto binary=m.vertices.size()*32U+m.indices.size()*4U;
 const auto total=28U+size.count+binary;
 if(!size.valid||total>128U*1024U*1024U||total>max_output_bytes)
  return {{Error::MemoryBudgetExceeded,"GLB exceeds output budget"},{}};
 std::shared_ptr<detail::StageStorage<Bytes>> owner;
 Sink bytes;
 if(original) {
  if(original->bytes->size()!=total) return {{Error::InvalidBundle,"recipe size mismatch"},{}};
  bytes.expected=original->bytes.get();
 } else {
  owner=detail::StageStorage<Bytes>::reserve(std::move(manager),"V9E-GLB",total);
  if(!owner) return {{Error::SharedMemoryDenied,"shared UMA reservation denied"},{}};
  owner->data.reserve(total);
  if(owner->data.capacity()>total)
   return {{Error::MemoryBudgetExceeded,"GLB capacity exceeds reservation"},{}};
  bytes.output=&owner->data;
 }
 word(bytes,0x46546c67U); word(bytes,2U); word(bytes,static_cast<std::uint32_t>(total));
 word(bytes,static_cast<std::uint32_t>(size.count)); word(bytes,0x4e4f534aU);
 Json json{&bytes};
 metadata(json,b,recipe);
 if(!json.valid||json.count!=size.count) return {{Error::InvalidBundle,"GLB metadata mismatch"},{}};
 word(bytes,static_cast<std::uint32_t>(binary)); word(bytes,0x004e4942U);
 for(const auto& v:m.vertices) {
  for(double value:{v.position.x,v.position.y,v.position.z,v.normal.x,v.normal.y,v.normal.z,v.u,v.v})
   word(bytes,std::bit_cast<std::uint32_t>(static_cast<float>(value)));
 }
 for(auto i:m.indices) word(bytes,i);
 if(!bytes.match||bytes.offset!=total)
  return {{Error::InvalidBundle,"saved GLB differs from regenerated terrain"},{}};
 if(original) return *original;
 if(!mtb::geometry::glb_container_valid(owner->data))
  return {{Error::InvalidBundle,"GLB container validation failed"},{}};
 return {{},std::shared_ptr<const Bytes>(owner,&owner->data)};
}

Status check_stream(const StageBundle& b,const StagedGlb& asset,const StageBuildSettings* settings) {
 if(!asset.status||!asset.bytes) return {Error::InvalidBundle,"missing stage GLB"};
 // Public bundles and GLB handles can be mixed by a caller. Check the full
 // stream before exposing offsets, even if the GLB container alone is valid.
 return encode(b,settings,&asset,{},asset.bytes->size()).status;
}

StageDrawResult prepare_draw(const StageBundle& b,const StagedGlb& asset,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager) {
 const detail::StageArithmetic arithmetic;
 if(!arithmetic) return {{Error::InvalidBundle,"stage arithmetic unavailable"},{}};
 if(!manager) return {{Error::SharedMemoryDenied,"missing shared UMA manager"},{}};
 using Storage=detail::StageStorage<StageDrawPacket>;
 const auto count=b.placements.size();
 auto owner=count==0U?std::make_shared<Storage>():
  Storage::reserve(std::move(manager),"V9E-render-markers",count*sizeof(StageDrawMarker));
 if(!owner) return {{Error::SharedMemoryDenied,"draw marker reservation denied"},{}};
 auto& packet=owner->data;
 packet.markers.reserve(count);
 if(packet.markers.capacity()>count)
  return {{Error::MemoryBudgetExceeded,"draw marker capacity exceeds reservation"},{}};
 for(const auto& p:b.placements) packet.markers.push_back(draw_marker(b,p));
 const auto& mesh=b.terrain_mesh;
 const auto vec=[](const procgen::Vec3& p) {
  return std::array{static_cast<float>(p.x),static_cast<float>(p.y),static_cast<float>(p.z)};
 };
 packet.minimum=vec(mesh.bounds.minimum);
 packet.maximum=vec(mesh.bounds.maximum);
 packet.samples_x=b.terrain.samples_x;
 packet.samples_z=b.terrain.samples_z;
 packet.backing=asset.bytes;
 const auto start=28U+mtb::geometry::glb_u32(*packet.backing,12U);
 const auto binary=std::span<const unsigned char>(*packet.backing).subspan(start);
 const auto vertex_bytes=mesh.vertices.size()*StageDrawPacket::vertex_stride;
 packet.vertices=binary.first(vertex_bytes);
 packet.indices=binary.subspan(vertex_bytes);
 return {{},std::shared_ptr<const StageDrawPacket>(owner,&packet)};
}

// Call only after plan_stage has bounded dimensions and index counts.
std::uint64_t binary_size(const StageBuildSettings& settings) noexcept {
 const std::uint64_t x=settings.terrain.samples_x,z=settings.terrain.samples_z;
 return 32U*x*z+24U*(x-1U)*(z-1U);
}
EditableStage generate(const StageBuildSettings& settings,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,std::uint64_t limit,
 const StagedGlb* original) {
 auto resident=prepare_resident_stage(settings,manager);
 if(!resident.status) return {{},{},{std::move(resident.status),{}}};
 auto glb=encode(*resident.bundle,&settings,original,std::move(manager),limit);
 if(!glb.status) return {{},{},std::move(glb)};
 return {settings,std::move(resident.bundle),std::move(glb)};
}
} // namespace

Status validate_editable_stage(const EditableStage& stage) {
 const detail::StageArithmetic arithmetic;
 if(!arithmetic) return {Error::InvalidBundle,"stage arithmetic unavailable"};
 if(!stage||stage.settings.stage_id!=stage.bundle->stage_id)
  return {Error::InvalidBundle,"inconsistent editable stage"};
 const auto plan=plan_stage(stage.settings);
 if(!plan.status) return plan.status;
 const auto& b=*stage.bundle;
 if(stage.settings.terrain.samples_x!=b.terrain.samples_x||
    stage.settings.terrain.samples_z!=b.terrain.samples_z||
    stage.settings.terrain.size_x!=b.terrain.size_x||stage.settings.terrain.size_z!=b.terrain.size_z||
    stage.settings.scatter.requested_count<b.placements.size()||b.estimated_memory_bytes>plan.payload_bytes)
  return {Error::InvalidBundle,"stage geometry differs from its recipe or reserved size"};
 return check_stream(b,stage.glb,&stage.settings);
}

StageDrawResult prepare_stage_draw(const StageBundle& b,const StagedGlb& preview,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager) {
 if(auto checked=check_stream(b,preview,nullptr);!checked) return {std::move(checked),{}};
 return prepare_draw(b,preview,std::move(manager));
}

StageDrawResult prepare_stage_draw(const EditableStage& stage,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager) {
 if(auto checked=validate_editable_stage(stage);!checked) return {std::move(checked),{}};
 return prepare_draw(*stage.bundle,stage.glb,std::move(manager));
}

StagedGlb stage_terrain_glb(const StageBundle& b,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,std::uint64_t max_output_bytes) {
 return encode(b,nullptr,nullptr,std::move(manager),max_output_bytes);
}

EditableStage build_editable_stage(const StageBuildSettings& settings,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,std::uint64_t max_output_bytes) {
 // Cover admission as well as terrain generation. Pressure telemetry
 // may set floating-point flags while reserving the resident terrain.
 const detail::StageArithmetic arithmetic;
 if(!arithmetic) return {{},{},{{Error::TerrainGenerationFailed,"stage arithmetic unavailable"},{}}};
 const auto plan=plan_stage(settings);
 if(!plan.status) return {{},{},{plan.status,{}}};
 // Headers and BIN alone provide a lower bound. The exact check in encode
 // includes the variable-length JSON and accepted scatter placements.
 if(28U+binary_size(settings)>max_output_bytes)
  return {{},{},{{Error::MemoryBudgetExceeded,"terrain cannot fit GLB output budget"},{}}};
 return generate(settings,std::move(manager),max_output_bytes,nullptr);
}

EditableStage restore_editable_stage(const StagedGlb& asset,const std::string& stage_id,
 const creative::Budget& budget,std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager) {
 const auto invalid=[]()->EditableStage {
  return {{},{},{{Error::InvalidBundle,"missing or invalid V9E recipe"}, {}}};
 };
 if(!asset.status||!asset.bytes||!mtb::geometry::glb_container_valid(*asset.bytes)) return invalid();
 const auto& bytes=*asset.bytes;
 const auto length=mtb::geometry::glb_u32(bytes,12);
 const auto bin=20U+length;
 if(bytes.size()<bin+8U||mtb::geometry::glb_u32(bytes,bin+4U)!=0x004e4942U) return invalid();
 StageBuildSettings settings;
 settings.stage_id=stage_id;
 settings.budget=budget;
 const detail::StageArithmetic arithmetic;
 if(!arithmetic) return invalid();
 if(!detail::read_recipe({reinterpret_cast<const char*>(bytes.data()+20U),length},settings)) return invalid();
 const auto plan=plan_stage(settings);
 if(!plan.status) return {{},{},{plan.status,{}}};
 // Check the BIN size before any terrain allocation or noise evaluation.
 const auto binary=binary_size(settings);
 if(binary!=mtb::geometry::glb_u32(bytes,bin)||bin+8U+binary!=bytes.size()) return invalid();
 return generate(settings,std::move(manager),bytes.size(),&asset);
}
} // namespace mtbx::production
