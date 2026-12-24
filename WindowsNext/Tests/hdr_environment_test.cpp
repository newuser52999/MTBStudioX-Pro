#include "../Source/Core/hdr_environment.hpp"
#include <iostream>
int main(){
 mtb::model::Environment env;
 const std::string header="#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 1 +X ";
 const std::string single=header+"1\n"+std::string("\200\100\040\202",4);
 if(!env.load(single)||!env.valid()||env.rgb[0]!=2||env.rgb[1]!=1||env.rgb.back()!=.5f)return 1;
 if(std::abs(env.diffuse[0]-2.f)>.001f||std::abs(env.diffuse[1]-1.f)>.001f)return 7;
 for(int i=3;i<27;++i)if(std::abs(env.diffuse[i])>.001f)return 8;
 const std::string row=header+"8\n"+std::string("\2\2\0\10\210\100\210\040\210\020\210\201",12);
 if(!env.load(row)||env.rgb.front()!=.5f||env.rgb.back()!=.125f)return 2;
 for(size_t i=0;i<row.size();++i)if(env.load(std::string_view(row).substr(0,i)))return 3;
 auto bad=row;
 bad[bad.size()-8]=char(137);
 if(env.load(bad)||env.load(header+"8193\n")||env.rgb.front()!=.5f)return 4;
 bad[bad.size()-8]=0;
 if(env.load(bad))return 5;
 const std::string literal=header+"8\n"+std::string("\2\2\0\10\10\0\1\2\3\4\5\6\7\210\0\210\0\210\210",19);
 if(!env.load(literal)||env.rgb[0]!=0||env.rgb[255*3]!=7)return 6;
 if(env.diffuse[3]<2.f||std::abs(env.diffuse[4])>.001f)return 9;
 std::cout<<"HDR environment flat, RLE, range, bounds and failure preservation passed\n";
}
