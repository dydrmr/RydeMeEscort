// The 3D chevrons. Each frame the mission says where they should be; this makes, moves and
// removes the game's markers to match.
#pragma once
#include "game.h"

namespace markers {

constexpr int kSlots = 4;  // 0: the target, 1-3: passengers

// The chevrons bob and turn. enable(false) removes them.
void enable(bool on);
void begin();  // start of a frame
void show(int slot, const game::Position& above, float scale);  // above: where the chevron floats
void end();    // moves the wanted ones, removes the rest

}  // namespace markers
