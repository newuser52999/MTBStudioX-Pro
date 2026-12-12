#pragma once
#include <string>
#include <functional>
#include <istream>
namespace mtb::input {
struct MappingLoadResult { unsigned accepted=0,rejected=0; };
inline MappingLoadResult load_sdl_mappings(std::istream& input,const std::function<int(const char*)>& add){
 MappingLoadResult result;std::string line;
 while(std::getline(input,line)){
  if(!line.empty()&&line.back()=='\r')line.pop_back();
  if(line.empty()||line[0]=='#')continue;
  if(line.size()>16384||line.find('\0')!=std::string::npos||!add){++result.rejected;continue;}
  if(add(line.c_str())<0)++result.rejected;else ++result.accepted;
 }
 return result;
}
}
