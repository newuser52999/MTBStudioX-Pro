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
   JobFolder job;
   if(!job.create(L"",input))return false;
   const auto out=job.path()/L"output.mp4";
   if(!run(job.path(),L" -map 0:v:0 -map 0:a? -map_metadata 0 -map_chapters 0 -fps_mode passthrough -c:v libx264 -preset veryfast -crf 20 -c:a aac -b:a 192k -movflags +faststart "+quote(out.wstring())))return false;
   std::vector<std::byte> candidate;
   if(!read_file(out,12U,max_output_bytes_,candidate))return false;
   if(CloneVideoOutputValidator::validate("output.mp4",candidate)!=VideoValidationError::None)return false;
   output.swap(candidate);return true;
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
   JobFolder job;
   if(!job.create(L"_frames",input))return false;
   const auto pattern=job.path()/L"frame_%08d.jpg";
   if(!run(job.path(),L" -map 0:v:0 -vf fps="+std::to_wstring(frames_per_second)+L" -frames:v "+std::to_wstring(maximum_frames)+
      L" -c:v mjpeg -q:v 3 "+quote(pattern.wstring())))return false;
   std::vector<ExtractedVideoFrame> candidate;std::uint64_t total=0U;
   for(std::uint32_t index=1U;index<=maximum_frames;++index){
    wchar_t number[16]{};swprintf_s(number,L"%08u",index);
    const auto file=job.path()/(L"frame_"+std::wstring(number)+L".jpg");
    std::error_code ec;
    if(!std::filesystem::exists(file,ec)){if(ec)return false;break;}
    ExtractedVideoFrame frame;
    if(!read_file(file,4U,maximum_total_bytes-total,frame.jpeg_bytes))return false;
    const auto size=frame.jpeg_bytes.size();
    if(frame.jpeg_bytes[0]!=std::byte{0xFF}||frame.jpeg_bytes[1]!=std::byte{0xD8}||
       frame.jpeg_bytes[size-2U]!=std::byte{0xFF}||frame.jpeg_bytes[size-1U]!=std::byte{0xD9})return false;
    frame.frame_index=static_cast<std::uint64_t>(index-1U);
    frame.presentation_timestamp_ms=(static_cast<std::uint64_t>(index-1U)*1000U)/frames_per_second;
    total+=size;candidate.push_back(std::move(frame));
   }
   if(candidate.empty())return false;
   frames.swap(candidate);return true;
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
#ifdef _WIN32
 // One temporary folder per FFmpeg run, holding input.mp4, ffmpeg.log and the
 // results. Removed by the destructor: every stream that reads from it is
 // closed by then (Windows cannot delete a file that is still open; the old
 // code deleted while the output was open and left videos in %TEMP%).
 class JobFolder {
 public:
  JobFolder()=default;
  JobFolder(const JobFolder&)=delete;JobFolder& operator=(const JobFolder&)=delete;
  ~JobFolder(){if(!path_.empty()){std::error_code ec;std::filesystem::remove_all(path_,ec);}}
  [[nodiscard]] const std::filesystem::path& path() const noexcept {return path_;}
  bool create(const wchar_t* tag,std::span<const std::byte> input){
   std::error_code ec;
   auto dir=std::filesystem::temp_directory_path(ec);if(ec)return false;
   dir/="MTBStudioX_FFmpeg";
   std::filesystem::create_directories(dir,ec);if(ec)return false;
   const auto job=dir/(std::to_wstring(GetTickCount64())+tag+L"_"+std::to_wstring(GetCurrentProcessId()));
   if(!std::filesystem::create_directory(job,ec)||ec)return false;
   path_=job;
   std::ofstream f(path_/L"input.mp4",std::ios::binary);if(!f)return false;
   f.write(reinterpret_cast<const char*>(input.data()),static_cast<std::streamsize>(input.size()));f.close();
   return static_cast<bool>(f);
  }
 private:
  std::filesystem::path path_;
 };
 static std::wstring quote(const std::wstring& v){return L"\""+v+L"\"";}
 // Runs "<ffmpeg> -nostdin -hide_banner -loglevel error -y -i input.mp4<arguments>"
 // in `job`, output to ffmpeg.log, inside a job object that kills FFmpeg and
 // its children if this process goes away. True only if it exits with 0
 // within the timeout; a run that times out is terminated.
 bool run(const std::filesystem::path& job,const std::wstring& arguments) const {
  HANDLE log=CreateFileW((job/L"ffmpeg.log").c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_TEMPORARY,nullptr);
  if(log==INVALID_HANDLE_VALUE)return false;
  HANDLE null_input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(null_input==INVALID_HANDLE_VALUE){CloseHandle(log);return false;}
  HANDLE job_object=CreateJobObjectW(nullptr,nullptr);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
  limits.BasicLimitInformation.LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if(job_object==nullptr||!SetInformationJobObject(job_object,JobObjectExtendedLimitInformation,&limits,sizeof(limits))){
   if(job_object)CloseHandle(job_object);
   CloseHandle(null_input);CloseHandle(log);return false;
  }
  std::wstring command=quote(executable_.wstring())+L" -nostdin -hide_banner -loglevel error -y -i "+
   quote((job/L"input.mp4").wstring())+arguments;
  STARTUPINFOW si{};si.cb=sizeof(si);si.dwFlags=STARTF_USESTDHANDLES;si.hStdOutput=log;si.hStdError=log;si.hStdInput=null_input;
  PROCESS_INFORMATION pi{};
  const BOOL started=CreateProcessW(executable_.c_str(),command.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,job.c_str(),&si,&pi);
  CloseHandle(null_input);CloseHandle(log);
  if(!started){CloseHandle(job_object);return false;}
  if(!AssignProcessToJobObject(job_object,pi.hProcess)){
   TerminateProcess(pi.hProcess,3U);WaitForSingleObject(pi.hProcess,5000U);
   CloseHandle(pi.hThread);CloseHandle(pi.hProcess);CloseHandle(job_object);return false;
  }
  const DWORD wait=WaitForSingleObject(pi.hProcess,timeout_ms_);
  DWORD code=1U;
  if(wait==WAIT_TIMEOUT){TerminateProcess(pi.hProcess,2U);WaitForSingleObject(pi.hProcess,5000U);}
  else if(wait==WAIT_OBJECT_0)GetExitCodeProcess(pi.hProcess,&code);
  CloseHandle(pi.hThread);CloseHandle(pi.hProcess);CloseHandle(job_object);
  return wait==WAIT_OBJECT_0&&code==0U;
 }
 // Reads a whole file of minimum..maximum bytes; the stream is closed on return.
 static bool read_file(const std::filesystem::path& file,std::uint64_t minimum,std::uint64_t maximum,std::vector<std::byte>& bytes){
  bytes.clear();
  std::error_code ec;
  if(!std::filesystem::is_regular_file(file,ec)||ec)return false;
  const auto size=std::filesystem::file_size(file,ec);
  if(ec||size<minimum||size>maximum)return false;
  std::ifstream f(file,std::ios::binary);if(!f)return false;
  bytes.resize(static_cast<std::size_t>(size));
  f.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
  if(!f||f.peek()!=std::char_traits<char>::eof()){bytes.clear();return false;}
  return true;
 }
#endif
};
} // namespace mtb::clone
