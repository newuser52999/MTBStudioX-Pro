#include "mtbx/production/stage_glb.hpp"
#include "integrations/GeometryProviderRegistry/glb.hpp"
#include <bit>
#include <fstream>
#include <iostream>
#include <limits>
#include <locale>

struct Comma final:std::numpunct<char> {
 char do_decimal_point() const override { return ','; }
};

int main(int argc,char** argv) {
 using namespace mtbx::production;
 using namespace mtb::memory;
 using mtb::geometry::glb_u32;
 auto pool=std::make_shared<MtbUmaMemoryManager>();
 if(!pool->initialize({})) return 1;
 StageBuildSettings s;
 s.stage_id="forest";
 s.terrain.samples_x=23U;
 s.terrain.samples_z=11U;
 s.scatter.requested_count=20;
 auto stage=prepare_resident_stage(s,pool);
 if(!stage.status||!stage.bundle) return 2;
 const auto charge=pool->telemetry().cpu_allocated_bytes;
 const auto& mesh=stage.bundle->terrain_mesh;
 constexpr auto limit=128U*1024U*1024U;
 auto encoded=stage_terrain_glb(*stage.bundle,pool,limit);
 if(!encoded.status||!encoded.bytes||!mtb::geometry::glb_container_valid(*encoded.bytes)) return 3;
 const auto& bytes=*encoded.bytes;
 const auto total=bytes.size();
 if(pool->telemetry().cpu_allocated_bytes!=charge+total) return 4;
 const auto json_size=glb_u32(bytes,12);
 const std::string json(bytes.begin()+20,bytes.begin()+20+json_size);
 const auto binary=28U+json_size;
 if(json.find(std::to_string(stage.bundle->placements.at(0).stable_id))==std::string::npos||
    binary+mesh.vertices.size()*32U+mesh.indices.size()*4U!=total) return 5;
 std::size_t pos=binary;
 for(const auto& v:mesh.vertices) {
  for(double value:{v.position.x,v.position.y,v.position.z,v.normal.x,v.normal.y,v.normal.z,v.u,v.v}) {
   if(std::bit_cast<float>(glb_u32(bytes,pos))!=static_cast<float>(value)) return 6;
   pos+=4U;
  }
 }
 for(auto i:mesh.indices) {
  if(glb_u32(bytes,pos)!=i) return 7;
  pos+=4U;
 }
 const auto old=std::locale::global(std::locale(std::locale::classic(),new Comma));
 {
  auto repeat=stage_terrain_glb(*stage.bundle,pool,total);
  if(!repeat.status||*repeat.bytes!=bytes) return 8;
 }
 std::locale::global(old);
 if(stage_terrain_glb(*stage.bundle,pool,total-1U).status.error!=Error::MemoryBudgetExceeded) return 9;
 if(stage_terrain_glb(*stage.bundle,{},limit).status.error!=Error::SharedMemoryDenied) return 10;
 auto invalid=*stage.bundle;
 invalid.terrain_mesh.indices[0]=0xffffffffU;
 if(stage_terrain_glb(invalid,pool,limit).status.error!=Error::InvalidBundle) return 11;
 s.terrain.amplitude=0.0;
 s.terrain.base_height=1e100;
 const auto huge=prepare_stage(s);
 if(!huge.status||stage_terrain_glb(huge.bundle,pool,limit).status.error!=Error::InvalidBundle) return 12;
 s.terrain.base_height=0.0;
 s.terrain.size_x=s.scatter.max_x=1e-60;
 const auto collapsed=prepare_stage(s);
 if(!collapsed.status||stage_terrain_glb(collapsed.bundle,pool,limit).status.error!=Error::InvalidBundle) return 13;
 if(pool->telemetry().cpu_allocated_bytes!=charge+total) return 14;
 if(argc==2) {
  std::ofstream output(argv[1],std::ios::binary);
  output.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(total));
  output.close();
  if(!output) return 15;
 }
 encoded.bytes.reset();
 if(pool->telemetry().cpu_allocated_bytes!=charge) return 16;
 UmaManagerConfig cfg{};
 cfg.platform.os_reserved_floor_bytes=cfg.platform.physical_ram_bytes-(charge+total-1U);
 if(!pool->update_platform_snapshot(cfg.platform)) return 17;
 if(stage_terrain_glb(*stage.bundle,pool,total).status.error!=Error::SharedMemoryDenied) return 18;
 stage.bundle.reset();
 if(pool->telemetry().active_allocations!=0U) return 19;
 std::cout<<"GLB staging passed ("<<total<<" bytes)\n";
}
