// What Ryders do while they wait at the pickup: on their phone, arms crossed, sunscreen at the beach ... Each is one of the
// game's own scenarios, which brings the phone, map or cigarette along. Cut short, it would drop it: it vanishes instead.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "game.h"

namespace waits {

struct Wait {
    const char* name;        // for the log and Debug=1
    std::uint32_t scenario;  // the game's id (ViceHook's menu/scenariolist.h, which has only those that start anywhere)
};
// Something to do at a place of these types at this hour, in this rain (0 to 1). Not one of TAKEN, what the others of
// the party do.
const Wait& choose(const std::vector<std::string>& types, int hour, float rain, const std::vector<const Wait*>& taken = {});
void begin(const game::PedHandle& ped, const std::vector<std::string>& types, int hour, float rain);
void finish(const game::PedHandle& ped);  // the car is here: cut it short. Asking again changes nothing
bool done(const game::PedHandle& ped);    // free to walk: finished, or never doing anything
void forget(const game::PedHandle& ped);  // they get other orders, which end it
void forgetAll();
void update();     // every frame
void drawNames();  // for Debug=1: what they do, over each Ryder

}  // namespace waits
