#include "../Source/Core/sdl_mapping_loader.hpp"
#include <sstream>
int main(){
 std::istringstream s("# comment\r\n\nvalid\r\ninvalid\n");
 auto r=mtb::input::load_sdl_mappings(s,[](const char* v){return std::string(v)=="valid"?1:-1;});
 return r.accepted==1&&r.rejected==1?0:1;
}
