#include "../Source/Core/clone_filesystem_stream_reader.hpp"
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <iostream>
#include <stdexcept>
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
 // A link to another directory inside the root must not be silently followed.
 std::filesystem::create_directory_symlink(root/"media",root/"alias",ec);
 if(!ec) {
  received.clear();
  if(reader.stream({"alias/source.bin",7U,true,false},3U,consume)!=StreamSourceError::UnsafePath || !received.empty()) return 9;
  // A symlink in an ancestor of the configured root is also unsafe.
  std::filesystem::create_directory(root/"media"/"nested",ec);
  if(ec) return 15;
  { std::ofstream out(root/"media"/"nested"/"child.bin",std::ios::binary); out<<"abc"; }
  FilesystemCloneStreamReader under_alias(root/"alias"/"nested",64U);
  if(under_alias.stream({"child.bin",3U,true,false},3U,consume)!=StreamSourceError::UnsafePath) return 16;
  FilesystemCloneStreamReader through_alias(root/"alias",64U);
  if(through_alias.stream({"source.bin",7U,true,false},3U,consume)!=StreamSourceError::UnsafePath) return 10;
 } else {
#ifdef _WIN32
  std::cout<<"[SKIP] directory symlink creation: "<<ec.message()<<'\n';
#else
  return 11;
#endif
 }
 ec.clear();
 // Both portable separators refer to the same logical candidate.
 received.clear();
 if(reader.stream({"media\\source.bin",7U,true,false},3U,consume)!=StreamSourceError::None || received.size()!=7U) return 12;
 if(reader.stream({"media/source.bin",7U,true,false},3U,[](auto){throw std::runtime_error("consumer");return true;})!=StreamSourceError::ConsumerFailed) return 13;
 if(reader.stream({"media/source.bin",7U,true,false},3U,[](auto){return false;})!=StreamSourceError::ConsumerFailed) return 14;
 const std::string utf8_name="media/\xE6\xA8\xA1\xE5\x9E\x8B.bin";
 { std::ofstream out(root/std::filesystem::path(std::u8string(utf8_name.begin(),utf8_name.end())),std::ios::binary); out<<"abc"; }
 received.clear();
 if(reader.stream({utf8_name,3U,true,false},3U,consume)!=StreamSourceError::None || received.size()!=3U) return 17;
 std::filesystem::remove_all(root,ec); if(ec) return 8;
 std::cout<<"[PASS] clone filesystem stream reader regression tests\n";
 return 0;
}