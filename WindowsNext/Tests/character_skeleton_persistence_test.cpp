#include "../Source/Core/hybrid_project_persistence.hpp"
#include <sstream>
int main(){
 using namespace mtb::sim_make;
 HybridProjectSession source;ProjectSetup setup;setup.project_name="Skeleton persistence";setup.engine=EngineId::Fighting;
 if(!source.create(setup))return 1;
 std::vector<mtb::characters::Bone> bones{{"root",-1,{0,0,0},{0,0,0,1},{1,1,1}},{"hand",0,{1,0,0},{0,0,0,1},{1,1,1}}};
 if(!source.restore_character_skeleton(42,bones))return 2;
 std::stringstream data;if(!save_project(data,source))return 3;
 HybridProjectSession restored;if(!load_project(data,restored))return 4;
 const auto* skeleton=restored.character_skeleton(42);
 if(!skeleton||skeleton->size()!=2||skeleton->bones()[1].name!="hand"||skeleton->bones()[1].translation.x!=1)return 5;
 return 0;
}
