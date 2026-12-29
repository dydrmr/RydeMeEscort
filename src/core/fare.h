// Money: the price of a ride, its ETA, and what a rough ride costs. Tips are in tips.h.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace fare {

struct Quote {
    int price;                 // dollars, without tip
    std::uint64_t etaMs;       // the ride's fair time: the road distance at AverageSpeed, plus 20% slack
    int surge = 0;             // dollars on top of the price at busy times (surge.h); no tip is due on it
    struct Fee { std::string label; int amount; };
    std::vector<Fee> fees;     // flat charges ("Airport fee" $5, "Port fee" $5): paid in full, no tip on them
    int premium = 0;           // the premium service charge (premium.h): on top like surge, and no tip on it either
    int feeTotal() const;
};
// The flat fees for a ride between locations of these types: $5 "Airport fee" when either end is an airport
// (arrivals, departures or private), $5 "Port fee" when either end is a cruise terminal. Each at most once.
std::vector<Quote::Fee> fees(const std::vector<std::string>& fromTypes, const std::vector<std::string>& toTypes);
constexpr int kAirportFee = 5, kPortFee = 5;

struct Rates {
    float perMile = 20;
    float averageKmh = 48.28f;  // 30 mph
    float routeFactor = 1.5f;  // road distance per metre of straight line
};

Quote quote(float straightMetres, const Rates& rates);  // the straight line x routeFactor
Quote quoteRoad(float roadMetres, const Rates& rates);   // the driving distance itself

enum class Ride { Fine, Rough, Wreck };
// health values are 0..1, at pickup and at drop-off.
Ride judge(float healthAtPickup, float healthAtDropOff);

// What the passenger pays for the ride (fare, surge, premium service and fees; the tip is decided apart, tips.h): a rough ride cuts the
// fare, surge and premium service by the damage, the fees are paid in full.
int settle(const Quote& q, float healthAtPickup, float healthAtDropOff);

}  // namespace fare
