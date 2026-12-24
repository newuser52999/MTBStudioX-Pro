#pragma once
#include "sim_make_asset_catalog.hpp"

namespace mtb::audio {
inline bool project_wav(const sim_make::AssetRecord& record){
 const auto& name=record.relative_source;
 if(record.kind!=sim_make::AssetKind::Audio||name.size()<4)return false;
 const auto* ext=name.data()+name.size()-4;
 return ext[0]=='.'&&(ext[1]=='w'||ext[1]=='W')&&(ext[2]=='a'||ext[2]=='A')&&(ext[3]=='v'||ext[3]=='V');
}
}
