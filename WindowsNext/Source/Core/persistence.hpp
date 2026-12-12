#pragma once
#include "settings.hpp"
#include <istream>
#include <string>
#include <ostream>
namespace mtb::settings {
inline bool save(std::ostream& out,const Preferences& p){
 if(!valid(p))return false;
 return bool(out<<"MTB3 "<<static_cast<int>(p.graphics)<<' '<<static_cast<int>(p.physics)<<' '<<static_cast<int>(p.compute)<<' '<<int(p.online)<<' '<<int(p.monitoring)<<' '<<p.interval<<'\n');
}
inline bool load(std::istream& in,Preferences& p){
 std::string tag;int g,f,c,o,m=1,i=1;
 if(!(in>>tag>>g>>f>>c>>o)||(tag!="MTB1"&&tag!="MTB2"&&tag!="MTB3")||g<0||g>=3||f<0||f>=4||c<0||c>=4||o<0||o>1)return false;
 if(tag!="MTB1"&&(!(in>>m)||m<0||m>1))return false;
 if(tag=="MTB3"&&(!(in>>i)||i<0||i>3))return false;
 in>>std::ws;if(!in.eof())return false;
 p={static_cast<Graphics>(g),static_cast<Physics>(f),static_cast<Compute>(c),o==1,m==1,static_cast<unsigned>(i)};return true;
}
}
