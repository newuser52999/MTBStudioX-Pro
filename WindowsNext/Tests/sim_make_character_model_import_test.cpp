#include "../Source/Core/sim_make_character_model_import.hpp"
static void u32(std::vector<unsigned char>& b,unsigned v){for(int i=0;i<4;++i)b.push_back((v>>(8*i))&255);}
static std::vector<unsigned char> minimal_glb(){
 std::vector<unsigned char>b{0x67,0x6c,0x54,0x46};u32(b,2);u32(b,24);u32(b,4);b.insert(b.end(),{0x4a,0x53,0x4f,0x4e});b.insert(b.end(),{'{','}',' ',' '});return b;
}
int main(){
 using namespace mtb::sim_make;
 CharacterModelImport importer;
 AssetCatalog catalog;
 auto bytes=minimal_glb();
 AssetRecord hero{901,EngineId::Fighting,AssetKind::Character,"Hero","Characters/hero.glb","sha256:hero",AssetState::Imported};
 if(!importer.validate_glb(bytes)||!importer.register_glb(bytes,hero,catalog)||catalog.count(EngineId::Fighting)!=1)return 1;
 if(importer.register_glb(bytes,hero,catalog))return 2;
 auto bad=bytes;bad[0]=0;
 if(importer.validate_glb(bad)||importer.register_glb(bad,{902,EngineId::Fighting,AssetKind::Character,"Bad","Characters/bad.glb","",AssetState::Imported},catalog))return 3;
 if(importer.register_glb(bytes,{903,EngineId::Fighting,AssetKind::Audio,"Audio","Audio/voice.glb","",AssetState::Imported},catalog))return 4;
 if(importer.register_glb(bytes,{904,EngineId::Fighting,AssetKind::Character,"Wrong extension","Characters/hero.obj","",AssetState::Imported},catalog))return 5;
 if(importer.register_glb(bytes,{905,EngineId::Fighting,AssetKind::Character,"Pending","Characters/pending.glb","",AssetState::Pending},catalog))return 6;
 CharacterModelImport small_limit(23);
 if(small_limit.validate_glb(bytes))return 7;
 if(!importer.register_glb(bytes,{906,EngineId::Platformer,AssetKind::Character,"Other engine","Characters/other.glb","",AssetState::Imported},catalog)||
    catalog.count(EngineId::Platformer)!=1)return 8;
 return 0;
}
