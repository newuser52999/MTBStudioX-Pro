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
 using namespace mtb::geometry;
 std::vector<Adapter> adapters{{Provider::ForMesh3D,Task::ImageToMesh,License::Permissive,true,true,true,false}};
 Request request;request.id=Provider::ForMesh3D;request.task=Task::ImageToMesh;request.enabled=true;request.commercial=true;
 Job job{request,Studio::Character,"input-image-1"};
 auto staged=importer.stage_generated_glb(adapters,job,bytes);
 if(staged.status!=StageStatus::AwaitingPreview||!staged.pending.validated)return 9;
 AssetRecord generated{907,EngineId::Fighting,AssetKind::Character,"Generated Hero","Characters/generated.glb","sha256:generated",AssetState::Imported};
 unsigned persist_calls=0;
 ImportSink persist=[&](const Job&,const std::vector<unsigned char>& data){++persist_calls;return data==bytes?std::string("907"):std::string();};
 auto declined=importer.import_generated_glb(adapters,staged.pending,false,generated,catalog,persist);
 if(declined.status!=StageStatus::ImportDeclined||persist_calls||catalog.find(907))return 10;
 auto imported=importer.import_generated_glb(adapters,staged.pending,true,generated,catalog,persist);
 if(imported.status!=StageStatus::Imported||imported.asset_id!="907"||persist_calls!=1||!catalog.find(907))return 11;
 auto duplicate=importer.import_generated_glb(adapters,staged.pending,true,generated,catalog,persist);
 if(duplicate.status!=StageStatus::Rejected||persist_calls!=1)return 12;
 AssetRecord invalid_record{908,EngineId::Fighting,AssetKind::Character,"","Characters/invalid.glb","hash",AssetState::Imported};
 auto invalid_import=importer.import_generated_glb(adapters,staged.pending,true,invalid_record,catalog,persist);
 if(invalid_import.status!=StageStatus::Rejected||persist_calls!=1||catalog.find(908))return 15;
 Job wrong_studio{request,Studio::Stage,"input-image-2"};
 if(importer.stage_generated_glb(adapters,wrong_studio,bytes).status!=StageStatus::Rejected)return 13;
 std::vector<Adapter> disabled;
 if(importer.stage_generated_glb(disabled,job,bytes).status!=StageStatus::Rejected)return 14;
 return 0;
}
