#pragma once
#include <cstdint>
#include <cwchar>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <string>
#include <utility>

namespace mtb::app {
// Import creates one audio file and a project copy on the same volume.
// Reserve the project reader's full 64 MiB allowance throughout the copy.
inline constexpr std::uint64_t project_reserve=64ull*1024*1024;

inline std::wstring size_text(std::uintmax_t bytes){
 const double mib=double(bytes)/(1024.0*1024.0);
 wchar_t text[48]{};
 // Switch at the value that would print as 1024, so 1023.6 MiB reads
 // "1.0 GB" rather than "1024 MB".
 if(mib>=1023.5)swprintf(text,48,L"%.1f GB",mib/1024.0);
 else swprintf(text,48,L"%.0f MB",mib);
 return text;
}
inline std::wstring space_problem(std::uintmax_t available,std::uint64_t audio_bytes){
 if(available==static_cast<std::uintmax_t>(-1))
  return L"Could not check free space beside the project. Check the destination drive.";
 if(available>=project_reserve&&available-project_reserve>=audio_bytes)return {};
 // Display a rounded-up shortfall so even a one-byte miss has a useful
 // answer when both sizes round to the same value.
 // Saturate instead of wrapping: a damaged header can report a size close
 // to 2^64, and a wrapped shortfall would ask for far too little space.
 constexpr auto mib=1024ull*1024;
 constexpr auto most=~std::uint64_t{0};
 const std::uint64_t have=available>=project_reserve?std::uint64_t(available-project_reserve):0;
 const std::uint64_t lack=available>=project_reserve?0:std::uint64_t(project_reserve-available);
 const std::uint64_t missing=audio_bytes-have>most-lack?most:audio_bytes-have+lack;
 return L"Not enough free space beside the project. Free at least "+
        std::to_wstring(1+(missing-1)/mib)+L" MiB more. Available space is "+
        size_text(available)+L".";
}

// Send a specific failure through the worker instead of reporting a codec error.
struct RecordingSpaceError : std::runtime_error {
 std::wstring message;
 explicit RecordingSpaceError(const std::wstring& problem)
  :std::runtime_error("Recording destination space check failed"),message(problem){}
};

using AvailableBytes=std::function<std::uintmax_t(const std::filesystem::path&)>;
class RecordingSpace {
 const std::filesystem::path directory_;
 AvailableBytes query_;
 std::uint64_t previous_=0;
public:
 explicit RecordingSpace(std::filesystem::path directory,AvailableBytes query={})
  :directory_(std::move(directory)),query_(std::move(query)){}
 // Recheck at bounded intervals. The remaining byte count includes any
 // gaps between timestamped packets, even if the output seeks over them.
 void check(std::uint64_t remaining){
  constexpr auto interval=8ull*1024*1024;
  if(remaining&&previous_>=remaining&&previous_-remaining<interval)return;
  previous_=remaining;
  std::error_code ec;
  auto available=query_?query_(directory_):std::filesystem::space(directory_,ec).available;
  if(ec)available=static_cast<std::uintmax_t>(-1);
  const auto problem=space_problem(available,remaining);
  if(!problem.empty())throw RecordingSpaceError(problem);
 }
};
}
