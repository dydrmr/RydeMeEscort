// Shopping bags in the hands of the Ryders picked up at shops: one is made beside the ped, given to them the way the
// game has its own people carry things, and taken away at the car door (nobody can get in with one, as far as we know).
#pragma once
#include <string>
#include <vector>

#include "game.h"

namespace bags {

enum class Kind { None, Grocery, Shopping };
// By the types of the place they come from: a grocery or supermarket gives a grocery bag, also when it is retail as well;
// retail a shopping bag; any other place none.
Kind from(const std::vector<std::string>& types);
void give(const game::PedHandle& ped, Kind kind);  // makes one for them; takes a second or so, they should stand still
bool settled(const game::PedHandle& ped);  // nothing left to wait for: they hold it, it didn't work out, or none was asked for
bool holding(const game::PedHandle& ped);
bool stow(const game::PedHandle& ped);     // getting in: the bag disappears, but is still theirs; false when they had none
bool giveBack(const game::PedHandle& ped);  // out of the car: the stowed bag again, as give(); false when there is none
void take(const game::PedHandle& ped);     // the bag is gone for good
void takeAll();
void update();     // every frame
void drawNames();  // for Debug=1: the model's name over each Ryder who holds one
void spawnTick();  // call only from the spawning script

}  // namespace bags
