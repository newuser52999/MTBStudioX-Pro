// MTBSTUDIOX PRO | Hybrid Intelligence P0 Patch 04
// Real monotonic deadlines and callback-scoped resource metering.
// C++20, standard library only, zero CUDA. Stage callbacks must use the supplied
// ExecutionContext / PMR resource for allocations to be metered.
#pragma once
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <new>
namespace mtbx::hi::patch04 {
enum class BudgetStatus : std::uint8_t { Ok=0, Cancelled, DeadlineExceeded, WorkQuotaExceeded, TokenQuotaExceeded, MemoryQuotaExceeded };
struct ExecutionLimits {
 std::chrono::steady_clock::duration timeout{std::chrono::seconds(30)};
 std::uint64_t max_work_units{100000};
 std::uint64_t max_tokens{4096};
 std::size_t max_callback_bytes{64u*1024u*1024u};
};
class ExecutionContext final {
public:
 using Clock=std::chrono::steady_clock;
 explicit ExecutionContext(ExecutionLimits limits,std::pmr::memory_resource* upstream=std::pmr::get_default_resource()) noexcept
  : limits_(limits),deadline_(Clock::now()+limits.timeout),memory_(limits.max_callback_bytes,upstream) {}
 ExecutionContext(const ExecutionContext&)=delete;
 ExecutionContext& operator=(const ExecutionContext&)=delete;
 [[nodiscard]] BudgetStatus status() const noexcept {
  if(cancelled_.load(std::memory_order_acquire)) return BudgetStatus::Cancelled;
  if(Clock::now()>=deadline_) return BudgetStatus::DeadlineExceeded;
  return quota_status_.load(std::memory_order_acquire);
 }
 void cancel() noexcept {cancelled_.store(true,std::memory_order_release);}
 [[nodiscard]] bool consume_work(std::uint64_t units=1) noexcept {return consume(work_,units,limits_.max_work_units,BudgetStatus::WorkQuotaExceeded);}
 [[nodiscard]] bool consume_tokens(std::uint64_t tokens) noexcept {return consume(tokens_,tokens,limits_.max_tokens,BudgetStatus::TokenQuotaExceeded);}
 [[nodiscard]] std::pmr::memory_resource* memory_resource() noexcept {return &memory_;}
 [[nodiscard]] std::uint64_t work_used() const noexcept {return work_.load(std::memory_order_relaxed);}
 [[nodiscard]] std::uint64_t tokens_used() const noexcept {return tokens_.load(std::memory_order_relaxed);}
 [[nodiscard]] std::size_t peak_callback_bytes() const noexcept {return memory_.peak();}
 [[nodiscard]] std::size_t current_callback_bytes() const noexcept {return memory_.current();}
 [[nodiscard]] bool checkpoint() const noexcept {return status()==BudgetStatus::Ok;}
private:
 bool consume(std::atomic<std::uint64_t>& counter,std::uint64_t amount,std::uint64_t limit,BudgetStatus failure) noexcept {
  if(status()!=BudgetStatus::Ok) return false;
  auto old=counter.load(std::memory_order_relaxed);
  for(;;){if(amount>limit||old>limit-amount){quota_status_.store(failure,std::memory_order_release);return false;}
   if(counter.compare_exchange_weak(old,old+amount,std::memory_order_acq_rel,std::memory_order_relaxed))return true;}
 }
 class MeteredResource final:public std::pmr::memory_resource {
 public:
  MeteredResource(std::size_t limit,std::pmr::memory_resource* upstream) noexcept:limit_(limit),upstream_(upstream){}
  [[nodiscard]] std::size_t peak() const noexcept{return peak_.load(std::memory_order_relaxed);}
  [[nodiscard]] std::size_t current() const noexcept{return current_.load(std::memory_order_relaxed);}
 private:
  void* do_allocate(std::size_t bytes,std::size_t alignment) override {
   auto old=current_.load(std::memory_order_relaxed);
   for(;;){if(bytes>limit_||old>limit_-bytes)throw std::bad_alloc();if(current_.compare_exchange_weak(old,old+bytes,std::memory_order_acq_rel,std::memory_order_relaxed))break;}
   const auto now=old+bytes;auto peak=peak_.load(std::memory_order_relaxed);
   while(now>peak&&!peak_.compare_exchange_weak(peak,now,std::memory_order_relaxed)){}
   try{return upstream_->allocate(bytes,alignment);}catch(...){current_.fetch_sub(bytes,std::memory_order_acq_rel);throw;}
  }
  void do_deallocate(void* p,std::size_t bytes,std::size_t alignment) override {upstream_->deallocate(p,bytes,alignment);current_.fetch_sub(bytes,std::memory_order_acq_rel);}
  bool do_is_equal(const std::pmr::memory_resource& other) const noexcept override{return this==&other;}
  const std::size_t limit_;std::pmr::memory_resource* upstream_;std::atomic<std::size_t> current_{0},peak_{0};
 };
 const ExecutionLimits limits_;const Clock::time_point deadline_;std::atomic<bool> cancelled_{false};
 std::atomic<std::uint64_t> work_{0},tokens_{0};std::atomic<BudgetStatus> quota_status_{BudgetStatus::Ok};MeteredResource memory_;
};
// Callbacks must cooperate by checking checkpoint()/consume_* and use memory_resource()
// for metered allocations. C++ cannot safely pre-empt an arbitrary in-process callback.
template<class Fn> [[nodiscard]] BudgetStatus invoke_stage(ExecutionContext& context,Fn&& fn) noexcept {
 if(!context.checkpoint())return context.status();
 try{fn(context);}catch(const std::bad_alloc&){return BudgetStatus::MemoryQuotaExceeded;}
 catch(...){const auto s=context.status();return s==BudgetStatus::Ok?BudgetStatus::WorkQuotaExceeded:s;}
 return context.status();
}
} // namespace mtbx::hi::patch04
