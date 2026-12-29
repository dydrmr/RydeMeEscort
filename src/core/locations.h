// The locations: taxi stops and the ped spawn points that belong to each. The list built into the .asi, or a
// RydeMeEscortLocations.json beside it, which replaces the whole list.
#pragma once
#include <string>
#include <vector>

#include "game.h"

namespace locations {

struct Pose {
    game::Position position;
    float heading;  // radians, as the game gives it
};

struct Location {
    std::string name;
    std::vector<std::string> types;
    int wealth = 0;  // 0..3: the LEAST wealth of the passengers picked up here (0: anyone; 2: High or Max only)
    Pose stop;
    std::vector<Pose> pedSpawns;
    int line = 0;  // of its name in the file, from 1, as last read or written; 0: not in the file
};

const char* wealthName(int wealth);  // "Low", "Med", "High", "Max"
// A passenger's wealth at a location whose least is MINIMUM: from MINIMUM up to Max, as the city's riders are spread
// (Low 35%, Med 35%, High 20%, Max 10%, among the levels allowed). ROLL: 0..999.
int passengerWealth(int minimum, int roll);

// The list in use, as last loaded.
const std::vector<Location>& all();
// Goes up each time all() changes (a load or an edit).
int version();
// For the log: "N without passenger spots: Name (x, y, z); ..." (empty when every location has some).
std::string withoutSpots();

// Reads RydeMeEscortLocations.json; without one, the built-in list. False if the file can't be read or understood: then the
// built-in list is in use too, and the file is left alone.
bool load();
bool usingBuiltIn();         // all() is the built-in list
std::size_t builtInCount();
std::string loadProblem();   // after a load that failed: for the player and the log
// Why the last load, add or change failed: "line 12, column 5: syntax error ..." for a file with a mistake in it,
// "the file can't be opened", or "" when it worked.
const std::string& lastError();
// Every change re-reads the file first (keeping hand edits), then rewrites it. Without a file it makes one, with the
// built-in list in it. False, with nothing changed, if the file can't be read, understood or written.
bool add(const Location& location);
bool addSpawn(const Location& to, const Pose& spawn);
bool removeLastSpawn(const Location& from);

}  // namespace locations
