#pragma once
#include <array>
#include <string>
#include <iomanip>
#include <istream>
#include <ostream>
#include <cmath>
#include <limits>
namespace mtb::stage {
struct LayerConfig {std::wstring path;double depth=0,x=0,y=0;bool visible=true;};
struct StageConfig {std::array<LayerConfig,64> layers{};double camera_x=0,camera_y=0,zoom=1;};
inline bool valid_config(const StageConfig& c){
 if(!std::isfinite(c.camera_x)||!std::isfinite(c.camera_y)||!std::isfinite(c.zoom)||c.zoom<.1||c.zoom>8)return false;
 for(const auto& l:c.layers)if(l.path.size()>32767||l.path.find_first_of(L"\r\n")!=std::wstring::npos||!std::isfinite(l.depth)||l.depth<0||l.depth>1||!std::isfinite(l.x)||!std::isfinite(l.y))return false;
 return true;
}
inline bool save_config(std::wostream& out,const StageConfig& c){
 if(!valid_config(c))return false;
 out<<std::setprecision(std::numeric_limits<double>::max_digits10)<<L"MTB_STAGE_1\n"<<c.camera_x<<L' '<<c.camera_y<<L' '<<c.zoom<<L'\n';
 for(const auto& l:c.layers)out<<std::quoted(l.path)<<L' '<<l.depth<<L' '<<l.x<<L' '<<l.y<<L' '<<int(l.visible)<<L'\n';
 return bool(out);
}
inline bool load_config(std::wistream& in,StageConfig& c){
 std::wstring magic;StageConfig next;
 if(!(in>>magic>>next.camera_x>>next.camera_y>>next.zoom)||magic!=L"MTB_STAGE_1")return false;
 for(auto& l:next.layers){int visible;if(!(in>>std::quoted(l.path)>>l.depth>>l.x>>l.y>>visible)||(visible!=0&&visible!=1))return false;l.visible=visible!=0;}
 in>>std::ws;if(!in.eof()||!valid_config(next))return false;c=std::move(next);return true;
}
}
