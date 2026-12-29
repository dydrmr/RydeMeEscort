#include "hazards.h"

#include <cstdint>

#include "game.h"

namespace hazards {
namespace {

constexpr std::uint64_t kRelightAfterMs = 500;

bool there;            // at a stop now
bool ours;             // this stop's hazards are on because of the mod
bool relit;            // switched on a second time at this stop
std::uint64_t outAt;   // when the game was first seen to have put them out, 0 while they are on

void letGo() {
    ours = false;
    game::forgetHazards();
}

}  // namespace

void reset() {
    there = ours = relit = false;
    outAt = 0;
    game::forgetHazards();
}

void update(bool atStop) {
    game::HazardState s;
    if (atStop && !there) {
        relit = false;
        outAt = 0;
        if (!game::hazardState(s)) return;  // no car to ask yet: tried again next frame
        there = true;
        if (!s.on) ours = game::switchHazards(true);  // already on: the player's
        return;
    }
    if (!atStop) {
        if (ours && game::hazardState(s) && s.on) game::switchHazards(false);
        if (ours) letGo();
        there = false;
        return;
    }
    if (!ours) return;
    if (!game::hazardState(s)) {  // the car is gone
        letGo();
        return;
    }
    if (s.on) {
        outAt = 0;
        return;
    }
    // Out. The game's vehicle menu leaves the light held; the game was once seen to put it out by itself around starting
    // the engine, and then nothing holds it: switched on again, once a stop. Anything else is the player.
    if (s.held || s.indicator || relit) {
        game::log("hazards: switched off by someone else, left off at this stop");
        letGo();
        return;
    }
    if (!outAt) outAt = game::milliseconds();
    if (game::milliseconds() - outAt < kRelightAfterMs) return;
    game::log("hazards: the game put them out, on again");
    relit = true;
    outAt = 0;
    if (!game::switchHazards(true)) letGo();
}

}  // namespace hazards
