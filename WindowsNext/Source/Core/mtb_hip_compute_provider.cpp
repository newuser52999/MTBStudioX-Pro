#include "mtb_hip_compute_provider.hpp"
#include "mtb_uma_memory_manager.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>

#if defined(MTB_HAS_HIP_RUNTIME)
#include <hip/hip_runtime_api.h>
#endif

namespace mtb::hip {
namespace {
template<class T> Result<T> fail(HipErrorCode code,const char* msg,int native=0) {
    return Result<T>::make_error({code,native,msg});
}
constexpr bool sdk_compiled=
#if defined(MTB_HAS_HIP_RUNTIME)
    true;
#else
    false;
#endif
void inc(std::uint64_t& n) noexcept { if(n!=(std::numeric_limits<std::uint64_t>::max)()) ++n; }

#if defined(MTB_HAS_HIP_RUNTIME)
// All native operations use the creating device and restore the caller's
// thread-local selection. Native errors retain HIP's integer status.
class DeviceGuard {
public:
    explicit DeviceGuard(int wanted) noexcept {
        error_=hipGetDevice(&previous_);
        if(error_==hipSuccess && previous_!=wanted) {
            error_=hipSetDevice(wanted);
            restore_=(error_==hipSuccess);
        }
    }
    ~DeviceGuard() { if(restore_) (void)hipSetDevice(previous_); }
    [[nodiscard]] hipError_t error() const noexcept { return error_; }
private:
    int previous_{-1};
    hipError_t error_{hipSuccess};
    bool restore_{false};
};
class NativeTransport final : public DeviceTransport {
public:
    explicit NativeTransport(int device) noexcept:device_(device){}
    int open() noexcept {
        DeviceGuard g(device_);
        if(g.error()!=hipSuccess) return static_cast<int>(g.error());
        return static_cast<int>(hipStreamCreateWithFlags(&stream_,hipStreamNonBlocking));
    }
    ~NativeTransport() override {
        if(stream_) {
            DeviceGuard g(device_);
            if(g.error()==hipSuccess) {
                (void)hipStreamSynchronize(stream_);
                (void)hipStreamDestroy(stream_);
            }
        }
    }
    int allocate(std::size_t bytes,void*& ptr) noexcept override {
        DeviceGuard g(device_);
        return static_cast<int>(g.error()==hipSuccess?hipMalloc(&ptr,bytes):g.error());
    }
    int release(void* ptr) noexcept override {
        DeviceGuard g(device_);
        return static_cast<int>(g.error()==hipSuccess?hipFree(ptr):g.error());
    }
    int upload(void* dst,const void* src,std::size_t n) noexcept override {
        DeviceGuard g(device_);
        return static_cast<int>(g.error()==hipSuccess?hipMemcpy(dst,src,n,hipMemcpyHostToDevice):g.error());
    }
    int download(void* dst,const void* src,std::size_t n) noexcept override {
        DeviceGuard g(device_);
        return static_cast<int>(g.error()==hipSuccess?hipMemcpy(dst,src,n,hipMemcpyDeviceToHost):g.error());
    }
    int execute(const DeviceComputeKernel& kernel,const void* in,std::size_t in_n,void* out,std::size_t out_n) noexcept override {
        DeviceGuard g(device_);
        if(g.error()!=hipSuccess) return static_cast<int>(g.error());
        int launch=-1;
        try { launch=kernel(in,in_n,out,out_n,static_cast<void*>(stream_)); } catch(...) {}
        // Even a failed or throwing callback can have queued work.
        const auto synced=hipStreamSynchronize(stream_);
        return synced==hipSuccess?launch:static_cast<int>(synced);
    }
private:
    int device_;
    hipStream_t stream_{nullptr};
};
#endif
}

namespace detail {
struct Session {
    ComputeTelemetry t{};
    std::shared_ptr<DeviceTransport> device{};
    std::shared_ptr<memory::MtbUmaMemoryManager> budget{};
};
}
namespace {
struct BudgetToken { std::uint64_t id{0},serial{0}; };
// The ledger is shared and serialized; reserve a fresh ID above the active
// range. A full ID space is rejected instead of replacing another owner.
Result<BudgetToken> reserve_budget(detail::Session& session,std::size_t n,
        memory::UmaDomain domain,const char* tag) {
    static_assert(sizeof(std::size_t)<=sizeof(std::uint64_t));
    if(!session.budget) return Result<BudgetToken>::make_value({});
    const auto reject=[&]() {
        inc(session.t.budget_rejections);
        return fail<BudgetToken>(HipErrorCode::BudgetRejected,"UMA reservation rejected.");
    };
    try {
        if(!session.budget->is_initialized()) return reject();
        std::uint64_t highest=0;
        for(const auto& a:session.budget->allocations()) highest=(std::max)(highest,a.allocation_id);
        if(highest==(std::numeric_limits<std::uint64_t>::max)()) return reject();
        const auto id=highest+1;
        const auto tracked=session.budget->track_allocation(id,tag,domain,
            memory::EvictionPriority::CriticalPinned,static_cast<std::uint64_t>(n));
        if(!tracked) return reject();
        const auto serial=session.budget->allocation_serial(id);
        if(!serial) return reject(); // fail closed, never remove an unknown lifetime
        return Result<BudgetToken>::make_value({id,*serial});
    } catch(...) { return reject(); }
}
void release_budget(detail::Session& session,BudgetToken token) noexcept {
    if(!token.id) return;
    try {
        if(session.budget && session.budget->release_allocation(token.id,token.serial)) return;
    } catch(...) {}
    // Retain any charge unless serial-aware release succeeded.
    inc(session.t.budget_release_failures);
}
class ReservationGuard {
public:
    ReservationGuard(detail::Session& session,BudgetToken token) noexcept:session_(session),token_(token){}
    ~ReservationGuard() { release_budget(session_,token_); }
    ReservationGuard(const ReservationGuard&)=delete;
    ReservationGuard& operator=(const ReservationGuard&)=delete;
    void retain() noexcept { token_={}; }
private:
    detail::Session& session_;
    BudgetToken token_;
};
}
HipBuffer::~HipBuffer() { reset(); }
HipBuffer::HipBuffer(HipBuffer&& other) noexcept
    :session_(std::move(other.session_)),bytes_(std::exchange(other.bytes_,0)),
     device_ptr_(std::exchange(other.device_ptr_,nullptr)),host_(std::move(other.host_)),
     budget_id_(std::exchange(other.budget_id_,0)),budget_serial_(std::exchange(other.budget_serial_,0)) {}
HipBuffer& HipBuffer::operator=(HipBuffer&& other) noexcept {
    if(this!=&other) {
        reset(); session_=std::move(other.session_); bytes_=std::exchange(other.bytes_,0);
        device_ptr_=std::exchange(other.device_ptr_,nullptr); host_=std::move(other.host_);
        budget_id_=std::exchange(other.budget_id_,0); budget_serial_=std::exchange(other.budget_serial_,0);
    }
    return *this;
}
void HipBuffer::reset() noexcept {
    if(session_) {
        if(device_ptr_ && session_->device->release(device_ptr_)!=0) {
            // Fail closed: do not claim bytes were released. Cannot safely
            // retry an ambiguous free error; report potential leaked bytes.
            inc(session_->t.release_failures);
            // Retain the pinned ledger record across provider shutdown.
        } else {
            std::vector<std::uint8_t>{}.swap(host_);
            session_->t.allocated_bytes-=bytes_;
            release_budget(*session_,{budget_id_,budget_serial_});
        }
    }
    device_ptr_=nullptr; bytes_=0; budget_id_=0; budget_serial_=0;
    std::vector<std::uint8_t>{}.swap(host_); session_.reset();
}

MtbHipComputeProvider::MtbHipComputeProvider(CpuComputeKernel cpu,DeviceComputeKernel device)
    :cpu_(std::move(cpu)),device_(std::move(device)) {}
MtbHipComputeProvider::~MtbHipComputeProvider()=default;
MtbHipComputeProvider::MtbHipComputeProvider(MtbHipComputeProvider&&) noexcept=default;
MtbHipComputeProvider& MtbHipComputeProvider::operator=(MtbHipComputeProvider&&) noexcept=default;

std::vector<HipDeviceInfo> MtbHipComputeProvider::detect_devices() {
    std::vector<HipDeviceInfo> result;
#if defined(MTB_HAS_HIP_RUNTIME)
    int count=0;
    if(hipGetDeviceCount(&count)!=hipSuccess) return result;
    for(int i=0;i<count;++i) {
        hipDeviceProp_t p{};
        if(hipGetDeviceProperties(&p,i)!=hipSuccess) continue;
        HipDeviceInfo d{i,p.name,p.gcnArchName,p.totalGlobalMem,false};
        d.is_gfx1150=d.gcn_arch_name.substr(0,d.gcn_arch_name.find(':'))=="gfx1150";
        result.push_back(std::move(d));
    }
#endif
    return result;
}
Result<void> MtbHipComputeProvider::start(const ComputeConfig& cfg,ComputeBackend path,
                                       std::shared_ptr<DeviceTransport> transport,const HipDeviceInfo& info) {
    if(cfg.uma_budget && !cfg.uma_budget->is_initialized())
        return fail<void>(HipErrorCode::InvalidState,"UMA ledger not initialized.");
    auto s=std::make_shared<detail::Session>();
    s->device=std::move(transport);
    s->budget=cfg.uma_budget;
    s->t.uma_budget_enabled=static_cast<bool>(s->budget);
    s->t.initialized=true; s->t.hip_sdk_compiled=sdk_compiled; s->t.active_backend=path;
    s->t.active_device_index=info.device_index; s->t.active_device_name=info.name;
    s->t.active_arch_name=info.gcn_arch_name;
    config_=cfg; session_=std::move(s);
    return Result<void>::make_value();
}
Result<void> MtbHipComputeProvider::initialize(const ComputeConfig& cfg) {
    if(cfg.preferred_device_index<0) return fail<void>(HipErrorCode::InvalidArgument,"Invalid device index.");
    if(session_) return fail<void>(HipErrorCode::InvalidState,"Shutdown before initialization.");
#if defined(MTB_HAS_HIP_RUNTIME)
    if(cfg.prefer_hip) {
        auto devices=detect_devices();
        std::stable_sort(devices.begin(),devices.end(),[&cfg](const auto& a,const auto& b){
            return (a.device_index==cfg.preferred_device_index)>(b.device_index==cfg.preferred_device_index);
        });
        for(const auto& d:devices) {
            // A supplied UMA ledger applies only to the explicitly selected
            // adapter. Never silently charge an unrelated fallback GPU.
            if(cfg.uma_budget && d.device_index!=cfg.preferred_device_index) continue;
            if(cfg.require_gfx1150_match && !d.is_gfx1150) continue;
            auto native=std::make_shared<NativeTransport>(d.device_index);
            if(native->open()==0) return start(cfg,ComputeBackend::HipDevice,std::move(native),d);
        }
    }
#endif
    if(!cfg.allow_cpu_fallback)
        return fail<void>(sdk_compiled?HipErrorCode::NoCompatibleDevice:HipErrorCode::SdkNotCompiled,"No permitted device route.");
    return start(cfg,ComputeBackend::CpuFallback,{},HipDeviceInfo{-1,"CPU","",0,false});
}
Result<void> MtbHipComputeProvider::initialize_simulated(const ComputeConfig& cfg,std::shared_ptr<DeviceTransport> d) {
    if(session_) return fail<void>(HipErrorCode::InvalidState,"Shutdown before initialization.");
    if(!d || cfg.preferred_device_index<0) return fail<void>(HipErrorCode::InvalidArgument,"Invalid simulated route.");
    return start(cfg,ComputeBackend::SimulatedDevice,std::move(d),HipDeviceInfo{-1,"Simulated adapter","",0,false});
}
void MtbHipComputeProvider::shutdown() noexcept { session_.reset(); }
ComputeTelemetry MtbHipComputeProvider::telemetry() const {
    if(session_) return session_->t;
    ComputeTelemetry t{}; t.hip_sdk_compiled=sdk_compiled; return t;
}
Result<HipBuffer> MtbHipComputeProvider::allocate_buffer(std::size_t n) {
    if(!session_) return fail<HipBuffer>(HipErrorCode::InvalidState,"Provider not initialized.");
    if(!n) return fail<HipBuffer>(HipErrorCode::InvalidArgument,"Empty buffer.");
    if(n>(std::numeric_limits<std::size_t>::max)()-session_->t.allocated_bytes)
        return fail<HipBuffer>(HipErrorCode::ArithmeticOverflow,"Allocation counter overflow.");
    const auto route=session_->t.active_backend;
    const auto reservation=reserve_budget(*session_,n,
        session_->device?memory::UmaDomain::GpuRender:memory::UmaDomain::CpuHost,
        route==ComputeBackend::SimulatedDevice?"hip.simulated-device":
        (session_->device?"hip.device":"hip.cpu-buffer"));
    if(!reservation) return Result<HipBuffer>::make_error(reservation.error());
    ReservationGuard guard(*session_,reservation.value());
    HipBuffer b;
    if(session_->device) {
        const int e=session_->device->allocate(n,b.device_ptr_);
        if(e || !b.device_ptr_) {
            if(b.device_ptr_ && session_->device->release(b.device_ptr_)!=0) {
                inc(session_->t.release_failures);
                session_->t.allocated_bytes+=n; // ambiguous live storage
                guard.retain(); // do not release the pinned ledger record
            }
            b.device_ptr_=nullptr;
            inc(session_->t.device_failures);
            // Do not rewrite route while previously allocated device buffers exist.
            return fail<HipBuffer>(HipErrorCode::AllocationFailed,"Device allocation failed.",e);
        }
    } else {
        try { b.host_.resize(n); }
        catch(const std::bad_alloc&) { return fail<HipBuffer>(HipErrorCode::AllocationFailed,"Host allocation failed."); }
        catch(const std::length_error&) { return fail<HipBuffer>(HipErrorCode::AllocationFailed,"Host allocation too large."); }
    }
    b.session_=session_; b.bytes_=n; session_->t.allocated_bytes+=n;
    b.budget_id_=reservation.value().id; b.budget_serial_=reservation.value().serial;
    guard.retain(); // ownership moves to the buffer
    return Result<HipBuffer>::make_value(std::move(b));
}
Result<void> MtbHipComputeProvider::free_buffer(HipBuffer& b) {
    if(!session_) return fail<void>(HipErrorCode::InvalidState,"Provider not initialized.");
    if(b.session_!=session_) return fail<void>(HipErrorCode::ForeignBuffer,"Buffer belongs to another session.");
    const auto before=session_->t.release_failures;
    const auto before_budget=session_->t.budget_release_failures;
    b.reset();
    if(before!=session_->t.release_failures) return fail<void>(HipErrorCode::HipApiError,"Device release failed; bytes remain charged.");
    if(before_budget!=session_->t.budget_release_failures)
        return fail<void>(HipErrorCode::BudgetReleaseFailed,"UMA ledger release failed.");
    return Result<void>::make_value();
}
Result<void> MtbHipComputeProvider::upload(HipBuffer& b,const std::uint8_t* data,std::size_t n) {
    if(!session_) return fail<void>(HipErrorCode::InvalidState,"Provider not initialized.");
    if(b.session_!=session_) return fail<void>(HipErrorCode::ForeignBuffer,"Buffer belongs to another session.");
    if(!data || !n || n>b.bytes_) return fail<void>(HipErrorCode::InvalidArgument,"Invalid upload.");
    if(b.device_ptr_) {
        const int e=session_->device->upload(b.device_ptr_,data,n);
        if(e) { inc(session_->t.device_failures); return fail<void>(HipErrorCode::TransferFailed,"Upload failed.",e); }
    } else std::memmove(b.host_.data(),data,n);
    inc(session_->t.uploads); return Result<void>::make_value();
}
Result<void> MtbHipComputeProvider::download(std::uint8_t* data,const HipBuffer& b,std::size_t n) {
    if(!session_) return fail<void>(HipErrorCode::InvalidState,"Provider not initialized.");
    if(b.session_!=session_) return fail<void>(HipErrorCode::ForeignBuffer,"Buffer belongs to another session.");
    if(!data || !n || n>b.bytes_) return fail<void>(HipErrorCode::InvalidArgument,"Invalid download.");
    if(b.device_ptr_) {
        const int e=session_->device->download(data,b.device_ptr_,n);
        if(e) { inc(session_->t.device_failures); return fail<void>(HipErrorCode::TransferFailed,"Download failed.",e); }
    } else std::memmove(data,b.host_.data(),n);
    inc(session_->t.downloads); return Result<void>::make_value();
}
Result<void> MtbHipComputeProvider::execute_or_fallback(const std::uint8_t* input,std::size_t in_n,
                                                      std::uint8_t* output,std::size_t out_n) {
    if(!session_) return fail<void>(HipErrorCode::InvalidState,"Provider not initialized.");
    session_->t.last_execution_backend=ComputeBackend::None;
    if(!input || !output || !in_n || !out_n) return fail<void>(HipErrorCode::InvalidArgument,"Invalid I/O.");
    try {
        const auto reservation=reserve_budget(*session_,out_n,memory::UmaDomain::CpuHost,"hip.host-staging");
        if(!reservation) return Result<void>::make_error(reservation.error());
        // Declaration order ensures physical staging is destroyed BEFORE its
        // ledger charge is removed, including on exceptions/early returns.
        ReservationGuard staging_guard(*session_,reservation.value());
        std::vector<std::uint8_t> staged(out_n);
        if(session_->device && device_) {
            const auto run_device=[&]() -> Result<void> {
                auto in=allocate_buffer(in_n);
                if(!in) return Result<void>::make_error(in.error());
                auto out=allocate_buffer(out_n);
                if(!out) return Result<void>::make_error(out.error());
                auto copied=upload(in.value(),input,in_n);
                if(!copied) return copied;
                // Zero output before launch to avoid exposing uninitialized memory.
                copied=upload(out.value(),staged.data(),out_n);
                if(!copied) return copied;
                const int e=session_->device->execute(device_,in.value().device_ptr_,in_n,out.value().device_ptr_,out_n);
                if(e) {
                    inc(session_->t.device_failures);
                    return fail<void>(HipErrorCode::HipApiError,"Device kernel failed.",e);
                }
                return download(staged.data(),out.value(),out_n);
            };
            const auto before_release_failures=session_->t.release_failures;
            const auto before_budget_release_failures=session_->t.budget_release_failures;
            const auto ran=run_device();
            if(ran && before_release_failures==session_->t.release_failures &&
               before_budget_release_failures==session_->t.budget_release_failures) {
                std::memmove(output,staged.data(),out_n);
                session_->t.last_execution_backend=session_->t.active_backend;
                if(session_->t.active_backend==ComputeBackend::HipDevice) inc(session_->t.gpu_operations);
                else inc(session_->t.simulated_operations);
                return Result<void>::make_value();
            }
            if(!config_.allow_cpu_fallback) {
                if(!ran) return ran;
                if(before_budget_release_failures!=session_->t.budget_release_failures)
                    return fail<void>(HipErrorCode::BudgetReleaseFailed,"UMA ledger release failed.");
                return fail<void>(HipErrorCode::HipApiError,"Device resource release failed.");
            }
        }
        if(!config_.allow_cpu_fallback || !cpu_)
            return fail<void>(HipErrorCode::KernelMissing,"No permitted CPU kernel or successful device kernel.");
        std::fill(staged.begin(),staged.end(),std::uint8_t{0});
        if(!cpu_(input,in_n,staged.data(),out_n))
            return fail<void>(HipErrorCode::CallbackFailed,"CPU kernel returned false.");
        std::memmove(output,staged.data(),out_n);
        session_->t.last_execution_backend=ComputeBackend::CpuFallback;
        inc(session_->t.cpu_fallback_operations);
        return Result<void>::make_value();
    } catch(const std::bad_alloc&) {
        return fail<void>(HipErrorCode::AllocationFailed,"Staging allocation failed.");
    } catch(const std::length_error&) {
        return fail<void>(HipErrorCode::AllocationFailed,"Staging size too large.");
    } catch(...) {
        return fail<void>(HipErrorCode::CallbackFailed,"Compute callback threw.");
    }
}
} // namespace mtb::hip
