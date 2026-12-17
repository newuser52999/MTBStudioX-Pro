#pragma once
#include "kokoro_worker_process.hpp"
#include <future>
#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
namespace mtb::audio::kokoro {
enum class AsyncSynthesisState : unsigned char { Idle, Running, Succeeded, Failed };
class KokoroAsyncSynthesisJob final {
public:
 KokoroAsyncSynthesisJob()=default;
 KokoroAsyncSynthesisJob(const KokoroAsyncSynthesisJob&)=delete;
 KokoroAsyncSynthesisJob& operator=(const KokoroAsyncSynthesisJob&)=delete;
 ~KokoroAsyncSynthesisJob(){ cancel_and_join(); }
 [[nodiscard]] bool start(std::shared_ptr<const KokoroWorkerProcess> worker,
                          KokoroSynthesisRequest request) {
  std::lock_guard<std::mutex> lock(mutex_);
  if(state_==AsyncSynthesisState::Running || !worker || !worker->configured() ||
     KokoroProviderContract::validate(request)!=KokoroRequestError::None) return false;
  if(future_.valid()) {
   if(future_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return false;
   try { result_=future_.get(); } catch(...) { result_.error=WorkerProcessError::WorkerFailed; }
  }
  result_={}; state_=AsyncSynthesisState::Running;
  try {
   future_=std::async(std::launch::async,[worker=std::move(worker),request=std::move(request)]() mutable {
    return worker->synthesize(request);
   });
  } catch(...) { state_=AsyncSynthesisState::Failed;result_.error=WorkerProcessError::WorkerFailed;return false; }
  return true;
 }
 [[nodiscard]] AsyncSynthesisState poll() {
  std::lock_guard<std::mutex> lock(mutex_);
  if(state_==AsyncSynthesisState::Running && future_.valid() &&
     future_.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
   try { result_=future_.get(); }
   catch(...) { result_={};result_.error=WorkerProcessError::WorkerFailed; }
   state_=result_?AsyncSynthesisState::Succeeded:AsyncSynthesisState::Failed;
  }
  return state_;
 }
 [[nodiscard]] WorkerProcessResult take_result() {
  std::lock_guard<std::mutex> lock(mutex_);
  if(state_==AsyncSynthesisState::Running) return {};
  WorkerProcessResult out=std::move(result_);
  result_={};state_=AsyncSynthesisState::Idle;return out;
 }
 void cancel_and_join() noexcept {
  std::lock_guard<std::mutex> lock(mutex_);
  if(future_.valid()) { try { (void)future_.get(); } catch(...) {} }
  state_=AsyncSynthesisState::Idle;result_={};
 }
private:
 std::mutex mutex_;
 std::future<WorkerProcessResult> future_;
 WorkerProcessResult result_;
 AsyncSynthesisState state_=AsyncSynthesisState::Idle;
};
} // namespace mtb::audio::kokoro
