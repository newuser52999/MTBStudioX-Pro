#include "../Source/Core/sim_make_asset_catalog.hpp"
int main(){
 using namespace mtb::sim_make;
 AssetCatalog catalog;
 AssetRecord character{1,EngineId::Fighting,AssetKind::Character,"Hero","Assets/Characters/hero.fbx","",AssetState::Pending};
 if(!catalog.add(character)||!catalog.find(1)||catalog.count(EngineId::Fighting)!=1)return 1;
 if(catalog.find_by_name(EngineId::Fighting,"Hero")!=catalog.find(1)||
    catalog.find_by_name(EngineId::Platformer,"Hero"))return 8;
 auto pending_characters=catalog.filter(EngineId::Fighting,AssetKind::Character,AssetState::Pending);
 if(pending_characters.size()!=1||pending_characters[0]->id!=1)return 9;
 if(catalog.add(character)||catalog.add({2,EngineId::Platformer,AssetKind::Stage,"Bad","../outside.stage","",AssetState::Pending})||
    catalog.add({6,EngineId::Platformer,AssetKind::Stage,"Bad dot","Assets/../outside.stage","",AssetState::Pending})||
    catalog.add({7,EngineId::Platformer,AssetKind::Stage,"Bad dot segment","Assets/./outside.stage","",AssetState::Pending})||
    catalog.add({8,EngineId::Platformer,AssetKind::Stage,"Bad win path","Assets/bad?.stage","",AssetState::Pending}))return 2;
 if(!catalog.add({3,EngineId::TransportTycoon,AssetKind::Vehicle,"Bus","Assets/Vehicles/bus.glb","",AssetState::Pending}))return 3;
 if(!catalog.set_import_result(1,AssetState::Imported,"sha256:abc")||
    catalog.find(1)->state!=AssetState::Imported||
    catalog.filter(EngineId::Fighting,AssetKind::Character,AssetState::Pending).size()!=0||
    catalog.filter(EngineId::Fighting,AssetKind::Character,AssetState::Imported).size()!=1)return 4;
 if(catalog.set_import_result(1,static_cast<AssetState>(99),""))return 5;
 if(!catalog.remove(3)||catalog.remove(3)||catalog.count(EngineId::TransportTycoon)!=0)return 6;
 if(catalog.add({4,EngineId::Platformer,AssetKind::Audio,"Bad","/root/file.wav","",AssetState::Pending})||
    catalog.add({5,EngineId::Platformer,AssetKind::Audio,"Bad","C:\\file.wav","",AssetState::Pending}))return 7;
 return 0;
}
