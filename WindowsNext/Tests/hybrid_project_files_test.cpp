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
 if(!first.create(a)||!first.add_asset({11,EngineId::TransportTycoon,AssetKind::Building,"Town Hall","Assets/Town Hall.glb","hash-1",AssetState::Imported})||!first.add_asset({12,EngineId::TransportTycoon,AssetKind::Road,"Main Street","Assets/Roads/main.glb","hash-2",AssetState::Pending})||!first.add_asset({13,EngineId::TransportTycoon,AssetKind::Audio,"Music","Audio/music.wav","hash-3",AssetState::Imported})||!first.add_asset({14,EngineId::TransportTycoon,AssetKind::Background,"Video","Video/intro.mp4","hash-4",AssetState::Imported}))return 1;
 if(!first.add_media_clip({101,1,14,MediaClipKind::Video,0,500,10000,{} })||!first.add_media_clip({102,2,13,MediaClipKind::Audio,0,0,10000,{}})||!first.add_media_clip({103,3,0,MediaClipKind::Subtitle,1000,0,2500,"Welcome"}))return 16;
 if(first.add_media_clip({104,2,14,MediaClipKind::Audio,0,0,1000,{}})||first.add_media_clip({105,3,0,MediaClipKind::Subtitle,0,0,1000,{}})||first.add_media_clip({101,1,14,MediaClipKind::Video,0,0,1000,{}}))return 17;
 if(!save_project_file(file,first)||!std::filesystem::exists(file))return 2;
 HybridProjectSession loaded;
 if(!load_project_file(file,loaded)||loaded.setup().project_name!="City Project"||loaded.assets().count(EngineId::TransportTycoon)!=4)return 3;
 AssetBrowserQuery query;query.filter_engine=true;query.engine=EngineId::TransportTycoon;
 query.filter_state=true;query.state=AssetState::Imported;
 query.text="town";
 auto browser_page=loaded.search_assets(query);
 if(browser_page.total!=1||browser_page.items.size()!=1||browser_page.items[0]->id!=11)return 13;
 query.text="";query.filter_state=false;query.sort=AssetSort::IdDescending;
 browser_page=loaded.search_assets(query);
 if(browser_page.total!=4||browser_page.items[0]->id!=14)return 14;
 if(loaded.search_assets(AssetBrowserQuery{}).total!=4)return 15;
 if(loaded.media_timeline().size()!=3||loaded.media_timeline().clips()[0].id!=101||loaded.media_timeline().clips()[2].text!="Welcome"||loaded.media_timeline().find(102)->asset_id!=13)return 18;
 HybridProjectSession second;ProjectSetup b=a;b.project_name="City Project v2";
 if(!second.create(b)||!second.media_timeline().clips().empty()||!save_project_file(file,second))return 4;
 auto backup=file;backup+=L".bak1";
 if(!std::filesystem::exists(backup))return 5;
 HybridProjectSession from_backup;
 if(!load_project_file(backup,from_backup)||from_backup.setup().project_name!="City Project")return 6;
 HybridProjectSession third;ProjectSetup c=a;c.project_name="City Project v3";
 if(!third.create(c)||!save_project_file(file,third))return 10;
 auto backup2=file;backup2+=L".bak2";
 if(!std::filesystem::exists(backup2))return 11;
 HybridProjectSession from_backup2;
 if(!load_project_file(backup2,from_backup2)||from_backup2.setup().project_name!="City Project")return 12;
 {std::ofstream corrupt(file,std::ios::binary|std::ios::trunc);corrupt<<"bad project";}
 HybridProjectSession preserved;ProjectSetup keep;keep.project_name="Preserve me";keep.engine=EngineId::Fighting;
 if(!preserved.create(keep))return 7;
 if(load_project_file(file,preserved)||preserved.setup().project_name!="Preserve me")return 8;
 if(load_project_file(file,preserved,2))return 9;
 std::filesystem::remove_all(root,ec);
 return 0;
}