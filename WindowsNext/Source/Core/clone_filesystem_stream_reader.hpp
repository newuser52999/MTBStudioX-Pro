#pragma once
#include "clone_source_importer.hpp"
#include "clone_streaming_media_processor.hpp"
#include <algorithm>
#include <array>
#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <functional>
#include <span>
#include <system_error>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace mtb::clone {
enum class StreamSourceError : unsigned char { None, InvalidRequest, UnsafePath, SizeMismatch, ReadFailed, ConsumerFailed };
class FilesystemCloneStreamReader final {
public:
 explicit FilesystemCloneStreamReader(std::filesystem::path root, std::uint64_t max_bytes = 2ULL*1024ULL*1024ULL*1024ULL)
  : root_(std::move(root).lexically_normal()), max_bytes_(max_bytes) {
  while(!root_.empty()&&!root_.has_filename()&&root_!=root_.root_path())
   root_=root_.parent_path();
 }
 [[nodiscard]] StreamSourceError stream(const ImportCandidate& candidate, std::size_t chunk_bytes,
   const std::function<bool(std::span<const std::byte>)>& consume) const noexcept {
  try {
   if (!candidate.user_authorised || candidate.symbolic_link || chunk_bytes == 0U || chunk_bytes > 4U*1024U*1024U ||
      candidate.size_bytes > max_bytes_ || !consume || root_.empty() || !root_.is_absolute() ||
      CloneSourceImporter::validate_relative_path(candidate.relative_path) != ImportError::None)
    return StreamSourceError::InvalidRequest;
   // Candidate paths are portable UTF-8 with either separator accepted by the importer.
   std::string portable=candidate.relative_path;
   std::replace(portable.begin(),portable.end(),'\\','/');
   const auto path=(root_/std::filesystem::path(std::u8string(portable.begin(),portable.end()))).lexically_normal();
   if (!within(root_,path) || !safe_parents(path.parent_path())) return StreamSourceError::UnsafePath;
   std::error_code ec;
   const auto st=std::filesystem::symlink_status(path,ec);
   if(ec || !std::filesystem::is_regular_file(st) || std::filesystem::is_symlink(st)) return StreamSourceError::UnsafePath;
#ifdef _WIN32
   const DWORD attr=GetFileAttributesW(path.c_str());
   if(attr==INVALID_FILE_ATTRIBUTES || (attr&FILE_ATTRIBUTE_REPARSE_POINT)!=0U) return StreamSourceError::UnsafePath;
#endif
   const auto size=std::filesystem::file_size(path,ec);
   if(ec || size!=candidate.size_bytes || size>max_bytes_) return StreamSourceError::SizeMismatch;
   std::ifstream in(path,std::ios::binary);
   if(!in) return StreamSourceError::ReadFailed;
   std::vector<std::byte> buffer(chunk_bytes);
   std::uint64_t total=0U;
   while(total<size) {
    const auto wanted=static_cast<std::streamsize>(std::min<std::uint64_t>(buffer.size(),size-total));
    in.read(reinterpret_cast<char*>(buffer.data()),wanted);
    const auto got=in.gcount();
    if(got<=0) return StreamSourceError::ReadFailed;
    const auto count=static_cast<std::size_t>(got);
    try { if(!consume(std::span<const std::byte>(buffer.data(),count))) return StreamSourceError::ConsumerFailed; }
    catch(...) { return StreamSourceError::ConsumerFailed; }
    total+=static_cast<std::uint64_t>(count);
   }
   char extra=0;
   if(in.get(extra)) return StreamSourceError::SizeMismatch;
   if(in.bad()||!in.eof()) return StreamSourceError::ReadFailed;
   return StreamSourceError::None;
  } catch(...) { return StreamSourceError::ReadFailed; }
 }
private:
 static bool within(const std::filesystem::path& b,const std::filesystem::path& p) {
  auto i=b.begin(),j=p.begin(); for(;i!=b.end();++i,++j) if(j==p.end()||*i!=*j) return false; return true;
 }
 // Walk original lexical components, not filesystem::relative(), which
 // canonicalizes and can hide an in-root symlink before inspection.
 static bool safe_directory(const std::filesystem::path& path) {
  std::error_code ec;
  const auto st=std::filesystem::symlink_status(path,ec);
  if(ec||!std::filesystem::is_directory(st)||std::filesystem::is_symlink(st)) return false;
#ifdef _WIN32
  const DWORD attr=GetFileAttributesW(path.c_str());
  if(attr==INVALID_FILE_ATTRIBUTES||(attr&FILE_ATTRIBUTE_REPARSE_POINT)!=0U) return false;
#endif
  return true;
 }
 bool safe_parents(const std::filesystem::path& parent) const {
  if(!within(root_,parent)) return false;
  // Check the configured root's ancestors too, including the root itself.
  auto cur=parent.root_path();
  if(cur.empty()||!safe_directory(cur)) return false;
  for(const auto& part:parent.relative_path()) {
   if(part.empty()||part==".") continue;
   if(part=="..") return false;
   cur/=part;
   if(!safe_directory(cur)) return false;
  }
  return true;
 }
 std::filesystem::path root_; std::uint64_t max_bytes_;
};
} // namespace mtb::clone
