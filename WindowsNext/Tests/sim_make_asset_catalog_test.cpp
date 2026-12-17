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
 if(!catalog.add({12,EngineId::Platformer,AssetKind::Video,"Source video","Media/source.mp4","sha256:video",AssetState::Imported})||
    catalog.find(12)->kind!=AssetKind::Video)return 13;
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
 if(!catalog.add({13,EngineId::Platformer,AssetKind::Stage,"Failed stage","Assets/Stages/failed.stage","sha256:legacy",AssetState::Failed})||
    catalog.find(13)->state!=AssetState::Failed||
    !catalog.find(13)->content_hash.empty())return 17;
 if(!catalog.remove(3)||catalog.remove(3)||catalog.count(EngineId::TransportTycoon)!=0)return 6;
 if(catalog.add({4,EngineId::Platformer,AssetKind::Audio,"Bad","/root/file.wav","",AssetState::Pending})||
    catalog.add({5,EngineId::Platformer,AssetKind::Audio,"Bad","C:\\file.wav","",AssetState::Pending}))return 7;
 // Studio Recreate imports must obey the same portable path rules as the catalog.
 const char* invalid_paths[]={"Assets/folder./hero.fbx","Assets/folder /hero.fbx","Assets/hero.fbx.",
                              "Assets/hero.fbx ","Assets/NUL.txt","Assets/COM1/hero.fbx"};
 for(const auto* path:invalid_paths) {
  if(catalog.add({100,EngineId::Fighting,AssetKind::Character,"Unsafe",path,"",AssetState::Pending}))return 13;
  if(catalog.rename(1,"Unsafe",path))return 14;
  if(catalog.find(1)->relative_source!="Assets/Characters/hero.fbx")return 15;
 }
 if(!catalog.add({101,EngineId::Fighting,AssetKind::Character,"Unicode","Assets/\xE6\xA8\xA1\xE5\x9E\x8B.fbx","",AssetState::Pending}))return 16;
 // Atomic batch import validates all records before publishing any.
 const auto count_before=catalog.records().size();
 const auto* existing=catalog.find(1);
 AssetRecord first{102,EngineId::Fighting,AssetKind::Character,"Batch A","Assets/a.fbx","h",AssetState::Imported};
 AssetRecord second{103,EngineId::Platformer,AssetKind::Character,"Batch B","Assets/b.fbx","h",AssetState::Imported};
 AssetRecord invalid=second;invalid.relative_source="../escape.fbx";
 if(catalog.add_batch({first,invalid})||catalog.records().size()!=count_before||
    catalog.find(102)||catalog.find(1)!=existing)return 17;
 if(catalog.add_batch({first,first})||catalog.find(102)||catalog.find(1)!=existing)return 18;
 if(catalog.add_batch({first,character})||catalog.find(102)||catalog.find(1)!=existing)return 19;
 if(!catalog.add_batch({})||catalog.find(1)!=existing)return 20;
 if(!catalog.add_batch({first,second})||catalog.records().size()!=count_before+2||
    !catalog.find(102)||!catalog.find(103)||catalog.records().back().id!=103)return 21;
 // Capacity limit: a large valid batch fills the existing catalog without
 // quadratic repeated lookups. Over-limit batch must not change it.
 AssetCatalog full;
 std::vector<AssetRecord> many(100000,first);
 for(std::size_t i=0;i<many.size();++i)many[i].id=static_cast<std::uint64_t>(i)+1;
 if(!full.add_batch(many)||full.records().size()!=many.size())return 22;
 first.id=100001;
 if(full.add_batch({first})||full.find(first.id)||full.records().size()!=many.size())return 23;
 // A partially overlapping input must not alter the source container.
 if(full.add_batch(full.records())||full.records().size()!=many.size())return 24;
 return 0;
}
