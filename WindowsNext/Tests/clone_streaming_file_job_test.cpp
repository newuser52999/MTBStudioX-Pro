#include "../Source/Core/clone_streaming_file_job.hpp"
#include <array>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
using namespace mtb::clone;
int main(){
 const auto id=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
 const auto root=std::filesystem::temp_directory_path()/("mtb_clone_job_"+id);
 std::error_code ec;if(!std::filesystem::create_directory(root,ec)||ec)return 1;
 std::filesystem::create_directories(root/"media",ec);if(ec)return 2;
 std::filesystem::create_directories(root/"project",ec);if(ec)return 7; // the project folder exists first
 {std::ofstream f(root/"media/in.bin",std::ios::binary);f<<"data";}
 const auto output_root=root/"project";
 const CloneFolderLayout layout(output_root);
 StreamingMediaProcessor processor(128U,128U);
 if(!processor.register_provider(MediaProcessorKind::Video,
  [](const StreamingMediaRequest& req,const MediaChunkReadFn& read,const MediaChunkWriteFn& write){
   std::vector<std::byte> chunk(req.chunk_bytes);std::size_t n=0U;
   while(true){if(!read(chunk,n))return false;if(n==0U)break;
    if(!write(std::span<const std::byte>(chunk.data(),n)))return false;}
   const std::array<std::byte,1> suffix{{std::byte{'!'}}};return write(suffix);
  }))return 3;
 CloneStreamingFileJob job(root,CloneWorkingFileStore(layout),128U);
 const auto result=job.run({"media/in.bin",4U,true,false},MediaProcessorKind::Video,5U,processor,2U);
 if(!result)return 4;
 const auto stored=layout.working_data()/"media/in.bin";
 if(!std::filesystem::is_regular_file(stored)||std::filesystem::file_size(stored,ec)!=5U||ec)return 5;
 std::filesystem::remove_all(root,ec);return ec?6:0;
}