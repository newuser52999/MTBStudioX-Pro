// C++20 reference; no provider execution or production wiring.
#pragma once
#include "compact_admission.hpp"
#include <array>
namespace mtb::knowledge {
class Escalation {
 std::array<std::uint32_t,256> attempted_{};
 std::size_t count_=0;
 bool terminal_=false;
public:
 enum class Outcome { Validated, RetryableFailure, Cancelled, Unsafe };
 void report(Outcome o) noexcept { if(o!=Outcome::RetryableFailure) terminal_=true; }
 std::optional<Candidate> next(std::span<const Candidate> candidates,const Request& r){
  if(terminal_ || count_>=8 || candidates.size()>256) return {};
  std::array<Candidate,256> eligible{};
  std::size_t n=0;
  for(const auto& c:candidates){
   bool seen=false;
   for(std::size_t i=0;i<count_;++i) if(attempted_[i]==c.id) seen=true;
   if(!seen) eligible[n++]=c;
  }
  auto selected=admit(std::span<const Candidate>(eligible.data(),n),r);
  if(selected) attempted_[count_++]=selected->id;
  return selected;
 }
};
}
