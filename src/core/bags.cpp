#include "bags.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

#include "categories.h"
#include "geometry.h"
#include "guides.h"

namespace bags {
namespace {

constexpr std::uint64_t kMakeMs = 5000;  // for the bag to be made, then
constexpr std::uint64_t kLoadMs = 2500;  // for the way of carrying to load (then it is tried anyway), then
constexpr std::uint64_t kGiveMs = 3000;  // for them to have it in hand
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

struct Bag {
    enum class Step { Wanted, Making, Loading, Given, Held, Stowed };
    int id = 0;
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

void give(const game::PedHandle& ped, Kind kind) {
    if (kind == Kind::None || of(ped) != all.end()) return;
    Bag b;
    b.id = ++lastId;
    b.ped = ped;
    b.model = kind == Kind::Grocery ? kGrocery : kShopping[nextShopping++ % std::size(kShopping)];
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
            if (waited > kGiveMs) failed = "the game didn't put it in their hand";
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
