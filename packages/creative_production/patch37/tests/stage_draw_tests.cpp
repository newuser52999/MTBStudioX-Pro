#include "mtbx/production/stage_draw.hpp"
#include <array>
#include <barrier>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <thread>

using namespace mtbx::production;

static bool save(const char* path,std::span<const unsigned char> bytes) {
 std::ofstream file(path,std::ios::binary);
 file.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
 file.close();
 return file.good();
}

int main(int argc,char** argv) {
 using namespace mtb::memory;
 constexpr auto limit=128U*1024U*1024U;
 auto pool=std::make_shared<MtbUmaMemoryManager>();
 if(!pool->initialize({})) return 1;
 StageBuildSettings s;
 s.stage_id="draw";
 s.terrain.samples_x=4097;
 s.terrain.samples_z=2;
 s.terrain.frequency=0.87;
 s.scatter.requested_count=64;
 s.scatter.min_spacing=0;
 auto stage=build_editable_stage(s,pool,limit);
 if(!stage||stage.bundle->placements.size()!=64U) return 2;
 const auto held=pool->telemetry().cpu_allocated_bytes;
 if(prepare_stage_draw(stage,{}).status.error!=Error::SharedMemoryDenied) return 3;
 {
  auto changed=stage;
  changed.settings.terrain.seed++;
  if(prepare_stage_draw(changed,pool).packet) return 4;
  auto bytes=std::make_shared<std::vector<unsigned char>>(*stage.glb.bytes);
  bytes->back()^=1U;
  changed=stage;
  changed.glb.bytes=bytes;
  if(prepare_stage_draw(changed,pool).packet) return 5;
  const auto preview=stage_terrain_glb(*stage.bundle,pool,limit);
  if(!preview.status||!prepare_stage_draw(*stage.bundle,preview,pool).packet||
     prepare_stage_draw(*stage.bundle,stage.glb,pool).packet) return 6;
 }
 const auto marker_bytes=stage.bundle->placements.size()*sizeof(StageDrawMarker);
 UmaManagerConfig cfg;
 cfg.platform.os_reserved_floor_bytes=cfg.platform.physical_ram_bytes-held-marker_bytes+1U;
 if(!pool->update_platform_snapshot(cfg.platform)||
    prepare_stage_draw(stage,pool).status.error!=Error::SharedMemoryDenied||
    pool->telemetry().total_allocated_bytes!=held) return 7;
 --cfg.platform.os_reserved_floor_bytes;
 if(!pool->update_platform_snapshot(cfg.platform)) return 8;
 std::array<StageDrawResult,8> results{};
 std::barrier start(8);
 {
  std::array<std::jthread,8> workers;
  for(std::size_t i=0;i<workers.size();++i) {
   workers[i]=std::jthread([&,i]{ start.arrive_and_wait(); results[i]=prepare_stage_draw(stage,pool); });
  }
 }
 std::shared_ptr<const StageDrawPacket> packet;
 for(auto& result:results) {
  if(result.packet) {
   if(packet||!result.status) return 9;
   packet=std::move(result.packet);
  } else if(result.status.error!=Error::SharedMemoryDenied) return 10;
 }
 if(!packet||packet->backing!=stage.glb.bytes||
    pool->telemetry().cpu_allocated_bytes!=held+marker_bytes) return 11;
 const auto& mesh=stage.bundle->terrain_mesh;
 const auto glb_bytes=stage.glb.bytes->size();
 if(packet->vertices.size()!=mesh.vertices.size()*StageDrawPacket::vertex_stride||
    packet->indices.size()!=mesh.indices.size()*StageDrawPacket::index_stride||
    packet->vertices.data()+packet->vertices.size()!=packet->indices.data()||
    packet->indices.data()+packet->indices.size()!=stage.glb.bytes->data()+glb_bytes||
    packet->markers.size()!=stage.bundle->placements.size()||
    packet->maximum[0]!=100.0F||packet->maximum[2]!=100.0F) return 12;
 unsigned adjusted=0;
 for(std::size_t i=0;i<packet->markers.size();++i) {
  const auto& p=stage.bundle->placements[i];
  const auto& m=packet->markers[i];
  if(m.stable_id!=p.stable_id||m.x!=static_cast<float>(p.position.x)||
     m.z!=static_cast<float>(p.position.z)) return 13;
  if(m.y!=static_cast<float>(p.position.y)) ++adjusted;
 }
 if(!adjusted) return 14;
 stage={};
 if(pool->telemetry().cpu_allocated_bytes!=glb_bytes+marker_bytes) return 15;
 if(argc==6) {
  // Keep only the stored bytes. The original terrain and the first draw
  // packet have both been released when rebuilding the renderer views.
  StagedGlb keep{{},packet->backing};
  packet.reset();
  packet=prepare_saved_stage_draw(keep,s.budget,pool).packet;
  if(!packet||packet->backing!=keep.bytes) return 21;
 }
 if(argc==5||argc==6) {
  if(!save(argv[1],*packet->backing)||!save(argv[2],packet->vertices)||!save(argv[3],packet->indices))
   return 16;
  std::ofstream file(argv[4]);
  file<<std::setprecision(17);
  for(const auto& m:packet->markers) file<<m.stable_id<<' '<<m.x<<' '<<m.y<<' '<<m.z<<'\n';
  file.close();
  if(!file) return 17;
 }
 packet.reset();
 if(pool->telemetry().active_allocations||!pool->initialize({})) return 18;
 s.scatter.requested_count=0;
 auto bare=build_editable_stage(s,pool,limit);
 if(!bare) return 19;
 const auto before=pool->telemetry().cpu_allocated_bytes;
 const auto terrain_only=prepare_stage_draw(bare,pool);
 if(!terrain_only.packet||!terrain_only.packet->markers.empty()||
    pool->telemetry().cpu_allocated_bytes!=before) return 20;
 std::cout<<"Shared draw views verified, "<<adjusted<<" marker heights adjusted after rounding\n";
}
