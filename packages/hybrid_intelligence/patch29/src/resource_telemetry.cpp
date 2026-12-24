#include "mtbx/hi/resource_telemetry.hpp"
#include <cmath>
namespace mtbx::hi::telemetry {
namespace {
bool percent_ok(const std::optional<double>& v) noexcept { return !v||(std::isfinite(*v)&&*v>=0.0&&*v<=100.0); }
bool nonnegative_ok(const std::optional<double>& v) noexcept { return !v||(std::isfinite(*v)&&*v>=0.0); }
bool near_limit(std::uint64_t v,std::uint64_t limit,double f) noexcept {
 return limit>0u&&static_cast<long double>(v)>=static_cast<long double>(limit)*static_cast<long double>(f);
}
bool near_limit(double v,double limit,double f) noexcept { return limit>0.0&&v>=limit*f; }
}
bool valid(const ResourceSample& s) noexcept {
 return percent_ok(s.cpu_utilization_pct)&&percent_ok(s.gpu_utilization_pct)&&
        nonnegative_ok(s.temperature_c)&&nonnegative_ok(s.power_watts);
}
Assessment assess(const ResourceSample& s,const ResourceBudget& b,double warning) noexcept {
 Assessment a{};
 if(!valid(s)||!std::isfinite(warning)||warning<=0.0||warning>1.0) { a.pressure=Pressure::Invalid; return a; }
 a.cpu_available=s.cpu_utilization_pct.has_value(); a.gpu_available=s.gpu_utilization_pct.has_value();
 a.memory_available=s.process_memory_bytes.has_value(); a.gpu_memory_available=s.gpu_memory_bytes.has_value();
 a.thermal_available=s.temperature_c.has_value(); a.power_available=s.power_watts.has_value();
 bool any=false,near=false,over=false;
 if(s.process_memory_bytes&&b.max_process_memory_bytes&&*b.max_process_memory_bytes>0u) {
  any=true; near|=near_limit(*s.process_memory_bytes,*b.max_process_memory_bytes,warning);
  over|=*s.process_memory_bytes>*b.max_process_memory_bytes;
 }
 if(s.gpu_memory_bytes&&b.max_gpu_memory_bytes&&*b.max_gpu_memory_bytes>0u) {
  any=true; near|=near_limit(*s.gpu_memory_bytes,*b.max_gpu_memory_bytes,warning);
  over|=*s.gpu_memory_bytes>*b.max_gpu_memory_bytes;
 }
 if(s.temperature_c&&b.max_temperature_c&&*b.max_temperature_c>0.0) {
  any=true; near|=near_limit(*s.temperature_c,*b.max_temperature_c,warning);
  over|=*s.temperature_c>*b.max_temperature_c;
 }
 if(s.power_watts&&b.max_power_watts&&*b.max_power_watts>0.0) {
  any=true; near|=near_limit(*s.power_watts,*b.max_power_watts,warning);
  over|=*s.power_watts>*b.max_power_watts;
 }
 a.pressure=!any?Pressure::Unknown:(over?Pressure::OverBudget:(near?Pressure::NearBudget:Pressure::WithinBudget));
 return a;
}
void History::push(const ResourceSample& s) noexcept {
 if(!valid(s)) return;
 samples_[next_]=s; next_=(next_+1u)%kHistoryCapacity;
 if(size_<kHistoryCapacity) ++size_;
}
const ResourceSample* History::newest(std::size_t age) const noexcept {
 if(age>=size_) return nullptr;
 return &samples_[(next_+kHistoryCapacity-1u-age)%kHistoryCapacity];
}
std::optional<std::uint64_t> History::peak_process_memory() const noexcept {
 std::optional<std::uint64_t> peak;
 for(std::size_t i=0;i<size_;++i) { const auto* s=newest(i); if(s&&s->process_memory_bytes&&(!peak||*s->process_memory_bytes>*peak)) peak=s->process_memory_bytes; }
 return peak;
}
std::optional<std::uint64_t> History::peak_gpu_memory() const noexcept {
 std::optional<std::uint64_t> peak;
 for(std::size_t i=0;i<size_;++i) { const auto* s=newest(i); if(s&&s->gpu_memory_bytes&&(!peak||*s->gpu_memory_bytes>*peak)) peak=s->gpu_memory_bytes; }
 return peak;
}
} // namespace mtbx::hi::telemetry
