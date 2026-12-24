#include "mtbx/production/stage_glb.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <string_view>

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
 std::cout<<"Editable recipe, exact regeneration and budget checks passed\n";
}
