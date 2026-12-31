// Remarks: short lines in the game's own recordings. A Ryder's to the driver: hello, goodbye, and what a bump or a crash
// makes them say; the driver's (the player's character) to a Ryder: hello and goodbye. Which line is picked at random
// among those the voice has.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "game.h"

namespace remarks {

using Names = std::vector<const char*>;  // names of the game's lines, or "#1EDC3A76": the number of one whose name isn't known

enum class Jolt { Bump, Crash };

Names hellos(const std::string& driver);  // DRIVER: game::playerCharacter()
Names goodbyes(int stars);                // the ryde's stars, 1 to 5
Names toJolt(Jolt jolt);
Names toTheft();                          // the driver leaves with their luggage
// The driver's own. Not all of them are in both voices: Jason has no goodbye for a woman, for one.
Names driverHellos();
Names driverGoodbyes(int stars, bool toMan);  // none for 3 stars
Names driverAfterCrash();
std::uint32_t lineOf(const char* name);

// PED says one of NAMES after a random pause of up to PAUSE ms, once they are done with what they are saying. WHAT is for the log.
void say(const game::PedHandle& ped, const Names& names, int pause, const std::string& what);
// The driver to TO, PAUSE ms from now, once TO is done with what they are saying.
void driverSays(const game::PedHandle& to, const Names& names, int pause, const std::string& what);
// All of PEDS, each their own line at their own moment, breaking off what they are saying. A bump and a crash that come
// together are one crash.
// After a crash the driver says something too, once all of them are done.
void react(const std::vector<game::PedHandle>& peds, Jolt jolt);
// PED at the driver who leaves with their suitcase: at once, in place of anything else they were about to say or saying.
void outrage(const game::PedHandle& ped);
void update();    // every frame
bool any();       // one is due or being said (a reaction; the others: due)
bool reacting();  // to a jolt, or just did: conversations wait
void forget();    // no more reactions: the ryde is off

}  // namespace remarks
