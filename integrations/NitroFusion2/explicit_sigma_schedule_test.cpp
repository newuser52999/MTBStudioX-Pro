// Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
#include "explicit_sigma_schedule.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
unsigned checks{};
void check(bool ok, const char* label) {
    ++checks;
    if (!ok) { std::cerr << "FAIL: " << label << '\n'; std::exit(EXIT_FAILURE); }
}
}
int main() {
    using namespace mtb::nitrofusion2;
    static_assert(make_explicit_sigma_schedule(*make_schedule(1, false))->sigmas[1] == 0.0f);
    const double expected[4][5] = {
        {1, 0, 0, 0, 0},
        {1, 6.0/7.0, 0, 0, 0},
        {1, 16.0/17.0, 4.0/5.0, 0, 0},
        {1, 27.0/28.0, 9.0/10.0, 3.0/4.0, 0}
    };
    for (std::uint32_t n = 1; n <= 4; ++n) {
        for (const bool lora : {false,true}) {
            const auto raw = make_schedule(n,lora);
            const auto out = make_explicit_sigma_schedule(*raw);
            check(out.has_value(), "canonical accepted");
            check(out->step_count == n, "logical step count");
            check(out->requires_stepwise_lora == (lora && n > 1), "variable adapter gate");
            for (std::uint32_t i = 0; i < 5; ++i) {
                check(std::abs(static_cast<double>(out->sigmas[i]) - expected[n-1][i]) < 2e-7,
                      "explicit shifted sigma");
                if (i > 0 && i <= n)
                    check(out->sigmas[i-1] > out->sigmas[i], "strict terminal-inclusive ordering");
                if (i < 4) check(out->dedistill_scale[i] == raw->steps[i].dedistill_scale,
                                 "adapter scale preserved");
            }
            check(out->sigmas[n] == 0.0f, "terminal zero not extra evaluation");
        }
    }
    auto bad = *make_schedule(2,true);
    bad.steps[1].raw_sigma = 6.0/7.0;
    check(!make_explicit_sigma_schedule(bad), "reject already shifted schedule");
    bad = *make_schedule(2,true); bad.steps[0].dedistill_scale = 0.4;
    check(!make_explicit_sigma_schedule(bad), "reject noncanonical adapter");
    bad = *make_schedule(2,true); bad.steps[3].raw_sigma = 0.1;
    check(!make_explicit_sigma_schedule(bad), "reject extra inactive entry");
    bad = *make_schedule(2,false); bad.scheduler_shift = 0;
    check(!make_explicit_sigma_schedule(bad), "reject bad shift");
    bad = *make_schedule(2,false); bad.steps[0].raw_sigma = std::numeric_limits<double>::quiet_NaN();
    check(!make_explicit_sigma_schedule(bad), "reject NaN");
    bad = *make_schedule(2,false); bad.classifier_free_guidance = 1;
    check(!make_explicit_sigma_schedule(bad), "reject wrong guidance convention");
    bad = *make_schedule(2,false); bad.step_count = 0;
    check(!make_explicit_sigma_schedule(bad), "reject zero count");
    bad.step_count = std::numeric_limits<std::uint32_t>::max();
    check(!make_explicit_sigma_schedule(bad), "reject out of range count");
    std::cout << "PASS: " << checks << " explicit sigma checks\n";
}
