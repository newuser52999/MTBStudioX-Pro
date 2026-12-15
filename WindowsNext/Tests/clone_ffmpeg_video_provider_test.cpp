#include "../Source/Core/clone_ffmpeg_video_provider.hpp"
#include <vector>
using namespace mtb::clone;
int main(){
 FfmpegVideoProvider missing({},1000U,1024U);
 if(missing.available())return 1;
 CloneMediaProcessorRegistry registry;
 if(missing.register_with(registry))return 2;
 std::vector<std::byte> output;
 const MediaProcessRequest request{MediaProcessorKind::Video,"clip.mp4"};
 const std::vector<std::byte> input(32U);
 if(missing.transform(request,input,output)||!output.empty())return 3;
 FfmpegVideoProvider invalid_timeout("ffmpeg.exe",0U,1024U);
 if(invalid_timeout.available())return 4;
 FfmpegVideoProvider too_small("ffmpeg.exe",1000U,8U);
 if(too_small.available())return 5;
 return 0;
}