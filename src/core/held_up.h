// Whether the player's car stands at a red light or behind another car. Meanwhile a ryde's late timer runs slower
// The rules and distances are those of the Wait Your Turn mod (src/core/scene.cpp), driven in game.
#pragma once
#include <cstdint>
#include <vector>

#include "game.h"

namespace heldup {

constexpr float kStopSpeed = 1.0f, kGoSpeed = 2.0f;  // m/s: standing below the first, until faster than the second
constexpr float kLane = 1.8f;                        // how far to the side a car's middle may be and still be in the lane
constexpr float kNextLanes = 5.5f;                   // and in the lanes beside it
constexpr float kAhead = 14.0f;                      // a car in front counts up to here, middle to middle
constexpr float kWitnesses = 25.0f;                  // drivers held at a red light this near say something about ours
constexpr std::uint64_t kSlowdown = 6;               // this many seconds held up count as one

enum class Why { No, RedLight, CarAhead };
const char* name(Why why);

// The part of WAITED (ms) that doesn't count towards being late.
constexpr std::uint64_t forgiven(std::uint64_t waited) { return waited - waited / kSlowdown; }

// STANDING: whether it stood at the last look. Updated.
bool stands(float speed, bool& standing);
// Why a standing car waits. FORWARD: the way it faces.
Why look(const game::Position& at, const game::Position& forward, const std::vector<game::NearCar>& cars, game::Light light);

}  // namespace heldup
