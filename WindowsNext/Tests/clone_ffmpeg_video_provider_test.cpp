#include "../Source/Core/clone_ffmpeg_video_provider.hpp"
#include <vector>
using namespace mtb::clone;
int main(){
 FfmpegVideoProvider missing({},1000U,1024U);
 if(missing.available())return 1;
 CloneMediaProcessorRegistry registry;
 if(missing.register_with(registry))return 2;
 std::vector<std::byte> output;
 std::vector<FfmpegVideoProvider::ExtractedVideoFrame> frames(1U);
 frames[0].frame_index=3U;frames[0].presentation_timestamp_ms=150U;
 if(frames[0].frame_index!=3U||frames[0].presentation_timestamp_ms!=150U)return 10;
 const std::vector<std::byte> sample(32U);
 if(missing.extract_frames(sample,0U,10U,1024U,frames)||!frames.empty())return 6;
 if(missing.extract_frames(sample,1U,0U,1024U,frames)||!frames.empty())return 7;
 if(missing.extract_frames(sample,1U,10U,0U,frames)||!frames.empty())return 8;
 const MediaProcessRequest request{MediaProcessorKind::Video,"clip.mp4"};
 const std::vector<std::byte> input(32U);
 if(missing.transform(request,input,output)||!output.empty())return 3;
 FfmpegVideoProvider invalid_timeout("ffmpeg.exe",0U,1024U);
 if(invalid_timeout.available())return 4;
 FfmpegVideoProvider too_small("ffmpeg.exe",1000U,8U);
 if(too_small.available())return 5;
 // The registered callable owns a provider copy, not the original object's lifetime.
#ifdef _WIN32
 wchar_t system_dir[MAX_PATH]{};
 const UINT system_len=GetSystemDirectoryW(system_dir,MAX_PATH);
 if(system_len==0U||system_len>=MAX_PATH)return 6;
 std::filesystem::path harmless_file=std::filesystem::path(system_dir)/L"kernel32.dll";
 CloneMediaProcessorRegistry owned_registry;
 {
  FfmpegVideoProvider temporary(harmless_file,1000U,1024U);
  if(!temporary.available()||!temporary.register_with(owned_registry))return 7;
 }
 if(!owned_registry.has_provider(MediaProcessorKind::Video))return 8;
 const auto after_lifetime=owned_registry.process(request,input);
 if(after_lifetime.error!=MediaProcessError::ProviderFailed||!after_lifetime.output.empty())return 9;
#endif
 return 0;
}