#include "mtbx/hi/development_coordinator_service.hpp"
#include <filesystem>
#include <system_error>
#include <utility>
namespace mtbx::hi::service {
namespace {
ServiceResult result(ServiceStatus s,const char* m){return {s,m};}
}
ServiceResult import_review_and_persist(const experiment::Record& source,
 const bridge::Metadata& metadata,const std::string& path,coordinator::Run& output){
 if(path.empty()||path.size()>4096u)return result(ServiceStatus::InvalidPath,"destination path must be non-empty and bounded");
 std::error_code ec;
 const auto target=std::filesystem::u8path(path);
 const bool exists=std::filesystem::exists(target,ec);
 if(ec)return result(ServiceStatus::InvalidPath,"cannot inspect destination path");
 if(exists)return result(ServiceStatus::DestinationExists,"refusing to overwrite an existing coordinator record");
 coordinator::Run candidate{};
 const auto imported=bridge::import_completed_experiment(source,metadata,candidate);
 if(imported.status!=bridge::BridgeStatus::Ok)
  return result(ServiceStatus::BridgeRejected,imported.message.c_str());
 const auto review=coordinator::request_integration(candidate);
 if(review.status!=coordinator::Status::Ok)
  return result(ServiceStatus::ApprovalTransitionRejected,review.message.c_str());
 const auto saved=coordinator::save_run_atomic(path,candidate);
 if(saved.status!=coordinator::StoreStatus::Ok)
  return result(ServiceStatus::PersistenceFailed,saved.message.c_str());
 coordinator::Run verified{};
 const auto loaded=coordinator::load_run(path,verified);
 if(loaded.status!=coordinator::StoreStatus::Ok)
  return result(ServiceStatus::PersistenceFailed,"saved coordinator record could not be reloaded and validated");
 if(verified.run_id!=candidate.run_id||verified.stage!=coordinator::Stage::AwaitingIntegrationApproval||
    !verified.evidence.correctness_passed||!verified.evidence.benchmark_comparable||
    !verified.evidence.licence_approved)
  return result(ServiceStatus::PersistenceFailed,"reloaded coordinator record failed post-write invariants");
 output=std::move(verified);
 return result(ServiceStatus::Ok,"experiment imported, queued for human integration review and persisted; no production change made");
}
const char* service_status_name(ServiceStatus s) noexcept {
 switch(s){case ServiceStatus::Ok:return "Ok";case ServiceStatus::DestinationExists:return "DestinationExists";
 case ServiceStatus::InvalidPath:return "InvalidPath";case ServiceStatus::BridgeRejected:return "BridgeRejected";
 case ServiceStatus::ApprovalTransitionRejected:return "ApprovalTransitionRejected";
 case ServiceStatus::PersistenceFailed:return "PersistenceFailed";}return "InvalidPath";
}
}
