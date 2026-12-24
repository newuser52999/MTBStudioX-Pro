#include "../../Source/Core/intelligence/radeon_uma.hpp"
#include "../../Source/Core/intelligence/gpu_live.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <random>
using namespace mtb::ai::v2::gpu;
using namespace std::chrono;
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)

static void adapters(){
    for(auto name:{L"AMD Radeon(TM) 890M Graphics",L"AMD RADEON 890m",L"Radeon 890M"}){
        CHECK(radeon_890m(0x1002,1,true,true,name));
        CHECK(!radeon_890m(0x1002,1,true,false,name));
        CHECK(!radeon_890m(0x1002,1,false,true,name));
        CHECK(!radeon_890m(0x1414,1,true,true,name));
        CHECK(!radeon_890m(0x1002,0,true,true,name));
    }
    for(auto name:{L"AMD Radeon 880M",L"AMD Radeon 1890M",L"Radeon 890MX",L"890M",L"Microsoft Basic Render Driver"})
        CHECK(!radeon_890m(0x1002,1,true,true,name));
    std::cout<<"PASS only physical AMD Radeon 890M UMA matches\n";
}

static void admission(){
    const UmaMemory free{32768*mib,6144*mib,8192*mib,4096*mib};
    CHECK(free.host_reserve()==2048*mib&&free.local_reserve()==512*mib);
    CHECK(free.permits(3584*mib,512*mib));
    CHECK(!free.permits(3584*mib+1));
    CHECK(!free.permits(3584*mib,512*mib+1));
    CHECK(!free.permits(1,(std::numeric_limits<std::uint64_t>::max)()));
    CHECK(!UmaMemory{}.permits(0));
    auto broken=free;
    broken.usage=broken.budget+1;
    CHECK(!broken.headroom()&&!broken.permits(0));
    broken=free;
    broken.available=broken.total+1;
    CHECK(!broken.valid());
    const auto fresh=uma_resize_bytes(512,288,1024,576);
    const auto result=1024ull*576*4;
    UmaMemory resident{32768*mib,2052*mib+result,8192*mib,7676*mib};
    CHECK(admits_resize(resident,fresh,1024,576,true));
    CHECK(!admits_resize(resident,fresh,1024,576,false));
    CHECK(!admits_resize(free,0,1024,576,false));
    CHECK(!admits_resize({},fresh,1024,576,true));
    CHECK(!admits_resize(free,fresh,0,576,true));
    CHECK(!admits_resize(free,fresh,1024,16385,true));
    --resident.available;
    CHECK(!admits_resize(resident,fresh,1024,576,true));
    ++resident.available;
    ++resident.usage;
    CHECK(!admits_resize(resident,fresh,1024,576,true));
    CHECK(uma_resize_bytes(1,1,1,1)==4*mib+4*65536);
    CHECK(uma_preview_bytes(1,1)==4*mib+2*65536);
    CHECK(uma_preview_bytes(1,1,1,1)==4*mib+3*65536);
    CHECK(uma_preview_bytes(1,16384)==8*mib+65536);
    CHECK(!uma_preview_bytes(0,1)&&!uma_preview_bytes(1,1,1,0)&&!uma_preview_bytes(16385,1));
    CHECK(uma_preview_bytes(16384,16384,16384,16384)==3076*mib);
    CHECK(uma_preview_bytes(3840,2160,580,240)<uma_resize_bytes(3840,2160,580,240));
    const auto top=(std::numeric_limits<std::uint64_t>::max)();
    CHECK(uma_with_allocation(4*mib,1,1,65536)==4*mib);
    CHECK(uma_with_allocation(4*mib,1,1,4096)==4*mib);
    CHECK(uma_with_allocation(4*mib,1,1,2*mib)==6*mib-65536);
    CHECK(!uma_with_allocation(4*mib,1,1,top));
    CHECK(!uma_with_allocation(4*mib,1,1,top-1));
    CHECK(!uma_with_allocation(4*mib,1,1,0));
    CHECK(!uma_with_allocation(1,16384,16384,1024));
    const auto small=uma_preview_bytes(580,240);
    UmaMemory bound{32768*mib,2048*mib+small+4*580*240,8192*mib,7680*mib-small};
    CHECK(bound.permits(small,4*580*240));
    --bound.available;
    CHECK(!bound.permits(small,4*580*240));
    CHECK(uma_resize_bytes(1,16384,1,16384)==12*mib+2*65536);
    CHECK(!uma_resize_bytes(0,1,1,1)&&!uma_resize_bytes(16385,1,1,1));
    CHECK(uma_resize_bytes(16384,16384,16384,16384)==4100*mib);
    std::mt19937 rng(890);
    for(unsigned i=0;i<50000;++i){
        auto t=free;
        t.available=(rng()%32769)*mib;
        t.usage=(rng()%9000)*mib;
        const std::uint64_t gpu=(rng()%4096)*mib,cpu=(rng()%2048)*mib;
        CHECK(t.permits(gpu,cpu)==(t.usage+gpu+512*mib<=t.budget&&cpu+gpu+2048*mib<=t.available));
    }
    std::cout<<"PASS padded transfers, exact boundaries and 50000 shared memory budget checks\n";
}

static void pressure(){
    UmaGuard g;
    auto now=UmaGuard::Clock::time_point{};
    const UmaMemory ok{32768*mib,8192*mib,8192*mib,500*mib};
    auto sample=ok;
    unsigned reads=0;
    auto read=[&]{++reads;return sample;};
    auto step=[&]{CHECK(g.tick(now,read));now+=seconds(1);};
    CHECK(g.tick(now,read));
    for(unsigned n=1;n<1000;++n)CHECK(!g.tick(now+milliseconds(n),read));
    CHECK(reads==1&&!g.conserving());
    now+=seconds(1);
    sample.available=2048*mib-1;
    step();
    CHECK(g.conserving());
    sample=ok;
    for(int n=0;n<3;++n)step();
    CHECK(g.conserving());
    // Suspending the preview between readings breaks the healthy run.
    now+=seconds(1);
    for(int n=0;n<3;++n){step();CHECK(g.conserving());}
    sample.usage=sample.budget-512*mib;
    step();
    sample=ok;
    for(int n=0;n<3;++n)step();
    CHECK(g.conserving());
    step();
    CHECK(!g.conserving());
    sample={};
    step();
    CHECK(g.conserving());
    sample=ok;
    for(unsigned duration:{4u,8u,16u,32u,64u,64u}){
        CHECK(PressureHistory::delay(g.next_strikes(now))==duration);
        g.pressure(now);
        for(unsigned i=0;i<duration+3;++i){step();CHECK(g.conserving());}
        step();
        CHECK(!g.conserving());
    }
    now+=minutes(2);
    CHECK(g.next_strikes(now)==1);
    g.pressure(now);
    CHECK(g.failures()==1);
    std::cout<<"PASS one driver query per second, recovery hysteresis and capped failure cooldown\n";
}

static void restart(){
    const auto now=UmaGuard::Clock::time_point{};
    const UmaMemory ok{32768*mib,8192*mib,8192*mib,500*mib};
    auto read=[&]{return ok;};
    for(auto h:{PressureHistory{0,3},{1001,2},{1000,6},{875,5},{1000,0}}){
        UmaGuard guard;
        guard.restore(h,1000,now);
        CHECK(!guard.failures()&&!guard.conserving());
    }
    for(unsigned n=1;n<=5;++n){
        const int delay=2<<n;
        for(int age=0;age<=delay+61;++age){
            UmaGuard guard;
            guard.restore({1000,n},1000+age,now);
            CHECK(guard.conserving()==(age<delay));
            CHECK(guard.failures()==(age>delay+60?0:n));
            guard.restore({1000,5},1000+age,now);
            if(age<=delay+60)CHECK(guard.failures()==n);
            if(age>=delay)continue;
            for(int elapsed=0;elapsed<=delay-age+3;++elapsed){
                CHECK(guard.tick(now+seconds(elapsed),read));
                CHECK(guard.conserving()==(elapsed<delay-age+3));
            }
        }
    }
    for(bool host:{true,false}){
        auto tight=ok;
        if(host)tight.available=(2048+256)*mib;
        else tight.usage=tight.budget-(512+64)*mib;
        UmaGuard guard;
        guard.restore({1000,2},1008,now);
        auto read_tight=[&]{return tight;};
        CHECK(guard.tick(now,read_tight)&&!guard.conserving());
        if(host)--tight.available;
        else ++tight.usage;
        CHECK(guard.tick(now+seconds(1),read_tight)&&guard.conserving());
        for(int i=2;i<=5;++i)CHECK(guard.tick(now+seconds(i),read));
        CHECK(!guard.conserving());
        CHECK(guard.tick(now+seconds(61),read_tight)&&!guard.conserving()&&!guard.failures());
        guard.restore({1000,5},1000,now);
        CHECK(!guard.conserving()&&!guard.failures());
    }
    std::cout<<"PASS restart preserves remaining cooldown, reserve boundaries, expiry and recovery\n";
}

static void study_recovery(){
    UmaStudyRecovery retry;
    const auto start=UmaGuard::Clock::time_point{};
    UmaMemory value{32768*mib,2560*mib,8192*mib,(8192-640)*mib};
    unsigned reads=0;
    auto poll=[&](int ms){return retry.ready(start+milliseconds(ms),[&]{++reads;return value;});};
    CHECK(!poll(0)&&!reads);
    retry.arm(start);
    for(int i=0;i<4000;++i)CHECK(!poll(i));
    CHECK(reads==3);
    --value.available;
    CHECK(!poll(4000));
    ++value.available;
    CHECK(!poll(5000)&&!poll(6000)&&!poll(7000));
    ++value.usage;
    CHECK(!poll(8000));
    --value.usage;
    CHECK(!poll(9000)&&!poll(10000)&&!poll(11000));
    // A pause, e.g. minimization, breaks consecutive evidence.
    CHECK(!poll(16000)&&!poll(17000)&&!poll(18000));
    CHECK(poll(19000)&&!retry.waiting()&&reads==15);
    CHECK(!poll(20000)&&reads==15);
    retry.arm(start+seconds(20));
    CHECK(!poll(21000));
    value={};
    CHECK(!poll(22000));
    retry.cancel();
    CHECK(!poll(23000)&&reads==17);
    value={32768*mib,2560*mib,8192*mib,7552*mib};
    for(unsigned hold:{4u,8u,16u,32u,64u,9999u}){
        retry.arm(start,hold);
        const auto expected=std::min(64u,hold)*1000;
        auto before=reads;
        CHECK(!poll(expected-1)&&reads==before);
        CHECK(!poll(expected)&&!poll(expected+1000)&&!poll(expected+2000));
        CHECK(poll(expected+3000)&&!retry.waiting()&&reads==before+4);
    }
    // 128 MiB of spare local budget clears the generic study threshold
    // but still cannot hold a 4096-square texture, staging and overhead.
    const auto upload=uma_preview_bytes(4096,4096);
    CHECK(value.can_resume()&&!value.permits(upload));
    retry.arm(start);
    unsigned estimates=0;
    auto preview=[&](unsigned ms){
        return retry.ready(start+milliseconds(ms),[&]{return value;},[&](const UmaMemory& m){
            ++estimates;
            return m.permits(upload);
        });
    };
    for(unsigned i=0;i<5000;++i)CHECK(!preview(i));
    CHECK(estimates==4&&retry.waiting());
    value.usage=value.budget-value.local_reserve()-upload;
    for(unsigned i=5;i<=7;++i)CHECK(!preview(i*1000));
    ++value.usage;
    CHECK(!preview(8000)&&value.can_resume());
    --value.usage;
    CHECK(!preview(9000)&&!preview(10000)&&!preview(11000));
    CHECK(preview(12000)&&!retry.waiting()&&estimates==12);
    CHECK(!preview(13000)&&estimates==12);
    std::cout<<"PASS preview waits for four image-sized samples before its sole retry\n";
    std::cout<<"PASS deferred study recovery checks RAM and DXGI, skips gaps, cancels and fires once\n";
}

static void comparisons(){
    UploadTuner tune(false);
    auto now=UploadTuner::Clock::time_point{};
    auto tick=[&]{
        const auto choice=tune.next(6,true,now);
        tune.completed(choice,choice.stream?5:50);
        now+=milliseconds(16);
    };
    for(int i=0;i<56;++i)tick();
    CHECK(!tune.rounds());
    for(int i=0;i<1000;++i){
        auto decision=tune.conserve(6,true);
        CHECK(decision.stream&&!decision.sample);
        tune.completed(decision,1);
        now+=milliseconds(16);
    }
    CHECK(!tune.conserve(6,false).stream&&!tune.conserve(0,true).stream);
    CHECK(!tune.rounds()&&!tune.switches());
    for(int i=0;i<56;++i)tick();
    CHECK(!tune.rounds());
    tick();
    CHECK(tune.rounds()==1&&tune.streaming());
    std::cout<<"PASS 1000 allocation-free decisions, discard interrupted observations and resume cleanly\n";
}
int main(){
    try{adapters();admission();pressure();restart();study_recovery();comparisons();}
    catch(const std::exception& ex){std::cerr<<ex.what()<<'\n';return 1;}
}
