#pragma once
#include "clone_media_processor_registry.hpp"
#include "clone_video_output_validator.hpp"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
namespace mtb::clone {
// Explicit opt-in FFmpeg CLI provider. Re-encodes video and audio streams;
// no provider is registered automatically and no network access is attempted.
class FfmpegVideoProvider final {
public:
 explicit FfmpegVideoProvider(std::filesystem::path executable,
   std::uint32_t timeout_ms=600000U,
   std::uint64_t max_output_bytes=2ULL*1024ULL*1024ULL*1024ULL)
  : executable_(std::move(executable)),timeout_ms_(timeout_ms),max_output_bytes_(max_output_bytes){}
 [[nodiscard]] bool available() const noexcept {
#ifdef _WIN32
  std::error_code ec;
  return !executable_.empty()&&std::filesystem::is_regular_file(executable_,ec)&&!ec&&timeout_ms_>0U&&max_output_bytes_>=12U;
#else
  return false;
#endif
 }
 [[nodiscard]] bool transform(const MediaProcessRequest& request,
   std::span<const std::byte> input,std::vector<std::byte>& output) const noexcept {
  output.clear();
#ifndef _WIN32
  (void)request;(void)input;return false;
#else
  if(request.kind!=MediaProcessorKind::Video||input.size()<12U||!available())return false;
  try{
   std::error_code ec;
   auto dir=std::filesystem::temp_directory_path(ec);if(ec)return false;
   dir/="MTBStudioX_FFmpeg";
   std::filesystem::create_directories(dir,ec);if(ec)return false;
   const auto nonce=std::to_wstring(GetTickCount64())+L"_"+std::to_wstring(GetCurrentProcessId());
   const auto job=dir/nonce;if(!std::filesystem::create_directory(job,ec)||ec)return false;
   const auto in=job/L"input.mp4",out=job/L"output.mp4",log=job/L"ffmpeg.log";
   {std::ofstream f(in,std::ios::binary);if(!f){std::filesystem::remove_all(job,ec);return false;}
    f.write(reinterpret_cast<const char*>(input.data()),static_cast<std::streamsize>(input.size()));f.close();
    if(!f){std::filesystem::remove_all(job,ec);return false;}}
   HANDLE hlog=CreateFileW(log.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
   if(hlog==INVALID_HANDLE_VALUE){std::filesystem::remove_all(job,ec);return false;}
   HANDLE hnull=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
   if(hnull==INVALID_HANDLE_VALUE){CloseHandle(hlog);std::filesystem::remove_all(job,ec);return false;}
   HANDLE job_object=CreateJobObjectW(nullptr,nullptr);
   if(job_object==nullptr){CloseHandle(hnull);CloseHandle(hlog);std::filesystem::remove_all(job,ec);return false;}
   JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
   limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
   if(!SetInformationJobObject(job_object,JobObjectExtendedLimitInformation,&limits,sizeof(limits))){
    CloseHandle(job_object);CloseHandle(hnull);CloseHandle(hlog);std::filesystem::remove_all(job,ec);return false;
   }
   const auto q=[](const std::wstring& v){return L"\""+v+L"\"";};
   std::wstring cmd=q(executable_.wstring())+L" -nostdin -hide_banner -loglevel error -y -i "+q(in.wstring())+
    L" -map 0:v:0 -map 0:a? -map_metadata 0 -map_chapters 0 -fps_mode passthrough -c:v libx264 -preset veryfast -crf 20 -c:a aac -b:a 192k -movflags +faststart "+q(out.wstring());
   STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;si.hStdOutput=hlog;si.hStdError=hlog;si.hStdInput=hnull;
   PROCESS_INFORMATION pi{};
   const BOOL ok=CreateProcessW(executable_.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,job.c_str(),&si,&pi);
   CloseHandle(hnull);CloseHandle(hlog);
   if(!ok){CloseHandle(job_object);std::filesystem::remove_all(job,ec);return false;}
   if(!AssignProcessToJobObject(job_object,pi.hProcess)){
    TerminateProcess(pi.hProcess,3U);WaitForSingleObject(pi.hProcess,5000U);
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);CloseHandle(job_object);std::filesystem::remove_all(job,ec);return false;
   }
   const DWORD wait=WaitForSingleObject(pi.hProcess,timeout_ms_);
   DWORD code=1U;if(wait==WAIT_TIMEOUT){TerminateProcess(pi.hProcess,2U);WaitForSingleObject(pi.hProcess,5000U);}
   else if(wait==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&code);
   CloseHandle(pi.hThread);CloseHandle(pi.hProcess);CloseHandle(job_object);
   if(wait!=WAIT_OBJECT_0||code!=0U||!std::filesystem::is_regular_file(out,ec)||ec){std::filesystem::remove_all(job,ec);return false;}
   const auto size=std::filesystem::file_size(out,ec);
   if(ec||size<12U||size>max_output_bytes_){std::filesystem::remove_all(job,ec);return false;}
   std::ifstream f(out,std::ios::binary);if(!f){std::filesystem::remove_all(job,ec);return false;}
   std::vector<std::byte> candidate(static_cast<std::size_t>(size));
   f.read(reinterpret_cast<char*>(candidate.data()),static_cast<std::streamsize>(candidate.size()));
   if(!f||f.peek()!=std::char_traits<char>::eof()){std::filesystem::remove_all(job,ec);return false;}
   if(CloneVideoOutputValidator::validate("output.mp4",candidate)!=VideoValidationError::None){std::filesystem::remove_all(job,ec);return false;}
   output.swap(candidate);std::filesystem::remove_all(job,ec);return true;
  }catch(...){output.clear();return false;}
#endif
 }
 struct ExtractedVideoFrame {
  std::uint64_t frame_index=0U;
  std::uint64_t presentation_timestamp_ms=0U;
  std::vector<std::byte> jpeg_bytes;
 };
 [[nodiscard]] bool extract_frames(std::span<const std::byte> input,
   std::uint32_t frames_per_second,std::uint32_t maximum_frames,
   std::uint64_t maximum_total_bytes,std::vector<ExtractedVideoFrame>& frames) const noexcept {
  frames.clear();
#ifndef _WIN32
  (void)input;(void)frames_per_second;(void)maximum_frames;(void)maximum_total_bytes;return false;
#else
  if(input.size()<12U||frames_per_second==0U||frames_per_second>60U||
     maximum_frames==0U||maximum_frames>10000U||maximum_total_bytes==0U||!available())return false;
  try{
   std::error_code ec;auto dir=std::filesystem::temp_directory_path(ec);if(ec)return false;
   dir/="MTBStudioX_FFmpeg";std::filesystem::create_directories(dir,ec);if(ec)return false;
   const auto nonce=std::to_wstring(GetTickCount64())+L"_frames_"+std::to_wstring(GetCurrentProcessId());
   const auto job=dir/nonce;if(!std::filesystem::create_directory(job,ec)||ec)return false;
   const auto in=job/L"input.mp4",pattern=job/L"frame_%08d.jpg",log=job/L"ffmpeg.log";
   {std::ofstream f(in,std::ios::binary);if(!f){std::filesystem::remove_all(job,ec);return false;}
    f.write(reinterpret_cast<const char*>(input.data()),static_cast<std::streamsize>(input.size()));f.close();
    if(!f){std::filesystem::remove_all(job,ec);return false;}}
   HANDLE hlog=CreateFileW(log.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
   if(hlog==INVALID_HANDLE_VALUE){std::filesystem::remove_all(job,ec);return false;}
   HANDLE hnull=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
   if(hnull==INVALID_HANDLE_VALUE){CloseHandle(hlog);std::filesystem::remove_all(job,ec);return false;}
   HANDLE job_object=CreateJobObjectW(nullptr,nullptr);
   if(job_object==nullptr){CloseHandle(hnull);CloseHandle(hlog);std::filesystem::remove_all(job,ec);return false;}
   JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
   if(!SetInformationJobObject(job_object,JobObjectExtendedLimitInformation,&limits,sizeof(limits))){
    CloseHandle(job_object);CloseHandle(hnull);CloseHandle(hlog);std::filesystem::remove_all(job,ec);return false;}
   const auto q=[](const std::wstring& v){return L"\""+v+L"\"";};
   std::wstring cmd=q(executable_.wstring())+L" -nostdin -hide_banner -loglevel error -y -i "+q(in.wstring())+
    L" -map 0:v:0 -vf fps="+std::to_wstring(frames_per_second)+L" -frames:v "+std::to_wstring(maximum_frames)+
    L" -c:v mjpeg -q:v 3 "+q(pattern.wstring());
   STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;si.hStdOutput=hlog;si.hStdError=hlog;si.hStdInput=hnull;
   PROCESS_INFORMATION pi{};const BOOL ok=CreateProcessW(executable_.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,job.c_str(),&si,&pi);
   CloseHandle(hnull);CloseHandle(hlog);
   if(!ok){CloseHandle(job_object);std::filesystem::remove_all(job,ec);return false;}
   if(!AssignProcessToJobObject(job_object,pi.hProcess)){
    TerminateProcess(pi.hProcess,3U);WaitForSingleObject(pi.hProcess,5000U);
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);CloseHandle(job_object);std::filesystem::remove_all(job,ec);return false;}
   const DWORD wait=WaitForSingleObject(pi.hProcess,timeout_ms_);DWORD code=1U;
   if(wait==WAIT_TIMEOUT){TerminateProcess(pi.hProcess,2U);WaitForSingleObject(pi.hProcess,5000U);}
   else if(wait==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&code);
   CloseHandle(pi.hThread);CloseHandle(pi.hProcess);CloseHandle(job_object);
   if(wait!=WAIT_OBJECT_0||code!=0U){std::filesystem::remove_all(job,ec);return false;}
   std::vector<ExtractedVideoFrame> candidate;std::uint64_t total=0U;
   for(std::uint32_t index=1U;index<=maximum_frames;++index){
    const auto file=job/(L"frame_"+[&](){wchar_t b[16]{};swprintf_s(b,L"%08u",index);return std::wstring(b);}()+L".jpg");
    if(!std::filesystem::exists(file,ec)){if(ec){std::filesystem::remove_all(job,ec);return false;}break;}
    const auto size=std::filesystem::file_size(file,ec);
    if(ec||size<4U||size>maximum_total_bytes-total){std::filesystem::remove_all(job,ec);return false;}
    std::ifstream f(file,std::ios::binary);if(!f){std::filesystem::remove_all(job,ec);return false;}
    ExtractedVideoFrame frame;frame.frame_index=static_cast<std::uint64_t>(index-1U);frame.jpeg_bytes.resize(static_cast<std::size_t>(size));
    f.read(reinterpret_cast<char*>(frame.jpeg_bytes.data()),static_cast<std::streamsize>(size));
    if(!f||f.peek()!=std::char_traits<char>::eof()||
       frame.jpeg_bytes[0]!=std::byte{0xFF}||frame.jpeg_bytes[1]!=std::byte{0xD8}||
       frame.jpeg_bytes[size-2U]!=std::byte{0xFF}||frame.jpeg_bytes[size-1U]!=std::byte{0xD9}){
      std::filesystem::remove_all(job,ec);return false;}
    frame.presentation_timestamp_ms=(static_cast<std::uint64_t>(index-1U)*1000U)/frames_per_second;
    total+=size;candidate.push_back(std::move(frame));
   }
   if(candidate.empty()){std::filesystem::remove_all(job,ec);return false;}
   frames.swap(candidate);std::filesystem::remove_all(job,ec);return true;
  }catch(...){frames.clear();return false;}
#endif
 }
 [[nodiscard]] bool register_with(CloneMediaProcessorRegistry& registry) const {
  if(!available())return false;
  return registry.register_provider(MediaProcessorKind::Video,
   [provider = *this](const MediaProcessRequest& request,std::span<const std::byte> input,std::vector<std::byte>& output){
    return provider.transform(request,input,output);
   });
 }
private:
 std::filesystem::path executable_;std::uint32_t timeout_ms_;std::uint64_t max_output_bytes_;
};
} // namespace mtb::clone
