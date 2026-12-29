#include "surge.h"

#include <algorithm>
#include <cmath>

#include "random.h"

namespace surge {
namespace {

using categories::Category;
using categories::bit;

// Weekday commutes (Miami traffic is worst 7-9 am and 4-7 pm; US-1 from 6:30 to 9:30 am): busier in the evening.
float commute(int hour) {
    switch (hour) {
        case 6: case 9: return 1.2f;
        case 7: case 8: return 1.5f;
        case 15: case 19: return 1.25f;
        case 16: case 17: case 18: return 1.7f;
        default: return 1.0f;
    }
}

// Friday and Saturday nights: Miami parties later than any other US city (last call around 5 am).
float weekendNight(int hour) {
    if (hour == 22 || hour == 23) return 1.4f;
    if (hour <= 2) return 1.8f;
    if (hour <= 4) return 1.6f;
    return 1.0f;
}

}  // namespace

namespace {
float g_noise = kDefaultNoise;

std::uint32_t mix32(std::uint32_t x) {  // a quick integer hash (lowbias32)
    x ^= x >> 16, x *= 0x7FEB352Du, x ^= x >> 15, x *= 0x846CA68Bu, x ^= x >> 16;
    return x;
}
float knot(std::int64_t k, std::uint32_t seed) {  // -1 .. 1, the same for the same knot and seed
    return static_cast<float>(mix32(static_cast<std::uint32_t>(k) * 0x9E3779B1u ^ seed) & 0xFFFFFF) / 8388607.5f - 1;
}
}  // namespace

void setNoise(float amplitude) { g_noise = amplitude < 0 ? 0 : amplitude > 0.5f ? 0.5f : amplitude; }

float wobble(Profile area, std::uint64_t ms) {
    if (g_noise <= 0) return 1;
    constexpr double kPi = 3.14159265358979;
    const std::uint32_t seed = mix32(static_cast<std::uint32_t>(area) + 0x51EDu);
    const double t = static_cast<double>(ms) / 1000.0;  // seconds
    // Smooth noise: a random value every 90 s, eased (cosine) from one to the next.
    const double pos = t / 90.0;
    const auto k = static_cast<std::int64_t>(std::floor(pos));
    const float f = static_cast<float>((1 - std::cos((pos - static_cast<double>(k)) * kPi)) / 2);
    const float smooth = knot(k, seed) * (1 - f) + knot(k + 1, seed) * f;
    // Two slow waves, each area starting at its own point of them.
    const double p1 = (seed & 0xFFFF) / 65536.0 * 2 * kPi, p2 = (seed >> 16) / 65536.0 * 2 * kPi;
    const float waves = static_cast<float>(0.6 * std::sin(2 * kPi * t / 150.0 + p1) + 0.4 * std::sin(2 * kPi * t / 420.0 + p2));
    const float n = 0.5f * smooth + 0.5f * waves;  // -1 .. 1
    return 1 + g_noise * n;
}

bool weekendEvening(int day, int hour) { return (day == 5 || day == 6 || day == 0) && hour >= 19 && hour <= 23; }

Event eventAt(int day, int hour, bool beachWeather) {
    const bool satSun = day == 0 || day == 6;
    if (weekendEvening(day, hour)) return Event::WeekendEvening;
    if (satSun && beachWeather && hour >= 10 && hour < 16) return Event::BeachDay;
    if (satSun && hour >= 7 && hour < 12) return Event::CruiseDay;
    if (!satSun && ((hour >= 7 && hour < 9) || (hour >= 17 && hour < 19))) return Event::RushHour;
    if ((day == 5 || day == 0) && ((hour >= 6 && hour < 10) || (hour >= 16 && hour < 21))) return Event::AirportRush;
    return Event::None;
}

bool beachWeather(const std::string& type, float rain) {
    if (rain > kLightRain) return false;
    std::string t = type;
    for (char& c : t)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    for (const char* bad : {"rain", "thunder", "storm", "drizzle", "shower", "overcast", "fog", "smog", "mist", "hurricane",
                            "snow", "blizzard"})
        if (t.find(bad) != std::string::npos) return false;
    return true;
}

float rainDemand(float rain) {
    if (!(rain > kLightRain)) return 0;  // light rain (and a bad reading) changes nothing
    return (std::min(rain, 1.0f) - kLightRain) / (1 - kLightRain) * kRainMost;
}

namespace {

// ---- The building blocks of an area's day: each a shape from 0 to 1 over the hours, by day of the week ----------

bool weekday(int day) { return day >= 1 && day <= 5; }
bool weekend(int day) { return day == 0 || day == 6; }

float pick(const float (&shape)[24], int hour) { return shape[((hour % 24) + 24) % 24]; }

// Going to work and coming home, Monday to Friday.
float amCommute(int day, int hour) {
    static const float s[24] = {0, 0, 0, 0, 0, 0, .4f, 1, 1, .5f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    return weekday(day) ? pick(s, hour) : 0;
}
float pmCommute(int day, int hour) {
    static const float s[24] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, .4f, .8f, 1, 1, .5f, 0, 0, 0, 0};
    return weekday(day) ? pick(s, hour) : 0;
}
float lunch(int day, int hour) {
    static const float s[24] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, .5f, 1, .8f, .3f, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    return weekday(day) ? pick(s, hour) : 0;
}
// Shops, galleries, sights: busier at weekends.
float daytime(int day, int hour) {
    static const float s[24] = {0, 0, 0, 0, 0, 0, 0, 0, 0, .4f, 1, 1, 1, 1, 1, 1, 1, 1, .6f, .3f, 0, 0, 0, 0};
    return pick(s, hour) * (weekend(day) ? 1.3f : 1);
}
// Going out to eat: busier on Friday and Saturday.
float dining(int day, int hour) {
    static const float s[24] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, .3f, .6f, 1, 1, .8f, .4f, .15f};
    return pick(s, hour) * (day == 5 || day == 6 ? 1.25f : 1);
}
// Bars and clubs. A night belongs to the day it started (Saturday 1 am is Friday night): Friday and Saturday nights
// in full, Thursday nearly half, Sunday and the rest a quarter or so.
float nightlife(int day, int hour) {
    static const float s[24] = {1, 1, .9f, .6f, .3f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, .25f, .5f, .8f};
    const int night = hour < 5 ? (day + 6) % 7 : day;
    const float weight = night == 5 || night == 6 ? 1.0f : night == 4 ? 0.45f : night == 0 ? 0.3f : 0.25f;
    return pick(s, hour) * weight;
}
// Beach days: half as busy again at weekends.
float beach(int day, int hour) {
    static const float s[24] = {0, 0, 0, 0, 0, 0, 0, 0, 0, .3f, .7f, 1, 1, 1, 1, 1, 1, .6f, .3f, 0, 0, 0, 0, 0};
    return pick(s, hour) * (weekend(day) ? 1.5f : 1);
}
// Cruise ships: passengers off in the morning, on by mid-afternoon; Saturday and Sunday are the big days.
float cruise(int day, int hour) {
    static const float s[24] = {0, 0, 0, 0, 0, 0, .3f, .8f, 1, 1, 1, .8f, .8f, .8f, .8f, .5f, .2f, 0, 0, 0, 0, 0, 0, 0};
    return pick(s, hour) * (weekend(day) ? 1.5f : 0.7f);
}
// Flights: early morning to late evening; Friday and Sunday the busiest.
float flights(int day, int hour) {
    static const float s[24] = {.15f, 0, 0, 0, .2f, .6f, .9f, 1, 1, 1, .6f, .6f, .6f, .6f, .6f, .8f, 1, 1, 1, 1, 1, .8f, .5f, .3f};
    return pick(s, hour) * (day == 5 || day == 0 ? 1.2f : 1);
}

// Each area's mix: a base (its quiet level), then how much of each block it has.
struct Mix {
    float base, am, pm, lunch, daytime, dining, nightlife, beach, cruise, flights;
};
Mix mixOf(Profile p) {
    switch (p) {  //            base  am    pm    lunch day   dine  night beach cruise flights
        case Profile::NightlifeBeach: return {.80f, 0, 0, 0, .15f, .45f, 1.2f, .35f, 0, 0};
        case Profile::QuietBeach:     return {.80f, .1f, .1f, 0, .1f, .3f, .3f, .3f, 0, 0};
        case Profile::BeachTown:      return {.80f, .1f, .1f, 0, .1f, .35f, .6f, .25f, 0, 0};
        case Profile::Business:       return {.75f, .6f, .8f, .35f, .1f, .3f, .35f, 0, 0, 0};
        case Profile::Arts:           return {.75f, 0, 0, .1f, .3f, .4f, .9f, 0, 0, 0};
        case Profile::Design:         return {.80f, 0, 0, .1f, .5f, .45f, .2f, 0, 0, 0};
        case Profile::Cultural:       return {.80f, 0, 0, .15f, .2f, .5f, .6f, 0, 0, 0};
        case Profile::Waterfront:     return {.80f, 0, 0, .1f, .45f, .4f, .3f, 0, 0, 0};
        case Profile::Village:        return {.80f, .2f, .15f, .1f, .2f, .45f, .35f, 0, 0, 0};
        case Profile::Civic:          return {.80f, .4f, .5f, .2f, .2f, 0, 0, 0, 0, 0};
        case Profile::UpscaleMixed:   return {.80f, .4f, .5f, .2f, .1f, .3f, .15f, 0, 0, 0};
        case Profile::Residential:    return {.75f, .5f, .3f, 0, 0, .1f, .15f, 0, 0, 0};
        case Profile::WealthyIslands: return {.70f, .15f, .1f, 0, .1f, .3f, .2f, 0, 0, 0};
        case Profile::Golf:           return {.70f, .2f, .15f, 0, .25f, .15f, 0, 0, 0, 0};
        case Profile::Port:           return {.55f, 0, 0, 0, 0, 0, 0, 0, 1.2f, 0};
        case Profile::Airport:        return {.80f, 0, 0, 0, 0, 0, 0, 0, 0, .8f};
        case Profile::Suburban:       return {.70f, .45f, .35f, .05f, .1f, .15f, .1f, 0, 0, 0};
        case Profile::Keys:           return {.65f, 0, 0, 0, .15f, .35f, .35f, .25f, 0, 0};
        case Profile::Rural:          return {.55f, .15f, .15f, 0, .05f, .1f, .05f, 0, 0, 0};
        case Profile::Generic: break;
    }
    return {1, 0, 0, 0, 0, 0, 0, 0, 0, 0};
}

float genericDemand(int day, int hour, categories::Set pickup, float rain) {
    const bool weekday = day >= 1 && day <= 5;
    // A night belongs to the day it started: Saturday 1 am is still Friday night.
    const bool friSatNight = ((day == 5 || day == 6) && hour >= 22) || ((day == 6 || day == 0) && hour < 5);
    const bool nightlife = (pickup & (bit(Category::Bar) | bit(Category::StripClub) | bit(Category::Entertainment))) != 0;
    float d = 1.0f;
    if (weekday && !(day == 5 && hour >= 19)) d = std::max(d, commute(hour));
    if (friSatNight) d = std::max(d, weekendNight(hour) * (nightlife ? 1.2f : 1.0f));
    else if (nightlife && (hour >= 23 || hour < 4)) d = std::max(d, 1.2f);  // a club letting out on a weeknight
    if (pickup & bit(Category::AirportArrive)) d += 0.15f;  // a plane landing: a queue at the pickup
    if (weekendEvening(day, hour)) d += kWeekendEvening;
    d += rainDemand(rain);  // nobody wants to walk or wait for a bus in a downpour: on top of the time of day
    return d;
}

}  // namespace

const char* profileName(Profile p) {
    switch (p) {
        case Profile::Generic: return "City";
        case Profile::NightlifeBeach: return "Nightlife beach";
        case Profile::QuietBeach: return "Quiet beach";
        case Profile::BeachTown: return "Beach town";
        case Profile::Business: return "Business";
        case Profile::Arts: return "Arts";
        case Profile::Design: return "Design";
        case Profile::Cultural: return "Cultural";
        case Profile::Waterfront: return "Waterfront";
        case Profile::Village: return "Village";
        case Profile::Civic: return "Civic";
        case Profile::UpscaleMixed: return "Upscale mixed";
        case Profile::Residential: return "Residential";
        case Profile::WealthyIslands: return "Wealthy islands";
        case Profile::Golf: return "Golf";
        case Profile::Port: return "Port";
        case Profile::Airport: return "Airport";
        case Profile::Suburban: return "Suburban";
        case Profile::Keys: return "Keys";
        case Profile::Rural: return "Rural";
    }
    return "?";
}

bool profileFrom(const std::string& name, Profile& out) {
    const auto lower = [](std::string s) {
        for (char& c : s)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        return s;
    };
    for (int i = 0; i <= static_cast<int>(Profile::Rural); i++)
        if (lower(profileName(static_cast<Profile>(i))) == lower(name)) {
            out = static_cast<Profile>(i);
            return true;
        }
    return false;
}

float demand(int day, int hour, categories::Set pickup, float rain) { return genericDemand(day, hour, pickup, rain); }

float demand(int day, int hour, Profile area, categories::Set pickup, float rain) {
    if (area == Profile::Generic) return genericDemand(day, hour, pickup, rain);
    const Mix m = mixOf(area);
    float d = m.base + m.am * amCommute(day, hour) + m.pm * pmCommute(day, hour) + m.lunch * lunch(day, hour) +
              m.daytime * daytime(day, hour) + m.dining * dining(day, hour) + m.nightlife * nightlife(day, hour) +
              m.beach * beach(day, hour) + m.cruise * cruise(day, hour) + m.flights * flights(day, hour);
    // The pickup itself: a bar or club letting out on a big night, a plane landing.
    if (pickup & (bit(Category::Bar) | bit(Category::StripClub) | bit(Category::Entertainment))) d += 0.3f * nightlife(day, hour);
    if (pickup & bit(Category::AirportArrive)) d += 0.15f;
    const bool goingOut = area != Profile::Airport && area != Profile::Port && area != Profile::Rural;
    if (goingOut && weekendEvening(day, hour)) d += kWeekendEvening;
    return d + rainDemand(rain);
}

float multiplier(float demand, float max) {
    float m = 1.0f;
    if (demand <= 1.0f) {
        if (rnd::between(1, 100) <= 6) m = 1.1f + 0.1f * static_cast<float>(rnd::between(0, 2));  // a game, a concert
    } else {
        const int chance = static_cast<int>(std::min(90.0f, (demand - 1) * 140));  // % of busy requests that surge
        if (rnd::between(1, 100) <= chance) m = 1 + (demand - 1) * static_cast<float>(rnd::between(60, 130)) / 100;
    }
    m = std::round(m * 10) / 10;  // shown as 1.3x, 1.8x ...
    if (m <= 1.0f) return 1.0f;
    return std::min(std::max(m, 1.1f), std::max(max, 1.1f));
}

int surcharge(int price, float m) { return m <= 1.0f ? 0 : static_cast<int>(std::lround(static_cast<float>(price) * (m - 1))); }

}  // namespace surge
