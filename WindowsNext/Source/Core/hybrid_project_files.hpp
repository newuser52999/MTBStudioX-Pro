#pragma once
#include "project_save_checks.hpp"
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <set>
#include <utility>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace mtb::sim_make {
namespace project_file_detail {
inline std::filesystem::path suffixed_path(const std::filesystem::path& base,const std::string& suffix) {
 auto result=base;
 result+=suffix;
 return result;
}
inline bool is_valid_journal_suffix(const std::string& suffix) {
 if(suffix==".bak.tmp"||suffix==".bak.evicting")return true;
 if(suffix.rfind(".bak",0)!=0||suffix.size()<=4)return false;
 unsigned index=0;
 for(std::size_t i=4;i<suffix.size();++i){
  if(suffix[i]<'0'||suffix[i]>'9')return false;
  index=index*10+static_cast<unsigned>(suffix[i]-'0');
  if(index>20)return false;
 }
 return index>=1&&index<=20;
}
inline bool check_regular_file(const std::filesystem::path& path,bool& exists_out) {
 std::error_code ec;
 const bool found=std::filesystem::exists(path,ec);
 if(ec)return false;
 if(!found){exists_out=false;return true;}
 const bool regular=std::filesystem::is_regular_file(path,ec);
 if(ec||!regular)return false;
 exists_out=true;
 return true;
}
inline bool remove_staging_file(const std::filesystem::path& path) {
 bool exists=false;
 if(!check_regular_file(path,exists))return false;
 if(!exists)return true;
 std::error_code ec;
 std::filesystem::permissions(path,std::filesystem::perms::owner_write,std::filesystem::perm_options::add,ec);
 ec.clear();
 std::filesystem::remove(path,ec);
 return !ec;
}
inline bool replace_file(const std::filesystem::path& from,const std::filesystem::path& to) {
#ifdef _WIN32
 return MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
 std::error_code ec;std::filesystem::rename(from,to,ec);return !ec;
#endif
}
inline bool write_verified_text_file(const std::filesystem::path& path,const std::string& contents) {
 if(contents.empty()||!remove_staging_file(path))return false;
 {
  std::ofstream out(path,std::ios::binary|std::ios::trunc);
  if(!out||!out.is_open())return false;
  out.write(contents.data(),static_cast<std::streamsize>(contents.size()));
  out.flush();
  const bool flushed=static_cast<bool>(out);
  out.close();
  if(!flushed||out.fail()){
   remove_staging_file(path);
   return false;
  }
 }
 std::error_code ec;
 if(!std::filesystem::is_regular_file(path,ec)||ec){
  remove_staging_file(path);
  return false;
 }
 const auto file_sz=std::filesystem::file_size(path,ec);
 if(ec||file_sz!=contents.size()){
  remove_staging_file(path);
  return false;
 }
 return true;
}
inline bool write_verified_temp(const std::filesystem::path& temp,const HybridProjectSession& session) {
 if(!remove_staging_file(temp))return false;
 {
  std::ofstream out(temp,std::ios::binary|std::ios::trunc);
  if(!out||!out.is_open())return false;
  if(!save_project(out,session)){
   out.close();
   remove_staging_file(temp);
   return false;
  }
  out.flush();
  const bool flushed=static_cast<bool>(out);
  out.close();
  if(!flushed||out.fail()){
   remove_staging_file(temp);
   return false;
  }
 }
 std::error_code ec;
 if(!std::filesystem::is_regular_file(temp,ec)||ec){
  remove_staging_file(temp);
  return false;
 }
 const auto temp_size=std::filesystem::file_size(temp,ec);
 if(ec||temp_size==0||!readable_snapshot(temp)){
  remove_staging_file(temp);
  return false;
 }
 return true;
}

struct BackupMove {
 std::string from_suffix;
 std::string to_suffix;
};

enum class JournalPhase {
 Rotating,
 RollbackPending,
 Committed
};

inline std::string format_journal(JournalPhase phase,const std::vector<BackupMove>& moves) {
 std::ostringstream out;
 const char* phase_name="ROTATING";
 if(phase==JournalPhase::RollbackPending)phase_name="ROLLBACK_PENDING";
 else if(phase==JournalPhase::Committed)phase_name="COMMITTED";
 out<<"MTBBACKUP_JOURNAL 1\n"<<phase_name<<' '<<moves.size()<<'\n';
 for(const auto& move:moves){
  out<<std::quoted(move.from_suffix)<<' '<<std::quoted(move.to_suffix)<<'\n';
 }
 return out.str();
}

inline bool write_journal(const std::filesystem::path& journal_path,JournalPhase phase,
                          const std::vector<BackupMove>& moves) {
 const auto tmp_journal=suffixed_path(journal_path,".tmp");
 const std::string payload=format_journal(phase,moves);
 if(!write_verified_text_file(tmp_journal,payload))return false;
 if(!replace_file(tmp_journal,journal_path)){
  remove_staging_file(tmp_journal);
  return false;
 }
 return true;
}

inline bool read_journal(const std::filesystem::path& journal_path,JournalPhase& phase_out,
                         std::vector<BackupMove>& moves_out) {
 bool exists=false;
 if(!check_regular_file(journal_path,exists)||!exists)return false;
 std::error_code ec;
 const auto sz=std::filesystem::file_size(journal_path,ec);
 if(ec||sz==0||sz>65536)return false;
 std::ifstream in(journal_path,std::ios::binary);
 if(!in||!in.is_open())return false;
 std::string magic,phase_text;
 unsigned version=0;
 std::size_t count=0;
 if(!(in>>magic>>version>>phase_text>>count)||magic!="MTBBACKUP_JOURNAL"||version!=1||count>25)return false;
 if(phase_text=="ROTATING")phase_out=JournalPhase::Rotating;
 else if(phase_text=="ROLLBACK_PENDING")phase_out=JournalPhase::RollbackPending;
 else if(phase_text=="COMMITTED")phase_out=JournalPhase::Committed;
 else return false;
 std::vector<BackupMove> parsed;
 parsed.reserve(count);
 for(std::size_t i=0;i<count;++i){
  BackupMove move;
  if(!(in>>std::quoted(move.from_suffix)>>std::quoted(move.to_suffix)))return false;
  if(!is_valid_journal_suffix(move.from_suffix)||!is_valid_journal_suffix(move.to_suffix)||
     move.from_suffix==move.to_suffix)return false;
  parsed.push_back(std::move(move));
 }
 in>>std::ws;
 if(!in.eof())return false;
 moves_out=std::move(parsed);
 return true;
}

// The journal precedes the first rename. Each source exists initially and
// each destination is either empty or vacated by an earlier move. Match the
// observed slots before undoing anything, including for sparse backup sets.
inline bool retain_completed_moves(const std::filesystem::path& target,std::vector<BackupMove>& moves) {
 std::set<std::string> expected,slots,observed;
 for(const auto& move:moves){
  if(!expected.insert(move.from_suffix).second)return false;
  slots.insert(move.from_suffix);
  slots.insert(move.to_suffix);
 }
 for(const auto& suffix:slots){
  bool exists=false;
  if(!check_regular_file(suffixed_path(target,suffix),exists))return false;
  if(exists)observed.insert(suffix);
 }
 std::size_t completed=0;
 bool matched=false;
 for(std::size_t i=0;;++i){
  if(expected==observed){
   if(matched)return false;
   matched=true;
   completed=i;
  }
  if(i==moves.size())break;
  if(!expected.erase(moves[i].from_suffix)||!expected.insert(moves[i].to_suffix).second)return false;
 }
 if(!matched)return false;
 moves.resize(completed);
 return true;
}

inline bool undo_moves_checked(const std::filesystem::path& target,const std::vector<BackupMove>& executed,
                               std::vector<BackupMove>& remaining_out) {
 remaining_out.clear();
 std::size_t un_reverted=executed.size();
 while(un_reverted>0){
  const auto& move=executed[un_reverted-1];
  const auto from=suffixed_path(target,move.from_suffix);
  const auto to=suffixed_path(target,move.to_suffix);
  bool to_exists=false,from_exists=false;
  if(!check_regular_file(to,to_exists)||!check_regular_file(from,from_exists))break;
  if(to_exists&&!from_exists){
   std::error_code ec;
   std::filesystem::rename(to,from,ec);
   if(ec)break;
  } else if(to_exists&&from_exists){
   break;
  } else if(!to_exists&&!from_exists&&move.from_suffix!=".bak.tmp"){
   break;
  }
  --un_reverted;
 }
 if(un_reverted>0){
  remaining_out.assign(executed.begin(),executed.begin()+static_cast<std::ptrdiff_t>(un_reverted));
  return false;
 }
 return true;
}

inline bool recover_evicted_without_journal(const std::filesystem::path& target,unsigned count) {
 const auto evicted=suffixed_path(target,".bak.evicting");
 bool evicted_exists=false;
 if(!check_regular_file(evicted,evicted_exists))return false;
 if(!evicted_exists)return true;
 const unsigned scan_limit=(count>0&&count<=20)?count:20u;
 std::vector<bool> slot_exists(scan_limit+1,false);
 for(unsigned i=1;i<=scan_limit;++i){
  bool exists=false;
  if(!check_regular_file(suffixed_path(target,".bak"+std::to_string(i)),exists))return false;
  slot_exists[i]=exists;
 }
 unsigned gap=0;
 for(unsigned i=1;i<=scan_limit;++i){
  if(!slot_exists[i]){gap=i;break;}
 }
 if(gap==0){
  return remove_staging_file(evicted);
 }
 unsigned tail=gap;
 while(tail<scan_limit&&slot_exists[tail+1])++tail;
 std::vector<BackupMove> recovery_moves;
 for(unsigned i=gap;i<tail;++i){
  recovery_moves.push_back({".bak"+std::to_string(i+1),".bak"+std::to_string(i)});
 }
 recovery_moves.push_back({".bak.evicting",".bak"+std::to_string(tail)});
 std::vector<BackupMove> done;
 for(const auto& move:recovery_moves){
  std::error_code ec;
  std::filesystem::rename(suffixed_path(target,move.from_suffix),suffixed_path(target,move.to_suffix),ec);
  if(ec){
   std::vector<BackupMove> ignored;
   undo_moves_checked(target,done,ignored);
   return false;
  }
  done.push_back(move);
 }
 return true;
}

inline bool recover_interrupted_backups(const std::filesystem::path& target,unsigned count) {
 if(target.empty()||count>20)return false;
 const auto journal_path=suffixed_path(target,".bak.journal");
 const auto staged_copy=suffixed_path(target,".bak.tmp");
 const auto evicted_backup=suffixed_path(target,".bak.evicting");
 const auto temp_project=suffixed_path(target,".tmp");
 bool journal_exists=false;
 if(!check_regular_file(journal_path,journal_exists))return false;
 if(journal_exists){
  JournalPhase phase=JournalPhase::Rotating;
  std::vector<BackupMove> moves;
  if(!read_journal(journal_path,phase,moves))return false;
  bool temp_exists=false;
  if(!check_regular_file(temp_project,temp_exists))return false;
  if(phase==JournalPhase::Committed||(phase==JournalPhase::Rotating&&!temp_exists)){
   if(!remove_staging_file(evicted_backup)||!remove_staging_file(staged_copy))return false;
   return remove_staging_file(journal_path);
  }
  std::vector<BackupMove> remaining;
  if(!retain_completed_moves(target,moves))return false;
  if(!undo_moves_checked(target,moves,remaining)){
   write_journal(journal_path,JournalPhase::RollbackPending,remaining);
   return false;
  }
  if(!remove_staging_file(staged_copy)||!remove_staging_file(temp_project))return false;
  return remove_staging_file(journal_path);
 }
 if(!recover_evicted_without_journal(target,count))return false;
 return remove_staging_file(staged_copy);
}

struct BackupRotationTransaction {
 std::filesystem::path target;
 unsigned count=0;
 std::filesystem::path staged_copy;
 std::filesystem::path evicted_backup;
 std::filesystem::path journal_path;
 std::vector<BackupMove> executed_moves;
 bool has_staged_copy=false;
 bool has_evicted=false;
 bool has_journal=false;
 bool rollback_succeeded=true;

 bool plan_moves(std::vector<BackupMove>& planned) {
  planned.clear();
  bool evicted_reserved=false;
  std::vector<bool> vacated(count+1,false);
  for(unsigned i=count;i>1;--i){
   const std::string dst_suffix=".bak"+std::to_string(i);
   const std::string src_suffix=".bak"+std::to_string(i-1);
   bool src_exists=false;
   if(!check_regular_file(suffixed_path(target,src_suffix),src_exists))return false;
   if(!src_exists)continue;
   bool dst_exists=false;
   if(!check_regular_file(suffixed_path(target,dst_suffix),dst_exists))return false;
   if(dst_exists&&!vacated[i]){
    if(i!=count||evicted_reserved)return false;
    planned.push_back({dst_suffix,".bak.evicting"});
    evicted_reserved=true;
   }
   planned.push_back({src_suffix,dst_suffix});
   vacated[i-1]=true;
  }
  bool first_exists=false;
  if(!check_regular_file(suffixed_path(target,".bak1"),first_exists))return false;
  if(first_exists&&!vacated[1]){
   if(count!=1||evicted_reserved)return false;
   planned.push_back({".bak1",".bak.evicting"});
  }
  planned.push_back({".bak.tmp",".bak1"});
  return true;
 }

 bool stage_and_rotate() {
  if(!recover_interrupted_backups(target,count))return false;
  if(!count)return true;
  bool target_exists=false;
  if(!check_regular_file(target,target_exists))return false;
  if(!target_exists)return true;
  staged_copy=suffixed_path(target,".bak.tmp");
  evicted_backup=suffixed_path(target,".bak.evicting");
  journal_path=suffixed_path(target,".bak.journal");
  std::vector<BackupMove> planned;
  if(!plan_moves(planned))return false;
  std::error_code ec;
  const auto expected_size=std::filesystem::file_size(target,ec);
  if(ec)return false;
  if(!std::filesystem::copy_file(target,staged_copy,std::filesystem::copy_options::overwrite_existing,ec)||ec){
   remove_staging_file(staged_copy);
   return false;
  }
  has_staged_copy=true;
  const auto copied_size=std::filesystem::file_size(staged_copy,ec);
  if(ec||copied_size!=expected_size||!identical_files(target,staged_copy)){
   remove_staging_file(staged_copy);
   has_staged_copy=false;
   return false;
  }
  if(!write_journal(journal_path,JournalPhase::Rotating,planned)){
   remove_staging_file(staged_copy);
   has_staged_copy=false;
   return false;
  }
  has_journal=true;
  for(const auto& move:planned){
   std::filesystem::rename(suffixed_path(target,move.from_suffix),suffixed_path(target,move.to_suffix),ec);
   if(ec){
    rollback();
    return false;
   }
   if(move.to_suffix==".bak.evicting")has_evicted=true;
   executed_moves.push_back(move);
  }
  return true;
 }
 bool rollback() {
  std::vector<BackupMove> remaining;
  rollback_succeeded=undo_moves_checked(target,executed_moves,remaining);
  if(!rollback_succeeded){
   if(has_journal&&!remaining.empty()){
    write_journal(journal_path,JournalPhase::RollbackPending,remaining);
   }
   executed_moves=std::move(remaining);
   return false;
  }
  executed_moves.clear();
  bool cleanup_ok=true;
  if(has_staged_copy){
   cleanup_ok=remove_staging_file(staged_copy)&&cleanup_ok;
   has_staged_copy=false;
  }
  if(has_journal){
   cleanup_ok=remove_staging_file(journal_path)&&cleanup_ok;
   has_journal=false;
  }
  has_evicted=false;
  rollback_succeeded=cleanup_ok;
  return cleanup_ok;
 }
 bool commit() {
  executed_moves.clear();
  has_staged_copy=false;
  bool ok=true;
  if(has_journal&&has_evicted){
   write_journal(journal_path,JournalPhase::Committed,{});
  }
  if(has_evicted){
   ok=remove_staging_file(evicted_backup)&&ok;
   if(ok)has_evicted=false;
  }
  if(has_journal&&!has_evicted){
   ok=remove_staging_file(journal_path)&&ok;
   if(ok)has_journal=false;
  }
  return ok;
 }
};

inline bool rotate_backups(const std::filesystem::path& target,unsigned count) {
 BackupRotationTransaction tx{target,count};
 if(!tx.stage_and_rotate())return false;
 return tx.commit();
}
}

inline bool recover_project_backups(const std::filesystem::path& target,unsigned backup_count=3) {
 return project_file_detail::recover_interrupted_backups(target,backup_count);
}

inline bool save_project_file(const std::filesystem::path& target,
                              const HybridProjectSession& session,unsigned backup_count=3) {
 if(target.empty()||!session.open()||backup_count>20)return false;
 auto saved=[&](){
  session.media_timeline().bind_audio_root(target.has_parent_path()?target.parent_path():std::filesystem::path("."));
  return true;
 };
 bool target_exists=false;
 std::error_code ec;
 const auto parent=target.parent_path();
 if(!parent.empty()){
  std::filesystem::create_directories(parent,ec);
  if(ec)return false;
 }
#ifdef _WIN32
 // Only one writer may touch this project's staging file and rotation journal.
 const auto guard_path=project_file_detail::suffixed_path(target,".saving");
 struct SaveGuard {
  HANDLE handle;
  ~SaveGuard(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
 } guard{CreateFileW(guard_path.c_str(),GENERIC_WRITE|DELETE,0,nullptr,CREATE_NEW,
                      FILE_ATTRIBUTE_TEMPORARY|FILE_FLAG_DELETE_ON_CLOSE,nullptr)};
 if(guard.handle==INVALID_HANDLE_VALUE)return false;
#endif
 if(!project_file_detail::check_regular_file(target,target_exists))return false;
#ifndef _WIN32
 // POSIX rename checks directory permissions, not write access to the
 // existing project. Respect a read-only primary before rotating backups.
 if(target_exists){
  using perms=std::filesystem::perms;
  const auto mode=std::filesystem::status(target,ec).permissions();
  constexpr auto writable=perms::owner_write|perms::group_write|perms::others_write;
  if(ec||(mode&writable)==perms::none||::access(target.c_str(),W_OK)!=0)return false;
 }
#endif
 const auto temp=project_file_detail::suffixed_path(target,".tmp");
 // Journal repair may remove a completed write that had not been published.
 if(project_file_detail::readable_snapshot(temp)&&
    !project_file_detail::identical_files(temp,target)&&
    !project_file_detail::preserve_snapshot(temp,true))return false;
 if(!project_file_detail::recover_interrupted_backups(target,backup_count))return false;
 if(!project_file_detail::write_verified_temp(temp,session))return false;
 if(target_exists&&backup_count){
  const auto first=project_file_detail::suffixed_path(target,".bak1");
  // Keep the first redundant safety copy, then retain distinct checkpoints.
  if(project_file_detail::identical_files(temp,target)&&project_file_detail::readable_snapshot(first))
   return project_file_detail::remove_staging_file(temp)&&saved();
  if(!project_file_detail::readable_snapshot(target)){
   if(!project_file_detail::preserve_snapshot(target)){
    project_file_detail::remove_staging_file(temp);
    return false;
   }
   backup_count=0;
  }
 }
 project_file_detail::BackupRotationTransaction backup_tx{target,backup_count};
 if(!backup_tx.stage_and_rotate()){
  project_file_detail::remove_staging_file(temp);
  return false;
 }
 if(!project_file_detail::replace_file(temp,target)){
  const bool rolled_back=backup_tx.rollback();
  project_file_detail::remove_staging_file(temp);
  (void)rolled_back;
  return false;
 }
 (void)backup_tx.commit();
 return saved();
}

inline bool load_project_file(const std::filesystem::path& source,HybridProjectSession& destination,
                              std::uintmax_t max_bytes=64ull*1024ull*1024ull) {
 if(source.empty()||!max_bytes)return false;
 bool source_exists=false;
 if(!project_file_detail::check_regular_file(source,source_exists)||!source_exists)return false;
 std::error_code ec;
 const auto size=std::filesystem::file_size(source,ec);
 if(ec||size==0||size>max_bytes)return false;
 std::ifstream in(source,std::ios::binary);
 if(!in||!in.is_open())return false;
 if(!load_project(in,destination))return false;
 destination.media_timeline().bind_audio_root(source.has_parent_path()?source.parent_path():std::filesystem::path("."));
 return true;
}

inline std::vector<std::filesystem::path> collect_project_recovery_candidates(
    const std::filesystem::path& primary,unsigned max_backups=3,bool include_autosave=true) {
 std::vector<std::filesystem::path> candidates;
 if(primary.empty()||max_backups>20)return candidates;
 // Keep the existing primary/backup preference. Add complete interrupted
 // writes as fallbacks within their respective autosave or manual chain.
 auto add_interrupted=[&](const auto& path){
  project_file_detail::visit_interrupted(path,[&](const auto& copy){
   std::error_code ec;
   if(std::filesystem::is_regular_file(std::filesystem::symlink_status(copy,ec))&&!ec)
    candidates.push_back(copy);
  });
 };
 if(include_autosave){
  const auto autosave=project_file_detail::suffixed_path(primary,".autosave.mtbx");
  candidates.push_back(autosave);
  for(unsigned i=1;i<=max_backups;++i){
   candidates.push_back(project_file_detail::suffixed_path(autosave,".bak"+std::to_string(i)));
  }
  add_interrupted(autosave);
 }
 candidates.push_back(primary);
 for(unsigned i=1;i<=max_backups;++i){
  candidates.push_back(project_file_detail::suffixed_path(primary,".bak"+std::to_string(i)));
 }
 add_interrupted(primary);
 return candidates;
}

inline bool load_first_valid_project_file(
    const std::vector<std::filesystem::path>& candidates,HybridProjectSession& destination,
    std::filesystem::path* loaded_path_out=nullptr,std::uintmax_t max_bytes=64ull*1024ull*1024ull) {
 if(loaded_path_out)loaded_path_out->clear();
 if(candidates.empty()||!max_bytes)return false;
 for(const auto& candidate:candidates){
  HybridProjectSession staged;
  if(load_project_file(candidate,staged,max_bytes)){
   destination=std::move(staged);
   if(loaded_path_out)*loaded_path_out=candidate;
   return true;
  }
 }
 return false;
}

} // namespace mtb::sim_make