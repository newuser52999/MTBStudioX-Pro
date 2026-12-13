#pragma once
#include <filesystem>
#include <string>

namespace mtb::sim_make::project_file_detail {
inline constexpr unsigned preserved_slots=20;

inline std::string interrupted_suffix(unsigned slot){
 return ".interrupted."+std::to_string(slot)+".mtbx";
}
inline std::filesystem::path interrupted_path(std::filesystem::path temp,unsigned slot){
 temp+=interrupted_suffix(slot);
 return temp;
}

// Enumerate bounded slots, including gaps left by moved recovery files.
template<class Visit>
void visit_interrupted(const std::filesystem::path& project,Visit visit){
 auto temp=project;temp+=".tmp";
 visit(temp);
 for(unsigned slot=1;slot<=preserved_slots;++slot)visit(interrupted_path(temp,slot));
}
}
