#include "provider.hpp"
#include "generation.hpp"
#include <cassert>
#include <vector>
using namespace mtb::geometry;
int main() {
 auto c=catalogue();
 assert(c.size()==8);
 for(auto provider:{Provider::StableDreamFusion,Provider::Unique3D,Provider::TripoSG}) {
  Request r; r.enabled=true; r.id=provider;
  if(provider==Provider::StableDreamFusion)r.task=Task::TextToMesh;
  assert(choose(c,r)==Status::LicenseDenied);
  r.commercial=true; r.license_approved=true;
  assert(choose(c,r)==Status::LicenseDenied);
 }
 Request r; r.enabled=true;r.id=Provider::TripoSG;
 assert(choose(c,r)==Status::LicenseDenied);
 c.back().license=License::ApprovedSpecific;
 c.back().cpu=true;c.back().installed=true;c.back().ready=true;
 assert(choose(c,r)==Status::LicenseDenied);
 r.license_approved=true;
 assert(choose(c,r)==Status::Ready);
 Job j{r,Studio::Character,"source-image"};
 auto out=dispatch(c,j,[](const Job&){return std::string("staged-glb");});
 assert(out.status==JobStatus::AwaitingPreview);
 assert(out.staged_asset_id=="staged-glb");
}
