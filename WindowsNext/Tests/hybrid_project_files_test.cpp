#include "../Source/Core/hybrid_project_files.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
int main(){
 using namespace mtb::sim_make;
 auto root=std::filesystem::temp_directory_path()/"mtbstudiox_hybrid_project_files_test";
 std::error_code ec;std::filesystem::remove_all(root,ec);
 auto file=root/"Projects"/"City Project.mtbx";
 HybridProjectSession first;ProjectSetup a;a.project_name="City Project";a.engine=EngineId::TransportTycoon;
 a.physics=mtb::stage::PhysicsProvider::None;
 if(!first.create(a)||!first.add_asset({11,EngineId::TransportTycoon,AssetKind::Building,"Town Hall","Assets/Town Hall.glb","hash-1",AssetState::Imported}))return 1;
 if(!save_project_file(file,first)||!std::filesystem::exists(file))return 2;
 HybridProjectSession loaded;
 if(!load_project_file(file,loaded)||loaded.setup().project_name!="City Project"||loaded.assets().count(EngineId::TransportTycoon)!=1)return 3;
 HybridProjectSession second;ProjectSetup b=a;b.project_name="City Project v2";
 if(!second.create(b)||!save_project_file(file,second))return 4;
 auto backup=file;backup+=L".bak1";
 if(!std::filesystem::exists(backup))return 5;
 HybridProjectSession from_backup;
 if(!load_project_file(backup,from_backup)||from_backup.setup().project_name!="City Project")return 6;
 {std::ofstream corrupt(file,std::ios::binary|std::ios::trunc);corrupt<<"bad project";}
 HybridProjectSession preserved;ProjectSetup keep;keep.project_name="Preserve me";keep.engine=EngineId::Fighting;
 if(!preserved.create(keep))return 7;
 if(load_project_file(file,preserved)||preserved.setup().project_name!="Preserve me")return 8;
 if(load_project_file(file,preserved,2))return 9;
 std::filesystem::remove_all(root,ec);
 return 0;
}