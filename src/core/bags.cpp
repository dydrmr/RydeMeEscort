#include "bags.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

#include "categories.h"
#include "geometry.h"
#include "guides.h"
#include "random.h"

namespace bags {

Chances chances;

namespace {

constexpr std::uint64_t kMakeMs = 8000;  // for the bag to be made (a party's one after another), then
constexpr std::uint64_t kLoadMs = 2500;  // for the way of carrying to load (then it is tried anyway), then
constexpr std::uint64_t kGiveMs = 3000, kGiveOursMs = 6000;  // for them to have it in hand (ours: measured first)
constexpr float kFar = 100;              // metres from the player: a bag they left the car with goes
constexpr std::uint64_t kLostMs = 1000;  // out of their hand this long: it is gone

// The ways of carrying, from the game's own scripts: which one goes with which bag there.
constexpr std::uint32_t kGroceryCarry = 0x1747DD87u;  // item_med_grocery_bag
constexpr std::uint32_t kGiftCarry = 0x16DA5CD7u;     // item_med_gift_bag: the DWNPLY shop bags of a mission's shoppers
const game::BagModel kGrocery = {"prop_am_con_bag_player_store_01b", 0x3BE1B08615FBF1CEull, kGroceryCarry};
// Shopping bags, taken in turn: the two made for carrying. Some of the others hung from their middle, not their handles (tried:
// paper bags, imogens_whisper, inspector_knickers, jonny_tung, tote_bag_souv), or are piles of bags (shopping_bag_01a to 05a).
const game::BagModel kShopping[] = {
    {"prop_am_con_bag_player_shopping_01a", 0xA434C469BDE52514ull, kGiftCarry},  // what the game's own shoppers leave most shops with
    {"prop_am_con_bag_player_dwnply_01a", 0x344DBBB73A7C7B59ull, kGiftCarry},
};
std::size_t nextShopping = 0;

// Luggage: how each is held was judged in game with a test plugin. The tall ones with their handle out (11a to 14a) reach into the
// ground when carried.
constexpr std::uint32_t kBriefcaseCarry = 0x2EF69454u;  // item_med_briefcase
constexpr std::uint32_t kHardCaseCarry = 0x780AC65Cu;   // item_med_hard_case
const game::BagModel kSuitcases[] = {
    {"prop_am_luggage_01a", 0x87B85BA00CF6BC27ull, kHardCaseCarry},
    {"prop_am_luggage_04a", 0x502314123862CA2Aull, kBriefcaseCarry, true, 0.11f, 0.07f},
    {"prop_am_luggage_02a", 0xDA0110C576F044D2ull, kBriefcaseCarry, true, 0.11f, 0.13f},
    {"prop_am_luggage_06a", 0xDC2D10A0B23CD941ull, 0x55AC3519u},
    {"prop_am_luggage_09a", 0xBF0B2E30DD2F6181ull, kBriefcaseCarry, true, 0.09f, 0.09f},
    {"prop_am_luggage_01b", 0x114059E6EB99674Full, kHardCaseCarry},
    {"prop_am_luggage_05a", 0x264061CE657C9BE6ull, kBriefcaseCarry, true, 0.09f, 0.02f},
    {"prop_am_luggage_02b", 0xF778F0123F159C8Bull, kBriefcaseCarry, true, 0.11f, 0.13f},
    {"prop_am_luggage_04a_sessantanove", 0x9045DC4914E78F14ull, kBriefcaseCarry, true, 0.11f, 0.07f},
};
std::size_t nextSuitcase = 0;
const game::BagModel kBriefcase = {"prop_am_bag_briefcase_01a", 0x273074FB26418A13ull, kBriefcaseCarry};
const game::BagModel kDuffle = {"prop_am_con_bag_player_duffle_01a", 0xCC8B2EC5037E818Dull, 0xF381087Cu};

game::BagModel modelOf(Kind kind) {
    switch (kind) {
        case Kind::Grocery: return kGrocery;
        case Kind::Suitcase: return kSuitcases[nextSuitcase++ % std::size(kSuitcases)];
        case Kind::Briefcase: return kBriefcase;
        case Kind::Duffle: return kDuffle;
        default: return kShopping[nextShopping++ % std::size(kShopping)];
    }
}

struct Bag {
    enum class Step { Wanted, Making, Loading, Given, Held, Stowed };
    int id = 0;
    Kind kind = Kind::None;
    game::PedHandle ped;
    game::BagModel model{};
    game::BagHandle object;
    Step step = Step::Wanted;
    std::uint64_t since = 0;   // when the step began
    bool returned = false;     // after the ryde: theirs until they are gone, or far off
    std::uint64_t lostAt = 0;  // held, then not: since when (0: it is held)
};
std::vector<Bag> all;
int lastId = 0;

bool same(const game::PedHandle& a, const game::PedHandle& b) { return a.a == b.a && a.b == b.b; }

std::vector<Bag>::iterator of(const game::PedHandle& ped) {
    return std::find_if(all.begin(), all.end(), [&](const Bag& b) { return same(b.ped, ped); });
}

void enter(Bag& b, Bag::Step step) {
    b.step = step;
    b.since = game::milliseconds();
}

void remove(const Bag& b) {
    if (b.object.a || b.object.b) game::removeBag(b.object);
}

}  // namespace

Kind from(const std::vector<std::string>& types) {
    Kind kind = Kind::None;
    for (const std::string& t : types) {
        if (categories::isGrocery(t)) return Kind::Grocery;
        if (categories::isRetail(t)) kind = Kind::Shopping;
    }
    return kind;
}

bool isLuggage(const std::vector<std::string>& types) {
    return std::any_of(types.begin(), types.end(), [](const std::string& t) {
        return categories::isAirport(t) || categories::isCruise(t) || categories::isLodging(t);
    });
}

Kind roll(const locations::Location& pickup, const locations::Location& destination) {
    const auto chance = [](int inHundred) { return inHundred > 0 && (inHundred >= 100 || rnd::between(1, 100) <= inHundred); };
    const auto any = [](const locations::Location& l, bool (*is)(const std::string&)) { return std::any_of(l.types.begin(), l.types.end(), is); };
    const bool visits = isLuggage(pickup.types) || isLuggage(destination.types);
    // Hotel guests have their luggage only when they move on: to an airport, a cruise or another hotel, some home, or
    // with a duffle bag to a boat.
    const bool arrives = any(pickup, categories::isAirport) || any(pickup, categories::isCruise);
    const bool travels = arrives || isLuggage(destination.types);
    const bool fromOffice = any(pickup, categories::isOffice), toOffice = any(destination, categories::isOffice);
    const Kind shop = from(pickup.types);
    if (shop != Kind::None && !isLuggage(pickup.types)) return chance(chances.shopping) ? shop : Kind::None;
    // On business: a briefcase, no travel luggage. Between a hotel or an airport and any office; else only the better offices, not
    // those of wealth 0.
    if (visits && (fromOffice || toOffice)) return chance(chances.briefcase) ? Kind::Briefcase : Kind::None;
    if (travels && chance(chances.luggage)) return chance(chances.duffle) ? Kind::Duffle : Kind::Suitcase;
    if (visits && !travels) {
        if (any(destination, categories::isHome)) {
            if (chance(chances.goingHome)) return chance(chances.duffle) ? Kind::Duffle : Kind::Suitcase;
        } else if (any(destination, categories::isMarina) && chance(chances.luggage)) {
            return Kind::Duffle;
        }
    }
    if (shop != Kind::None && !travels) return chance(chances.shopping) ? shop : Kind::None;  // a hotel with shops
    const bool work = (fromOffice && pickup.wealth >= 1) || (toOffice && destination.wealth >= 1 && any(pickup, categories::isHome));
    return work && chance(chances.briefcase) ? Kind::Briefcase : Kind::None;
}

void give(const game::PedHandle& ped, Kind kind) {
    if (kind == Kind::None || of(ped) != all.end()) return;
    Bag b;
    b.id = ++lastId;
    b.ped = ped;
    b.kind = kind;
    b.model = modelOf(kind);
    b.since = game::milliseconds();
    all.push_back(b);
    game::prepareBag(b.model, ped);
}

bool settled(const game::PedHandle& ped) {
    const auto b = of(ped);
    return b == all.end() || b->step == Bag::Step::Held || b->step == Bag::Step::Stowed;
}

bool holding(const game::PedHandle& ped) {
    const auto b = of(ped);
    return b != all.end() && b->step == Bag::Step::Held;
}

bool isSuitcase(const game::PedHandle& ped) {
    const auto b = of(ped);
    return b != all.end() && b->kind == Kind::Suitcase;
}

bool stow(const game::PedHandle& ped) {
    const auto b = of(ped);
    if (b == all.end() || b->step == Bag::Step::Stowed) return false;
    if (b->step != Bag::Step::Held) {  // never had it in hand: nothing to give back later
        take(ped);
        return true;
    }
    remove(*b);
    b->object = {};
    b->lostAt = 0;
    enter(*b, Bag::Step::Stowed);
    return true;
}

bool giveBack(const game::PedHandle& ped) {
    const auto b = of(ped);
    if (b == all.end() || b->step != Bag::Step::Stowed) return false;
    b->returned = true;
    enter(*b, Bag::Step::Wanted);
    game::prepareBag(b->model, ped);
    return true;
}

void take(const game::PedHandle& ped) {
    const auto b = of(ped);
    if (b == all.end()) return;
    remove(*b);
    all.erase(b);
}

void takeAll() {
    for (const Bag& b : all) remove(b);
    all.clear();
}

void update() {
    game::Position player;
    const bool playing = game::playerPosition(player);
    for (auto b = all.begin(); b != all.end();) {
        const std::uint64_t t = game::milliseconds(), waited = t - b->since;
        const char* failed = nullptr;
        const game::PedStatus ped = game::pedStatus(b->ped);
        if (!ped.exists) {
            failed = "its Ryder is gone";
        } else if (b->returned && playing && geometry::distance(player, ped.position) > kFar) {
            failed = "its Ryder is far away";
        } else if (b->step == Bag::Step::Stowed) {
            // in the car
        } else if (b->step == Bag::Step::Wanted || b->step == Bag::Step::Making) {
            if (waited > kMakeMs) failed = "the game made none";
        } else if (b->step == Bag::Step::Loading) {
            const bool loaded = game::bagReady(b->model, b->ped);
            if (loaded || waited > kLoadMs) {
                game::log(std::string("bag: ") + b->model.name + ", way of carrying " + (loaded ? "loaded" : "NOT loaded, tried anyway"));
                game::handOverBag(b->model, b->object, b->ped);
                enter(*b, Bag::Step::Given);
            }
        } else if (game::holdsBag(b->object, b->ped)) {
            if (b->step == Bag::Step::Given) {
                game::log(std::string("bag: ") + b->model.name + " in the Ryder's hand after " + std::to_string(waited) + " ms");
                enter(*b, Bag::Step::Held);
            }
            b->lostAt = 0;
        } else if (b->step == Bag::Step::Given) {
            if (waited > (b->model.ours ? kGiveOursMs : kGiveMs)) failed = "the game didn't put it in their hand";
        } else if (!b->lostAt) {
            b->lostAt = t;
        } else if (t - b->lostAt > kLostMs) {
            failed = "it left their hand by itself";
        }
        if (failed && b->lostAt && !b->returned) {  // on the way to the car: they have it again after the ryde
            game::log(std::string("bag: ") + b->model.name + " removed, " + failed + "; kept for the drop-off");
            stow(b->ped);
            ++b;
        } else if (failed) {
            game::log(std::string("bag: ") + b->model.name + " removed, " + failed);
            remove(*b);
            b = all.erase(b);
        } else {
            ++b;
        }
    }
}

void drawNames() {
    for (const Bag& b : all) {
        if (b.step != Bag::Step::Held) continue;
        game::Position at = game::pedStatus(b.ped).position;
        at.z += 1.2f;
        guides::label(at, 0.018f, b.model.name, 0xFFFFFFFFu);
    }
}

void spawnTick() {
    const auto next = std::find_if(all.begin(), all.end(), [](const Bag& b) { return b.step == Bag::Step::Wanted; });
    if (next == all.end()) return;
    enter(*next, Bag::Step::Making);
    const int id = next->id;
    const game::PedHandle ped = next->ped;
    const game::BagModel model = next->model;
    game::BagHandle object;
    const bool ok = game::makeBag(model, ped, object);  // yields: the list may change
    const auto b = std::find_if(all.begin(), all.end(), [&](const Bag& x) { return x.id == id; });
    if (b == all.end()) {  // no longer wanted
        if (ok) game::removeBag(object);
    } else if (!ok) {
        game::log(std::string("bag: ") + model.name + " could not be made");
        all.erase(b);
    } else {
        b->object = object;
        enter(*b, Bag::Step::Loading);
    }
}

}  // namespace bags
