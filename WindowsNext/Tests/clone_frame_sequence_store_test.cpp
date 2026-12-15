#include "../Source/Core/clone_frame_sequence_store.hpp"
#include <filesystem>
using namespace mtb::clone;
int main(){
 const auto root=std::filesystem::temp_directory_path()/"mtb_clone_frame_store_test";
 std::error_code ec;std::filesystem::remove_all(root,ec);
 CloneFolderLayout layout(root);
 std::vector<FfmpegVideoProvider::ExtractedVideoFrame> frames(2U);
 for(std::size_t i=0;i<frames.size();++i){
  frames[i].frame_index=i;
  frames[i].jpeg_bytes={std::byte{0xFF},std::byte{0xD8},std::byte{0xFF},std::byte{0xD9}};
 }
 const auto saved=CloneFrameSequenceStore::write(layout,"sequence_a",2U,frames);
 if(!saved||saved.frame_count!=2U)return 1;
 if(!std::filesystem::is_regular_file(layout.working_data()/saved.relative_directory/"frame_00000001.jpg"))return 2;
 if(!std::filesystem::is_regular_file(layout.working_data()/saved.relative_directory/"frames.txt"))return 3;
 const auto duplicate=CloneFrameSequenceStore::write(layout,"sequence_a",2U,frames);
 if(duplicate.error!=FrameStoreError::DestinationExists)return 4;
 auto invalid=frames;invalid[1].frame_index=7U;
 if(CloneFrameSequenceStore::write(layout,"sequence_b",2U,invalid).error!=FrameStoreError::InvalidInput)return 5;
 if(CloneFrameSequenceStore::write(layout,"../escape",2U,frames).error!=FrameStoreError::InvalidInput)return 6;
 std::filesystem::remove_all(root,ec);return ec?7:0;
}