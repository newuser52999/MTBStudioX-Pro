#include "../Source/Core/clone_frame_sequence_store.hpp"
#include <filesystem>
#include <fstream>
using namespace mtb::clone;
int main(){
 const auto root=std::filesystem::temp_directory_path()/"mtb_clone_frame_store_test";
 std::error_code ec;std::filesystem::remove_all(root,ec);
 CloneFolderLayout layout(root);
 std::vector<FfmpegVideoProvider::ExtractedVideoFrame> frames(2U);
 for(std::size_t i=0;i<frames.size();++i){
  frames[i].frame_index=i;frames[i].presentation_timestamp_ms=i*500U;
  frames[i].jpeg_bytes={std::byte{0xFF},std::byte{0xD8},std::byte{0xFF},std::byte{0xD9}};
 }
 const auto saved=CloneFrameSequenceStore::write(layout,"sequence_a",2U,frames);
 if(!saved||saved.frame_count!=2U)return 1;
 if(!std::filesystem::is_regular_file(layout.working_data()/saved.relative_directory/"frame_00000001.jpg"))return 2;
 if(!std::filesystem::is_regular_file(layout.working_data()/saved.relative_directory/"frames.txt"))return 3;
 {std::ifstream manifest(layout.working_data()/saved.relative_directory/"frames.txt");std::string magic;unsigned version=0;std::uint64_t fps=0,count=0,index=0,pts=0;
  if(!(manifest>>magic>>version)||magic!="MTB_FRAME_SEQUENCE"||version!=2U||
     !(manifest>>magic>>fps)||magic!="FPS"||!(manifest>>magic>>count)||magic!="COUNT"||count!=2U||
     !(manifest>>index>>pts)||index!=0U||pts!=0U||!(manifest>>index>>pts)||index!=1U||pts!=500U)return 16;}
 const auto duplicate=CloneFrameSequenceStore::write(layout,"sequence_a",2U,frames);
 if(duplicate.error!=FrameStoreError::DestinationExists)return 4;
 auto invalid=frames;invalid[1].frame_index=7U;
 if(CloneFrameSequenceStore::write(layout,"sequence_b",2U,invalid).error!=FrameStoreError::InvalidInput)return 5;
 if(CloneFrameSequenceStore::write(layout,"../escape",2U,frames).error!=FrameStoreError::InvalidInput)return 6;
 // Resume only accepts a byte-identical contiguous prefix from the staged extraction.
 const auto interrupted=layout.working_data()/"sequence_resume.staging";
 std::filesystem::create_directories(interrupted,ec);if(ec)return 8;
 {std::ofstream f(interrupted/"frame_00000000.jpg",std::ios::binary);
  const auto& b=frames[0].jpeg_bytes;f.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));if(!f)return 9;}
 const auto resumed=CloneFrameSequenceStore::resume(layout,"sequence_resume",2U,frames);
 if(!resumed||resumed.frame_count!=2U)return 10;
 if(!std::filesystem::is_regular_file(layout.working_data()/resumed.relative_directory/"frames.txt"))return 11;
 const auto duplicate_resume=CloneFrameSequenceStore::resume(layout,"sequence_resume",2U,frames);
 if(duplicate_resume.error!=FrameStoreError::DestinationExists)return 12;
 const auto mismatch=layout.working_data()/"sequence_mismatch.staging";
 std::filesystem::create_directories(mismatch,ec);if(ec)return 13;
 {std::ofstream f(mismatch/"frame_00000000.jpg",std::ios::binary);const char b[]="bad!";f.write(b,4);}
 if(CloneFrameSequenceStore::resume(layout,"sequence_mismatch",2U,frames).error!=FrameStoreError::InvalidInput)return 14;
 if(!std::filesystem::is_directory(mismatch))return 15;
 std::filesystem::remove_all(root,ec);return ec?7:0;
}