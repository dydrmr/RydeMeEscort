// Bags and luggage in the Ryders' hands: shopping bags from shops, suitcases and duffle bags to and from airports and
// hotels, briefcases from offices. One is made beside the ped, given to them the way the game has its own people carry
// things (or fixed to their hand by us), and taken away at the car door (nobody can get in with one: they swing it
// about). Suitcases go in the trunk instead, where the car has one (mission.cpp).
#pragma once
#include <string>
#include <vector>

#include "game.h"
#include "locations.h"

namespace bags {

enum class Kind { None, Grocery, Shopping, Suitcase, Briefcase, Duffle };
// Of 100 Ryders, each on their own: how many carry one, where there is a reason to.
struct Chances {
    int shopping = 60;    // from a shop
    int luggage = 70;     // to or from an airport or a cruise, or to a hotel; and hotel guests to a marina (always a duffle bag)
    int goingHome = 25;   // hotel guests to a house or an apartment: many are only visiting
    int briefcase = 70;   // from an office, or to one from a home, an airport, a cruise or a hotel
    int duffle = 25;      // of those with luggage: a duffle bag, not a suitcase
};
extern Chances chances;
// By the types of the place they come from: a grocery or supermarket gives a grocery bag, also when it is retail as well;
// retail a shopping bag; any other place none.
Kind from(const std::vector<std::string>& types);
Kind roll(const locations::Location& pickup, const locations::Location& destination);  // what this Ryder has with them
bool isLuggage(const std::vector<std::string>& types);  // a place people go to or come from with luggage
void give(const game::PedHandle& ped, Kind kind);  // makes one for them; takes a second or so, they should stand still
bool settled(const game::PedHandle& ped);  // nothing left to wait for: they hold it, it didn't work out, or none was asked for
bool holding(const game::PedHandle& ped);
bool isSuitcase(const game::PedHandle& ped);  // theirs is one, in hand or put away: it goes in the trunk
bool stow(const game::PedHandle& ped);     // getting in: the bag disappears, but is still theirs; false when they had none
bool giveBack(const game::PedHandle& ped);  // out of the car: the stowed bag again, as give(); false when there is none
void take(const game::PedHandle& ped);     // the bag is gone for good
void takeAll();
void update();     // every frame
void drawNames();  // for Debug=1: the model's name over each Ryder who holds one
void spawnTick();  // call only from the spawning script

}  // namespace bags
