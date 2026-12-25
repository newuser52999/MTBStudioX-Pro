#include "mtbx/production/stage_asset_store.hpp"
#include "stage_fields.hpp"
#include "Core/path_within.hpp"
#include "AppShell/atomic_file.hpp"
#include "integrations/GeometryProviderRegistry/glb.hpp"
#include <algorithm>
#include <array>
#include <fstream>
#include <optional>
#ifdef _WIN32
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#include <memory>
#include <mutex>
#endif

namespace mtbx::production {
namespace {
namespace fs=std::filesystem;
namespace sim=mtb::sim_make;
using Bytes=std::vector<unsigned char>;
std::optional<studio::GameProfile> profile(sim::EngineId engine) {
 switch(engine) {
 case sim::EngineId::Fighting: return studio::GameProfile::BeatEmUpFighting;
 case sim::EngineId::Platformer: return studio::GameProfile::PlatformerMetroidvania;
 case sim::EngineId::SurvivalHorror: return studio::GameProfile::SurvivalHorror;
 case sim::EngineId::TransportTycoon: return studio::GameProfile::SimMake;
 }
 return std::nullopt;
}
bool valid_label(const std::string& value) {
 return value.size()<=128U&&detail::stage_reference(value);
}
// Stage filenames are ASCII. Reserve their Windows spelling even when
// editing a portable project on a case-sensitive filesystem. Never use
// the alternate spelling to open a file.
bool same_stage_path(const std::string& stored,const std::string& expected) noexcept {
 if(stored.size()!=expected.size()) return false;
 const auto fold=[](char c) {
  if(c=='\\') return '/';
  return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;
 };
 for(std::size_t i=0;i<stored.size();++i)
  if(fold(stored[i])!=fold(expected[i])) return false;
 return true;
}
// A project asset path never comes from an arbitrary catalog string. Check
// each existing component before creating children or reading a target.
std::optional<fs::path> location(const fs::path& root,std::uint64_t id,bool create) {
 std::error_code ec;
 if(!root.is_absolute()||!fs::is_directory(root,ec)||ec) return {};
 const auto base=fs::canonical(root,ec);
 if(ec) return {};
 auto dir=base;
 for(const char* name:{"Assets","Stages"}) {
  dir/=name;
  if(create) {
   fs::create_directory(dir,ec);
   if(ec) return {};
  }
  if(fs::symlink_status(dir,ec).type()!=fs::file_type::directory||ec) return {};
  const auto actual=fs::canonical(dir,ec);
  if(ec||!mtb::path_is_within(actual,base)||actual!=dir) return {};
 }
 return dir/fs::path(stage_glb_path(id)).filename();
}
bool place_new(const fs::path& temp,const fs::path& target) {
#ifdef _WIN32
 return MoveFileW(temp.c_str(),target.c_str())!=0;
#else
 // Plain POSIX rename would replace a file created after the existence check.
 std::error_code ec;
 fs::create_hard_link(temp,target,ec);
 if(ec) return false;
 fs::remove(temp,ec);
 return true;
#endif
}
}

std::string stage_glb_path(std::uint64_t id) {
 return "Assets/Stages/stage_"+std::to_string(id)+".glb";
}
std::string stage_glb_hash(const StagedGlb& glb) {
 if(!glb.status||!glb.bytes||!mtb::geometry::glb_container_valid(*glb.bytes)) return {};
 const auto& bytes=*glb.bytes;
 std::array<unsigned char,32> digest{};
#ifdef _WIN32
 BCRYPT_ALG_HANDLE handle=nullptr;
 if(BCryptOpenAlgorithmProvider(&handle,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return {};
 // BCryptHash's input buffer is read-only despite the legacy PUCHAR signature.
 const auto status=BCryptHash(handle,nullptr,0,const_cast<PUCHAR>(bytes.data()),
  static_cast<ULONG>(bytes.size()),digest.data(),static_cast<ULONG>(digest.size()));
 BCryptCloseAlgorithmProvider(handle,0);
 if(status<0) return {};
#else
 // Concurrent cold starts triggered a ThreadSanitizer report inside
 // libcrypto's provider lookup. Serialize only the initialization step
 // for this adapter. Each worker then hashes its buffer independently.
 using Context=std::unique_ptr<EVP_MD_CTX,decltype(&EVP_MD_CTX_free)>;
 Context context(EVP_MD_CTX_new(),EVP_MD_CTX_free);
 if(!context) return {};
 {
  static std::mutex initialization;
  std::lock_guard guard(initialization);
  if(EVP_DigestInit_ex(context.get(),EVP_sha256(),nullptr)!=1) return {};
 }
 unsigned int count=0;
 if(EVP_DigestUpdate(context.get(),bytes.data(),bytes.size())!=1||
    EVP_DigestFinal_ex(context.get(),digest.data(),&count)!=1||count!=digest.size()) return {};
#endif
 constexpr char hex[]="0123456789abcdef";
 std::string hash="sha256:";
 for(auto byte:digest) {
  hash+=hex[byte>>4U];
  hash+=hex[byte&15U];
 }
 return hash;
}

studio::Result publish_editable_stage(const EditableStage& stage,
 const creative::ArtifactProvenance& provenance,const std::string& reviewed_digest,std::uint64_t asset_id,
 const std::vector<studio::Studio>& studios,const std::vector<studio::GameProfile>& profiles,
 studio::SharedAssetRegistry& registry) {
 if(!asset_id||!valid_label(stage.settings.stage_id)||provenance.artifact_id!=stage.settings.stage_id||
    !creative::validate_artifact(provenance,true)||!detail::stage_digest(reviewed_digest))
  return {studio::Error::InvalidArtifact,"invalid stage approval or catalog identity"};
 if(!validate_editable_stage(stage)||stage_glb_hash(stage.glb)!=reviewed_digest)
  return {studio::Error::InvalidArtifact,"editable stage differs from reviewed export"};
 return publish_stage(*stage.bundle,provenance,reviewed_digest,stage_glb_path(asset_id),
                      studios,profiles,registry);
}

namespace {
StoreError approved_record(const studio::SharedAssetRegistry& registry,const std::string& stage_id,
 std::uint64_t id,sim::EngineId engine,const sim::AssetCatalog& catalog,sim::AssetRecord& record) {
 const auto target_profile=profile(engine);
 if(!id||!target_profile||!valid_label(stage_id)) return StoreError::InvalidRecord;
 if(catalog.find(id)||catalog.find_by_name(engine,stage_id)) return StoreError::AlreadyExists;
 const auto* published=registry.find(stage_id);
 const auto relative=stage_glb_path(id);
 if(!published||published->kind!=studio::AssetKind::Stage||published->storage_uri!=relative||
    !detail::stage_digest(published->content_hash)||
    !detail::stage_reference(published->provenance.evidence_ref)||
    !detail::stage_reference(published->provenance.license_id)||
    !detail::stage_reference(published->provenance.generator_version)||
    !registry.assign({stage_id,studio::Studio::Game,*target_profile},published->estimated_memory_bytes))
  return StoreError::NotApproved;
 for(const auto& item:catalog.records())
  if(same_stage_path(item.relative_source,relative)) return StoreError::AlreadyExists;
 record={id,engine,sim::AssetKind::Stage,stage_id,relative,published->content_hash,sim::AssetState::Imported};
 return StoreError::None;
}
}

StoreError reattach_stage_glb(const fs::path& root,const studio::SharedAssetRegistry& registry,
 const std::string& stage_id,std::uint64_t id,sim::EngineId engine,sim::AssetCatalog& catalog,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,std::uint64_t max_output_bytes) {
 sim::AssetRecord record;
 const auto approval=approved_record(registry,stage_id,id,engine,catalog,record);
 if(approval!=StoreError::None) return approval;
 const auto file=reopen_stage_glb(root,record,std::move(manager),max_output_bytes);
 if(!file.status) {
  if(file.status.error==Error::SharedMemoryDenied) return StoreError::SharedMemoryDenied;
  if(file.status.error==Error::MemoryBudgetExceeded) return StoreError::MemoryBudgetExceeded;
  return StoreError::InvalidStoredAsset;
 }
 return catalog.add(record)?StoreError::None:StoreError::CatalogRejected;
}

StoreError store_stage_glb(const fs::path& root,const StagedGlb& glb,
 const studio::SharedAssetRegistry& registry,const std::string& stage_id,
 std::uint64_t id,sim::EngineId engine,sim::AssetCatalog& catalog) {
 if(!glb.status||!glb.bytes) return StoreError::InvalidRecord;
 sim::AssetRecord record;
 const auto approval=approved_record(registry,stage_id,id,engine,catalog,record);
 if(approval!=StoreError::None) return approval;
 if(record.content_hash!=stage_glb_hash(glb)) return StoreError::NotApproved;
 const auto path=location(root,id,true);
 if(!path) return StoreError::InvalidRoot;
 std::error_code ec;
 const auto type=fs::symlink_status(*path,ec).type();
 if(type!=fs::file_type::not_found) return StoreError::AlreadyExists;
 const auto writer=[&](const fs::path& temp) {
  std::ofstream out(temp,std::ios::binary);
  out.write(reinterpret_cast<const char*>(glb.bytes->data()),static_cast<std::streamsize>(glb.bytes->size()));
  out.close();
  return out.good();
 };
 if(!mtb::app::save_atomically(*path,writer,place_new)) return StoreError::WriteFailed;
 try {
  if(catalog.add(record)) return StoreError::None;
 } catch(...) {
  fs::remove(*path,ec);
  throw;
 }
 fs::remove(*path,ec);
 return StoreError::CatalogRejected;
}

StagedGlb reopen_stage_glb(const fs::path& root,const sim::AssetRecord& record,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,std::uint64_t max_output_bytes) {
 if(!record.id||!profile(record.engine)||record.kind!=sim::AssetKind::Stage||
    record.state!=sim::AssetState::Imported||!valid_label(record.logical_name)||
    record.relative_source!=stage_glb_path(record.id)||!detail::stage_digest(record.content_hash))
  return {{Error::InvalidBundle,"invalid V9 stage record"},{}};
 const auto path=location(root,record.id,false);
 std::error_code ec;
 if(!path||fs::symlink_status(*path,ec).type()!=fs::file_type::regular||ec)
  return {{Error::InvalidBundle,"stage asset missing or unsafe"},{}};
 const auto size=fs::file_size(*path,ec);
 if(ec||size<24U||size>128U*1024U*1024U)
  return {{Error::InvalidBundle,"invalid stage asset size"},{}};
 if(size>max_output_bytes)
  return {{Error::MemoryBudgetExceeded,"stage asset exceeds output budget"},{}};
 auto owner=detail::StageStorage<Bytes>::reserve(std::move(manager),"V9E-reopen",size);
 if(!owner) return {{Error::SharedMemoryDenied,"shared UMA reservation denied"},{}};
 auto& bytes=owner->data;
 bytes.resize(static_cast<std::size_t>(size));
 if(bytes.capacity()>size) return {{Error::MemoryBudgetExceeded,"stage capacity exceeds reservation"},{}};
 std::ifstream in(*path,std::ios::binary);
 if(!in.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size))||
    in.peek()!=std::char_traits<char>::eof()||in.bad())
  return {{Error::InvalidBundle,"stage file changed or read failed"},{}};
 StagedGlb loaded{{},std::shared_ptr<const Bytes>(owner,&bytes)};
 if(stage_glb_hash(loaded)!=record.content_hash)
  return {{Error::InvalidBundle,"stage GLB or content hash mismatch"},{}};
 return loaded;
}

StageDrawResult reopen_stage_draw(const fs::path& root,const sim::AssetRecord& record,
 const creative::Budget& budget,std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,
 std::uint64_t max_output_bytes,StagePreviewMode mode) {
 const auto limit=std::min(max_output_bytes,budget.max_memory_bytes);
 auto stored=reopen_stage_glb(root,record,manager,limit);
 if(!stored.status) return {std::move(stored.status),{}};
 return prepare_saved_stage_draw(stored,budget,std::move(manager),mode);
}
} // namespace mtbx::production
