// Creating a ped takes several frames, so requests queue up for the spawning script
// and the rest of the mod carries on drawing and reacting while it works.
#pragma once
#include <cstdint>

#include "game.h"

namespace spawner {

struct Request {
    game::Position at;
    float heading;
    int wealth;
};
using Ticket = int;  // 0 is never used

enum class State { Pending, Ready, Failed };
struct Result {
    State state;
    game::PedHandle ped;
};

Ticket request(const Request& r);
// Ready and Failed are reported once; the ticket is then spent.
Result take(Ticket ticket);
void cancel(Ticket ticket);  // a ped that still arrives is let go
void reset();                // cancels everything
void update();               // call only from the spawning script

}  // namespace spawner
