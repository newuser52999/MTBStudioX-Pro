#include "generation.hpp"
#include <cassert>
using namespace mtb::geometry;
int main(){auto c=catalogue(); Job j{{},Studio::Character,"input"}; int calls=0; Worker w=[&](const Job&){++calls;return "staged";}; assert(dispatch(c,j,w).status==JobStatus::Rejected); assert(calls==0); j.request.enabled=true;c[0].license=License::Permissive;c[0].cpu=true;c[0].installed=true;c[0].ready=true;assert(dispatch(c,j,{}).status==JobStatus::WorkerUnavailable);for(auto s:{Studio::Character,Studio::Stage,Studio::CloneFusion}){j.studio=s;assert(dispatch(c,j,w).status==JobStatus::AwaitingPreview);}assert(calls==3);assert(dispatch(c,j,[](const Job&)->std::string{throw 1;}).status==JobStatus::Failed);j.input_asset_id.clear();assert(dispatch(c,j,w).status==JobStatus::Rejected);}
