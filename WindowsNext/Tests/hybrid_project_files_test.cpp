#include "../Source/AppShell/autosave.hpp"
#include "../Source/Core/utf8_path.hpp"
#include "../Source/Core/hybrid_project_files.hpp"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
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
 auto journal=target;journal+=".bak.journal";
 auto journal_tmp=target;journal_tmp+=".bak.journal.tmp";
 return !std::filesystem::exists(tmp,ec)&&!ec&&
        !std::filesystem::exists(bak_tmp,ec)&&!ec&&
        !std::filesystem::exists(evicted,ec)&&!ec&&
        !std::filesystem::exists(journal,ec)&&!ec&&
        !std::filesystem::exists(journal_tmp,ec)&&!ec;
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

 // Crash after journal publication or any rename, including sparse backup chains.
 for(bool sparse:{false,true}){
  for(unsigned completed=0;completed<=(sparse?2u:4u);++completed){
   auto base=root/"Projects"/((sparse?"Sparse":"Full")+std::to_string(completed)+".mtbx");
   auto slot=[&](const std::string& suffix){auto path=base;path+=suffix;return path;};
   if(!save_project_file(base,s1)||!save_project_file(base,s2)||
      !save_project_file(base,s3)||!save_project_file(base,s4))return 110;
   if(sparse&&!std::filesystem::remove(slot(".bak2"),ec))return 111;
   project_file_detail::BackupRotationTransaction rotation{base,3};
   std::vector<project_file_detail::BackupMove> plan;
   if(!rotation.plan_moves(plan)||plan.size()!=(sparse?2u:4u))return 112;
   if(!std::filesystem::copy_file(base,slot(".bak.tmp"),ec)||
      !std::filesystem::copy_file(base,slot(".tmp"),ec))return 113;
   if(!project_file_detail::write_journal(slot(".bak.journal"),project_file_detail::JournalPhase::Rotating,plan))return 114;
   for(unsigned i=0;i<completed;++i){
    std::filesystem::rename(slot(plan[i].from_suffix),slot(plan[i].to_suffix),ec);
    if(ec)return 115;
   }
   if(!recover_project_backups(base)||!recover_project_backups(base)||!no_staging_files(base))return 116;
   if(!expect_project_name(base,"v4")||!expect_project_name(slot(".bak1"),"v3")||
      !expect_project_name(slot(".bak3"),"v1"))return 117;
   if(sparse?std::filesystem::exists(slot(".bak2")):!expect_project_name(slot(".bak2"),"v2"))return 118;
   if(!save_project_file(base,s5)||!expect_project_name(base,"v5")||
      !expect_project_name(slot(".bak1"),"v4")||!no_staging_files(base))return 119;
  }
 }

 // Interrupted backup recovery with a ROTATING journal (crash before replace_file).
 auto jrot=root/"Projects"/"JournalInterrupted.mtbx";
 auto jrot_b1=jrot;jrot_b1+=".bak1";
 auto jrot_b2=jrot;jrot_b2+=".bak2";
 auto jrot_b3=jrot;jrot_b3+=".bak3";
 auto jrot_ev=jrot;jrot_ev+=".bak.evicting";
 auto jrot_tmp=jrot;jrot_tmp+=".tmp";
 auto jrot_bak_tmp=jrot;jrot_bak_tmp+=".bak.tmp";
 auto jrot_journal=jrot;jrot_journal+=".bak.journal";
 if(!save_project_file(jrot,s1,3)||!save_project_file(jrot,s2,3)||!save_project_file(jrot,s3,3)||!save_project_file(jrot,s4,3))return 59;
 // Simulate interrupted mid-save after moving .bak3->.bak.evicting, .bak2->.bak3, .bak1->.bak2, .bak.tmp->.bak1 while .tmp still exists.
 std::filesystem::rename(jrot_b3,jrot_ev,ec);if(ec)return 60;
 std::filesystem::rename(jrot_b2,jrot_b3,ec);if(ec)return 61;
 std::filesystem::rename(jrot_b1,jrot_b2,ec);if(ec)return 62;
 std::filesystem::copy_file(jrot,jrot_b1,std::filesystem::copy_options::overwrite_existing,ec);if(ec)return 63;
 {std::ofstream out(jrot_tmp,std::ios::binary|std::ios::trunc);if(!save_project(out,s5))return 64;}
 {std::ofstream jout(jrot_journal,std::ios::binary|std::ios::trunc);
  jout<<"MTBBACKUP_JOURNAL 1\nROTATING 4\n\".bak3\" \".bak.evicting\"\n\".bak2\" \".bak3\"\n\".bak1\" \".bak2\"\n\".bak.tmp\" \".bak1\"\n";
  if(!jout)return 65;}
 if(!recover_project_backups(jrot,3)||!no_staging_files(jrot))return 66;
 if(!expect_project_name(jrot,"v4")||!expect_project_name(jrot_b1,"v3")||!expect_project_name(jrot_b2,"v2")||!expect_project_name(jrot_b3,"v1"))return 67;

 // Interrupted backup recovery with a COMMITTED journal (crash after replace_file succeeded).
 std::filesystem::copy_file(jrot_b3,jrot_ev,std::filesystem::copy_options::overwrite_existing,ec);if(ec)return 68;
 std::filesystem::copy_file(jrot,jrot_bak_tmp,std::filesystem::copy_options::overwrite_existing,ec);if(ec)return 69;
 {std::ofstream jout(jrot_journal,std::ios::binary|std::ios::trunc);jout<<"MTBBACKUP_JOURNAL 1\nCOMMITTED 0\n";if(!jout)return 70;}
 if(!save_project_file(jrot,s5,3)||!no_staging_files(jrot))return 71;
 if(!expect_project_name(jrot,"v5")||!expect_project_name(jrot_b1,"v4")||!expect_project_name(jrot_b2,"v3")||!expect_project_name(jrot_b3,"v2"))return 72;

 // Interrupted backup recovery without a journal when .bak.evicting was stranded.
 auto noj=root/"Projects"/"NoJournalEvicted.mtbx";
 auto noj_b1=noj;noj_b1+=".bak1";
 auto noj_b2=noj;noj_b2+=".bak2";
 auto noj_b3=noj;noj_b3+=".bak3";
 auto noj_ev=noj;noj_ev+=".bak.evicting";
 auto noj_bak_tmp=noj;noj_bak_tmp+=".bak.tmp";
 if(!save_project_file(noj,s1,3)||!save_project_file(noj,s2,3)||!save_project_file(noj,s3,3)||!save_project_file(noj,s4,3))return 73;
 std::filesystem::rename(noj_b3,noj_ev,ec);if(ec)return 74;
 std::filesystem::rename(noj_b2,noj_b3,ec);if(ec)return 75;
 std::filesystem::rename(noj_b1,noj_b2,ec);if(ec)return 76;
 std::filesystem::copy_file(noj,noj_bak_tmp,std::filesystem::copy_options::overwrite_existing,ec);if(ec)return 77;
 if(!recover_project_backups(noj,3)||!no_staging_files(noj))return 78;
 if(!expect_project_name(noj,"v4")||!expect_project_name(noj_b1,"v3")||!expect_project_name(noj_b2,"v2")||!expect_project_name(noj_b3,"v1"))return 79;

 // Single-backup interrupted recovery without journal (missing primary + .bak.evicting stranded).
 auto noj1=root/"Projects"/"NoJournalSingle.mtbx";
 auto noj1_b1=noj1;noj1_b1+=".bak1";
 auto noj1_ev=noj1;noj1_ev+=".bak.evicting";
 if(!save_project_file(noj1,s1,1)||!save_project_file(noj1,s2,1))return 80;
 std::filesystem::rename(noj1_b1,noj1_ev,ec);if(ec)return 81;
 std::filesystem::remove(noj1,ec);if(ec)return 82;
 if(!save_project_file(noj1,s3,1)||!no_staging_files(noj1))return 83;
 if(!expect_project_name(noj1,"v3")||!expect_project_name(noj1_b1,"v1"))return 84;

 // Invalid/corrupt journal must fail safely without deleting .bak.evicting or backups.
 auto badj=root/"Projects"/"BadJournal.mtbx";
 auto badj_b1=badj;badj_b1+=".bak1";
 auto badj_ev=badj;badj_ev+=".bak.evicting";
 auto badj_journal=badj;badj_journal+=".bak.journal";
 if(!save_project_file(badj,s1,1)||!save_project_file(badj,s2,1))return 85;
 std::filesystem::copy_file(badj_b1,badj_ev,std::filesystem::copy_options::overwrite_existing,ec);if(ec)return 86;
 {std::ofstream jout(badj_journal,std::ios::binary|std::ios::trunc);
  jout<<"MTBBACKUP_JOURNAL 1\nROTATING 1\n\"../escape\" \".bak1\"\n";
  if(!jout)return 87;}
 if(recover_project_backups(badj,1)||save_project_file(badj,s3,1))return 88;
 if(!expect_project_name(badj,"v2")||!expect_project_name(badj_b1,"v1")||!expect_project_name(badj_ev,"v1"))return 89;

#ifdef _WIN32
 // Rollback error handling: if rollback fails while a backup is locked, ROLLBACK_PENDING journal
 // persists until the lock clears, and subsequent recovery restores every backup intact.
 auto rbf=root/"Projects"/"RollbackFailure.mtbx";
 auto rbf_b1=rbf;rbf_b1+=".bak1";
 auto rbf_b2=rbf;rbf_b2+=".bak2";
 auto rbf_b3=rbf;rbf_b3+=".bak3";
 auto rbf_ev=rbf;rbf_ev+=".bak.evicting";
 auto rbf_journal=rbf;rbf_journal+=".bak.journal";
 if(!save_project_file(rbf,s1,3)||!save_project_file(rbf,s2,3)||!save_project_file(rbf,s3,3)||!save_project_file(rbf,s4,3))return 90;
 project_file_detail::BackupRotationTransaction tx{rbf,3};
 if(!tx.stage_and_rotate())return 91;
 HANDLE lock_during_rb=CreateFileW(rbf_b1.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(lock_during_rb==INVALID_HANDLE_VALUE)return 92;
 const bool rb_ok=tx.rollback();
 CloseHandle(lock_during_rb);
 if(rb_ok||tx.rollback_succeeded)return 93;
 if(!std::filesystem::exists(rbf_journal,ec)||!std::filesystem::exists(rbf_ev,ec))return 94;
 // While locked, recover_project_backups must also fail cleanly without discarding journal or backups.
 HANDLE lock_during_rec=CreateFileW(rbf_b1.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
 if(lock_during_rec==INVALID_HANDLE_VALUE)return 95;
 const bool rec_while_locked=recover_project_backups(rbf,3);
 CloseHandle(lock_during_rec);
 if(rec_while_locked||!std::filesystem::exists(rbf_journal,ec)||!std::filesystem::exists(rbf_ev,ec))return 96;
 // Once unlocked, deferred recovery completes the rollback and preserves all 3 backups.
 if(!recover_project_backups(rbf,3)||!no_staging_files(rbf))return 97;
 if(!expect_project_name(rbf,"v4")||!expect_project_name(rbf_b1,"v3")||!expect_project_name(rbf_b2,"v2")||!expect_project_name(rbf_b3,"v1"))return 98;
#endif

 // Crash/autosave recovery candidate selection: prefer newest valid autosave, fall back to autosave backups, then primary/backups.
 auto cand_base=root/"Projects"/"RecoveryCandidates.mtbx";
 auto cand_auto=cand_base;cand_auto+=".autosave.mtbx";
 auto cand_auto_b1=cand_auto;cand_auto_b1+=".bak1";
 if(!save_project_file(cand_base,s1,2)||!save_project_file(cand_base,s2,2))return 99;
 if(!save_project_file(cand_auto,s3,2)||!save_project_file(cand_auto,s4,2))return 100;
 auto candidates=collect_project_recovery_candidates(cand_base,2,true);
 HybridProjectSession recovered_session;
 std::filesystem::path recovered_from;
 if(!load_first_valid_project_file(candidates,recovered_session,&recovered_from)||
    recovered_session.setup().project_name!="v4"||recovered_from!=cand_auto)return 101;
 {std::ofstream corrupt_auto(cand_auto,std::ios::binary|std::ios::trunc);corrupt_auto<<"corrupt autosave";}
 if(!load_first_valid_project_file(candidates,recovered_session,&recovered_from)||
    recovered_session.setup().project_name!="v3"||recovered_from!=cand_auto_b1)return 102;
 // The Recover autosave button must never silently load a manual save.
 auto load_checkpoint=[&](const auto& path){return load_project_file(path,recovered_session);};
 if(mtb::app::recover_autosave(cand_base,load_checkpoint)!=cand_auto_b1||
    recovered_session.setup().project_name!="v3")return 120;
 auto cand_auto_b2=cand_auto;cand_auto_b2+=".bak2";
 if(!save_project_file(cand_auto_b2,s5,0))return 121;
 {std::ofstream bad(cand_auto_b1,std::ios::trunc);bad<<"invalid";}
 if(mtb::app::recover_autosave(cand_base,load_checkpoint)!=cand_auto_b2||
    recovered_session.setup().project_name!="v5")return 122;
 std::filesystem::remove(cand_auto_b2,ec);
 if(!mtb::app::recover_autosave(cand_base,load_checkpoint).empty()||
    recovered_session.setup().project_name!="v5")return 123;
 std::filesystem::remove(cand_auto,ec);std::filesystem::remove(cand_auto_b1,ec);ec.clear();
 if(!load_first_valid_project_file(candidates,recovered_session,&recovered_from)||
    recovered_session.setup().project_name!="v2"||recovered_from!=cand_base)return 103;
 {std::ofstream corrupt_primary(cand_base,std::ios::binary|std::ios::trunc);corrupt_primary<<"bad";}
 auto cand_b1=cand_base;cand_b1+=".bak1";
 if(!load_first_valid_project_file(candidates,recovered_session,&recovered_from)||
    recovered_session.setup().project_name!="v1"||recovered_from!=cand_b1)return 104;
 std::filesystem::remove(cand_b1,ec);ec.clear();
 if(load_first_valid_project_file(candidates,recovered_session,&recovered_from)||
    recovered_session.setup().project_name!="v1"||!recovered_from.empty())return 105;

 // Manual backup recovery stays separate from the autosave chain.
 auto manual=root/"Projects"/"Manual.mtbx";
 if(!save_project_file(manual,s1)||!save_project_file(manual,s2)||
    !save_project_file(manual,s3)||!save_project_file(manual,s4)||
    !save_project_file(mtb::app::autosave_path(manual),s5))return 124;
 for(unsigned i=1;i<=mtb::app::project_backups;++i){
  auto expected=manual;expected+=".bak"+std::to_string(i);
  if(mtb::app::recover_project_backup(manual,load_checkpoint)!=expected||
     recovered_session.setup().project_name!="v"+std::to_string(4-i))return 125;
  std::ofstream bad(expected,std::ios::trunc);bad<<"invalid";
 }
 if(!mtb::app::recover_project_backup(manual,load_checkpoint).empty()||
    recovered_session.setup().project_name!="v1"||!expect_project_name(manual,"v4")||
    !expect_project_name(mtb::app::autosave_path(manual),"v5"))return 126;

 // Repeated timer ticks must not evict either distinct recovery point.
 const auto checkpoint=mtb::app::autosave_path(root/"Projects"/"History.mtbx");
 auto slot=[&](const std::string& suffix){auto p=checkpoint;p+=suffix;return p;};
 if(!save_project_file(checkpoint,s1,2)||!save_project_file(checkpoint,s2,2)||
    !save_project_file(checkpoint,s3,2))return 127;
 for(int i=0;i<6;++i)if(!save_project_file(checkpoint,s3,2))return 128;
 auto history_intact=[&](){return expect_project_name(slot(".bak1"),"v2")&&
     expect_project_name(slot(".bak2"),"v1")&&no_staging_files(checkpoint);};
 if(!history_intact())return 129;
 // Preserve both good checkpoints even after multiple corrupt primaries.
 for(int i=1;i<=2;++i){
  const auto broken="damaged"+std::to_string(i);
  {std::ofstream bad(checkpoint,std::ios::binary);bad<<broken;}
  if(!save_project_file(checkpoint,s4,2)||!expect_project_name(checkpoint,"v4")||!history_intact())return 130;
  std::ifstream copy(slot(".damaged."+std::to_string(i)));
  std::string actual;
  if(!(copy>>actual)||actual!=broken)return 131;
 }
#ifdef _WIN32
 {std::ofstream busy(slot(".saving"));
  if(!busy||save_project_file(checkpoint,s5,2)||!history_intact()||!expect_project_name(checkpoint,"v4"))return 132;}
 if(!std::filesystem::remove(slot(".saving")))return 133;
#endif
 if(!save_project_file(checkpoint,s5,2)||!expect_project_name(slot(".bak1"),"v4")||
    !expect_project_name(slot(".bak2"),"v2"))return 134;
 // Missing primary, invalid newest copy, valid older autosave and manual backup.
 auto lost=root/"Projects"/"lost.mtbx";
 auto checkpoint_path=mtb::app::autosave_path(lost);
 auto older=checkpoint_path;older+=".bak1";
 auto last=lost;last+=".bak2";
 auto temp=lost;temp+=".tmp";
 if(!save_project_file(last,s1)||!save_project_file(older,s2)||!save_project_file(temp,s4))return 135;
 {std::ofstream bad(checkpoint_path);bad<<"invalid";}
 using namespace std::chrono;
 const auto now=std::filesystem::file_time_type::clock::now();
 std::filesystem::last_write_time(last,now-hours(4));
 std::filesystem::last_write_time(older,now-hours(3));
 std::filesystem::last_write_time(temp,now-hours(2));
 std::filesystem::last_write_time(checkpoint_path,now-hours(1));
 const auto available=mtb::app::recovery_copies(lost);
 if(available.size()!=4||mtb::app::recovery_owner(older)!=lost||
    mtb::app::recovery_owner(temp)!=lost||mtb::app::recovery_owner(last)!=lost||
    mtb::app::recovery_owner(lost)!=lost)return 136;
 if(mtb::app::restore_copy(available,load_checkpoint)!=temp||recovered_session.setup().project_name!="v4")return 137;
 if(!save_project_file(lost,s5)||!expect_project_name(lost,"v5")||
    !expect_project_name(root/"Projects"/"lost.mtbx.tmp.interrupted.1.mtbx","v4"))return 138;
 if(mtb::app::restore_copy(available,load_checkpoint)!=older||recovered_session.setup().project_name!="v2")return 139;
 std::filesystem::remove(older);
 if(mtb::app::restore_copy(available,load_checkpoint)!=last||recovered_session.setup().project_name!="v1")return 140;
 std::filesystem::remove(last);
 if(!mtb::app::restore_copy(available,load_checkpoint).empty()||recovered_session.setup().project_name!="v1")return 141;
 // The next save moved a complete .tmp out of the rotation. The dialog
 // must still find it even if the project and all regular backups vanish.
 const auto rescued=root/"Projects"/"lost.mtbx.tmp.interrupted.1.mtbx";
 std::filesystem::remove(lost);
 if(mtb::app::recovery_owner(rescued)!=lost||
    mtb::app::restore_copy(mtb::app::recovery_copies(lost),load_checkpoint)!=rescued||
    recovered_session.setup().project_name!="v4")return 142;
 const auto saved_auto=root/"Projects"/"lost.mtbx.autosave.mtbx.tmp.interrupted.20.mtbx";
 if(!save_project_file(saved_auto,s3,0))return 143;
 std::filesystem::last_write_time(saved_auto,now-hours(5));
 std::filesystem::last_write_time(rescued,now-hours(2));
 if(mtb::app::recovery_owner(saved_auto)!=lost||
    mtb::app::recover_autosave(lost,load_checkpoint)!=saved_auto||
    recovered_session.setup().project_name!="v3")return 144;
 // An interrupted autosave is not a manual backup. Corrupt copies cannot
 // replace the active session or block older valid checkpoints.
 {std::ofstream bad(rescued);bad<<"bad";}
 if(!mtb::app::recover_project_backup(lost,load_checkpoint).empty()||
    mtb::app::restore_copy(mtb::app::recovery_copies(lost),load_checkpoint)!=saved_auto)return 145;
 for(const auto* suffix:{".tmp.interrupted.0.mtbx",".tmp.interrupted.21.mtbx",
                         ".tmp.interrupted.01.mtbx",".interrupted.1.mtbx"}){
  auto unrelated=lost;unrelated+=suffix;
  if(mtb::app::recovery_owner(unrelated)!=unrelated)return 146;
 }
 auto partial=checkpoint_path;partial+=".tmp";
 if(!save_project_file(partial,s5,0)||mtb::app::recover_autosave(lost,load_checkpoint)!=partial||
    recovered_session.setup().project_name!="v5")return 147;

 if(load_first_valid_project_file(collect_project_recovery_candidates(lost,3,false),
                                  recovered_session,&recovered_from))return 148;
 if(!load_first_valid_project_file(collect_project_recovery_candidates(lost,3,true),
                                   recovered_session,&recovered_from)||recovered_from!=partial)return 149;
 const auto named=root/mtb::utf8_path("Music.\u97f3\u697d.mtbx");
 auto direct=named;direct+=".AUTOSAVE.MTBX.TMP.INTERRUPTED.15.MTBX";
 if(mtb::app::recovery_owner(direct)!=named)return 150;
 // The same damage over and over (a sync tool restoring a bad copy) keeps one
 // .damaged copy and never stops saving once 20 slots would have filled.
 {
  const auto synced=root/"Projects"/"Synced.mtbx";
  if(!save_project_file(synced,s4,2))return 151;
  for(int i=0;i<25;++i){
   {std::ofstream bad(synced,std::ios::binary|std::ios::trunc);bad<<"garbage from sync";}
   if(!save_project_file(synced,s4,2)||!expect_project_name(synced,"v4"))return 152;
  }
  auto damaged=[&](int i){auto p=synced;p+=".damaged."+std::to_string(i);return p;};
  if(!std::filesystem::exists(damaged(1))||std::filesystem::exists(damaged(2)))return 153;
 }
 std::filesystem::remove_all(root,ec);
 return 0;
}