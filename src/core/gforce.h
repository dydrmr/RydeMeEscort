// G-forces in the car, for the debug window: the last five seconds on the car's own axes.
// X lateral (+ right), Y longitudinal (+ speeding up, - braking), Z vertical (1 g at rest: gravity included, as a
// passenger feels it). From the car's velocity, sampled every 50 ms and differenced, then turned onto the car's axes.
#pragma once
#include <cstdint>
#include <vector>

namespace gforce {

constexpr std::uint64_t kSampleMs = 50;
constexpr int kSamples = 100;  // 5 s

enum Axis { X, Y, Z };

void update();  // every frame (cheap when not in a car)
void reset();
bool recording();  // in a car now
// The last five seconds of one axis, oldest first (fewer at the start).
const std::vector<float>& history(Axis axis);
float speed();  // m/s at the last sample
std::uint64_t samples();  // how many samples so far: a new one when it goes up

// How rough a reading is, for its colour: 0 at or under its limit, 1 at "hard" (yellow),
// 2 at or over "violent" (red). Z is judged by its distance from 1 g.
// The bands are the ride score's (ridescore.h): green costs nothing, yellow is hard, red violent.
float severity(Axis axis, float g);
// Green to yellow to red for that severity (RGBA).
std::uint32_t colour(float severity);

}  // namespace gforce
