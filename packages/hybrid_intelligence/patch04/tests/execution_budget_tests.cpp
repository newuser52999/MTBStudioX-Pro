#include "mtbx/hi/execution_budget.hpp"
#include <array>
#include <chrono>
#include <cstdio>
#include <memory_resource>
#include <thread>
#include <vector>
namespace {int checks=0,failures=0;void check(bool b,const char* e,int l){++checks;if(!b){++failures;std::fprintf(stderr,"FAIL %d %s\n",l,e);}}}
#define CHECK(x) check((x),#x,__LINE__)
using namespace mtbx::hi::patch04;
int main(){
 ExecutionContext basic(ExecutionLimits{std::chrono::seconds(2),10,5,1024});
 CHECK(basic.checkpoint());CHECK(basic.consume_work(4));CHECK(!basic.consume_work(7));CHECK(basic.status()==BudgetStatus::WorkQuotaExceeded);
 ExecutionContext tokens(ExecutionLimits{std::chrono::seconds(2),100,5,1024});CHECK(tokens.consume_tokens(5));CHECK(!tokens.consume_tokens(1));CHECK(tokens.status()==BudgetStatus::TokenQuotaExceeded);
 ExecutionContext memory(ExecutionLimits{std::chrono::seconds(2),100,100,128});
 {std::pmr::vector<std::byte> v(memory.memory_resource());v.resize(64);CHECK(memory.current_callback_bytes()==64);CHECK(memory.peak_callback_bytes()>=64);}
 CHECK(memory.current_callback_bytes()==0);
 const auto result=invoke_stage(memory,[&](ExecutionContext& c){std::pmr::vector<std::byte> v(c.memory_resource());v.resize(256);});CHECK(result==BudgetStatus::MemoryQuotaExceeded);
 ExecutionContext cancelled(ExecutionLimits{std::chrono::seconds(2),100,100,128});cancelled.cancel();CHECK(cancelled.status()==BudgetStatus::Cancelled);CHECK(invoke_stage(cancelled,[](ExecutionContext&){})==BudgetStatus::Cancelled);
 ExecutionContext deadline(ExecutionLimits{std::chrono::milliseconds(1),100,100,128});std::this_thread::sleep_for(std::chrono::milliseconds(3));CHECK(deadline.status()==BudgetStatus::DeadlineExceeded);CHECK(invoke_stage(deadline,[](ExecutionContext&){})==BudgetStatus::DeadlineExceeded);
 ExecutionContext concurrency(ExecutionLimits{std::chrono::seconds(2),1000,1000,128});std::array<std::thread,8> threads;
 for(auto& t:threads){t=std::thread([&]{for(int i=0;i<100;++i)(void)concurrency.consume_work();});}
 for(auto& t:threads){t.join();}
 CHECK(concurrency.work_used()==800);
 ExecutionContext overflow(ExecutionLimits{std::chrono::seconds(2),3,3,128});CHECK(!overflow.consume_work(UINT64_MAX));CHECK(overflow.status()==BudgetStatus::WorkQuotaExceeded);
 std::printf("execution_budget_tests: %d/%d passed (%d failed)\n",checks-failures,checks,failures);return failures?1:0;
}
