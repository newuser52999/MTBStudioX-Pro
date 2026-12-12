#pragma once
#include "settings.hpp"
#include <istream>
#include <ostream>
namespace mtb::settings {
inline bool save(std::ostream& out,const Preferences& p){
 if(!valid(p))return false;
 return bool(out<<"MTB1 "<<static_cast<int>(p.graphics)<<' '<<static_cast<int>(p.physics)<<' '<<static_cast<int>(p.compute)<<' '<<int(p.online)<<'\n');
}
inline bool load(std::istream& in,Preferences& p){
 std::string tag;int g,f,c,o;
 if(!(in>>tag>>g>>f>>c>>o)||tag!="MTB1"||g<0||g>=3||f<0||f>=4||c<0||c>=4||o<0||o>1)return false;
 in>>std::ws;if(!in.eof())return false;
 p={static_cast<Graphics>(g),static_cast<Physics>(f),static_cast<Compute>(c),o==1};return true;
}
}
