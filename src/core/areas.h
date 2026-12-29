// Which demand profile (surge.h) an area of the map has, after its real Miami counterpart: Ocean Beach is South
// Beach, Stockyard Wynwood, Little Cuba Little Havana, and so on (areas.cpp has the list).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "regions.h"
#include "surge.h"

namespace areas {

// The neighbourhood's profile if it has one (a district of ours without a type: the game's neighbourhood around it), else its city or town's, else Rural inside a county, else Generic.
surge::Profile profileOf(const regions::Area& area);
surge::Profile profileAt(float x, float y);

// Where it is busiest right now, of the neighbourhoods and the cities and towns that have a profile: its name (the
// game's) and its demand there now (with the rain and its own wobble), as surge::demand counts it for a plain pickup.
struct Hot {
    std::string name;
    float demand = 0;
};
Hot busiest(int day, int hour, float rain, std::uint64_t ms);
// Up to COUNT places surging now (surgeUpTo over 1), busiest first, of those whose middle is within RADIUS metres of
// X, Y; when none is that close, the busiest anywhere.
std::vector<Hot> surgingNear(int day, int hour, float rain, std::uint64_t ms, float x, float y, std::size_t count,
                             float radius, float max);
// The most a request there can surge at that demand, rounded to 0.1 (1.0: no surge), at most MAX.
float surgeUpTo(float demand, float max);

}  // namespace areas
