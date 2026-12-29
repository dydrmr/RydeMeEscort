// Passengers after the fare is over: walk to a spot, maybe sit, wait, then become ordinary pedestrians.
#pragma once
#include <cstdint>
#include <vector>

#include "game.h"

namespace departures {

// One party. Without a spot (nowhere recorded) they are let go at once. STAY: how long they wait at the spot before
// being let go (0: as soon as they get there).
void add(const std::vector<game::PedHandle>& peds, const game::Position* spot, float spotHeading,
         std::uint64_t stay = 20000);
// Someone whose ride was cancelled: walks DISTANCE metres away from the car (from FROM, straight out past where they
// stand), still the player's friend and deaf to the world, and is let go only there: let go beside the car, a
// passenger who just got out may try to take it back.
void walkAway(const game::PedHandle& ped, const game::Position& from, float distance = 18);
void update();
void releaseAll();
// Those still walking to their spot (not the cancelled ones, who only walk away).
struct OnFoot {
    game::PedHandle ped;
    game::Position at, spot;
};
std::vector<OnFoot> onFoot();
void sendOn(const game::PedHandle& ped);  // to the spot again: one who stopped on the way

}  // namespace departures
