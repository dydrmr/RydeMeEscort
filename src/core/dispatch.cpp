#include "dispatch.h"

#include <algorithm>
#include <cmath>

#include "geometry.h"
#include "random.h"

namespace dispatch {

using locations::Location;

unsigned char tripsOf(const Location& l) {
    unsigned char t = 0;
    for (const auto& type : l.types) {
        if (categories::isAirlineTerminal(type)) t |= Index::kAirline;
        if (categories::isCruise(type)) t |= Index::kCruise;
        if (categories::airportPartner(type)) t |= Index::kAirportPartner;
        if (categories::cruisePartner(type)) t |= Index::kCruisePartner;
        if (categories::isLodging(type)) t |= Index::kLodging;
        if (categories::isAttraction(type)) t |= Index::kAttraction;
        if (categories::isBeach(type)) t |= Index::kBeach;
    }
    return t;
}

// An airline terminal pairs only with its partners, either way round; a cruise terminal likewise.
bool pairable(unsigned char from, unsigned char to) {
    const auto ok = [](unsigned char hub, unsigned char other) {
        if ((hub & Index::kAirline) && !(other & Index::kAirportPartner)) return false;
        if ((hub & Index::kCruise) && !(other & Index::kCruisePartner)) return false;
        return true;
    };
    return ok(from, to) && ok(to, from);
}

// ---- Index ----------------------------------------------------------------------------------------------------------

Index::Index(const std::vector<Location>& all) : all_(all) {
    types_.reserve(all.size());
    bool first = true;
    for (std::size_t i = 0; i < all.size(); i++) {
        const Location& l = all[i];
        types_.push_back(categories::of(l.types));  // the type words are read once, not on every request
        trips_.push_back(tripsOf(l));
        anySpawns_ = anySpawns_ || !l.pedSpawns.empty();
        const int cx = static_cast<int>(std::floor(l.stop.position.x / kCell));
        const int cy = static_cast<int>(std::floor(l.stop.position.y / kCell));
        grid_[cellKey(cx, cy)].push_back(i);
        minCx_ = first ? cx : std::min(minCx_, cx), maxCx_ = first ? cx : std::max(maxCx_, cx);
        minCy_ = first ? cy : std::min(minCy_, cy), maxCy_ = first ? cy : std::max(maxCy_, cy);
        first = false;
    }
}

namespace {

bool within(const Location& a, const Location& b, const Limits& limits) {
    const float d = geometry::distance(a.stop.position, b.stop.position);
    return d > 1 && (limits.minimum <= 0 || d >= limits.minimum) && (limits.maximum <= 0 || d <= limits.maximum);
}

bool limited(const Limits& limits) { return limits.minimum > 0 || limits.maximum > 0; }

}  // namespace

// Looks only in map squares that can hold a location within the maximum: a few dozen squares, not every location.
bool Index::searchRide(std::size_t i, const Limits& limits) const {
    const Location& from = all_[i];
    auto inCell = [&](const std::vector<std::size_t>& cell) {
        return std::any_of(cell.begin(), cell.end(),
                           [&](std::size_t j) { return within(from, all_[j], limits) && pairable(trips_[i], trips_[j]); });
    };
    if (limits.maximum <= 0) {  // a minimum only: almost any square far enough away has one
        for (const auto& [key, cell] : grid_)
            if (inCell(cell)) return true;
        return false;
    }
    const int reach = static_cast<int>(std::ceil(limits.maximum / kCell));
    const int cx = static_cast<int>(std::floor(from.stop.position.x / kCell));
    const int cy = static_cast<int>(std::floor(from.stop.position.y / kCell));
    const int x0 = std::max(cx - reach, minCx_), x1 = std::min(cx + reach, maxCx_);
    const int y0 = std::max(cy - reach, minCy_), y1 = std::min(cy + reach, maxCy_);
    if (static_cast<std::size_t>(x1 - x0 + 1) * static_cast<std::size_t>(y1 - y0 + 1) > grid_.size()) {
        for (const auto& [key, cell] : grid_)  // fewer squares are in use than in reach: look at those
            if (inCell(cell)) return true;
        return false;
    }
    for (int x = x0; x <= x1; x++)
        for (int y = y0; y <= y1; y++) {
            const auto it = grid_.find(cellKey(x, y));
            if (it != grid_.end() && inCell(it->second)) return true;
        }
    return false;
}

bool Index::hasRide(std::size_t i, const Limits& limits) const {
    if (!(cachedFor_ == limits) || hasRide_.size() != all_.size()) {
        cachedFor_ = limits;
        hasRide_.assign(all_.size(), -1);
    }
    if (hasRide_[i] < 0) hasRide_[i] = searchRide(i, limits) ? 1 : 0;
    return hasRide_[i] == 1;
}

void Index::prepare(const Limits& limits) const {
    if (limits.minimum <= 0 && limits.maximum <= 0) return;
    for (std::size_t i = 0; i < all_.size(); i++) hasRide(i, limits);
}

// ---- Choosing -------------------------------------------------------------------------------------------------------

namespace {

using List = std::vector<std::size_t>;  // indices into Index::all(); no copies of the locations

constexpr float kMinimumRide = 450;  // metres

template <typename Keep>
List filter(const List& in, Keep keep) {
    List out;
    out.reserve(in.size());
    for (std::size_t i : in)
        if (keep(i)) out.push_back(i);
    return out;
}

std::size_t any(const List& from) { return from[static_cast<std::size_t>(rnd::between(0, static_cast<int>(from.size()) - 1))]; }

List everything(const Index& index) {
    List out(index.all().size());
    for (std::size_t i = 0; i < out.size(); i++) out[i] = i;
    return out;
}

// The usual choice among FROM: open, with spawn points, busy at this hour, as near the player as offers a choice.
std::optional<std::size_t> choosePickup(const Index& index, const List& from, const game::Position& player, int hour) {
    const auto& all = index.all();
    // Closed clinics take no rides, unless nothing else is saved.
    List open = filter(from, [&](std::size_t i) { return !categories::closedAt(index.types(i), hour); });
    if (open.empty()) open = from;
    List usable = filter(open, [&](std::size_t i) { return !all[i].pedSpawns.empty(); });
    if (usable.empty()) usable = open;  // no spawn points at all: passengers wait beside the stop
    if (usable.empty()) return std::nullopt;

    const auto busy = categories::pickupsAt(hour);
    List candidates = filter(usable, [&](std::size_t i) { return (index.types(i) & busy) != 0; });
    if (candidates.empty()) candidates = usable;

    // The nearest band that offers a choice.
    for (float reach : {300.0f, 800.0f, 1200.0f}) {
        const float inner = reach == 300 ? 0 : (reach == 800 ? 300 : 800);
        const List band = filter(candidates, [&](std::size_t i) {
            const float d = geometry::distance(player, all[i].stop.position);
            return d >= inner && d < reach;
        });
        if (band.size() >= 2) return any(band);
    }
    return any(candidates);
}

}  // namespace

std::optional<Location> pickup(const Index& index, const game::Position& player, int hour, const Limits& limits,
                               int beaches) {
    const List all = everything(index);
    std::optional<std::size_t> chosen;
    if (beaches != kAsAnyPlace) {  // a beach day: a share of the rides from a beach nearby, if one can start a ride
        const List near = filter(all, [&](std::size_t i) {
            return (index.trips(i) & Index::kBeach) && (index.types(i) & categories::pickupsAt(hour)) &&
                   (!index.anySpawns() || !index.all()[i].pedSpawns.empty()) &&
                   geometry::distance(player, index.all()[i].stop.position) < kBeachReach &&
                   (!limited(limits) || index.hasRide(i, limits));
        });
        if (!near.empty() && rnd::between(1, 100) <= beaches) chosen = choosePickup(index, near, player, hour);
    }
    if (!chosen && limited(limits)) {
        // Only the locations that can start a ride of the wanted length (with spawn points, if any location has
        // them); none: the usual choice, ignoring the limits.
        const List starts = filter(all, [&](std::size_t i) {
            return (!index.anySpawns() || !index.all()[i].pedSpawns.empty()) && index.hasRide(i, limits);
        });
        if (!starts.empty()) chosen = choosePickup(index, starts, player, hour);
    }
    if (!chosen) chosen = choosePickup(index, all, player, hour);
    if (!chosen) return std::nullopt;
    return index.all()[*chosen];
}

std::optional<Location> destination(const Index& index, const Location& from, int hour, const Limits& limits,
                                    int departures, int attractions, int beaches) {
    const auto& all = index.all();
    const unsigned char fromTrips = tripsOf(from);
    List others = filter(everything(index), [&](std::size_t i) {
        return geometry::distance(all[i].stop.position, from.stop.position) > 1 && pairable(fromTrips, index.trips(i));
    });
    const List open = filter(others, [&](std::size_t i) { return !categories::closedAt(index.types(i), hour); });
    if (!open.empty()) others = open;  // closed clinics only when nothing else is left
    bool limitsMet = true;
    if (limited(limits)) {
        const List fitting = filter(others, [&](std::size_t i) { return within(from, all[i], limits); });
        limitsMet = !fitting.empty();
        if (limitsMet) others = fitting;  // none: the usual choice
    }
    if (others.empty()) return std::nullopt;

    const auto wanted = categories::dropOffsAt(hour);
    // A fair way off. Distance, not the name, tells two places apart: 98 locations can be called "Apartment Building".
    auto farEnough = [&](std::size_t i) {
        return geometry::distance(all[i].stop.position, from.stop.position) >= kMinimumRide;
    };
    List candidates = filter(others, [&](std::size_t i) { return (index.types(i) & wanted) && farEnough(i); });
    // Places that are few among many hundreds: their share of the rides is rolled for instead of left to their number.
    // Only among the candidates, so never at night, too near or outside the limits. True: the ride goes to one of them.
    const auto rollFor = [&](Index::Trip kind, categories::Category busy, int percent) {
        if (percent == kAsAnyPlace || !limitsMet) return false;
        const auto isOne = [&](std::size_t i) {
            return (index.trips(i) & kind) && (index.types(i) & wanted & categories::bit(busy));
        };
        const List those = filter(candidates, isOne);
        const List rest = filter(candidates, [&](std::size_t i) { return !isOne(i); });
        if (those.empty() || rest.empty()) return false;
        const bool won = rnd::between(1, 100) <= percent;
        candidates = won ? those : rest;
        return won;
    };
    // The airport's departures first, so that their share stays what the setting says; then the sights for the hotel
    // guests who aren't flying out, then the beach for the rest.
    const bool flying = rollFor(Index::kAirline, categories::Category::AirportDepart, departures);
    const bool sightseeing = !flying && (fromTrips & Index::kLodging) &&
                             rollFor(Index::kAttraction, categories::Category::Entertainment, attractions);
    if (!flying && !sightseeing && !(fromTrips & Index::kBeach))
        rollFor(Index::kBeach, categories::Category::Sport, beaches);
    if (candidates.empty()) candidates = filter(others, farEnough);
    if (!candidates.empty()) return all[any(candidates)];
    // Everything saved is close together: take the longest ride there is.
    return all[*std::max_element(others.begin(), others.end(), [&](std::size_t a, std::size_t b) {
        return geometry::distance(all[a].stop.position, from.stop.position) <
               geometry::distance(all[b].stop.position, from.stop.position);
    })];
}

std::optional<Location> pickup(const std::vector<Location>& all, const game::Position& player, int hour,
                               const Limits& limits) {
    return pickup(Index(all), player, hour, limits);
}

std::optional<Location> destination(const std::vector<Location>& all, const Location& from, int hour,
                                    const Limits& limits, int departures, int attractions) {
    return destination(Index(all), from, hour, limits, departures, attractions);
}

int passengerCount() {
    const int r = rnd::between(0, 4);
    return r == 0 ? 2 : r == 1 ? 3 : 1;
}

std::uint64_t nextFareWaitMs(float demand) {
    const float busy = demand <= 1 ? 0 : demand >= 1.8f ? 1 : (demand - 1) / 0.8f;  // 0 normal .. 1 very busy
    const int least = static_cast<int>(3000 - 1000 * busy), most = static_cast<int>(20000 - 12000 * busy);
    return static_cast<std::uint64_t>(rnd::between(least, most));
}

}  // namespace dispatch
