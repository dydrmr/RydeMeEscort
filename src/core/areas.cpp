#include "areas.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>

namespace areas {
namespace {

using P = surge::Profile;

struct Entry {
    const char* name;
    P profile;
};

// Neighbourhoods, with the real places they stand for (from the GTA VI location guides), or what they look
// like from where they are on the map.
const Entry kNeighbourhoods[] = {
    {"Ocean Beach", P::NightlifeBeach},    // South Beach, Ocean Drive
    {"Washington Beach", P::QuietBeach},   // the calmer beach north of it (Mid-Beach)
    {"Vinewood Beach", P::QuietBeach},     // a beach town north of the city (Hollywood Beach)
    {"Starfish Island", P::WealthyIslands},  // Star Island
    {"Waxman Island", P::WealthyIslands},    // the Venetian Islands
    {"Dalton Island", P::WealthyIslands},    // Fisher Island
    {"Leaf Links", P::Golf},                 // the golf course islands of Miami Beach
    {"Downtown", P::Business},               // Downtown Miami and Brickell
    {"Stockyard", P::Arts},                  // Wynwood
    {"Decor District", P::Design},           // the Design District
    {"Little Cuba", P::Cultural},            // Little Havana, Calle Ocho
    {"Bayside", P::Waterfront},              // Bayside Marketplace, the bayfront
    {"Peacock Bay", P::Village},             // Coconut Grove (Peacock Park)
    {"Rockridge", P::Civic},                 // civic blocks and the police station (the Civic Center)
    {"Tequesta", P::UpscaleMixed},           // south of Downtown along the bay
    {"Tequesta Retreat", P::WealthyIslands}, // its waterfront estates
    {"Catalan Key", P::WealthyIslands},      // Key Biscayne
    {"Gloriana Key", P::WealthyIslands},     // Virginia Key
    {"La Perle", P::Residential},            // Little Haiti
    {"Crosstown", P::Residential},           // Allapattah, Overtown
    {"Balsero", P::Residential},             // Hialeah way
    {"Salton", P::Residential},              // west of the city, by the airport
    {"Southside", P::Residential},           // the rougher south side
    {"port vc", P::Port},                    // PortMiami
    {"Waning Sands Central", P::Suburban},   // Aventura
    {"Millport Harbor", P::Suburban},
    {"North Key Lento", P::Keys},
};

// Cities and towns, for places in no neighbourhood with a profile.
const Entry kCities[] = {
    {"Vice City", P::Generic},  // the city-wide curve
    {"Vice Beach", P::BeachTown},
    {"VCIA", P::Airport},       // Miami International
    {"Waning Sands", P::Suburban}, {"Belville", P::Suburban}, {"Millport", P::Suburban}, {"Hamlet", P::Suburban},
    {"Ambrosia", P::Suburban}, {"Port Gellhorn", P::Suburban}, {"South Vice-Dale County", P::Suburban},
    {"West Vice-Dale County", P::Suburban},
    {"Permit Keys", P::Keys}, {"Key Lento", P::Keys}, {"Shoeless Keys", P::Keys}, {"Maroon Key", P::Keys},
    {"Abismo Key", P::Keys}, {"Riquezas Keys", P::Keys}, {"Southwind", P::Keys},
};

bool find(const Entry* begin, const Entry* end, const std::string& name, P& out) {
    for (const Entry* e = begin; e != end; ++e)
        if (name == e->name) {
            out = e->profile;
            return true;
        }
    return false;
}

// Every place with a profile: the mod's own districts that have a type, then the lists above.
template <class Look>
void eachPlace(const Look& look) {
    P p;
    for (const regions::District& d : regions::custom())
        if (surge::profileFrom(d.type, p)) look(d.name, p);
    for (const Entry& e : kNeighbourhoods) look(e.name, e.profile);
    for (const Entry& e : kCities) look(e.name, e.profile);
}

}  // namespace

surge::Profile profileOf(const regions::Area& area) {
    P p;
    if (!area.neighbourhood.empty()) {
        for (const regions::District& d : regions::custom())
            if (d.name == area.neighbourhood && surge::profileFrom(d.type, p)) return p;
        // One of ours without a type: that of the game's neighbourhood around it.
        for (const std::string& name : {area.neighbourhood, area.around})
            if (!name.empty() && find(std::begin(kNeighbourhoods), std::end(kNeighbourhoods), name, p)) return p;
    }
    if (!area.city.empty()) return find(std::begin(kCities), std::end(kCities), area.city, p) ? p : P::Rural;
    return area.county.empty() ? P::Generic : P::Rural;
}

surge::Profile profileAt(float x, float y) { return profileOf(regions::areaAt(x, y)); }

Hot busiest(int day, int hour, float rain, std::uint64_t ms) {
    Hot best;
    eachPlace([&](const std::string& name, P profile) {
        const float d = (surge::demand(day, hour, profile, 0, 0) + surge::rainDemand(rain)) * surge::wobble(profile, ms);
        if (d > best.demand) best = {name, d};
    });
    return best;
}

std::vector<Hot> surgingNear(int day, int hour, float rain, std::uint64_t ms, float x, float y, std::size_t count,
                             float radius, float max) {
    std::vector<Hot> near, all;
    eachPlace([&](const std::string& name, P profile) {
        const float d = (surge::demand(day, hour, profile, 0, 0) + surge::rainDemand(rain)) * surge::wobble(profile, ms);
        if (surgeUpTo(d, max) <= 1.0f) return;
        all.push_back({name, d});
        float cx, cy;
        if (regions::centre(name, cx, cy) && (cx - x) * (cx - x) + (cy - y) * (cy - y) <= radius * radius)
            near.push_back({name, d});
    });
    std::vector<Hot>& pick = near.empty() ? all : near;
    std::sort(pick.begin(), pick.end(), [](const Hot& a, const Hot& b) { return a.demand > b.demand; });
    if (pick.size() > count) pick.resize(count);
    return pick;
}

float surgeUpTo(float demand, float max) {
    if (demand <= 1.0f) return 1.0f;
    const float m = std::round((1 + (demand - 1) * 1.3f) * 10) / 10;  // surge::multiplier's top for that demand
    return m < 1.1f ? 1.0f : std::min(m, std::max(max, 1.1f));
}

}  // namespace areas
