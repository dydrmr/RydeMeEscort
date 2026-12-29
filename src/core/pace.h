// How fast passengers go to the car, as a move blend ratio (1 walk, 2 run, 3 sprint).
// Below rain level 0.05 they walk, as always. From 0.05 the pace rises in step with the rain: a brisk walk in light
// rain, a run around 0.4, and from 0.75 a flat-out sprint. Never slower than their usual walk.
#pragma once

namespace pace {

constexpr float kWalk = 1.0f, kRun = 2.0f, kSprint = 3.0f;
constexpr float kDry = 0.05f;        // below this rain level they walk normally
constexpr float kSprintRain = 0.75f; // and from here they sprint

inline float forRain(float rain) {
    if (!(rain >= kDry)) return kWalk;  // dry, drizzle (or a bad reading)
    if (rain >= kSprintRain) return kSprint;
    return kWalk + (kSprint - kWalk) * (rain - kDry) / (kSprintRain - kDry);  // 0.4: a run
}

}  // namespace pace
