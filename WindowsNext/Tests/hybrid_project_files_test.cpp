#include "../Source/Core/hybrid_project_files.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {
bool make_session(mtb::sim_make::HybridProjectSession& out,const std::string& name) {
 mtb::sim_make::ProjectSetup setup;
 setup.project_name=name;
 setup.engine=mtb::sim_make::EngineId::TransportTycoon;
 setup.physics=mtb::stage::PhysicsProvider::None;
 return out.create(setup);
}

bool expect_project_name(const std::filesystem::path& path,const std::string& expected) {
 mtb::sim_make::HybridProjectSession session;
 return mtb::sim_make::load_project_file(path,session)&&session.setup().project_name==expected;
}

bool no_staging_files(const std::filesystem::path& target) {
 std::error_code ec;
 auto tmp=target;tmp+=".tmp";
 auto bak_tmp=target;bak_tmp+=".bak.tmp";
 auto evicted=target;evicted+=".bak.evicting";
 return !std::filesystem::exists(tmp,ec)&&!ec&&
        !std::filesystem::exists(bak_tmp,ec)&&!ec&&
        !std::filesystem::exists(evicted,ec)&&!ec;
}
}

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

 // Missing primary file and explicit error handling in load_project_file.
 auto missing_path=root/"Projects"/"DoesNotExist.mtbx";
 if(load_project_file(missing_path,preserved)||preserved.setup().project_name!="Preserve me")return 19;
 if(load_project_file({},preserved)||load_project_file(file,preserved,0))return 20;
 auto zero_file=root/"Projects"/"Zero.mtbx";
 {std::ofstream empty_out(zero_file,std::ios::binary|std::ios::trunc);}
 if(load_project_file(zero_file,preserved)||preserved.setup().project_name!="Preserve me")return 21;

 // Preserve existing backups when the primary project is missing.
 auto missing_primary=root/"Projects"/"MissingPrimary.mtbx";
 HybridProjectSession s1,s2,s3,s4,s5;
 if(!make_session(s1,"v1")||!make_session(s2,"v2")||!make_session(s3,"v3")||!make_session(s4,"v4")||!make_session(s5,"v5"))return 22;
 if(!save_project_file(missing_primary,s1,3)||!save_project_file(missing_primary,s2,3)||!save_project_file(missing_primary,s3,3))return 23;
 auto mp_bak1=missing_primary;mp_bak1+=".bak1";
 auto mp_bak2=missing_primary;mp_bak2+=".bak2";
 if(!expect_project_name(mp_bak1,"v2")||!expect_project_name(mp_bak2,"v1"))return 24;
 if(!std::filesystem::remove(missing_primary,ec)||ec)return 25;
 if(save_project_file(missing_primary,HybridProjectSession{},3))return 26;
 if(!expect_project_name(mp_bak1,"v2")||!expect_project_name(mp_bak2,"v1"))return 27;
 if(!save_project_file(missing_primary,s4,3)||!no_staging_files(missing_primary))return 28;
 if(!expect_project_name(missing_primary,"v4")||!expect_project_name(mp_bak1,"v2")||!expect_project_name(mp_bak2,"v1"))return 29;
 // Same preservation check when backup_count == 1 and primary is missing.
 auto single_bak=root/"Projects"/"SingleBackupMissingPrimary.mtbx";
 auto sb_bak1=single_bak;sb_bak1+=".bak1";
 if(!save_project_file(single_bak,s1,1)||!save_project_file(single_bak,s2,1)||!expect_project_name(sb_bak1,"v1"))return 30;
 if(!std::filesystem::remove(single_bak,ec)||ec)return 31;
 if(!save_project_file(single_bak,s3,1)||!expect_project_name(single_bak,"v3")||!expect_project_name(sb_bak1,"v1"))return 32;

 // Successful 3-backup rotation and exact window retention.
 auto rot=root/"Projects"/"Rotate.mtbx";
 auto rot_b1=rot;rot_b1+=".bak1";
 auto rot_b2=rot;rot_b2+=".bak2";
 auto rot_b3=rot;rot_b3+=".bak3";
 auto rot_b4=rot;rot_b4+=".bak4";
 if(!save_project_file(rot,s1,3)||!save_project_file(rot,s2,3)||!save_project_file(rot,s3,3)||!save_project_file(rot,s4,3))return 33;
 if(!expect_project_name(rot,"v4")||!expect_project_name(rot_b1,"v3")||!expect_project_name(rot_b2,"v2")||!expect_project_name(rot_b3,"v1")||std::filesystem::exists(rot_b4,ec))return 34;
 if(!save_project_file(rot,s5,3)||!no_staging_files(rot))return 35;
 if(!expect_project_name(rot,"v5")||!expect_project_name(rot_b1,"v4")||!expect_project_name(rot_b2,"v3")||!expect_project_name(rot_b3,"v2")||std::filesystem::exists(rot_b4,ec))return 36;

 // Failed saves due to invalid session / backup count must leave primary and all backups intact.
 if(save_project_file(rot,HybridProjectSession{},3)||save_project_file(rot,s1,21)||save_project_file({},s1,3))return 37;
 if(!expect_project_name(rot,"v5")||!expect_project_name(rot_b1,"v4")||!expect_project_name(rot_b2,"v3")||!expect_project_name(rot_b3,"v2")||!no_staging_files(rot))return 38;

 // Failed replacement (target open without delete sharing on Windows, or read-only elsewhere)
 // must roll back backup rotation and preserve all backups.
#ifdef _WIN32
 HANDLE shared_read_primary=CreateFileW(rot.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(shared_read_primary==INVALID_HANDLE_VALUE)return 39;
 const bool saved_while_replace_blocked=save_project_file(rot,s1,3);
 CloseHandle(shared_read_primary);
 if(saved_while_replace_blocked)return 40;
#else
 std::filesystem::permissions(rot,std::filesystem::perms::owner_write,std::filesystem::perm_options::remove,ec);
 if(ec)return 39;
 if(save_project_file(rot,s1,3))return 40;
 std::filesystem::permissions(rot,std::filesystem::perms::owner_write,std::filesystem::perm_options::add,ec);
 if(ec)return 41;
#endif
 if(!expect_project_name(rot,"v5")||!expect_project_name(rot_b1,"v4")||!expect_project_name(rot_b2,"v3")||!expect_project_name(rot_b3,"v2")||!no_staging_files(rot))return 42;

#ifdef _WIN32
 // Failed copying when primary file is exclusively locked must preserve all backups.
 HANDLE locked_primary=CreateFileW(rot.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(locked_primary==INVALID_HANDLE_VALUE)return 43;
 const bool saved_while_primary_locked=save_project_file(rot,s1,3);
 CloseHandle(locked_primary);
 if(saved_while_primary_locked||!no_staging_files(rot))return 44;
 if(!expect_project_name(rot,"v5")||!expect_project_name(rot_b1,"v4")||!expect_project_name(rot_b2,"v3")||!expect_project_name(rot_b3,"v2"))return 45;

 // Failed rotation when a backup is exclusively locked must roll back prior moves and preserve every backup.
 HANDLE locked_bak1=CreateFileW(rot_b1.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(locked_bak1==INVALID_HANDLE_VALUE)return 46;
 const bool saved_while_bak1_locked=save_project_file(rot,s1,3);
 CloseHandle(locked_bak1);
 if(saved_while_bak1_locked||!no_staging_files(rot))return 47;
 if(!expect_project_name(rot,"v5")||!expect_project_name(rot_b1,"v4")||!expect_project_name(rot_b2,"v3")||!expect_project_name(rot_b3,"v2"))return 48;
#endif

 // Directory collision on target or backup slot fails cleanly without deleting sibling backups.
 auto dir_target=root/"Projects"/"DirTarget.mtbx";
 std::filesystem::create_directories(dir_target,ec);
 if(ec)return 49;
 if(save_project_file(dir_target,s1,3)||load_project_file(dir_target,preserved))return 50;
 auto conflict=root/"Projects"/"ConflictBak.mtbx";
 auto conflict_b1=conflict;conflict_b1+=".bak1";
 auto conflict_b2=conflict;conflict_b2+=".bak2";
 if(!save_project_file(conflict,s1,3)||!save_project_file(conflict,s2,3))return 51;
 std::filesystem::create_directories(conflict_b2,ec);
 if(ec)return 52;
 if(save_project_file(conflict,s3,3)||!no_staging_files(conflict))return 53;
 if(!expect_project_name(conflict,"v2")||!expect_project_name(conflict_b1,"v1")||!std::filesystem::is_directory(conflict_b2,ec))return 54;

 // Sparse backups (.bak1 and .bak3 present, .bak2 missing) must preserve .bak3 rather than deleting it.
 auto sparse=root/"Projects"/"Sparse.mtbx";
 auto sp_b1=sparse;sp_b1+=".bak1";
 auto sp_b2=sparse;sp_b2+=".bak2";
 auto sp_b3=sparse;sp_b3+=".bak3";
 if(!save_project_file(sparse,s1,3)||!save_project_file(sparse,s2,3)||!save_project_file(sparse,s3,3)||!save_project_file(sparse,s4,3))return 55;
 if(!std::filesystem::remove(sp_b2,ec)||ec)return 56;
 if(!save_project_file(sparse,s5,3)||!no_staging_files(sparse))return 57;
 if(!expect_project_name(sparse,"v5")||!expect_project_name(sp_b1,"v4")||!expect_project_name(sp_b2,"v3")||!expect_project_name(sp_b3,"v1"))return 58;

 std::filesystem::remove_all(root,ec);
 return 0;
}