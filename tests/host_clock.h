// The clock of the host-side tests (Vst3Host, Vst3Zoo, ClapZoo)
#pragma once
#include <chrono>

using Clock = std::chrono::steady_clock;
inline double ms (Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli> (b - a).count(); }
