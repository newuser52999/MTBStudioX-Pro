#include "mtbx/production/stage_draw.hpp"
#include <cfenv>
#include <algorithm>
#include <array>
#include <barrier>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <string_view>
#include <thread>

using namespace mtbx::production;
using Bytes=std::vector<unsigned char>;

int main(int argc,char** argv) {
 const auto pool=std::make_shared<mtb::memory::MtbUmaMemoryManager>();
 if(!pool->initialize({})) return 1;
 constexpr auto limit=128U*1024U*1024U;
 StageBuildSettings s;
 s.stage_id="ridge";
 s.terrain={43,29,101.5,93.25,-0.0,17.5,0.1723,7,0.625,0xffffffffffffffffULL};
 s.scatter={101,1.25,98.5,2.75,91.0,0.375,0xfedcba9876543210ULL};
 // Even the packed vertex/index block exceeds this limit. Reject before
 // reserving terrain storage or evaluating the procedural generator.
 constexpr auto binary=43U*29U*32U+42U*28U*24U;
 if(build_editable_stage(s,pool,binary).glb.status.error!=Error::MemoryBudgetExceeded||
    pool->telemetry().peak_allocated_bytes!=0U) return 24;
 auto created=build_editable_stage(s,pool,limit);
 if(!created) return 2;
 const auto input=created.glb;
 const auto& bytes=*input.bytes;
 if(argc==2) {
  std::ofstream out(argv[1],std::ios::binary);
  out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
  out.close();
  if(!out) return 3;
 }
 const auto plan=plan_stage(s);
 if(!plan.status) return 4;
 const auto preview=stage_terrain_glb(*created.bundle,pool,limit);
 if(!preview.status||restore_editable_stage(preview,s.stage_id,s.budget,pool)) return 5;
 const auto heights=created.bundle->terrain.heights;
 created={};
 const auto held=pool->telemetry().cpu_allocated_bytes;
 auto budget=s.budget;
 budget.max_vertices=1;
 if(restore_editable_stage(input,"limited",budget,pool).glb.status.error!=Error::VertexBudgetExceeded)
  return 6;
 budget=s.budget;
 budget.max_memory_bytes=plan.payload_bytes-1U;
 if(restore_editable_stage(input,"limited",budget,pool).glb.status.error!=Error::MemoryBudgetExceeded)
  return 7;
 if(restore_editable_stage(input,"",s.budget,pool)||restore_editable_stage(input,"a",s.budget,{})) return 8;

 // Only the regenerated terrain should need new memory, even while both
 // immutable GLBs remain resident. A one-byte shortfall must reject admission.
 mtb::memory::UmaManagerConfig cfg;
 cfg.platform.os_reserved_floor_bytes=cfg.platform.physical_ram_bytes-held-plan.payload_bytes+1U;
 if(!pool->update_platform_snapshot(cfg.platform)) return 9;
 if(restore_editable_stage(input,"a",s.budget,pool).glb.status.error!=Error::SharedMemoryDenied)
  return 10;
 --cfg.platform.os_reserved_floor_bytes;
 if(!pool->update_platform_snapshot(cfg.platform)) return 11;
 budget.max_memory_bytes=plan.payload_bytes;
 {
  const auto edit=restore_editable_stage(input,"renamed",budget,pool);
  if(!edit||edit.glb.bytes!=input.bytes||edit.bundle->terrain.heights!=heights||
     edit.settings.stage_id!="renamed"||edit.bundle->stage_id!="renamed"||
     edit.settings.budget.max_memory_bytes!=budget.max_memory_bytes||
     pool->telemetry().cpu_allocated_bytes!=held+plan.payload_bytes) return 12;
  const auto& t=edit.settings.terrain;
  const auto& p=edit.settings.scatter;
  if(t.samples_x!=43U||t.samples_z!=29U||t.size_x!=101.5||t.size_z!=93.25||
     !std::signbit(t.base_height)||t.amplitude!=17.5||t.frequency!=0.1723||
     t.octaves!=7U||t.persistence!=0.625||t.seed!=s.terrain.seed||
     p.requested_count!=101U||p.min_x!=1.25||p.max_x!=98.5||p.min_z!=2.75||
     p.max_z!=91.0||p.min_spacing!=0.375||p.seed!=s.scatter.seed) return 13;
 }
 if(pool->telemetry().cpu_allocated_bytes!=held) return 14;
 // Eight consumers of a single saved asset contend for one terrain slot.
 // Keep the winner live until all other admissions have completed.
 {
  std::array<EditableStage,8> edits{};
  std::barrier start(8);
  {
   std::array<std::jthread,8> readers;
   for(std::size_t i=0;i<readers.size();++i) {
    readers[i]=std::jthread([&,i]{
     start.arrive_and_wait();
     edits[i]=restore_editable_stage(input,s.stage_id,budget,pool);
    });
   }
  }
  unsigned admitted=0;
  for(const auto& edit:edits) {
   if(edit) {
    ++admitted;
    if(edit.glb.bytes!=input.bytes||edit.bundle->terrain.heights!=heights) return 25;
   } else if(edit.glb.status.error!=Error::SharedMemoryDenied||edit.bundle||edit.glb.bytes) return 26;
  }
  if(admitted!=1U||pool->telemetry().cpu_allocated_bytes!=held+plan.payload_bytes) return 27;
 }
 if(pool->telemetry().cpu_allocated_bytes!=held) return 28;
 if(!pool->update_platform_snapshot({})) return 15;
 constexpr std::string_view prefix="mtbxRecipeV1\":\"";
 const auto it=std::search(bytes.begin(),bytes.end(),prefix.begin(),prefix.end());
 if(it==bytes.end()) return 16;
 const auto first=static_cast<std::size_t>(it-bytes.begin())+prefix.size();
 const auto rejected=[&](Bytes bad) {
  StagedGlb changed{{},std::make_shared<const Bytes>(std::move(bad))};
  const auto edit=restore_editable_stage(changed,"a",s.budget,pool);
  return !edit&&!edit.bundle&&!edit.glb.bytes&&pool->telemetry().cpu_allocated_bytes==held;
 };
 auto bad=bytes;
 bad[first]='x';
 if(!rejected(bad)) return 17;
 bad=bytes;
 bad[first]='1'; // encoded value would truncate to original sample count
 if(!rejected(bad)) return 18;
 bad=bytes;
 std::fill_n(bad.begin()+static_cast<std::ptrdiff_t>(first+2U*16U),16,'f');
 if(!rejected(bad)) return 19;
 bad=bytes;
 bad[first+9U*16U]='0'; // legitimate but different terrain seed
 if(!rejected(bad)) return 20;
 bad=bytes;
 bad.back()^=1U;
 if(!rejected(bad)) return 21;
 bad=bytes;
 bad.resize(23U);
 if(!rejected(bad)) return 22;
 if(build_editable_stage(s,pool,bytes.size()-1U)||pool->telemetry().cpu_allocated_bytes!=held) return 23;
 // This offset cancels the rounded height at (1,1) exactly. Contracting
 // noise arithmetic into FMAs produced 2^-55 instead, changing one GLB
 // byte and making a recipe from the non-FMA build fail exact replay.
 StageBuildSettings cross;
 cross.stage_id="cross";
 cross.terrain={4,3,100.0,100.0,0x1.f190fea213576p-4,12.0,0.035,5,0.5,1};
 const auto reference=build_editable_stage(cross,pool,limit);
 if(!reference||reference.bundle->terrain.heights.at(5)!=0.0) return 29;
 // Simultaneous jobs must agree on bytes without leaking the stage's
 // arithmetic settings back into the calling worker.
 {
  constexpr std::array modes{FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO};
  std::array<bool,4> passed{};
  std::barrier gate(4);
  {
   std::array<std::jthread,4> workers;
   for(std::size_t i=0;i<modes.size();++i) {
    workers[i]=std::jthread([&,i] {
     const bool set=std::fesetround(modes[i])==0;
     gate.arrive_and_wait();
     if(!set||std::feclearexcept(FE_ALL_EXCEPT)!=0) return;
     const auto again=build_editable_stage(s,pool,limit);
     if(!again||*again.glb.bytes!=bytes||std::fegetround()!=modes[i]||
        std::fetestexcept(FE_ALL_EXCEPT)!=0) return;
     const auto loaded=restore_editable_stage(input,s.stage_id,s.budget,pool);
     if(!loaded||loaded.bundle->terrain.heights!=again.bundle->terrain.heights||
        std::fegetround()!=modes[i]) return;
     const auto packet=prepare_stage_draw(loaded,pool);
     if(!packet.packet||packet.packet->backing!=input.bytes||std::fegetround()!=modes[i]) return;
     auto bad_settings=s;
     bad_settings.terrain.octaves=0;
     passed[i]=!build_editable_stage(bad_settings,pool,limit)&&std::fegetround()==modes[i];
    });
   }
  }
  for(bool ok:passed) if(!ok) return 30;
 }
 std::cout<<"Editable recipe, exact regeneration and budget checks passed\n";
}
