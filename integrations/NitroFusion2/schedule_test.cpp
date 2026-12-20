// Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
#include "schedule.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
unsigned checks = 0;
void check(bool ok, const char* description) {
    ++checks;
    if (!ok) {
        std::cerr << "FAIL: " << description << '\n';
        std::exit(EXIT_FAILURE);
    }
}
}

int main() {
    using mtb::nitrofusion2::make_schedule;
    static_assert(make_schedule(1, false)->scheduler_shift == 3.0);
    static_assert(!make_schedule(0, false));
    const double shifts[] = {3.0, 6.0, 8.0, 9.0};
    const double sigmas[][4] = {
        {1.0, 0.0, 0.0, 0.0},
        {1.0, 0.5, 0.0, 0.0},
        {1.0, 2.0 / 3.0, 1.0 / 3.0, 0.0},
        {1.0, 0.75, 0.5, 0.25}
    };
    const double weights[][4] = {
        {0.0, 0.0, 0.0, 0.0},
        {0.5, 0.0, 0.0, 0.0},
        {0.5, 0.6, 0.0, 0.0},
        {0.5, 0.6, 0.7, 0.0}
    };
    for (bool adapter : {false, true}) {
        for (std::uint32_t n = 1; n <= 4; ++n) {
            const auto plan = make_schedule(n, adapter);
            check(plan.has_value(), "valid count");
            check(plan->step_count == n, "step count");
            check(plan->scheduler_shift == shifts[n - 1], "upstream shift");
            check(plan->classifier_free_guidance == 0.0, "Diffusers guidance");
            for (std::uint32_t i = 0; i < 4; ++i) {
                check(std::abs(plan->steps[i].raw_sigma - sigmas[n - 1][i]) < 1e-15,
                      "raw sigma / inactive zero");
                check(plan->steps[i].dedistill_scale ==
                      (adapter ? weights[n - 1][i] : 0.0), "per-step LoRA");
                if (i > 0 && i < n) {
                    check(plan->steps[i].raw_sigma < plan->steps[i - 1].raw_sigma,
                          "descending scale");
                }
            }
            check(plan->steps[n - 1].dedistill_scale == 0.0, "last adapter off");
        }
        for (std::uint32_t bad : {0u, 5u, 1024u, std::numeric_limits<std::uint32_t>::max()}) {
            check(!make_schedule(bad, adapter), "reject invalid count");
        }
    }
    std::cout << "PASS: " << checks << " schedule checks\n";
}
