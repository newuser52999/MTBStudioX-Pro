#include "mtbx/production/stage_glb.hpp"
#include "integrations/GeometryProviderRegistry/glb.hpp"
#include <bit>
#include <fstream>
#include <cmath>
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
 // A one-ULP edit remains within the double surface tolerance, but
 // the placement itself lies just beyond the binary32 input range.
 s.terrain.size_x=s.scatter.max_x=100.0;
 s.terrain.base_height=std::numeric_limits<float>::max();
 auto limit_case=prepare_stage(s);
 if(!limit_case.status||limit_case.bundle.placements.empty()) return 20;
 // The preview computes (min+max)/2 and max-min in binary32. Both
 // operations must stay finite even if the local cell edges are safe.
 if(stage_terrain_glb(limit_case.bundle,pool,limit).status.error!=Error::InvalidBundle) return 29;
 s.terrain.base_height=-std::numeric_limits<float>::max();
 if(build_editable_stage(s,pool,limit).glb.status.error!=Error::InvalidBundle) return 30;
 s.terrain.base_height=std::numeric_limits<float>::max()/2.0;
 if(!build_editable_stage(s,pool,limit)) return 31;
 auto& pos_y=limit_case.bundle.placements.front().position.y;
 pos_y=std::nextafter(pos_y,std::numeric_limits<double>::infinity());
 if(!validate_stage_bundle(limit_case.bundle)||
    stage_terrain_glb(limit_case.bundle,pool,limit).status.error!=Error::InvalidBundle) return 21;
 // Float coordinates can each be normal yet the projected area can vanish.
 s.terrain.base_height=0.0;
 s.terrain.size_x=s.scatter.max_x=1e-22;
 s.terrain.size_z=s.scatter.max_z=1e-22;
 auto tiny=prepare_stage(s);
 if(!tiny.status||stage_terrain_glb(tiny.bundle,pool,limit).status.error!=Error::InvalidBundle) return 22;
 // A huge pair of finite heights can overflow a renderer's edge subtraction.
 s.terrain.size_x=s.scatter.max_x=100.0;
 s.terrain.size_z=s.scatter.max_z=100.0;
 s.scatter.requested_count=0;
 auto edge=prepare_stage(s);
 if(!edge.status) return 23;
 auto& b=edge.bundle;
 const double top=std::numeric_limits<float>::max();
 b.terrain_mesh.bounds.maximum.y=b.terrain.heights[0]=b.terrain_mesh.vertices[0].position.y=top;
 b.terrain_mesh.bounds.minimum.y=b.terrain.heights[1]=b.terrain_mesh.vertices[1].position.y=-top;
 if(!validate_stage_bundle(b)||stage_terrain_glb(b,pool,limit).status.error!=Error::InvalidBundle) return 24;
 s.terrain.size_x=s.scatter.max_x=1.0;
 s.terrain.size_z=s.scatter.max_z=1.0;
 auto span=prepare_stage(s);
 if(!span.status) return 32;
 auto& grid=span.bundle;
 for(std::size_t i=0;i<grid.terrain.heights.size();++i) {
  const auto y=(grid.terrain_mesh.vertices[i].u-0.5)*1.5*top;
  grid.terrain.heights[i]=grid.terrain_mesh.vertices[i].position.y=y;
 }
 grid.terrain_mesh.bounds.minimum.y=grid.terrain.heights.front();
 grid.terrain_mesh.bounds.maximum.y=grid.terrain.heights.back();
 if(!validate_stage_bundle(grid)||
    stage_terrain_glb(grid,pool,limit).status.error!=Error::InvalidBundle) return 33;
 if(pool->telemetry().cpu_allocated_bytes!=charge+total) return 14;
 if(argc>=2) {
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
 if(argc==3) {
  if(!pool->initialize({})) return 25;
  StageBuildSettings fine;
  fine.stage_id="rounding";
  fine.terrain.samples_x=4097U;
  fine.terrain.samples_z=2U;
  fine.terrain.frequency=0.87;
  fine.scatter.requested_count=64U;
  fine.scatter.min_spacing=0.0;
  auto dense=prepare_resident_stage(fine,pool);
  if(!dense.status) return 26;
  auto asset=stage_terrain_glb(*dense.bundle,pool,limit);
  if(!asset.status) return 27;
  std::ofstream output(argv[2],std::ios::binary);
  output.write(reinterpret_cast<const char*>(asset.bytes->data()),static_cast<std::streamsize>(asset.bytes->size()));
  output.close();
  if(!output) return 28;
 }
 std::cout<<"GLB staging passed ("<<total<<" bytes)\n";
}
