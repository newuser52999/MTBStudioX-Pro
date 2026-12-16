#include "../Source/Core/mtb_hip_compute_provider.hpp"
#include <array>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
#include <new>
#include <stdexcept>
#include <type_traits>

using namespace mtb::hip;
namespace {
unsigned checks=0;
void require(bool cond,const char* expression,int line) {
    ++checks;
    if(!cond) { std::cerr<<"FAIL line "<<line<<": "<<expression<<'\n'; std::exit(1); }
}
#define CHECK(x) require(static_cast<bool>(x),#x,__LINE__)
template<class T> bool err(const Result<T>& r,HipErrorCode e) { return !r && r.error().code==e; }
bool xor_bytes(const std::uint8_t* in,std::size_t n,std::uint8_t* out,std::size_t m) {
    if(n!=m) return false;
    for(std::size_t i=0;i<n;++i) out[i]=static_cast<std::uint8_t>(in[i]^0xffu);
    return true;
}
struct Mock final:DeviceTransport {
    unsigned allocations=0,releases=0,launches=0;
    bool fail_alloc=false,fail_upload=false,fail_download=false,fail_execute=false,fail_release=false;
    int allocate(std::size_t n,void*& p) noexcept override {
        if(fail_alloc) return 10;
        p=new(std::nothrow) std::uint8_t[n];
        if(!p) return 11;
        ++allocations; return 0;
    }
    int release(void* p) noexcept override {
        delete[] static_cast<std::uint8_t*>(p); ++releases; return fail_release?12:0;
    }
    int upload(void* d,const void* s,std::size_t n) noexcept override {
        if(fail_upload) return 13;
        std::memcpy(d,s,n); return 0;
    }
    int download(void* d,const void* s,std::size_t n) noexcept override {
        if(fail_download) { std::memset(d,0xee,n); return 14; }
        std::memcpy(d,s,n); return 0;
    }
    int execute(const DeviceComputeKernel& k,const void* in,std::size_t n,void* out,std::size_t m) noexcept override {
        ++launches;
        if(fail_execute) { std::memset(out,0xdd,m); return 15; }
        try { return k(in,n,out,m,nullptr); } catch(...) { return 16; }
    }
};
DeviceComputeKernel mock_kernel() {
    return [](const void* src,std::size_t n,void* dst,std::size_t m,void*) {
        return xor_bytes(static_cast<const std::uint8_t*>(src),n,static_cast<std::uint8_t*>(dst),m)?0:1;
    };
}
ComputeConfig cpu_config() { ComputeConfig c{}; c.prefer_hip=false; return c; }
ComputeConfig strict_config() { ComputeConfig c{}; c.allow_cpu_fallback=false; return c; }
void cpu_and_lifecycle() {
    static_assert(!std::is_copy_constructible_v<HipBuffer>);
    static_assert(!std::is_copy_constructible_v<MtbHipComputeProvider>);
    MtbHipComputeProvider p(xor_bytes);
    CHECK(err(p.allocate_buffer(4),HipErrorCode::InvalidState));
    CHECK(!p.telemetry().initialized);
    CHECK(p.initialize(cpu_config()));
    CHECK(p.telemetry().active_backend==ComputeBackend::CpuFallback);
    CHECK(p.telemetry().last_execution_backend==ComputeBackend::None);
    CHECK(err(p.initialize({}),HipErrorCode::InvalidState));
    CHECK(err(p.allocate_buffer(0),HipErrorCode::InvalidArgument));
    std::array<std::uint8_t,4> src{1,2,3,4},dst{};
    {
        auto r=p.allocate_buffer(4);
        CHECK(r);
        HipBuffer b=std::move(r.value());
        CHECK(!b.uses_device_memory() && b.size_bytes()==4);
        CHECK(r.value().size_bytes()==0 && p.telemetry().allocated_bytes==4);
        CHECK(err(p.upload(b,nullptr,4),HipErrorCode::InvalidArgument));
        CHECK(err(p.upload(b,src.data(),5),HipErrorCode::InvalidArgument));
        CHECK(p.upload(b,src.data(),4));
        CHECK(p.download(dst.data(),b,4) && dst==src);
        auto r2=p.allocate_buffer(9);
        CHECK(r2 && p.telemetry().allocated_bytes==13);
        b=std::move(r2.value());
        CHECK(b.size_bytes()==9 && p.telemetry().allocated_bytes==9);
        CHECK(err(p.allocate_buffer((std::numeric_limits<std::size_t>::max)()),HipErrorCode::ArithmeticOverflow));
    }
    CHECK(p.telemetry().allocated_bytes==0);
    CHECK(p.execute_or_fallback(src.data(),4,dst.data(),4));
    CHECK(dst[0]==254 && dst[3]==251 && p.telemetry().cpu_fallback_operations==1);
    CHECK(p.telemetry().last_execution_backend==ComputeBackend::CpuFallback && p.telemetry().gpu_operations==0);
    CHECK(p.execute_or_fallback(src.data(),4,src.data(),4) && src[0]==254);
    CHECK(err(p.execute_or_fallback(src.data(),0,dst.data(),4),HipErrorCode::InvalidArgument));
    CHECK(p.telemetry().last_execution_backend==ComputeBackend::None);
    MtbHipComputeProvider missing;
    CHECK(missing.initialize(cpu_config()));
    CHECK(err(missing.execute_or_fallback(src.data(),4,dst.data(),4),HipErrorCode::KernelMissing));
#if !defined(MTB_HAS_HIP_RUNTIME)
    MtbHipComputeProvider strict;
    CHECK(err(strict.initialize(strict_config()),HipErrorCode::SdkNotCompiled));
#endif
}
void ownership() {
    auto mock=std::make_shared<Mock>();
    HipBuffer survivor;
    {
        MtbHipComputeProvider p;
        CHECK(p.initialize_simulated({},mock));
        auto r=p.allocate_buffer(8);
        CHECK(r && r.value().uses_device_memory());
        survivor=std::move(r.value());
        MtbHipComputeProvider moved(std::move(p));
        CHECK(!p.is_initialized() && moved.is_initialized());
        MtbHipComputeProvider other;
        CHECK(other.initialize_simulated({},mock));
        std::array<std::uint8_t,8> data{};
        CHECK(err(other.upload(survivor,data.data(),8),HipErrorCode::ForeignBuffer));
        CHECK(err(other.free_buffer(survivor),HipErrorCode::ForeignBuffer));
        CHECK(moved.upload(survivor,data.data(),8));
        moved.shutdown();
        CHECK(mock->releases==0);
        CHECK(moved.initialize_simulated({},mock));
        CHECK(err(moved.download(data.data(),survivor,8),HipErrorCode::ForeignBuffer));
    }
    CHECK(mock->releases==0);
    survivor=HipBuffer{};
    CHECK(mock->releases==1 && mock->allocations==1);
}
void simulated_execution() {
    auto mock=std::make_shared<Mock>();
    MtbHipComputeProvider p(xor_bytes,mock_kernel());
    CHECK(p.initialize_simulated({},mock));
    CHECK(p.telemetry().active_backend==ComputeBackend::SimulatedDevice);
    std::array<std::uint8_t,4> src{1,2,3,4},dst{};
    CHECK(p.execute_or_fallback(src.data(),4,dst.data(),4));
    CHECK(dst[0]==254 && dst[3]==251 && mock->launches==1);
    CHECK(p.telemetry().simulated_operations==1 && p.telemetry().gpu_operations==0);
    CHECK(p.telemetry().last_execution_backend==ComputeBackend::SimulatedDevice);
    CHECK(p.telemetry().allocated_bytes==0 && mock->allocations==mock->releases);
    auto buffer=p.allocate_buffer(8);
    CHECK(buffer);
    mock->fail_alloc=true;
    CHECK(err(p.allocate_buffer(4),HipErrorCode::AllocationFailed));
    CHECK(p.telemetry().active_backend==ComputeBackend::SimulatedDevice);
    CHECK(p.upload(buffer.value(),src.data(),4));
    CHECK(p.download(dst.data(),buffer.value(),4) && dst==src);
    CHECK(p.execute_or_fallback(src.data(),4,dst.data(),4));
    CHECK(p.telemetry().last_execution_backend==ComputeBackend::CpuFallback && dst[0]==254);
    CHECK(p.telemetry().allocated_bytes==8);
    mock->fail_alloc=false;
    mock->fail_upload=true;
    CHECK(p.execute_or_fallback(src.data(),4,dst.data(),4));
    CHECK(p.telemetry().cpu_fallback_operations==2);
    mock->fail_upload=false;
    mock->fail_execute=true;
    CHECK(p.execute_or_fallback(src.data(),4,dst.data(),4) && dst[0]==254);
    mock->fail_execute=false;
    mock->fail_download=true;
    CHECK(p.execute_or_fallback(src.data(),4,dst.data(),4) && dst[0]==254);
    CHECK(p.telemetry().cpu_fallback_operations==4 && p.telemetry().simulated_operations==1);
    CHECK(p.telemetry().device_failures>=5);
    mock->fail_download=false;
    CHECK(p.free_buffer(buffer.value()));
    CHECK(p.telemetry().allocated_bytes==0 && mock->allocations==mock->releases);
    auto r=p.allocate_buffer(4);
    CHECK(r);
    mock->fail_release=true;
    CHECK(err(p.free_buffer(r.value()),HipErrorCode::HipApiError));
    CHECK(p.telemetry().release_failures==1 && p.telemetry().allocated_bytes==4 && r.value().size_bytes()==0);
}
void no_fake_success() {
    auto mock=std::make_shared<Mock>();
    MtbHipComputeProvider strict(xor_bytes,mock_kernel());
    CHECK(strict.initialize_simulated(strict_config(),mock));
    std::array<std::uint8_t,4> src{1,2,3,4},dst{9,9,9,9};
    const auto original=dst;
    mock->fail_download=true;
    const auto failure=strict.execute_or_fallback(src.data(),4,dst.data(),4);
    CHECK(err(failure,HipErrorCode::TransferFailed) && failure.error().native_code==14);
    CHECK(dst==original && strict.telemetry().last_execution_backend==ComputeBackend::None);
    CHECK(strict.telemetry().simulated_operations==0 && strict.telemetry().cpu_fallback_operations==0);
    MtbHipComputeProvider no_device(xor_bytes);
    CHECK(no_device.initialize_simulated(strict_config(),mock));
    CHECK(err(no_device.execute_or_fallback(src.data(),4,dst.data(),4),HipErrorCode::KernelMissing));
    CHECK(dst==original);
    MtbHipComputeProvider failing([](const std::uint8_t*,std::size_t,std::uint8_t* out,std::size_t){
        out[0]=1; return false;
    });
    CHECK(failing.initialize(cpu_config()));
    CHECK(err(failing.execute_or_fallback(src.data(),4,dst.data(),4),HipErrorCode::CallbackFailed));
    CHECK(dst==original);
    MtbHipComputeProvider throwing([](const std::uint8_t*,std::size_t,std::uint8_t*,std::size_t)->bool{
        throw std::runtime_error("failure");
    });
    CHECK(throwing.initialize(cpu_config()));
    CHECK(err(throwing.execute_or_fallback(src.data(),4,dst.data(),4),HipErrorCode::CallbackFailed));
    CHECK(dst==original);
}
}
int main() {
    cpu_and_lifecycle(); ownership(); simulated_execution(); no_fake_success();
    std::cout<<"PASS: "<<checks<<" HIP provider checks (CPU / simulated device)\n";
}
