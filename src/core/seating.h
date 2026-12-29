// Who sits where, and where to stand to get in there by the right door.
#pragma once
#include <vector>

#include "game.h"

namespace seating {

// One passenger takes the nearer rear door. Two take a rear door each; with three, one goes in front.
std::vector<game::Seat> assign(const game::Position& car, float heading, const std::vector<game::Position>& peds);
game::Position doorPoint(const game::Position& car, float heading, game::Seat seat);

}  // namespace seating
