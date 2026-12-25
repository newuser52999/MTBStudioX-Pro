#pragma once
#include "hybrid_project_persistence.hpp"
#include "project_snapshot_names.hpp"
#include "project_snapshot_copy.hpp"
#include <filesystem>
#include <fstream>
#include <memory>
#include <algorithm>
#include <string>

namespace mtb::sim_make::project_file_detail {
inline constexpr std::uintmax_t project_limit=64ull*1024*1024;

inline bool readable_snapshot(const std::filesystem::path& path){
 std::error_code ec;
 const auto size=std::filesystem::file_size(path,ec);
 if(ec||!size||size>project_limit)return false;
 std::ifstream input(path,std::ios::binary);
 auto scratch=std::make_unique<HybridProjectSession>();
 return input&&load_project(input,*scratch)&&!input.bad();
}

}
