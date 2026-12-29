// RydeMe promotions: bonuses for doing a set thing within a time. A new escort's first is "Complete
// your first escort" (rated 4 stars or better); once that is done, or missed, procedural ones are offered while online,
// up to kMaxActive at a time, each for some game hours. Kept per character in RydeMeEscort.json (records).
#pragma once

#include <string>
#include <vector>

namespace promos {

enum class Kind { FirstEscort, Area, Streak, LateNight, Airport };

struct Promo {
    long long id = 0;      // unique within the character's book
    Kind kind = Kind::Area;
    std::string area;      // Area: the neighbourhood (regions name), shown with regions::shown
    int target = 1, progress = 0;
    int reward = 0;        // dollars, paid to BuckMe when earned
    long long endsAt = 0;  // game minutes (records::gameMinutes); 0: no end (the first escort)
    int flavour = 0;       // which of the kind's titles and lines
};

// A character's promotions.
struct Book {
    std::vector<Promo> active;
    int first = 0;           // the first-escort promotion: 0 not decided yet, 1 earned, 2 missed, 3 not offered
    long long nextAt = 0;    // game minutes: when the next procedural one may be offered
    long long nextId = 1;
    long long earned = 0, earnedDollars = 0;  // all time
};

constexpr int kMaxActive = 3;
constexpr int kFirstReward = 150;
// Now and then a lull: one in kLullOdds times that the last free place is filled, no more are offered until all
// have ended or been earned, and then none for kLullMin to kLullMax game minutes.
constexpr int kLullOdds = 4;
constexpr int kLullMin = 60, kLullMax = 180;

// What a finished ryde counts for.
struct RideInfo {
    std::string pickupNeighbourhood;  // regions name ("" outside every neighbourhood)
    bool airport = false;             // picked up at or dropped off at an airport
    int pickupHour = 12;              // 0..23, game time
    int stars = 5;
};

// A promotion that just finished: EARNED pays, else it was missed (the first escort rated under 4 stars).
struct Outcome {
    Promo promo;
    bool earned = false;
};

// Sets the book up for a character: the first-escort promotion for one with no rydes (once), else straight to the
// procedural ones.
void start(Book& book, long long rydes);
// A finished ryde: progress on each, the finished ones taken off and returned (pay those EARNED).
std::vector<Outcome> onRide(Book& book, const RideInfo& ride);
// Each game minute or so: the ended ones taken off (returned), and, while ONLINE, a new one offered when there is room
// and it's time (returned in OFFERED). AREAS: neighbourhoods busy enough to ask for (regions names); AIRPORTS: whether
// any airport is a stop.
std::vector<Promo> refresh(Book& book, long long gameNow, bool online, const std::vector<std::string>& areas, bool airports,
                           std::vector<Promo>* offered);

std::string title(const Promo& p);  // "Airport Quickie"
std::string line(const Promo& p);   // "2 airport runs. In, out, nobody gets hurt."
std::string kindName(Kind k);       // for the log and the JSON: "first", "area", "streak", "night", "airport"
bool kindFrom(const std::string& name, Kind& out);

}  // namespace promos
