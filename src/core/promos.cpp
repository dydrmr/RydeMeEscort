#include "promos.h"

#include <algorithm>
#include <iterator>

#include "random.h"
#include "regions.h"

namespace promos {

namespace {

// Each procedural kind's titles and lines ("%n" the count, "%a" the area); a promotion keeps the one it was given.
struct Flavour {
    const char* title;
    const char* line;
};
const Flavour kArea[] = {
    {"%a Late Shift", "%n rydes from %a. They're lonely."},
    {"%a Needs You", "%n pickups in %a. Somebody there is desperate, and it isn't you."},
    {"Local Hero: %a", "%n rydes from %a. Be the one who shows up."},
};
const Flavour kStreak[] = {
    {"Five-Star Stamina", "%n rydes in a row rated 5\xE2\x98\x85. Consistency is sexy."},
    {"Keep It Smooth", "%n rydes in a row at 4\xE2\x98\x85 or better. One bump and you start over."},
};
constexpr int kStreakStars[] = {5, 4};  // the fewest stars that keep each one going
const Flavour kNight[] = {
    {"Night Owl Special", "%n pickups between midnight and 5 AM. Nothing good happens then. Except money."},
    {"After Hours", "%n rydes picked up after midnight, before 5. The night is young. Your Ryders aren't."},
};
const Flavour kAirport[] = {
    {"Airport Quickie", "%n airport runs. In, out, nobody gets hurt."},
    {"Frequent Flyer", "%n rydes to or from the airport. Tourists tip in confusion."},
};

template <std::size_t N>
const Flavour& pick(const Flavour (&list)[N], int i) {
    return list[static_cast<std::size_t>(std::max(0, i)) % N];
}

int streakStars(const Promo& p) {
    static_assert(std::size(kStreakStars) == std::size(kStreak));
    return kStreakStars[static_cast<std::size_t>(std::max(0, p.flavour)) % std::size(kStreakStars)];
}

const Flavour& flavourOf(const Promo& p) {
    switch (p.kind) {
        case Kind::Area: return pick(kArea, p.flavour);
        case Kind::Streak: return pick(kStreak, p.flavour);
        case Kind::LateNight: return pick(kNight, p.flavour);
        case Kind::Airport: return pick(kAirport, p.flavour);
        default: {
            static const Flavour first{"Your First Time",
                                       "Finish your first ryde rated 4\xE2\x98\x85 or better. Everyone remembers their first."};
            return first;
        }
    }
}

std::string fill(const char* text, const Promo& p) {
    std::string out;
    for (const char* c = text; *c; c++) {
        if (c[0] == '%' && c[1] == 'n') out += std::to_string(p.target), c++;
        else if (c[0] == '%' && c[1] == 'a') out += regions::shown(p.area), c++;
        else out += *c;
    }
    return out;
}

bool lateNight(int hour) { return hour >= 0 && hour < 5; }

}  // namespace

void start(Book& book, long long rydes) {
    if (book.first != 0 || !book.active.empty()) return;
    if (rydes > 0) {  // already escorting before promotions came: straight to the procedural ones
        book.first = 3;
        return;
    }
    Promo p;
    p.id = book.nextId++;
    p.kind = Kind::FirstEscort;
    p.target = 1;
    p.reward = kFirstReward;
    book.active.push_back(p);
}

std::vector<Outcome> onRide(Book& book, const RideInfo& ride) {
    std::vector<Outcome> done;
    for (auto p = book.active.begin(); p != book.active.end();) {
        bool finished = false, earned = false;
        switch (p->kind) {
            case Kind::FirstEscort:  // one go: rated 4 stars or better, or missed
                finished = true;
                earned = ride.stars >= 4;
                if (earned) p->progress = 1;
                book.first = earned ? 1 : 2;
                break;
            case Kind::Area:
                if (!ride.pickupNeighbourhood.empty() && ride.pickupNeighbourhood == p->area) p->progress++;
                break;
            case Kind::Streak:  // in a row: a ryde with fewer stars than it asks for starts it over
                p->progress = ride.stars >= streakStars(*p) ? p->progress + 1 : 0;
                break;
            case Kind::LateNight:
                if (lateNight(ride.pickupHour)) p->progress++;
                break;
            case Kind::Airport:
                if (ride.airport) p->progress++;
                break;
        }
        if (!finished && p->progress >= p->target) finished = earned = true;
        if (finished) {
            if (earned) book.earned++, book.earnedDollars += p->reward;
            done.push_back({*p, earned});
            p = book.active.erase(p);
        } else {
            ++p;
        }
    }
    return done;
}

std::vector<Promo> refresh(Book& book, long long gameNow, bool online, const std::vector<std::string>& areas, bool airports,
                           std::vector<Promo>* offered) {
    std::vector<Promo> ended;
    for (auto p = book.active.begin(); p != book.active.end();) {
        if (p->endsAt > 0 && gameNow >= p->endsAt) {
            ended.push_back(*p);
            p = book.active.erase(p);
        } else {
            ++p;
        }
    }
    // A lull starts once nothing is left (earned early or ended): its length counts from now, online or not.
    if (book.active.empty() && book.nextAt > gameNow + kLullMax) book.nextAt = gameNow + rnd::between(kLullMin, kLullMax);
    // The procedural ones: once the first escort is decided, while online, one at a time with a pause between.
    const bool firstPending = std::any_of(book.active.begin(), book.active.end(), [](const Promo& p) { return p.kind == Kind::FirstEscort; });
    if (!online || firstPending || book.first == 0 || static_cast<int>(book.active.size()) >= kMaxActive) return ended;
    if (book.nextAt == 0) book.nextAt = gameNow + rnd::between(5, 20);  // the first soon after logging on
    if (gameNow < book.nextAt) return ended;
    // A kind not already running, where it can be done.
    std::vector<Kind> kinds;
    const auto running = [&](Kind k) {
        return std::any_of(book.active.begin(), book.active.end(), [k](const Promo& p) { return p.kind == k; });
    };
    if (!areas.empty()) kinds.push_back(Kind::Area);  // (more than one area at a time is fine: a different area)
    if (!running(Kind::Streak)) kinds.push_back(Kind::Streak);
    // Late night only from 20:00 to 03:00, so the night it asks for is the one coming (or under way), with time left in it.
    const long long minuteOfDay = ((gameNow % 1440) + 1440) % 1440;
    const bool nightAhead = minuteOfDay >= 20 * 60 || minuteOfDay < 3 * 60;
    if (nightAhead && !running(Kind::LateNight)) kinds.push_back(Kind::LateNight);
    if (airports && !running(Kind::Airport)) kinds.push_back(Kind::Airport);
    if (kinds.empty()) return ended;
    Promo p;
    p.id = book.nextId++;
    p.kind = kinds[static_cast<std::size_t>(rnd::between(0, static_cast<int>(kinds.size()) - 1))];
    p.endsAt = gameNow + 60LL * rnd::between(6, 12);  // 6 to 12 game hours
    switch (p.kind) {
        case Kind::Area: {
            std::vector<std::string> free;
            for (const std::string& a : areas)
                if (std::none_of(book.active.begin(), book.active.end(), [&](const Promo& q) { return q.kind == Kind::Area && q.area == a; }))
                    free.push_back(a);
            if (free.empty()) return ended;
            p.area = free[static_cast<std::size_t>(rnd::between(0, static_cast<int>(free.size()) - 1))];
            p.target = rnd::between(2, 4);
            p.reward = 50 * p.target + 25 * rnd::between(0, 2);
            p.flavour = rnd::between(0, 2);
            break;
        }
        case Kind::Streak:
            p.target = rnd::between(3, 5);
            p.reward = 60 * p.target;
            p.flavour = rnd::between(0, 1);
            break;
        case Kind::LateNight:
            p.target = rnd::between(2, 3);
            p.reward = 75 * p.target;
            p.flavour = rnd::between(0, 1);
            p.endsAt = gameNow - minuteOfDay + 5 * 60 + (minuteOfDay >= 5 * 60 ? 1440 : 0);  // ends with the night: 05:00
            break;
        default:  // Airport
            p.target = rnd::between(1, 2);
            p.reward = 120 * p.target + 40;
            p.flavour = rnd::between(0, 1);
            break;
    }
    book.active.push_back(p);
    book.nextAt = gameNow + rnd::between(30, 90);  // the next not before half an hour to an hour and a half
    if (static_cast<int>(book.active.size()) == kMaxActive && rnd::between(1, kLullOdds) == 1) {  // a lull after these
        for (const Promo& q : book.active) book.nextAt = std::max(book.nextAt, q.endsAt + kLullMax + 1);
    }
    if (offered) offered->push_back(p);
    return ended;
}

std::string title(const Promo& p) { return fill(flavourOf(p).title, p); }
std::string line(const Promo& p) { return fill(flavourOf(p).line, p); }

std::string kindName(Kind k) {
    switch (k) {
        case Kind::FirstEscort: return "first";
        case Kind::Area: return "area";
        case Kind::Streak: return "streak";
        case Kind::LateNight: return "night";
        default: return "airport";
    }
}

bool kindFrom(const std::string& name, Kind& out) {
    for (const Kind k : {Kind::FirstEscort, Kind::Area, Kind::Streak, Kind::LateNight, Kind::Airport})
        if (kindName(k) == name) {
            out = k;
            return true;
        }
    return false;
}

}  // namespace promos
