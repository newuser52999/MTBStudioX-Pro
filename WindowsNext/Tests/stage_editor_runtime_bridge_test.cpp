#include "../Source/Core/stage_editor_runtime_bridge.hpp"
#include <fstream>
#include <chrono>
int main(){
 using namespace mtb::stage;namespace fs=std::filesystem;
 auto root=fs::temp_directory_path()/("mtb_stage_bridge_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 if(!fs::create_directory(root))return 1;
 struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{root};
 auto sky=root/"sky.png";{std::ofstream f(sky);f<<"texture";}
 StageConfig config;config.layers[0]={sky.wstring(),0,10,20,true};
 config.layers[1]={sky.wstring(),.5,30,40,true};
 config.layers[2]={sky.wstring(),.8,0,0,false};
 mtb::sim_make::AssetCatalog catalog;
 if(!catalog.add({801,mtb::sim_make::EngineId::Platformer,mtb::sim_make::AssetKind::Background,"Sky","sky.png","hash",mtb::sim_make::AssetState::Imported}))return 2;
 std::vector<StageTextureBinding> textures{{801,901,256,128}};
 StageEditorRuntimeBridge bridge;
 if(!bridge.load(config,root,catalog,mtb::sim_make::EngineId::Platformer,textures)||!bridge.ready())return 3;
 auto commands=bridge.render_commands({0,0},1);
 if(commands.size()!=2||commands[0].texture_id!=901||commands[0].sprite.bounds.x!=10||
    commands[1].sprite.bounds.x!=30||commands[1].sprite.bounds.width!=256)return 4;
 auto bad_textures=std::vector<StageTextureBinding>{{801,0,256,128}};
 if(bridge.load(config,root,catalog,mtb::sim_make::EngineId::Platformer,bad_textures)||
    bridge.render_commands({0,0},1).size()!=2)return 5;
 auto pending=catalog;if(!pending.set_import_result(801,mtb::sim_make::AssetState::Pending,""))return 6;
 if(bridge.load(config,root,pending,mtb::sim_make::EngineId::Platformer,textures)||
    bridge.render_commands({0,0},1).size()!=2)return 7;
 if(bridge.load(config,root,catalog,mtb::sim_make::EngineId::Fighting,textures))return 8;
 // Zoom about a pivot (the view centre): layer 0 at (10,20), zoom 2, pivot (100,50).
 auto pivoted=bridge.render_commands({0,0},2,{100,50});
 if(pivoted.size()!=2||pivoted[0].sprite.bounds.x!=100+2*(10-100)||pivoted[0].sprite.bounds.y!=50+2*(20-50)||
    pivoted[0].sprite.bounds.width!=512)return 10;
 bridge.clear();if(bridge.ready()||!bridge.render_commands({0,0},1).empty())return 9;
 return 0;
}
