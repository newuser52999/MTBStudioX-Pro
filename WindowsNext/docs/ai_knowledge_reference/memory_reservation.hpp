// C++20 reference only; production must use existing shared UMA ledger.
#pragma once
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
namespace mtb::knowledge {
class MemoryReservation {
 struct State { std::mutex mutex; std::uint64_t capacity=0, used=0; };
 std::shared_ptr<State> state_;
public:
 class Lease {
  friend class MemoryReservation;
  std::shared_ptr<State> state_;
  std::uint64_t bytes_;
  Lease(std::shared_ptr<State> s,std::uint64_t b):state_(std::move(s)),bytes_(b){}
 public:
  Lease(const Lease&)=delete;
  Lease& operator=(const Lease&)=delete;
  Lease(Lease&& other) noexcept:state_(std::move(other.state_)),bytes_(other.bytes_){}
  Lease& operator=(Lease&&)=delete;
  ~Lease(){if(state_){std::lock_guard lock(state_->mutex);state_->used-=bytes_;}}
 };
 explicit MemoryReservation(std::uint64_t capacity):state_(std::make_shared<State>()){state_->capacity=capacity;}
 std::optional<Lease> acquire(std::uint64_t bytes){
  std::lock_guard lock(state_->mutex);
  if(!bytes || bytes>state_->capacity-state_->used) return {};
  state_->used+=bytes;
  return Lease(state_,bytes);
 }
 std::uint64_t used() const {std::lock_guard lock(state_->mutex);return state_->used;}
};
}
