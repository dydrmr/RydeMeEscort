// Choosing fares from the saved locations.
#pragma once
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

#include "categories.h"
#include "locations.h"

namespace dispatch {

// How long a fare may be: the straight line between pickup and drop-off, in metres. 0 = no limit.
struct Limits {
    float minimum = 0, maximum = 0;
    bool operator==(const Limits& o) const { return minimum == o.minimum && maximum == o.maximum; }
};

constexpr int kAsAnyPlace = -1;  // airport departures / attractions / beaches are drawn like any other place
// On a beach day (surge::Event::BeachDay), for BEACHES below: the percentage of rides that start at a beach when there is
// one within kBeachReach metres of the player, and that go to one from anywhere else.
constexpr int kBeachDayPercent = 25;
constexpr float kBeachReach = 2000;

// What dispatch needs to know about the saved locations, worked out once per change of the list rather than on every
// request (thousands of locations): each location's types, and a grid of map squares for "is there a drop-off within
// the limits". It refers to ALL, which must stay put while the index is used.
class Index {
public:
    explicit Index(const std::vector<locations::Location>& all);
    const std::vector<locations::Location>& all() const { return all_; }
    categories::Set types(std::size_t i) const { return types_[i]; }
    bool anySpawns() const { return anySpawns_; }
    // Airline and cruise terminals, and who may ride to or from them; hotels, attractions and beaches (categories.h).
    enum Trip : unsigned char {
        kAirline = 1, kCruise = 2, kAirportPartner = 4, kCruisePartner = 8, kLodging = 16, kAttraction = 32,
        kBeach = 64
    };
    unsigned char trips(std::size_t i) const { return trips_[i]; }
    // Location I has at least one other location within the limits (remembered per limits).
    bool hasRide(std::size_t i, const Limits& limits) const;
    // Works out hasRide for every location now (at log-on), so no ride request pays for it.
    void prepare(const Limits& limits) const;

private:
    static constexpr float kCell = 250;  // metres
    static std::int64_t cellKey(int cx, int cy) { return (static_cast<std::int64_t>(cx) << 32) ^ static_cast<std::uint32_t>(cy); }
    bool searchRide(std::size_t i, const Limits& limits) const;

    const std::vector<locations::Location>& all_;
    std::vector<categories::Set> types_;
    std::vector<unsigned char> trips_;
    bool anySpawns_ = false;
    std::unordered_map<std::int64_t, std::vector<std::size_t>> grid_;
    int minCx_ = 0, maxCx_ = 0, minCy_ = 0, maxCy_ = 0;
    mutable Limits cachedFor_;
    mutable std::vector<signed char> hasRide_;  // -1 not known yet, 0 no, 1 yes
};

// A pickup for this hour, preferring one near the player. With limits, only a pickup that has a drop-off within them
// (if any location has one; otherwise the limits are ignored).
std::optional<locations::Location> pickup(const Index& index, const game::Position& player, int hour,
                                          const Limits& limits = {}, int beaches = kAsAnyPlace);
// A drop-off for this hour, a fair way from the pickup; within the limits when any location is.
// DEPARTURES: the percentage of rides that go to an airline terminal's departures, among those that could (a pickup
// that pairs with the airport, an hour when people fly out, a departures stop a fair way off and within the limits).
// ATTRACTIONS: the percentage of the hotel guests not flying out who go to an attraction, in the same way (6 am to
// midnight).
// BEACHES: the percentage of the rest who go to a beach, in the same way (6 am to 4 pm); not from another beach.
std::optional<locations::Location> destination(const Index& index, const locations::Location& from, int hour,
                                               const Limits& limits = {}, int departures = kAsAnyPlace,
                                               int attractions = kAsAnyPlace, int beaches = kAsAnyPlace);
// The same, building an index for this one call (tests, small lists).
std::optional<locations::Location> pickup(const std::vector<locations::Location>& all, const game::Position& player,
                                          int hour, const Limits& limits = {});
std::optional<locations::Location> destination(const std::vector<locations::Location>& all,
                                               const locations::Location& from, int hour, const Limits& limits = {},
                                               int departures = kAsAnyPlace, int attractions = kAsAnyPlace);
int passengerCount();  // 1 to 3
// Time between a drop-off and the next fare: 3 to 20 seconds, shorter when it is busy: DEMAND (surge.h) of 1 or less
// keeps it so, 1.8 and up makes it 2 to 8 seconds, scaled in between.
std::uint64_t nextFareWaitMs(float demand = 1);
// Whether a ride between these two may happen (airline and cruise terminals only with their partners).
unsigned char tripsOf(const locations::Location& l);
bool pairable(unsigned char from, unsigned char to);

}  // namespace dispatch
