// Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// API-contract test double, deliberately NOT a real inference backend.
// Compile against the unmodified pinned public stable-diffusion.h. Do not link
// the real backend into this unit test because these functions are fakes.
#include "sd_schedule_options.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <new>
#include <string_view>

namespace {
unsigned checks{}, calls{}, creates{}, frees{}, fail_at{};
bool fail_create{};
std::uint32_t expected_steps{};
std::array<float,5> expected_sigmas{};
void check(bool ok, const char* label) {
    ++checks;
    if (!ok) { std::cerr << "FAIL: " << label << '\n'; std::exit(EXIT_FAILURE); }
}
sd_status_t setter(unsigned sequence, const char* key, std::string_view want) {
    ++calls;
    check(calls == sequence && key && std::string_view(key) == want, "exact ordered option key");
    return calls == fail_at ? SD_STATUS_UNKNOWN_KEY : SD_STATUS_OK;
}
void reset() { calls=0; creates=0; frees=0; fail_at=0; fail_create=false; }
}
struct sd_opt { int dummy{}; };
extern "C" sd_img_gen_opt_t* sd_img_gen_opt_create(void) {
    ++creates;
    return fail_create ? nullptr : new(std::nothrow) sd_opt{};
}
extern "C" void sd_opt_free(sd_opt_t* p) {
    ++frees;
    delete p;
}
extern "C" sd_status_t sd_opt_set_floats(sd_opt_t* p, const char* key, const float* values, size_t count) {
    check(p && values && count == static_cast<std::size_t>(expected_steps)+1, "terminal-inclusive array size");
    for (std::size_t i=0; i<count; ++i) check(values[i] == expected_sigmas[i], "copied numeric sigma");
    return setter(1,key,"sample.sigmas");
}
extern "C" sd_status_t sd_opt_set_int(sd_opt_t* p, const char* key, int64_t value) {
    check(p && value == expected_steps, "logical count");
    return setter(2,key,"sample.steps");
}
extern "C" sd_status_t sd_opt_set_string(sd_opt_t* p, const char* key, const char* value) {
    check(p && value, "valid string option");
    if (calls == 2) {
        check(std::string_view(value) == "euler","Euler only");
        return setter(3,key,"sample.method");
    }
    check(std::string_view(value) == "disabled","disabled cache");
    return setter(5,key,"cache.mode");
}
extern "C" sd_status_t sd_opt_set_float(sd_opt_t* p, const char* key, double value) {
    check(p && value == 1.0, "positive-only backend CFG");
    return setter(4,key,"sample.guidance.txt_cfg");
}
int main() {
    using namespace mtb::nitrofusion2;
    for (std::uint32_t n=1;n<=4;++n) {
        reset();
        const auto plan = *make_schedule(n,false);
        expected_steps=n;
        expected_sigmas=make_explicit_sigma_schedule(plan)->sigmas;
        { const auto result=make_sd_schedule_options(plan);
          check(result.options && result.error==OptionsError::None, "success");
          check(creates==1 && frees==0 && calls==5, "caller owns complete handle"); }
        check(frees==1,"free once");
    }
    reset();
    expected_steps=1; expected_sigmas=make_explicit_sigma_schedule(*make_schedule(1,true))->sigmas;
    { const auto result=make_sd_schedule_options(*make_schedule(1,true));
      check(result.options && result.error==OptionsError::None, "single-step zero adapter permitted"); }
    check(frees==1,"single-step free");
    for (std::uint32_t n=2;n<=4;++n) {
        reset();
        const auto result=make_sd_schedule_options(*make_schedule(n,true));
        check(!result.options && result.error==OptionsError::StepwiseLoraUnsupported,"refuse variable LoRA");
        check(calls==0 && creates==0 && frees==0,"no side effects on refusal");
    }
    reset();
    auto bad=*make_schedule(1,false); bad.scheduler_shift=99;
    { const auto result=make_sd_schedule_options(bad);
      check(!result.options && result.error==OptionsError::InvalidSchedule,"invalid plan");
      check(creates==0 && calls==0,"reject before creation"); }
    reset();
    fail_create=true;
    { const auto result=make_sd_schedule_options(*make_schedule(1,false));
      check(!result.options && result.error==OptionsError::CreateFailed,"creation failure");
      check(calls==0 && frees==0,"no setter on null"); }
    expected_steps=2; expected_sigmas=make_explicit_sigma_schedule(*make_schedule(2,false))->sigmas;
    for (unsigned i=1;i<=5;++i) {
        reset(); fail_at=i;
        const auto result=make_sd_schedule_options(*make_schedule(2,false));
        check(!result.options && result.error==OptionsError::SetterFailed &&
              result.setter_status==SD_STATUS_UNKNOWN_KEY,"setter failure propagated");
        check(creates==1 && frees==1 && calls==i,"incomplete option handle freed, stop at failure");
    }
    std::cout << "PASS: " << checks << " API-contract checks (test double only)\n";
}
