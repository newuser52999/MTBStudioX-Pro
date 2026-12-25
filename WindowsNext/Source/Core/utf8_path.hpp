#pragma once
// UTF-8 <-> std::filesystem::path conversions that behave the same in C++17
// and C++20. In C++20 path::u8string() returns std::u8string and
// std::filesystem::u8path is deprecated, so all project code goes through
// these helpers instead (project files store paths as UTF-8 std::string).
#include <filesystem>
#include <string>
#include <string_view>

namespace mtb {
inline std::filesystem::path utf8_path(std::string_view utf8){
#if defined(__cpp_char8_t)
 return std::filesystem::path(std::u8string(utf8.begin(),utf8.end()));
#else
 return std::filesystem::u8path(utf8.begin(),utf8.end());
#endif
}
inline std::string path_utf8(const std::filesystem::path& path){
 const auto s=path.u8string();
 return std::string(s.begin(),s.end());
}
inline std::string path_generic_utf8(const std::filesystem::path& path){
 const auto s=path.generic_u8string();
 return std::string(s.begin(),s.end());
}
}
