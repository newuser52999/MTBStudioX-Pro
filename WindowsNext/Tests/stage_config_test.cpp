#include "../Source/Core/stage_config.hpp"
#include <sstream>
int main(){using namespace mtb::stage;StageConfig a,b;a.layers[63]={L"C:\\Stage Assets\\sky.png",.75,-32,64,false};a.camera_x=123.5;a.zoom=2;std::wstringstream s;if(!save_config(s,a)||!load_config(s,b)||b.layers[63].path!=a.layers[63].path||b.layers[63].depth!=.75||b.layers[63].x!=-32||b.layers[63].visible||b.camera_x!=123.5||b.zoom!=2)return 1;std::wistringstream bad(L"MTB_STAGE_1 0 0 1");if(load_config(bad,b)||b.zoom!=2)return 2;a.zoom=0;if(valid_config(a))return 3;return 0;}
