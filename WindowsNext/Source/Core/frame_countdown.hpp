#pragma once
// Gameplay timers that count down (or up) in frame steps. Subtracting dt each
// frame leaves rounding residue: 0.3 s at 1/60 s a step leaves about 1e-16 s,
// so a timer meant to last 18 frames lasted 19, and which timers ran over
// depended on the frame rate. Anything within a microsecond of done is done.
// No gameplay timer is set to less than a microsecond, so nothing real is lost.
namespace mtb::gameplay {

inline constexpr double timer_finished_below=1e-6;

// Time left after one step; 0 once under a microsecond.
inline double count_down(double seconds,double dt) {
 const double left=seconds-dt;
 return left<timer_finished_below?0.0:left;
}

// True once a timer counting up has reached its length, give or take the
// same microsecond.
inline bool reached(double elapsed,double length) {
 return elapsed>=length-timer_finished_below;
}

} // namespace mtb::gameplay
