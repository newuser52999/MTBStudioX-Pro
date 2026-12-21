#pragma once
// MTBStudioX Pro: independent geometry provider policy; no third-party runtime code.
#include <string>
#include <vector>
namespace mtb::geometry {
enum class Provider { ForMesh3D, Hunyuan3D2, Img2ThreeJS, StableDreamFusion, Unique3D, TripoSG, Magic123, Trellis2, Hunyuan3D21 };
enum class Task { ImageToMesh, MeshTexture, ThreeJSReconstruct, TextToMesh };
enum class License { Permissive, Restricted, Unknown, ApprovedSpecific };
enum class Status { Disabled, LicenseDenied, NotInstalled, Unsupported, Ready };
struct Adapter {
 Provider id; Task task; License license=License::Unknown;
 bool installed=false, ready=false, cpu=false, gpu=false;
};
struct Request {
 Provider id=Provider::ForMesh3D;Task task=Task::ImageToMesh;
 bool enabled=false, commercial=false, license_approved=false;
 bool use_gpu=false;
};
inline Status choose(const std::vector<Adapter>& adapters,const Request& req) noexcept {
 if(!req.enabled)return Status::Disabled;
 for(const auto& a:adapters) {
  if(a.id!=req.id||a.task!=req.task)continue;
  if(a.license==License::Unknown)return Status::LicenseDenied;
  if(a.license==License::Restricted&&(req.commercial||!req.license_approved))return Status::LicenseDenied;
  if(a.license==License::ApprovedSpecific&&!req.license_approved)return Status::LicenseDenied;
  if((req.use_gpu&&!a.gpu)||(!req.use_gpu&&!a.cpu))return Status::Unsupported;
  if(!a.installed||!a.ready)return Status::NotInstalled;
  return Status::Ready;
 }
 return Status::Unsupported;
}
inline std::vector<Adapter> catalogue() {
 return {{Provider::ForMesh3D,Task::ImageToMesh,License::Unknown,false,false,false,false},
         {Provider::Hunyuan3D2,Task::ImageToMesh,License::Restricted,false,false,false,false},
         {Provider::Hunyuan3D2,Task::MeshTexture,License::Restricted,false,false,false,false},
         {Provider::Img2ThreeJS,Task::ThreeJSReconstruct,License::Permissive,false,false,false,false},
         // Apache-2.0 code; separately licensed diffusion checkpoints and runtime.
         {Provider::StableDreamFusion,Task::TextToMesh,License::Unknown,false,false,false,false},
         {Provider::StableDreamFusion,Task::ImageToMesh,License::Unknown,false,false,false,false},
         // MIT repo; checkpoint and transitive dependency rights remain unverified.
         {Provider::Unique3D,Task::ImageToMesh,License::Unknown,false,false,false,false},
         // MIT repo NOTICE lists BRIA and Tencent community-licensed dependencies.
         {Provider::TripoSG,Task::ImageToMesh,License::Restricted,false,false,false,false},
         // Apache-2.0 repository; diffusion and Zero123 weights have separate usage terms.
         {Provider::Magic123,Task::ImageToMesh,License::Unknown,false,false,false,false},
         // MIT upstream; complete runtime/checkpoint/dependency approval and AMD execution unverified.
         {Provider::Trellis2,Task::ImageToMesh,License::Unknown,false,false,false,false},
         {Provider::Trellis2,Task::MeshTexture,License::Unknown,false,false,false,false},
         // Separate 2.1 version: territory and distribution constraints cannot be enforced here.
         // Unknown means not cleared for this product, even with a generic approval flag.
         {Provider::Hunyuan3D21,Task::ImageToMesh,License::Unknown,false,false,false,false},
         {Provider::Hunyuan3D21,Task::MeshTexture,License::Unknown,false,false,false,false}};
}
}
