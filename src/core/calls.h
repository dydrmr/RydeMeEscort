// A phone call: one Ryder alone on board talks to someone on the phone, and only their side is heard: the teller's half of
// one of the game's stories (stories.h), or a generic call put together from short lines at random, with pauses while the
// other end speaks. Their phone rings and they answer it, or
// they dial and wait until it's picked up.
#pragma once
#include <cstdint>
#include <string>

#include "game.h"

namespace calls {

bool can(const game::PedHandle& ped);  // the voice has something to say in one
enum class Way { Any, In, Out };  // Any: talk_plan.h's chances; else one that comes in, one they dial
// LEFTMS: the drive left, for as many lines as fit in it (at least one).
void begin(const game::PedHandle& ped, std::uint64_t leftMs, Way way = Way::Any);
void update(bool wait = false);  // every frame. WAIT: nothing said for now
void interrupt();  // the line being said is broken off, and the call goes on with the next one
void wrapUp();  // nearly there: the line being said is the last one
void stop();    // the phone goes away now
bool on();
const std::string& now();  // for the debug window: "party scene, line 2 of 6", "over, 6 of 6 lines"

}  // namespace calls
