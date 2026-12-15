#pragma once
#include "clone_streaming_media_processor.hpp"
#include "clone_filesystem_stream_reader.hpp"
#include "clone_working_file_store.hpp"
#include "clone_source_importer.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace mtb::clone {
struct StreamingFileJobResult {
 StreamingMediaError processing=StreamingMediaError::None;
 StageFileError storage=StageFileError::None;
 StreamSourceError source=StreamSourceError::None;
 [[nodiscard]] explicit operator bool() const noexcept {
  return processing==StreamingMediaError::None && storage==StageFileError::None && source==StreamSourceError::None;
 }
};
// Connects a selected disk file to an already-configured streaming processor
// and transactionally commits its output to WorkingData.
class CloneStreamingFileJob final {
public:
 CloneStreamingFileJob(std::filesystem::path source_root,CloneWorkingFileStore store,
   std::uint64_t max_file_bytes) : root_(std::move(source_root).lexically_normal()),
   store_(std::move(store)),max_file_bytes_(max_file_bytes) {}
 [[nodiscard]] StreamingFileJobResult run(const ImportCandidate& candidate,
   MediaProcessorKind kind,std::uint64_t expected_output_size,
   StreamingMediaProcessor& processor,std::size_t chunk_bytes=256U*1024U) const noexcept {
  StreamingFileJobResult result;
  if(!candidate.user_authorised||candidate.symbolic_link||root_.empty()||!root_.is_absolute()||
     candidate.size_bytes>max_file_bytes_||expected_output_size>max_file_bytes_||
     chunk_bytes==0U||chunk_bytes>4U*1024U*1024U||
     CloneSourceImporter::validate_relative_path(candidate.relative_path)!=ImportError::None) {
   result.processing=StreamingMediaError::InvalidRequest;return result;
  }
  try {
   const auto path=(root_/std::filesystem::path(candidate.relative_path)).lexically_normal();
   if(!within(root_,path)||!safe_parents(path.parent_path())) {
    result.source=StreamSourceError::UnsafePath;return result;
   }
   std::error_code ec;const auto st=std::filesystem::symlink_status(path,ec);
   if(ec||!std::filesystem::is_regular_file(st)||std::filesystem::is_symlink(st)) {
    result.source=StreamSourceError::UnsafePath;return result;
   }
#ifdef _WIN32
   const DWORD attr=GetFileAttributesW(path.c_str());
   if(attr==INVALID_FILE_ATTRIBUTES||(attr&FILE_ATTRIBUTE_REPARSE_POINT)!=0U) {
    result.source=StreamSourceError::UnsafePath;return result;
   }
#endif
   const auto size=std::filesystem::file_size(path,ec);
   if(ec||size!=candidate.size_bytes) {result.source=StreamSourceError::SizeMismatch;return result;}
   std::ifstream input(path,std::ios::binary);
   if(!input){result.source=StreamSourceError::ReadFailed;return result;}
   auto reader=[&](std::span<std::byte> target,std::size_t& count) {
    count=0U;if(target.size()>chunk_bytes)return false;
    input.read(reinterpret_cast<char*>(target.data()),static_cast<std::streamsize>(target.size()));
    const auto got=input.gcount();if(got<0)return false;
    count=static_cast<std::size_t>(got);
    return count!=0U || input.eof();
   };
   result.storage=store_.write_stream(candidate.relative_path,expected_output_size,
    [&](const auto& sink) {
     const StreamingMediaRequest request{{kind,candidate.relative_path},
       candidate.size_bytes,expected_output_size,chunk_bytes};
     result.processing=processor.process(request,reader,sink);
     return result.processing==StreamingMediaError::None;
    });
   if(result.storage!=StageFileError::None && result.processing==StreamingMediaError::None)
    result.processing=StreamingMediaError::OutputWriteFailed;
   return result;
  } catch(...) {result.processing=StreamingMediaError::ProviderFailed;return result;}
 }
private:
 static bool within(const std::filesystem::path& base,const std::filesystem::path& path) {
  auto i=base.begin(),j=path.begin();for(;i!=base.end();++i,++j)if(j==path.end()||*i!=*j)return false;return true;
 }
 bool safe_parents(const std::filesystem::path& parent) const {
  std::error_code ec;const auto rel=std::filesystem::relative(parent,root_,ec);if(ec)return false;
  auto cur=root_;auto st=std::filesystem::symlink_status(cur,ec);
  if(ec||!std::filesystem::is_directory(st)||std::filesystem::is_symlink(st))return false;
  for(const auto& part:rel){if(part=="."||part.empty())continue;cur/=part;st=std::filesystem::symlink_status(cur,ec);
   if(ec||!std::filesystem::is_directory(st)||std::filesystem::is_symlink(st))return false;
#ifdef _WIN32
   const DWORD attr=GetFileAttributesW(cur.c_str());if(attr==INVALID_FILE_ATTRIBUTES||(attr&FILE_ATTRIBUTE_REPARSE_POINT)!=0U)return false;
#endif
  }return true;
 }
 std::filesystem::path root_;CloneWorkingFileStore store_;std::uint64_t max_file_bytes_;
};
} // namespace mtb::clone
