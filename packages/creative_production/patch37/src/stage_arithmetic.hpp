#pragma once
#include <cfenv>

namespace mtbx::production::detail {
// A worker may arrive with rounding or exception flags left by another
// operation. Run stage arithmetic in the default environment and return
// the caller's thread-local state even on rejection or stack unwinding.
class StageArithmetic final {
 std::fenv_t saved_{};
 bool captured_;
 bool ready_;
public:
 StageArithmetic() noexcept:
  captured_(std::fegetenv(&saved_)==0),
  ready_(captured_&&std::fesetenv(FE_DFL_ENV)==0&&std::fegetround()==FE_TONEAREST) {}
 StageArithmetic(const StageArithmetic&)=delete;
 StageArithmetic& operator=(const StageArithmetic&)=delete;
 ~StageArithmetic() { if(captured_) (void)std::fesetenv(&saved_); }
 explicit operator bool() const noexcept { return ready_; }
};
} // namespace mtbx::production::detail
