// Deleting a project asset must not orphan timeline clips. Reproduces the
// Codex Windows report: an imported background (ID 1) used by an image clip
// was deleted along with its file while the clip stayed on the timeline.
#include "../Source/Core/hybrid_engine.hpp"
#include <filesystem>
#include <fstream>
#include <string>

namespace {
namespace fs=std::filesystem;
using namespace mtb;

bool write_file(const fs::path& path){
 std::error_code ec;fs::create_directories(path.parent_path(),ec);
 std::ofstream out(path,std::ios::binary);out<<"png-bytes";return out.good();
}
sim_make::AssetRecord image(std::uint64_t id,const std::string& file){
 return {id,sim_make::EngineId::Platformer,sim_make::AssetKind::Background,
         "Background "+std::to_string(id),"Assets/"+file,"",sim_make::AssetState::Imported};
}
sim_make::MediaTimelineClip clip(std::uint64_t id,std::uint64_t asset,std::uint64_t start){
 return {id,1,asset,sim_make::MediaClipKind::Image,start,0,500,{}};
}
}

int main(){
 const auto root=fs::temp_directory_path()/"mtb_project_asset_removal_test";
 std::error_code ec;fs::remove_all(root,ec);
 const auto a=root/"Assets"/"a.png",b=root/"Assets"/"b.png",c=root/"Assets"/"c.png";
 if(!write_file(a)||!write_file(b)||!write_file(c))return 1;

 hybrid::HybridEngine engine;
 sim_make::ProjectSetup setup;setup.project_name="Asset removal";
 setup.engine=sim_make::EngineId::Platformer;
 if(!engine.create_project(setup))return 2;
 engine.set_project_asset_root(root);
 auto& session=engine.project();
 if(!session.add_asset(image(1,"a.png"))||!session.add_asset(image(2,"b.png"))||
    !session.add_asset(image(3,"c.png")))return 3;
 // Asset 1 is used twice, asset 2 once, asset 3 by nothing.
 if(!session.add_media_clip(clip(10,1,0))||!session.add_media_clip(clip(11,1,500))||
    !session.add_media_clip(clip(12,2,1000)))return 4;

 // Single deletion of a referenced asset is refused and changes nothing.
 if(!engine.project_asset_in_use(1)||!engine.project_asset_in_use(2)||engine.project_asset_in_use(3))return 5;
 if(engine.remove_project_asset(1))return 6;
 if(!fs::exists(a)||!session.assets().find(1)||session.media_timeline().size()!=3)return 7;

 // Bulk deletion, as the asset browser does it: only the unused asset goes.
 unsigned removed=0,skipped=0;
 for(std::uint64_t id:{1ull,2ull,3ull}){
  if(engine.project_asset_in_use(id)){++skipped;continue;}
  if(engine.remove_project_asset(id))++removed;else ++skipped;
 }
 if(removed!=1||skipped!=2)return 8;
 if(fs::exists(c)||session.assets().find(3)||!fs::exists(a)||!fs::exists(b))return 9;
 // Even skipping the pre-check, the engine itself must refuse.
 if(engine.remove_project_asset(2)||!fs::exists(b))return 10;

 // Removing one of two clips keeps asset 1 protected; removing the last frees it.
 if(!session.remove_media_clip(10)||!engine.project_asset_in_use(1)||engine.remove_project_asset(1))return 11;
 if(!session.remove_media_clip(11)||engine.project_asset_in_use(1))return 12;
 if(!engine.remove_project_asset(1)||fs::exists(a)||session.assets().find(1))return 13;
 if(!session.remove_media_clip(12)||!engine.remove_project_asset(2)||fs::exists(b))return 14;

 // Every remaining clip still resolves to a live asset.
 for(const auto& item:session.media_timeline().clips())
  if(item.asset_id&&!session.assets().find(item.asset_id))return 15;
 if(!session.assets().records().empty())return 16;
 // An unknown ID stays a plain refusal.
 if(engine.project_asset_in_use(99)||engine.remove_project_asset(99))return 17;
 fs::remove_all(root,ec);
 return 0;
}
