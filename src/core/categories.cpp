#include "categories.h"

#include <initializer_list>

namespace categories {
namespace {

using C = Category;

struct Word {
    const char* text;  // lower case, letters and digits only
    Set set;
};

constexpr Set kAirport = bit(C::AirportArrive) | bit(C::AirportDepart);

const Word kWords[] = {
    {"residential", bit(C::Residential)}, {"residence", bit(C::Residential)}, {"house", bit(C::Residential)},
    {"home", bit(C::Residential)}, {"apartment", bit(C::Residential)}, {"apartments", bit(C::Residential)},
    {"condo", bit(C::Residential)},
    {"entertainment", bit(C::Entertainment)}, {"attraction", bit(C::Entertainment)}, {"casino", bit(C::Entertainment)},
    {"museum", bit(C::Entertainment)}, {"landmark", bit(C::Entertainment)},
    {"shopping", bit(C::Shopping)}, {"shop", bit(C::Shopping)}, {"store", bit(C::Shopping)}, {"mall", bit(C::Shopping)},
    {"restaurant", bit(C::Restaurant)}, {"diner", bit(C::Restaurant)}, {"cafe", bit(C::Restaurant)},
    {"fastfood", bit(C::FastFood)},
    {"bar", bit(C::Bar)}, {"pub", bit(C::Bar)}, {"club", bit(C::Bar)}, {"nightclub", bit(C::Bar)},
    {"danceclub", bit(C::Bar)}, {"nightlife", bit(C::Bar)},
    {"theater", bit(C::Theater)}, {"theatre", bit(C::Theater)}, {"cinema", bit(C::Theater)},
    {"stripclub", bit(C::StripClub)},
    {"sport", bit(C::Sport)}, {"sports", bit(C::Sport)}, {"park", bit(C::Sport)}, {"beach", bit(C::Sport)},
    {"gym", bit(C::Sport)}, {"golf", bit(C::Sport)}, {"recreation", bit(C::Sport)},
    {"hotel", bit(C::Hotel)}, {"hotells", bit(C::Hotel)}, {"resort", bit(C::Hotel)},
    {"motel", bit(C::Motel)}, {"motells", bit(C::Motel)}, {"motelbc", bit(C::Motel)},
    {"airport", kAirport}, {"airportarrive", bit(C::AirportArrive)}, {"airportarrival", bit(C::AirportArrive)},
    {"airportarrivals", bit(C::AirportArrive)}, {"arrivals", bit(C::AirportArrive)},
    {"airportdepart", bit(C::AirportDepart)}, {"airportdeparture", bit(C::AirportDepart)},
    {"airportdepartures", bit(C::AirportDepart)}, {"departures", bit(C::AirportDepart)},
    {"religious", bit(C::Religious)}, {"church", bit(C::Religious)},
    {"office", bit(C::Office)}, {"business", bit(C::Office)}, {"work", bit(C::Office)},
    {"retail", bit(C::Retail)}, {"grocery", bit(C::Shopping)}, {"supermarket", bit(C::Shopping)},
    {"convenience", bit(C::Shopping)}, {"liquor", bit(C::Shopping)},
    {"spa", bit(C::Entertainment)}, {"marina", bit(C::Sport) | bit(C::Entertainment)}, {"bank", bit(C::Office)},
    {"hospital", bit(C::Medical)}, {"clinic", bit(C::Clinic)}, {"urgentcare", bit(C::Clinic)}, {"doctor", bit(C::Clinic)}, {"airportprivate", kAirport},
    {"school", bit(C::School)}, {"college", bit(C::School)}, {"university", bit(C::School)},
    {"factory", bit(C::Factory)}, {"industrial", bit(C::Factory)}, {"warehouse", bit(C::Factory)},
    {"industry", bit(C::Factory)},
    {"venue", bit(C::Entertainment) | bit(C::Theater)},  // concerts and events: busy in the evening
    {"gallery", bit(C::Entertainment)}, {"sculpture", bit(C::Entertainment)},
    {"leisure", bit(C::Sport)},
    {"pawn", bit(C::Retail)}, {"guns", bit(C::Retail)},   // shops with opening hours
    {"government", bit(C::Office)},
    {"cruise", kAirport},  // a cruise terminal: passengers come off and go on board, like an airport
};

Set make(std::initializer_list<C> list) {
    Set s = 0;
    for (C c : list) s |= bit(c);
    return s;
}

}  // namespace

static std::string keyOf(const std::string& type) {  // "Airport Arrival" -> "airportarrival"
    std::string key;
    for (char c : type) {
        if (c >= 'A' && c <= 'Z') key += static_cast<char>(c + 32);
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) key += c;
    }
    return key;
}

bool isCruise(const std::string& type) { return keyOf(type) == "cruise"; }

bool isAirlineTerminal(const std::string& type) {
    const std::string k = keyOf(type);
    return k != "airportprivate" && k != "cruise" && (parse(type) & kAirport) != 0;
}

namespace {
bool oneOf(const std::string& key, std::initializer_list<const char*> words) {
    for (const char* w : words)
        if (key == w) return true;
    return false;
}
}  // namespace

bool cruisePartner(const std::string& type) {
    return oneOf(keyOf(type), {"hotel", "hotells", "resort", "motel", "motells", "motelbc", "apartment", "apartments",
                               "house", "home", "residence", "residential", "condo"});
}

bool airportPartner(const std::string& type) {
    return cruisePartner(type) || oneOf(keyOf(type), {"office", "business", "work"});
}
bool isLodging(const std::string& type) { return (parse(type) & (bit(C::Hotel) | bit(C::Motel))) != 0; }
bool isAttraction(const std::string& type) { return keyOf(type) == "attraction"; }
bool isGrocery(const std::string& type) { return oneOf(keyOf(type), {"grocery", "supermarket"}); }
bool isMarina(const std::string& type) { return keyOf(type) == "marina"; }
bool isHome(const std::string& type) { return (parse(type) & bit(C::Residential)) != 0; }
bool isOffice(const std::string& type) { return oneOf(keyOf(type), {"office", "business", "work"}); }
bool isRetail(const std::string& type) { return oneOf(keyOf(type), {"retail", "shopping", "mall"}); }
bool isBeach(const std::string& type) { return keyOf(type) == "beach"; }
bool isGym(const std::string& type) { return keyOf(type) == "gym"; }
bool isAirport(const std::string& type) { return !isCruise(type) && (parse(type) & kAirport) != 0; }

Set parse(const std::string& type) {
    const std::string key = keyOf(type);
    for (const Word& w : kWords)
        if (key == w.text) return w.set;
    return 0;
}

Set of(const std::vector<std::string>& types) {
    Set s = 0;
    for (const auto& t : types) s |= parse(t);
    return s;
}

// The hour tables of the GTA V mod, with hospitals busy all day. Clinics and retail are added by opening hours below.
static Set pickupsAtAnyHour(int hour) {
    if (hour <= 5) return make({C::Medical, C::AirportArrive, C::Bar, C::Motel, C::StripClub, C::Theater, C::Factory}) |
               (hour >= 4 ? bit(C::Hotel) : 0);  // from 4 am: guests with an early flight
    if (hour <= 10)
        return make({C::Medical, C::Residential, C::Hotel, C::Motel, C::Sport, C::FastFood, C::AirportArrive, C::Shopping,
                     C::Religious, C::StripClub, C::Factory});
    if (hour <= 15)
        return make({C::Medical, C::AirportArrive, C::Hotel, C::Motel, C::Sport, C::Entertainment, C::FastFood, C::Residential,
                     C::Restaurant, C::Religious, C::Shopping, C::Office, C::School});
    if (hour <= 19)
        return make({C::Medical, C::AirportArrive, C::Hotel, C::Motel, C::Sport, C::Entertainment, C::FastFood, C::Restaurant,
                     C::Shopping, C::Religious, C::Office, C::Theater, C::School, C::Factory});
    return make({C::Medical, C::AirportArrive, C::Hotel, C::Motel, C::Entertainment, C::FastFood, C::Residential, C::Restaurant,
                 C::Shopping, C::Bar, C::StripClub, C::Theater, C::School});
}

static Set dropOffsAtAnyHour(int hour) {
    if (hour <= 5) return make({C::Medical, C::Hotel, C::Residential, C::Bar, C::Motel, C::StripClub});
    if (hour <= 10)
        return make({C::Medical, C::Hotel, C::Motel, C::Sport, C::Entertainment, C::FastFood, C::Shopping,
                     C::Religious, C::Office, C::School, C::Factory});
    if (hour <= 15)
        return make({C::Medical, C::Hotel, C::Motel, C::Sport, C::Entertainment, C::FastFood, C::Residential,
                     C::Restaurant, C::Religious, C::Shopping, C::Office, C::Theater, C::School});
    if (hour <= 19)
        return make({C::Medical, C::Hotel, C::Motel, C::Entertainment, C::FastFood, C::Residential,
                     C::Restaurant, C::Shopping, C::Bar, C::Theater, C::School, C::Factory});
    return make({C::Medical, C::Residential, C::Hotel, C::Motel, C::Entertainment, C::FastFood, C::Shopping, C::Bar,
                 C::StripClub, C::Theater});
}

bool openAt(Category c, int hour) {
    if (c == C::Clinic) return hour >= 7 && hour < 21;
    if (c == C::Retail) return hour >= 10 && hour < 22;
    return true;
}

// The types open now among those with opening hours: busy for pickups and drop-offs whenever open.
static Set openLimited(int hour) {
    Set s = 0;
    for (C c : {C::Clinic, C::Retail})
        if (openAt(c, hour)) s |= bit(c);
    return s;
}

bool closedAt(Set types, int hour) {
    if (types == 0) return false;
    for (int i = 0; i < 32; i++)
        if ((types & (Set{1} << i)) && openAt(static_cast<C>(i), hour)) return false;
    return true;
}

Set pickupsAt(int hour) { return pickupsAtAnyHour(hour) | openLimited(hour); }

Set dropOffsAt(int hour) {
    const bool departures = hour >= 4 && hour < 23;  // people fly out (and board cruises) from 4 am to 11 pm
    return dropOffsAtAnyHour(hour) | openLimited(hour) | (departures ? bit(Category::AirportDepart) : 0);
}

}  // namespace categories
