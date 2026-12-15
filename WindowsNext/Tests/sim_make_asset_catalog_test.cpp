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
 if(!catalog.add({9,EngineId::Fighting,AssetKind::Audio,"Pending strike","Assets/Audio/strike.wav","",AssetState::Pending})||
    !catalog.add({10,EngineId::Fighting,AssetKind::Audio,"Strike","Assets/Audio/strike.wav","sha256:audio",AssetState::Imported})||
    !catalog.add({11,EngineId::Platformer,AssetKind::Audio,"Jump","Assets/Audio/jump.wav","sha256:jump",AssetState::Imported}))return 10;
 AudioBindingCatalog audio_bindings;
 if(audio_bindings.bind({0,0,9,1.0f},catalog)||
    !audio_bindings.bind({0,0,10,0.8f},catalog)||
    audio_bindings.bind({0,6,11,1.0f},catalog)||
    audio_bindings.bind({0,0,11,1.0f},catalog)||
    audio_bindings.bind({0,0,10,5.0f},catalog))return 11;
 const auto* strike=audio_bindings.find(0,0);
 if(!strike||strike->asset_id!=10||strike->gain<0.799f||strike->gain>0.801f||
    !audio_bindings.remove(0,0)||audio_bindings.remove(0,0))return 12;
 if(!catalog.set_import_result(1,AssetState::Imported,"sha256:abc")||
    catalog.find(1)->state!=AssetState::Imported||
    catalog.find(1)->content_hash!="sha256:abc"||
    catalog.filter(EngineId::Fighting,AssetKind::Character,AssetState::Pending).size()!=0||
    catalog.filter(EngineId::Fighting,AssetKind::Character,AssetState::Imported).size()!=1)return 4;
 if(catalog.set_import_result(1,static_cast<AssetState>(99),""))return 5;
 // A failed re-import must not retain the digest from an earlier success.
 if(!catalog.set_import_result(1,AssetState::Failed,"")||
    catalog.find(1)->state!=AssetState::Failed||
    !catalog.find(1)->content_hash.empty())return 13;
 if(!catalog.set_import_result(1,AssetState::Imported,"sha256:recovered")||
    catalog.find(1)->content_hash!="sha256:recovered")return 14;
 // Persisted failed records may contain a legacy digest. Never expose it.
 if(!catalog.add({12,EngineId::Platformer,AssetKind::Stage,"Failed stage","Assets/Stages/failed.stage","sha256:legacy",AssetState::Failed})||
    catalog.find(12)->state!=AssetState::Failed||
    !catalog.find(12)->content_hash.empty())return 15;
 if(!catalog.remove(3)||catalog.remove(3)||catalog.count(EngineId::TransportTycoon)!=0)return 6;
 if(catalog.add({4,EngineId::Platformer,AssetKind::Audio,"Bad","/root/file.wav","",AssetState::Pending})||
    catalog.add({5,EngineId::Platformer,AssetKind::Audio,"Bad","C:\\file.wav","",AssetState::Pending}))return 7;
 return 0;
}
