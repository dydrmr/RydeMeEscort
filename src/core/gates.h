// Locked fence gates and house doors in the passengers' way: unlocked while they walk to the car, and after the drop-off
// to their spot (they push them open themselves), then shut and given their own lock back. The game doesn't say which door is in the way, so it goes
// by distance: see gates.cpp.
#pragma once
#include <vector>

#include "game.h"

namespace gates {

struct Walker {
    game::PedHandle ped;
    game::Position at;
    game::Position to;     // the car, or their spot
    bool leaving = false;  // dropped off, on their way to their spot
};

// Every frame, also between rydes: WALKERS are the passengers on foot on their way. A door is shut once none are left of
// those it was unlocked for: the ones coming to the car and the ones leaving count apart, as a pickup can begin while the
// last passengers still walk.
// Returns those to send on their way again: they have stood still for a while, far from where they are going. What is
// around them goes to the log, and for a few seconds they walk through any loose object there, door or not.
std::vector<game::PedHandle> update(const std::vector<Walker>& walkers);

}  // namespace gates
