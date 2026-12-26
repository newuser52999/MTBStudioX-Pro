// The stage runtime bridge loads a saved project's stage. Once a project is
// saved, HybridProjectSession keeps layer paths relative to the project folder
// (store_editor_stage -> make_project_relative), and load_stage_runtime hands
// that config to StageEditorRuntimeBridge::load. The bridge used to resolve
// those relative paths against the process's working folder, so a saved
// project's stage never loaded unless the app happened to run from inside the
// project. It also refused a layer catalogued as a Stage image, which the
// session's own validation accepts.
#include "../Source/Core/stage_editor_runtime_bridge.hpp"
#include <chrono>
#include <fstream>
#include <string>

int main(){
 using namespace mtb::stage;namespace fs=std::filesystem;
 using mtb::sim_make::AssetKind;using mtb::sim_make::AssetState;using mtb::sim_make::EngineId;
 const auto stamp=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
 const auto base=fs::temp_directory_path()/("mtb_bridge_rel_"+stamp);
 if(!fs::create_directory(base))return 1;
 const auto start_dir=fs::current_path();
 struct Cleanup{fs::path p,back;~Cleanup(){std::error_code ec;fs::current_path(back,ec);fs::remove_all(p,ec);}} cleanup{base,start_dir};
 const auto root=base/"Project";
 const auto elsewhere=base/"Elsewhere";
 if(!fs::create_directories(root/"Images")||!fs::create_directories(elsewhere/"Images"))return 2;
 {std::ofstream f(root/"Images"/"sky.png");f<<"texture";}
 {std::ofstream f(root/"Images"/"hills.png");f<<"texture";}
 {std::ofstream f(base/"outside.png");f<<"texture";}
 // A decoy with the same relative name in the working folder.
 {std::ofstream f(elsewhere/"Images"/"sky.png");f<<"decoy";}

 mtb::sim_make::AssetCatalog catalog;
 if(!catalog.add({801,EngineId::Platformer,AssetKind::Background,"Sky","Images/sky.png","h1",AssetState::Imported})||
    !catalog.add({802,EngineId::Platformer,AssetKind::Stage,"Hills","Images/hills.png","h2",AssetState::Imported}))return 3;
 const std::vector<StageTextureBinding> textures{{801,901,256,128},{802,902,512,64}};

 // What the editor holds (absolute) and what the session keeps after a save.
 StageConfig editor;
 editor.layers[0]={(root/"Images"/"sky.png").wstring(),0,10,20,true};
 editor.layers[1]={(root/"Images"/"hills.png").wstring(),.5,30,40,true};
 StageConfig stored;
 if(!make_project_relative(editor,root,stored))return 4;
 if(fs::path(stored.layers[0].path).is_absolute()||fs::path(stored.layers[1].path).is_absolute())return 5;

 // Run from a different folder, as the app does.
 fs::current_path(elsewhere);
 StageEditorRuntimeBridge bridge;
 if(!bridge.load(stored,root,catalog,EngineId::Platformer,textures)||!bridge.ready())return 6;
 auto commands=bridge.render_commands({0,0},1);
 if(commands.size()!=2)return 7;
 bool sky=false,hills=false;
 for(const auto& c:commands){
  if(c.texture_id==901&&c.sprite.bounds.x==10&&c.sprite.bounds.width==256)sky=true;
  if(c.texture_id==902&&c.sprite.bounds.x==30&&c.sprite.bounds.width==512)hills=true;
 }
 if(!sky||!hills)return 8;
 // The bridge reports the paths it actually used, under the project folder.
 for(unsigned i=0;i<2;++i){
  const fs::path used(bridge.config().layers[i].path);
  if(!used.is_absolute()||fs::weakly_canonical(used)!=fs::weakly_canonical(editor.layers[i].path))return 9;
 }

 // Absolute paths (an editor config that was never saved) still load.
 StageEditorRuntimeBridge absolute;
 if(!absolute.load(editor,root,catalog,EngineId::Platformer,textures)||absolute.render_commands({0,0},1).size()!=2)return 10;

 // A relative path that climbs out of the project is refused, and the bridge
 // keeps the stage it had.
 StageConfig escape=stored;escape.layers[2]={L"../outside.png",.2,0,0,true};
 if(bridge.load(escape,root,catalog,EngineId::Platformer,textures)||!bridge.ready()||
    bridge.render_commands({0,0},1).size()!=2)return 11;
 // A relative path to an image that is not in the catalogue is refused too.
 {std::ofstream f(root/"Images"/"loose.png");f<<"texture";}
 StageConfig loose=stored;loose.layers[2]={L"Images/loose.png",.2,0,0,true};
 if(bridge.load(loose,root,catalog,EngineId::Platformer,textures)||bridge.render_commands({0,0},1).size()!=2)return 12;
 // A missing relative file is refused.
 StageConfig missing=stored;missing.layers[2]={L"Images/gone.png",.2,0,0,true};
 if(bridge.load(missing,root,catalog,EngineId::Platformer,textures))return 13;

 // A relative project folder (from the working folder) still works.
 fs::current_path(base);
 StageEditorRuntimeBridge from_relative_root;
 if(!from_relative_root.load(stored,fs::path("Project"),catalog,EngineId::Platformer,textures)||
    from_relative_root.render_commands({0,0},1).size()!=2)return 14;
 if(from_relative_root.load(stored,fs::path(),catalog,EngineId::Platformer,textures))return 15;

 // The round trip the app uses: read_project_stage gives the editor its
 // absolute paths back, and the bridge agrees with it.
 fs::current_path(elsewhere);
 StageConfig reopened;
 if(!resolve_project_paths(stored,root,reopened))return 16;
 StageEditorRuntimeBridge reopened_bridge;
 if(!reopened_bridge.load(reopened,root,catalog,EngineId::Platformer,textures)||
    reopened_bridge.render_commands({0,0},1).size()!=2)return 17;

 // A hidden relative layer is checked but not drawn.
 StageConfig hidden=stored;hidden.layers[1].visible=false;
 if(!bridge.load(hidden,root,catalog,EngineId::Platformer,textures)||bridge.render_commands({0,0},1).size()!=1)return 18;
 return 0;
}
