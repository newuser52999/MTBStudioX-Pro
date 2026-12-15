#include "../Source/Core/clone_filesystem_stream_reader.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
using namespace mtb::clone;
int main() {
 const auto id=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
 const auto root=std::filesystem::temp_directory_path()/("mtb_stream_reader_"+id);
 std::error_code ec; if(!std::filesystem::create_directory(root,ec)||ec) return 1;
 std::filesystem::create_directories(root/"media",ec); if(ec) return 2;
 { std::ofstream out(root/"media/source.bin",std::ios::binary); out<<"abcdefg"; }
 FilesystemCloneStreamReader reader(root,64U);
 std::vector<std::byte> received;
 const auto consume=[&](std::span<const std::byte> part){received.insert(received.end(),part.begin(),part.end());return true;};
 if(reader.stream({"media/source.bin",7U,true,false},3U,consume)!=StreamSourceError::None) return 3;
 if(received.size()!=7U || received[0]!=std::byte{'a'} || received[6]!=std::byte{'g'}) return 4;
 if(reader.stream({"media/source.bin",6U,true,false},3U,consume)!=StreamSourceError::SizeMismatch) return 5;
 if(reader.stream({"../escape.bin",7U,true,false},3U,consume)!=StreamSourceError::InvalidRequest) return 6;
 if(reader.stream({"media/source.bin",7U,false,false},3U,consume)!=StreamSourceError::InvalidRequest) return 7;
 std::filesystem::remove_all(root,ec); return ec?8:0;
}