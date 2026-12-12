#include "../Source/Core/input_mapping.hpp"
int main(){
 mtb::input::Mapping m;std::array<bool,256> s{};s[87]=true;s[2]=true;s[1]=true;
 auto a=m.survival(s);if(a.move_y!=1||!a.aim||!a.fire)return 1;
 if(!m.bind(mtb::input::Action::Forward,70)||m.survival(s).move_y!=0)return 2;
 s[70]=true;s[83]=true;if(m.survival(s).move_y!=0)return 3;
 if(m.bind(mtb::input::Action::Forward,256))return 4;
 return 0;
}
