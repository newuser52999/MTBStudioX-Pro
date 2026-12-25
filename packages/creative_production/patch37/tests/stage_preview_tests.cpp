#include "mtbx/production/stage_draw.hpp"
#include <array>
#include <barrier>
#include <charconv>
#include <stdexcept>
#include <iostream>
#include <string_view>
#include <thread>

using namespace mtbx::production;
using Bytes=std::vector<unsigned char>;
static void set_word(Bytes& target,std::size_t pos,std::uint32_t word) {
 for(unsigned i=0;i<4;++i) target.at(pos+i)=static_cast<unsigned char>(word>>(8*i));
}
// Reproduce the older writer independently. It rounded the original Y to
// float instead of evaluating the rounded mesh at the new X/Z.
static StagedGlb compact_fixture(const StageBundle& stage,const StagedGlb& file,bool duplicate) {
 const auto& src=*file.bytes;
 const auto start=src.size()-32U*stage.terrain_mesh.vertices.size()-4U*stage.terrain_mesh.indices.size();
 std::string text(reinterpret_cast<const char*>(src.data()+20U),start-28U);
 const auto begin=text.find(R"({"id":)");
 const auto end=text.find(R"(]}}],"meshes":[)");
 const auto first=stage.placements.front().stable_id;
 std::string body;
 for(const auto& p:stage.placements) {
  if(!body.empty()) body+=',';
  body+=R"({"id":")"+std::to_string(duplicate?first:p.stable_id)+R"(","position":[)";
  for(double x:{p.position.x,p.position.y,p.position.z}) {
   char tmp[64];
   const auto r=std::to_chars(tmp,tmp+sizeof(tmp),static_cast<float>(x));
   if(r.ec!=std::errc{}) throw std::runtime_error("fixture formatting");
   body.append(tmp,r.ptr);
   body+=',';
  }
  body.back()=']';body+='}';
 }
 text.replace(begin,end-begin,body);
 while(text.back()==' ') text.pop_back();
 while(text.size()%4U) text+=' ';
 auto out=std::make_shared<Bytes>(src.begin(),src.begin()+20);
 out->insert(out->end(),text.begin(),text.end());
 out->insert(out->end(),src.begin()+static_cast<std::ptrdiff_t>(start-8U),src.end());
 set_word(*out,8U,static_cast<std::uint32_t>(out->size()));
 set_word(*out,12U,static_cast<std::uint32_t>(text.size()));
 return {{},out};
}
int main() {
 using namespace mtb::memory;
 constexpr auto limit=128U<<20;
 auto pool=std::make_shared<MtbUmaMemoryManager>();
 if(!pool->initialize({})) return 1;
 StageBuildSettings settings;
 settings.stage_id="saved-preview";
 settings.terrain.samples_x=31;
 settings.terrain.samples_z=23;
 settings.scatter.requested_count=24;
 settings.scatter.min_spacing=0;
 auto stage=build_editable_stage(settings,pool,limit);
 if(!stage) return 2;
 auto legacy=stage_terrain_glb(*stage.bundle,pool,limit);
 if(!legacy.status||stage.bundle->placements.size()!=24U) return 22;
 {
  const auto compact=compact_fixture(*stage.bundle,legacy,false);
  const auto before=*compact.bytes;
  const auto recovery=StagePreviewMode::RecoverCompactMarkers;
  if(prepare_saved_stage_draw(compact,settings.budget,pool).packet) return 23;
  const auto loaded=prepare_saved_stage_draw(compact,settings.budget,pool,recovery);
  const auto expected=prepare_stage_draw(stage,pool);
  if(!loaded.packet||!expected.packet||!loaded.packet->corrected_heights||
     loaded.packet->markers.size()!=expected.packet->markers.size()||*compact.bytes!=before||
     loaded.packet->backing!=compact.bytes) return 24;
  for(std::size_t i=0;i<expected.packet->markers.size();++i) {
   const auto& a=expected.packet->markers[i];
   const auto& b=loaded.packet->markers[i];
   if(a.x!=b.x||a.y!=b.y||a.z!=b.z||a.stable_id!=b.stable_id) return 25;
  }
  const auto duplicate=compact_fixture(*stage.bundle,legacy,true);
  if(prepare_saved_stage_draw(duplicate,settings.budget,pool,recovery).packet||
     prepare_saved_stage_draw(legacy,settings.budget,pool,static_cast<StagePreviewMode>(99)).packet)
   return 26;
 }
 auto stored=stage.glb;
 const auto marker_bytes=stage.bundle->placements.size()*sizeof(StageDrawMarker);
 const auto vertices=stage.bundle->terrain_mesh.vertices.size();
 const auto triangles=stage.bundle->terrain_mesh.indices.size()/3U;
 stage={};
 if(!legacy.status||restore_editable_stage(legacy,"legacy",settings.budget,pool)) return 3;
 auto budget=settings.budget;
 const auto held=pool->telemetry().total_allocated_bytes;
 UmaManagerConfig cfg;
 cfg.platform.os_reserved_floor_bytes=cfg.platform.physical_ram_bytes-held-marker_bytes+1U;
 if(!pool->update_platform_snapshot(cfg.platform)) return 4;
 if(prepare_saved_stage_draw(stored,budget,pool).status.error!=Error::SharedMemoryDenied||
    pool->telemetry().total_allocated_bytes!=held) return 5;
 --cfg.platform.os_reserved_floor_bytes;
 if(!pool->update_platform_snapshot(cfg.platform)) return 6;
 if(restore_editable_stage(stored,"x",budget,pool).glb.status.error!=Error::SharedMemoryDenied) return 7;
 for(const auto& input:{legacy,stored}) {
  auto drawn=prepare_saved_stage_draw(input,budget,pool);
  if(!drawn.packet||!drawn.status||drawn.packet->backing!=input.bytes||
     drawn.packet->markers.size()!=24U||drawn.packet->samples_x!=31U||drawn.packet->samples_z!=23U||
     drawn.packet->vertices.size()!=vertices*32U||drawn.packet->indices.size()!=triangles*12U||
     pool->telemetry().total_allocated_bytes!=held+marker_bytes) return 8;
 }
 budget.max_vertices=vertices-1U;
 if(prepare_saved_stage_draw(stored,budget,pool).status.error!=Error::VertexBudgetExceeded) return 9;
 budget.max_vertices=vertices;
 budget.max_triangles=triangles-1U;
 if(prepare_saved_stage_draw(stored,budget,pool).status.error!=Error::TriangleBudgetExceeded) return 10;
 budget.max_triangles=triangles;
 budget.max_memory_bytes=stored.bytes->size()+marker_bytes-1U;
 if(prepare_saved_stage_draw(stored,budget,pool).status.error!=Error::MemoryBudgetExceeded) return 11;
 ++budget.max_memory_bytes;
 if(!prepare_saved_stage_draw(stored,budget,pool).packet||
    prepare_saved_stage_draw(stored,budget,{}).packet||prepare_saved_stage_draw({},budget,pool).packet) return 12;

 const auto& valid=*stored.bytes;
 const auto rejected=[&](Bytes bytes) {
  const auto result=prepare_saved_stage_draw({{},std::make_shared<const Bytes>(std::move(bytes))},budget,pool);
  return !result.packet&&result.status.error==Error::InvalidBundle&&pool->telemetry().total_allocated_bytes==held;
 };
 const auto bin=valid.size()-vertices*32U-triangles*12U;
 const auto indices=bin+vertices*32U;
 for(const auto pos:{bin,bin+4U,bin+8U,bin+12U,bin+16U,bin+20U,bin+24U,bin+28U,
                     bin+32U,indices,indices+4U,valid.size()-4U}) {
  auto changed=valid;
  set_word(changed,pos,0x7fc00000U);
  if(!rejected(std::move(changed))) return 13;
 }
 for(const auto pos:{bin+32U,bin+16U,indices+4U,indices+8U}) {
  auto changed=valid;
  set_word(changed,pos,0U);
  if(!rejected(std::move(changed))) return 14;
 }
 auto changed=valid;
 const std::string_view json(reinterpret_cast<const char*>(valid.data()+20U),bin-28U);
 for(const auto key:{"position\":[","byteStride\":","byteOffset\":","count\":","mtbxPlacements\":["}) {
  changed=valid;
  const auto pos=json.find(key);
  if(pos==json.npos) return 15;
  changed.at(20U+pos+std::string_view(key).size())='?';
  if(!rejected(std::move(changed))) return 16;
 }
 // Change the marker's Y while keeping legal JSON and the same byte count.
 changed=valid;
 const auto y=20U+json.find(',',json.find("position\":["))+1U;
 auto& digit=changed.at(y+(changed.at(y)=='-'?1U:0U));
 digit=digit=='7'?'6':'7';
 if(prepare_saved_stage_draw({{},std::make_shared<const Bytes>(changed)},budget,pool,
      StagePreviewMode::RecoverCompactMarkers).packet||!rejected(std::move(changed))) return 17;
 std::array<StageDrawResult,8> results;
 std::barrier start(8);
 {
  std::array<std::jthread,8> threads;
  for(std::size_t i=0;i<threads.size();++i) threads[i]=std::jthread([&,i] {
   start.arrive_and_wait();
   results[i]=prepare_saved_stage_draw(stored,budget,pool);
  });
 }
 std::shared_ptr<const StageDrawPacket> retained;
 for(auto& r:results) {
  if(!r.packet) { if(r.status.error!=Error::SharedMemoryDenied) return 18; }
  else { if(retained) return 19; retained=std::move(r.packet); }
 }
 const auto expected=stored.bytes->size()+marker_bytes;
 legacy={};stored={};
 if(!retained||pool->telemetry().total_allocated_bytes!=expected||retained->markers.size()!=24U||
    retained->indices.data()+retained->indices.size()!=retained->backing->data()+retained->backing->size()) return 20;
 retained.reset();
 if(pool->telemetry().active_allocations) return 21;
 std::cout<<"Saved previews, stream validation, exact-budget admission and release passed\n";
}
