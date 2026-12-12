#include "../Source/Core/stage_zip.hpp"
#include <sstream>
#include <chrono>
int main(){
 namespace fs=std::filesystem;
 auto root=fs::temp_directory_path()/("mtb_zip_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 if(!fs::create_directory(root))return 1;
 struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{root};
 {std::ofstream f(root/"a.txt",std::ios::binary);f<<"123456789";}
 std::ostringstream out(std::ios::binary|std::ios::out);
 if(!mtb::stage::write_stage_zip(root,out))return 2;
 auto s=out.str();auto read=[&](size_t p,unsigned n){uint32_t v=0;for(unsigned i=0;i<n;++i)v|=uint32_t(static_cast<unsigned char>(s.at(p+i)))<<(8*i);return v;};
 if(s.size()!=117)return 3;
 if(read(0,4)!=0x04034b50||read(14,4)!=0xcbf43926||read(18,4)!=9||s.substr(35,9)!="123456789")return 4;
 if(read(44,4)!=0x02014b50||read(60,4)!=0xcbf43926||read(86,4)!=0)return 5;
 if(read(95,4)!=0x06054b50||read(105,2)!=1||read(107,4)!=51||read(111,4)!=44)return 6;
 std::ostringstream bad;if(mtb::stage::write_stage_zip(root/"missing",bad))return 7;
 return 0;
}
