#include "provider.hpp"
#include "generation.hpp"
#include <cassert>
#include <vector>
using namespace mtb::geometry;
int main() {
 auto c=catalogue();
 assert(c.size()==13);
 for(auto provider:{Provider::StableDreamFusion,Provider::Unique3D,Provider::TripoSG,Provider::Magic123}) {
  Request r; r.enabled=true; r.id=provider;
  if(provider==Provider::StableDreamFusion)r.task=Task::TextToMesh;
  assert(choose(c,r)==Status::LicenseDenied);
  r.commercial=true; r.license_approved=true;
  assert(choose(c,r)==Status::LicenseDenied);
 }
 Request r; r.enabled=true;r.id=Provider::TripoSG;
 assert(choose(c,r)==Status::LicenseDenied);
 for(auto& cap:c)if(cap.id==Provider::TripoSG&&cap.task==Task::ImageToMesh){
  cap.license=License::ApprovedSpecific;
  cap.cpu=true;cap.installed=true;cap.ready=true;
 }
 assert(choose(c,r)==Status::LicenseDenied);
 r.license_approved=true;
 assert(choose(c,r)==Status::Ready);
 Job j{r,Studio::Character,"source-image"};
 auto out=dispatch(c,j,[](const Job&){return std::string("staged-glb");});
 assert(out.status==JobStatus::AwaitingPreview);
 assert(out.staged_asset_id=="staged-glb");
}
