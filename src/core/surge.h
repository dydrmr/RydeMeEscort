// Surge pricing: busy times make fares dearer, as RydeMe (like Uber and Lyft) does when riders outnumber drivers.
// Real apps measure demand live per area; here it comes from Miami's busy times (see surge.cpp).
#pragma once
#include <cstdint>
#include <string>

#include "categories.h"

namespace surge {

// What kind of place an area is, for its demand through the day and the week (areas.cpp says which area is which,
// after its real Miami counterpart). Generic: the city-wide curve (rush hours, Friday and Saturday nights).
enum class Profile {
    Generic,         // the city-wide curve: areas without a profile of their own
    NightlifeBeach,  // Ocean Beach (South Beach): beach days, evenings, and above all weekend nights
    QuietBeach,      // Washington Beach, Vinewood Beach: hotels and beach, calmer nights
    BeachTown,       // the rest of Vice Beach
    Business,        // Downtown (Downtown Miami, Brickell): weekday rush hours and lunch, quiet weekends
    Arts,            // Stockyard (Wynwood): galleries by day, bars late, weekends
    Design,          // Decor District (Design District): shops by day, dinner, weekends
    Cultural,        // Little Cuba (Little Havana): lunch, dinner, Calle Ocho nights
    Waterfront,      // Bayside (Bayside Marketplace): sightseeing, shops and dinner, weekends
    Village,         // Peacock Bay (Coconut Grove): dining and some nightlife, a little commuting
    Civic,           // Rockridge (civic and medical blocks): weekday working hours
    UpscaleMixed,    // Tequesta: homes and offices, weekday rush hours
    Residential,     // La Perle, Crosstown, Balsero, Salton, Southside: people heading out in the morning
    WealthyIslands,  // Starfish, Waxman, Dalton, Catalan and Gloriana Keys, Tequesta Retreat: few, mostly evenings
    Golf,            // Leaf Links: homes and golf, daytime on weekends
    Port,            // port vc (PortMiami): cruise mornings and middays, busiest on weekends
    Airport,         // VCIA: flights from early morning to late evening, Fridays and Sundays busiest
    Suburban,        // towns (Waning Sands, Belville, Millport, Ambrosia, Port Gellhorn ...): rush hours, little else
    Keys,            // the Leonida Keys: tourists, dinner and evenings
    Rural,           // swamp, farmland, small islands: rarely busy
};
const char* profileName(Profile profile);
// The profile of that name ("Suburban", in any case); false when there is none.
bool profileFrom(const std::string& name, Profile& out);

// How busy it is for a pickup: 1 = normal, more is busier. day: 0 Sunday ... 6 Saturday; hour 0-23; AREA: the
// pickup's area; PICKUP: its location types (nightlife and airport arrivals add to it); rain: the rain level, 0 (dry)
// to 1 (pouring). Below 1 at quiet times in quiet areas.
float demand(int day, int hour, Profile area, categories::Set pickup, float rain = 0);
// The same for the city-wide curve (Profile::Generic).
float demand(int day, int hour, categories::Set pickup, float rain = 0);
// A slow wobble on an area's demand, as real surge zones rise and fall minute to minute: a factor around 1, within
// 1 +- the ini's SurgeNoise (default 0.2), from smooth random noise (a new value every 90 s, eased between) and two
// slow waves (2.5 and 7 minutes). Each area wobbles on its own. MS: the game's clock in milliseconds (real time).
float wobble(Profile area, std::uint64_t ms);
void setNoise(float amplitude);  // 0 (off) .. 0.5
constexpr float kDefaultNoise = 0.2f;

// The demand rain adds: nothing up to kLightRain, then rising to kRainMost at 1.
constexpr float kLightRain = 0.1f, kRainMost = 0.6f;
float rainDemand(float rain);
// Friday, Saturday and Sunday from 7 pm to midnight: everybody is going out, and demand() adds kWeekendEvening nearly
// everywhere (not at the airport, the port and in the wild). Home shows a notice meanwhile.
constexpr float kWeekendEvening = 0.3f;
bool weekendEvening(int day, int hour);
// The busy time Home tells of, one at a time: where two overlap, the one listed first here. Their demand is in the areas'
// own days (surge.cpp), but for the weekend evening's.
enum class Event {
    None,
    WeekendEvening,  // above
    BeachDay,        // Saturday and Sunday 10 am to 4 pm, when BEACHWEATHER: more rides to and from the beaches too (dispatch.h)
    CruiseDay,       // Saturday and Sunday 7 am to noon
    RushHour,        // Monday to Friday 7 to 9 am and 5 to 7 pm
    AirportRush,     // Friday and Sunday 6 to 10 am and 4 to 9 pm
};
Event eventAt(int day, int hour, bool beachWeather);
// No beach weather: more than light rain, or a type (game::WeatherText::state) known to be grey or wet. The names of GTA
// VI's types aren't all known, so an unknown one is fine as long as it's dry.
bool beachWeather(const std::string& type, float rain);
// A multiplier for that demand: 1.0 (no surge) or 1.1 and up in steps of 0.1, at most MAX. Random: not every busy
// hour surges, and how much varies, as on the real apps.
float multiplier(float demand, float max);
// The surcharge in dollars on a fare of PRICE at multiplier M.
int surcharge(int price, float m);

}  // namespace surge
