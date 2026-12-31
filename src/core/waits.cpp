#include "waits.h"

#include <algorithm>

#include "categories.h"
#include "guides.h"
#include "random.h"

namespace waits {
namespace {

constexpr std::uint64_t kStartMs = 8000;   // for the game to load it and have them start
constexpr std::uint64_t kFinishMs = 600;   // to break it off; then all they do is dropped at once
constexpr std::uint64_t kSettleMs = 100;   // after that
constexpr std::uint64_t kGapMs = 1500, kOutMs = 100;  // not in it for this long: it is over (a gap between two of its moves isn't)
constexpr int kPlaceChance = 60;           // in 100: what goes with the place, where there is such a thing
constexpr float kDry = 0.05f;
constexpr int kSunFrom = 8, kSunTo = 18;   // hours: sunscreen

const Wait kPhone{"phone", 0xA98783F1u}, kArmsCrossed{"arms crossed", 0x240964F6u}, kStand{"waiting", 0xC6315488u},
    kSmoke{"smoking", 0x53C5566Fu}, kDrink{"drink", 0x68AA60CBu}, kSunscreen{"sunscreen", 0x663E823Fu},
    kMap{"map", 0xE7FE060Bu}, kIll{"ill", 0xCEAEE720u}, kExhausted{"worn out", 0xCFC20DF1u},
    kPhoto{"taking photos", 0xF7356024u}, kSelfie{"selfie", 0x966B6182u};

struct Waiter {
    enum class Step { Starting, Going, Finishing, Stopped, Done };
    game::PedHandle ped;
    const Wait* wait = nullptr;
    Step step = Step::Starting;
    std::uint64_t since = 0;
    std::uint64_t outAt = 0;  // not in the scenario since (0: in it)
    std::vector<game::HeldThing> hidden;  // what they had in hand, gone from sight; removed once the scenario let go of it
};
std::vector<Waiter> all;

bool same(const game::PedHandle& a, const game::PedHandle& b) { return a.a == b.a && a.b == b.b; }

std::vector<Waiter>::iterator of(const game::PedHandle& ped) {
    return std::find_if(all.begin(), all.end(), [&](const Waiter& w) { return same(w.ped, ped); });
}

void enter(Waiter& w, Waiter::Step step) {
    w.step = step;
    w.since = game::milliseconds();
    w.outAt = 0;
}

// Breaking off drops what they hold on the ground: it vanishes from their hand instead, as if put in a pocket.
void hideHeld(Waiter& w) {
    for (const game::HeldThing& t : game::inHands(w.ped)) {
        const bool known = std::any_of(w.hidden.begin(), w.hidden.end(), [&](const game::HeldThing& h) { return h.a == t.a && h.b == t.b; });
        if (known) continue;
        game::hideThing(t);
        w.hidden.push_back(t);
    }
}

void removeHeld(Waiter& w) {
    for (const game::HeldThing& t : w.hidden) game::removeThing(t);
    w.hidden.clear();
}

void note(const Waiter& w, const std::string& what) { game::log(std::string("waiting: ") + w.wait->name + " " + what); }

struct Choice {
    const Wait* wait;
    int weight;
};

const Wait* draw(std::vector<Choice> from, const std::vector<const Wait*>& taken) {
    from.erase(std::remove_if(from.begin(), from.end(), [&](const Choice& c) {
                   return c.weight <= 0 || std::find(taken.begin(), taken.end(), c.wait) != taken.end();
               }), from.end());
    int total = 0;
    for (const Choice& c : from) total += c.weight;
    if (!total) return nullptr;
    int at = rnd::between(1, total);
    for (const Choice& c : from)
        if ((at -= c.weight) <= 0) return c.wait;
    return nullptr;
}

}  // namespace

const Wait& choose(const std::vector<std::string>& types, int hour, float rain, const std::vector<const Wait*>& taken) {
    using C = categories::Category;
    const categories::Set set = categories::of(types);
    const auto any = [&](bool (*is)(const std::string&)) { return std::any_of(types.begin(), types.end(), is); };
    const bool medical = (set & (categories::bit(C::Medical) | categories::bit(C::Clinic))) != 0, gym = any(categories::isGym);
    const bool drinks = (set & (categories::bit(C::Bar) | categories::bit(C::Restaurant))) != 0;
    const bool noSmoking = medical || gym || (set & categories::bit(C::School)) != 0;

    std::vector<Choice> place;
    if (any(categories::isBeach) && rain < kDry && hour >= kSunFrom && hour < kSunTo) place.push_back({&kSunscreen, 1});
    if (any(categories::isLodging)) place.push_back({&kMap, 1});
    if (medical) place.push_back({&kIll, 1});
    if (gym) place.push_back({&kExhausted, 1});
    if (any(categories::isAttraction)) place.push_back({&kPhoto, 2}), place.push_back({&kSelfie, 1});
    if (!place.empty() && rnd::between(1, 100) <= kPlaceChance)
        if (const Wait* w = draw(place, taken)) return *w;
    const Wait* w = draw({{&kPhone, 40}, {&kArmsCrossed, 20}, {&kStand, 20}, {&kSmoke, noSmoking ? 0 : 10},
                          {&kDrink, noSmoking ? 0 : drinks ? 25 : 8}}, taken);
    return w ? *w : kStand;
}

void begin(const game::PedHandle& ped, const std::vector<std::string>& types, int hour, float rain) {
    if (of(ped) != all.end()) return;
    std::vector<const Wait*> taken;
    for (const Waiter& w : all) taken.push_back(w.wait);
    Waiter w;
    w.ped = ped;
    w.wait = &choose(types, hour, rain, taken);
    w.since = game::milliseconds();
    all.push_back(w);
    game::startScenario(ped, w.wait->scenario);
}

void finish(const game::PedHandle& ped) {
    const auto w = of(ped);
    if (w == all.end() || (w->step != Waiter::Step::Starting && w->step != Waiter::Step::Going)) return;
    hideHeld(*w);
    game::cutScenario(ped);  // also when not seen doing it yet: it may be about to begin
    enter(*w, Waiter::Step::Finishing);
}

bool done(const game::PedHandle& ped) {
    const auto w = of(ped);
    return w == all.end() || w->step == Waiter::Step::Done;
}

void forget(const game::PedHandle& ped) {
    const auto w = of(ped);
    if (w == all.end()) return;
    removeHeld(*w);
    all.erase(w);
}

void forgetAll() {
    for (Waiter& w : all) removeHeld(w);
    all.clear();
}

void update() {
    for (std::size_t i = all.size(); i-- > 0;)
        if (!game::pedStatus(all[i].ped).exists) removeHeld(all[i]), all.erase(all.begin() + static_cast<std::ptrdiff_t>(i));
    for (Waiter& w : all) {
        using Step = Waiter::Step;
        if (w.step == Step::Done) continue;
        const std::uint64_t t = game::milliseconds(), waited = t - w.since;
        const std::string after = " after " + std::to_string(waited) + " ms";
        const bool active = game::inScenario(w.ped);
        if (w.step == Step::Finishing || w.step == Step::Stopped) hideHeld(w);  // taken out only now
        if (active) w.outAt = 0;
        else if (!w.outAt) w.outAt = t;
        const std::uint64_t out = active ? 0 : t - w.outAt;
        bool over = false;
        if (w.step == Step::Starting) {
            if (active) note(w, "started" + after), enter(w, Step::Going);
            else if (waited > kStartMs) note(w, "did not start"), over = true;
        } else if (w.step == Step::Going) {
            if (out > kGapMs) note(w, "ended by itself" + after), over = true;
        } else if (w.step == Step::Finishing) {
            if (out > kOutMs) {
                note(w, "cut short" + after + ", things in hand: " + std::to_string(w.hidden.size())), over = true;
            } else if (waited > kFinishMs) {
                note(w, "not cut short in time: stopped, things in hand: " + std::to_string(w.hidden.size()));
                game::stopTasks(w.ped);
                enter(w, Step::Stopped);
            }
        } else if (waited > kSettleMs) {
            over = true;
        }
        if (!over) continue;
        removeHeld(w);
        enter(w, Step::Done);
        game::standStill(w.ped, 600000);  // until they are told to walk
    }
}

void drawNames() {
    for (const Waiter& w : all) {
        if (w.step != Waiter::Step::Starting && w.step != Waiter::Step::Going) continue;
        game::Position at = game::pedStatus(w.ped).position;
        at.z += 1.2f;
        guides::label(at, 0.018f, w.wait->name, 0xFFFFFFFFu, w.step == Waiter::Step::Starting ? "(starting)" : "");
    }
}

}  // namespace waits
