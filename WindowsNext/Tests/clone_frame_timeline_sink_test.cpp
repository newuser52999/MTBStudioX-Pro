#include "../Source/Core/clone_frame_timeline_sink.hpp"
#include <filesystem>
#include <fstream>
#include <limits>
#include <vector>
using namespace mtb::clone;
int main(){
 const auto root=std::filesystem::temp_directory_path()/"mtb_clone_timeline_sink_test";
 std::error_code ec;std::filesystem::remove_all(root,ec);
 const auto frames=root/"Frames"/"seq";std::filesystem::create_directories(frames,ec);if(ec)return 1;
 for(int i=0;i<3;++i){char n[32]{};std::snprintf(n,sizeof(n),"frame_%08d.jpg",i);std::ofstream f(frames/n,std::ios::binary);const char b[4]={char(0xff),char(0xd8),char(0xff),char(0xd9)};f.write(b,4);if(!f)return 2;}
 std::uint64_t got=99U,got_timestamp=99U;
 CloneFrameTimelineSink sink(root,[&](std::uint64_t,const std::filesystem::path& p,std::uint64_t index,std::uint64_t timestamp_ms,std::uint32_t fps){got=index;got_timestamp=timestamp_ms;return std::filesystem::is_regular_file(p)&&fps==2U;});
 if(!sink.register_sequence(42U,"seq",2U,3U))return 3;
 if(!sink.open({7U,42U,0U}))return 4;
 if(!sink.present(7U,0U)||got!=0U||got_timestamp!=0U)return 5;
 if(!sink.seek(7U,1000U)||got!=2U||got_timestamp!=1000U)return 6;
 if(!sink.seek(7U,(std::numeric_limits<std::uint64_t>::max)())||got!=2U)return 10;
 sink.close(7U);if(sink.present(7U,0U))return 7;
 if(sink.register_sequence(0U,"bad",2U,3U))return 8;
 const std::vector<std::uint64_t> pts{0U,100U,700U};
 if(!sink.register_sequence(43U,"seq",2U,pts))return 11;
 if(!sink.open({8U,43U,0U}))return 12;
 if(!sink.seek(8U,500U)||got!=1U||got_timestamp!=100U)return 13;
 if(!sink.seek(8U,800U)||got!=2U||got_timestamp!=700U)return 14;
 if(sink.register_sequence(44U,"seq",2U,std::vector<std::uint64_t>{0U,100U,100U}))return 15;
 if(sink.register_sequence(45U,"seq",2U,std::vector<std::uint64_t>{1U,100U}))return 16;
 std::filesystem::remove_all(root,ec);return ec?9:0;
}