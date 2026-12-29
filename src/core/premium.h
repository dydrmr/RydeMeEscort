// Premium Escort: in an expensive car in good condition, Ryders who can afford it pay a "Premium
// service charge" on top of the fare, and are harder to please. The car counts by the price the game sells it for
// (game::carPrice), from PremiumCarPrice in the ini.
#pragma once
#include <cstdint>

namespace premium {

constexpr float kShare = 0.5f;            // the charge, of the base fare (never of surge or fees)
constexpr float kStrictness = 1.25f;      // x the points off for everything that goes wrong on a premium ryde
constexpr float kGoodCondition = 0.85f;   // tips::carCondition at the request: a few scratches or some dust are fine
constexpr float kStillPremium = 0.7f;     // and as they get in: a scrape on the way to the pickup doesn't lose the charge
constexpr int kLeastWealth = 1;           // Ryders of wealth 0 pay the ordinary fare, as with a surge

// Buses, ambulances, trucks, building machines and boats: never premium, whatever they cost. ITEM: the game's id for the
// car in its price list.
bool workVehicle(std::uint32_t item);
// PRICE: dollars, below 0 when not known. CUTOFF: PremiumCarPrice, 0 = off. CONDITION: 0..1; LEAST: how much is needed.
bool qualifies(int price, std::uint32_t item, int cutoff, float condition, float least = kGoodCondition);
int charge(int fare);  // dollars, for a base fare

}  // namespace premium
