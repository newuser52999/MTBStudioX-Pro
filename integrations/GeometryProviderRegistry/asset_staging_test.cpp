#include "asset_staging.hpp"
#include <cassert>
using namespace mtb::geometry;
static std::vector<unsigned char> sample(){return {
 0x67,0x6c,0x54,0x46,2,0,0,0,24,0,0,0,4,0,0,0,
 0x4a,0x53,0x4f,0x4e,123,125,32,32};}
int main(){
 auto caps=catalogue();Job j{{},Studio::Stage,"source-image"};
 j.request.enabled=true;j.request.id=Provider::Img2ThreeJS;j.request.task=Task::ThreeJSReconstruct;
 // Cannot stage until installed and reviewed provider is actually ready.
 assert(stage_glb(caps,j,sample()).status==StageStatus::Rejected);
 auto& p=caps[3];p.installed=true;p.ready=true;p.cpu=true;
 auto invalid=sample();invalid[0]=0;
 assert(stage_glb(caps,j,std::move(invalid)).status==StageStatus::InvalidGLB);
 assert(stage_glb(caps,j,sample(),20).status==StageStatus::InvalidGLB);
 auto stage=stage_glb(caps,j,sample());assert(stage.status==StageStatus::AwaitingPreview);
 int committed=0;
 ImportSink sink=[&](const Job&,const std::vector<unsigned char>& b){++committed;assert(b.size()==24);return "asset-01";};
 assert(import_approved(caps,stage.pending,false,sink).status==StageStatus::ImportDeclined);
 assert(committed==0);
 assert(import_approved(caps,stage.pending,true,{}).status==StageStatus::SinkUnavailable);
 auto result=import_approved(caps,stage.pending,true,sink);
 assert(result.status==StageStatus::Imported&&result.asset_id=="asset-01"&&committed==1);
 caps[3].ready=false;
 assert(import_approved(caps,stage.pending,true,sink).status==StageStatus::Rejected);
 assert(committed==1);
}
