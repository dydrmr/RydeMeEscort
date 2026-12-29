#include "fare.h"

#include "categories.h"

#include <cmath>

namespace fare {
namespace {

constexpr float kBase = 6, kMilesPerKm = 0.621371f, kEtaSlack = 1.2f;
constexpr float kWreck = 0.75f, kRoughDamage = 0.015f;  // 15 of the game's 1000 health points

}  // namespace

Quote quote(float straightMetres, const Rates& rates) { return quoteRoad(straightMetres * rates.routeFactor, rates); }

Quote quoteRoad(float roadMetres, const Rates& rates) {
    const float km = roadMetres / 1000;
    const float ideal = km / (rates.averageKmh > 0 ? rates.averageKmh : 1) * 3600000;
    return {static_cast<int>(std::lround(kBase + km * kMilesPerKm * rates.perMile)),
            static_cast<std::uint64_t>(ideal * kEtaSlack), 0, {}, 0};
}

Ride judge(float healthAtPickup, float healthAtDropOff) {
    if (healthAtDropOff < kWreck) return Ride::Wreck;
    if (healthAtDropOff < healthAtPickup - kRoughDamage) return Ride::Rough;
    return Ride::Fine;
}

int Quote::feeTotal() const {
    int sum = 0;
    for (const Fee& f : fees) sum += f.amount;
    return sum;
}

std::vector<Quote::Fee> fees(const std::vector<std::string>& fromTypes, const std::vector<std::string>& toTypes) {
    bool airport = false, port = false;
    for (const auto* types : {&fromTypes, &toTypes})
        for (const std::string& t : *types) {
            airport = airport || categories::isAirport(t);
            port = port || categories::isCruise(t);
        }
    std::vector<Quote::Fee> out;
    if (airport) out.push_back({"Airport fee", kAirportFee});
    if (port) out.push_back({"Port fee", kPortFee});
    return out;
}

// A rough ride cuts the fare, surge and premium service by the damage; the fees are paid in full either way.
int settle(const Quote& q, float healthAtPickup, float healthAtDropOff) {
    const int price = q.price + q.surge + q.premium;
    if (judge(healthAtPickup, healthAtDropOff) == Ride::Fine) return price + q.feeTotal();
    return static_cast<int>(std::lround(static_cast<float>(price) * healthAtDropOff)) + q.feeTotal();
}

}  // namespace fare
