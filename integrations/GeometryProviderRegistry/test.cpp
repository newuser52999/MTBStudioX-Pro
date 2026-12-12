#include "provider.hpp"
#include <cassert>
using namespace mtb::geometry;
int main(){
 auto c=catalogue();Request q;assert(choose(c,q)==Status::Disabled);
 q.enabled=true;assert(choose(c,q)==Status::LicenseDenied);
 q.id=Provider::Hunyuan3D2;q.commercial=true;q.license_approved=true;assert(choose(c,q)==Status::LicenseDenied);
 q.commercial=false;q.license_approved=false;assert(choose(c,q)==Status::LicenseDenied);
 q.license_approved=true;assert(choose(c,q)==Status::Unsupported);
 c[1].cpu=true;assert(choose(c,q)==Status::NotInstalled);
 c[1].installed=true;c[1].ready=true;assert(choose(c,q)==Status::Ready);
 q.id=Provider::Img2ThreeJS;q.task=Task::ThreeJSReconstruct;
 assert(choose(c,q)==Status::Unsupported);
 c[3].cpu=true;assert(choose(c,q)==Status::NotInstalled);
 c[3].installed=true;c[3].ready=true;assert(choose(c,q)==Status::Ready);
 q.use_gpu=true;assert(choose(c,q)==Status::Unsupported);
}
