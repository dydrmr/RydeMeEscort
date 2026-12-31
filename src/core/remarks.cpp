#include "remarks.h"

#include <algorithm>
#include <cstdlib>

#include "random.h"
#include "stories.h"

namespace remarks {
namespace {

// A jolt waits a moment before it is answered: a crash often begins as a bump. Then each has a moment of their own.
constexpr std::uint64_t kSettleMs = 250;
constexpr int kSpreadMs = 350;
constexpr std::uint64_t kAfterCrashMs = 500, kStaleMs = 12000;    // the driver's word after a crash: this long after the last reaction; not at all after that
constexpr std::uint64_t kHushMs = 100, kHushedMs = 1000;           // after breaking off a line, before the next one
constexpr std::uint64_t kPoliteMs = 2500;                          // a hello or goodbye waits this long for the end of another line
constexpr std::uint64_t kVoiceMs = 2000;                           // a voice can take a moment to be there
constexpr std::uint64_t kTakenMs = 900, kRefusedMs = 250;          // how long a line may take to begin
constexpr std::uint64_t kLongestMs = 10000, kAfterMs = 1200;       // a reaction, and the silence after it

const std::string kHello = "hello";  // what a hello is called, the driver's and a passenger's

struct Remark {
    game::PedHandle ped, to;  // to: whom the driver speaks to
    bool driver = false;
    std::vector<const char*> left;  // still to be tried, in a random order
    std::string what;
    std::uint64_t at = 0;
    bool jolt = false, crash = false;
    bool cuts = false;   // breaks off what they are saying, and waits for nobody
    bool after = false;  // the driver's, after everyone's reaction to a crash
    bool holds() const { return jolt || after; }  // conversations wait for it
    enum class Step { Due, Asked, Said } step = Step::Due;
    bool hushed = false, insist = false, taken = false;
    std::uint64_t since = 0, stale = 0;
};
std::vector<Remark> remarks;
std::uint64_t calmAt = 0;
bool driverKnown = false;  // the check of a voice has said yes to a line of the driver's: it can be trusted for them

bool same(const game::PedHandle& a, const game::PedHandle& b) { return a.a == b.a && a.b == b.b; }

std::vector<const char*> shuffled(const Names& names) {
    std::vector<const char*> out = names;
    for (int i = static_cast<int>(out.size()) - 1; i > 0; i--)
        std::swap(out[static_cast<std::size_t>(i)], out[static_cast<std::size_t>(rnd::between(0, i))]);
    return out;
}

bool over(const Remark& r, const std::string& how) {
    game::log((r.driver ? "speech: the driver's " : "speech: a passenger's ") + r.what + ": " + how);
    return true;
}

// True once R is done with.
bool go(Remark& r) {
    const std::uint64_t t = game::milliseconds();
    if (t < r.at) return false;
    const game::PedStatus s = game::pedStatus(r.ped);
    if (!s.exists || s.dead) return over(r, "not said, they are gone");
    if (r.step == Remark::Step::Said) {  // a reaction, until its end
        if (game::speaking(r.ped) && t - r.since < kLongestMs) return false;
        calmAt = std::max(calmAt, t + kAfterMs);
        return true;
    }
    if (r.step == Remark::Step::Due) {
        if (!r.since) r.since = t;
        if (game::speaking(r.ped)) {
            if (r.cuts && !r.hushed) {
                r.hushed = true;
                game::hush(r.ped);
            }
            if (t - r.since < (r.cuts ? kHushedMs : kPoliteMs)) return false;
        }
        if (r.hushed && t - r.since < kHushMs) return false;
        // The driver and a passenger one after the other.
        if (!r.jolt && !r.cuts && t - r.since < (r.driver ? 2 * kPoliteMs : kPoliteMs) && game::speaking(r.driver ? r.to : game::playerPed())) return false;
        const auto has = [&](const char* name) { return game::hasLine(r.ped, lineOf(name)); };
        auto found = std::find_if(r.left.begin(), r.left.end(), has);
        if (r.driver) {  // where the check doesn't know the player's voice, their lines are simply tried
            driverKnown = driverKnown || found != r.left.end();
            if (!driverKnown) found = r.left.begin();
        }
        if (found == r.left.end()) {
            if (t - r.since < kVoiceMs) return false;
            return over(r, "none of the lines is in their voice");
        }
        std::rotate(r.left.begin(), found, found + 1);
        const std::uint32_t line = lineOf(r.left[0]);
        r.taken = r.driver ? game::sayTo(r.ped, r.to, line, r.insist) : game::sayLine(r.ped, line, r.insist);
        r.step = Remark::Step::Asked;
        r.since = t;
        return false;
    }
    if (game::saying(r.ped, lineOf(r.left[0]))) {
        over(r, std::string(r.left[0]) + (r.insist ? " (insisted)" : ""));
        r.step = Remark::Step::Said;
        r.since = t;
        return !r.holds();
    }
    if (t - r.since < (r.taken ? kTakenMs : kRefusedMs)) return false;
    r.step = Remark::Step::Due;
    r.since = t;
    if (!r.insist) {  // some lines are only given to who insists, as the game's own scripts do
        r.insist = true;
        return false;
    }
    over(r, std::string(r.left[0]) + " stayed silent" + (r.taken ? "" : ", refused"));
    r.insist = false;
    r.left.erase(r.left.begin());
    return r.left.empty();
}

}  // namespace

Names hellos(const std::string& driver) {
    if (driver == "Jason") return {"greet_friendly", "greet_friendly_male"};
    if (driver == "Lucia") return {"greet_friendly", "greet_friendly_female"};
    return {"greet_friendly"};
}

Names goodbyes(int stars) {
    if (stars >= 4) return {"goodbye_response", "thanks_friendly"};
    if (stars == 3) return {"generic_disappointed"};
    return {"insult_mutter", "go_to_hell", "generic_outrage_callout", "generic_outrage_insult"};
}

Names toJolt(Jolt jolt) {
    if (jolt == Jolt::Bump) return {"bump", "bump_agitated", "generic_shocked", "generic_shocked_high"};
    return {"incoming_reaction", "generic_frightened", "generic_frightened_high"};
}

Names toTheft() {
    return {"generic_outrage_insult", "generic_outrage_driving", "generic_outrage_callout", "generic_curse_to_self",
            "insult_mutter", "fuck_you_back", "go_to_hell", "#03D9E730"};
}

Names driverHellos() { return {"greet_friendly", "greet_response", "#030686CD"}; }

Names driverGoodbyes(int stars, bool toMan) {
    if (stars >= 4)
        return {toMan ? "#1EDC3A76" : "#7EED55F4", "greet_friendly_farewell", "thanks_friendly", "thanks_compliment", "thanks_clerk", "#259E7DEA"};
    if (stars <= 2) return {"#07CE6366"};
    return {};
}

Names driverAfterCrash() {
    return {"#D8A99553", "generic_disappointed", "excuse_me", "generic_curse_med", "generic_shocked_med", "#07082FFF"};
}

std::uint32_t lineOf(const char* name) {
    return *name == '#' ? static_cast<std::uint32_t>(std::strtoul(name + 1, nullptr, 16)) : stories::lineId(name);
}

void say(const game::PedHandle& ped, const Names& names, int pause, const std::string& what) {
    Remark r;
    r.ped = ped, r.left = shuffled(names), r.what = what;
    r.at = game::milliseconds() + static_cast<std::uint64_t>(rnd::between(0, pause));
    remarks.push_back(r);
}

void driverSays(const game::PedHandle& to, const Names& names, int pause, const std::string& what) {
    Remark r;
    r.ped = game::playerPed(), r.to = to, r.driver = true, r.left = shuffled(names), r.what = what;
    r.at = game::milliseconds() + static_cast<std::uint64_t>(pause);
    remarks.push_back(r);
}

void react(const std::vector<game::PedHandle>& peds, Jolt jolt) {
    const bool crash = jolt == Jolt::Crash;
    if (crash && !peds.empty()) {  // (one more crash: still only one word from the driver)
        remarks.erase(std::remove_if(remarks.begin(), remarks.end(), [](const Remark& r) { return r.after && r.step == Remark::Step::Due; }), remarks.end());
        if (std::none_of(remarks.begin(), remarks.end(), [](const Remark& r) { return r.after; })) {
            driverSays(peds.front(), driverAfterCrash(), 0, "word after a crash");
            remarks.back().after = true, remarks.back().stale = game::milliseconds() + kStaleMs;
        }
    }
    for (const auto& ped : peds) {
        const bool worse = std::any_of(remarks.begin(), remarks.end(), [&](const Remark& r) {
            return same(r.ped, ped) && r.crash && !crash && r.step != Remark::Step::Said;
        });
        if (worse) continue;  // about to answer the crash this bump is part of
        // One due or begun gives way, a hello too.
        remarks.erase(std::remove_if(remarks.begin(), remarks.end(), [&](const Remark& r) { return same(r.ped, ped); }), remarks.end());
        say(ped, toJolt(jolt), kSpreadMs, crash ? "reaction to a crash" : "reaction to a bump");
        remarks.back().at += kSettleMs;
        remarks.back().jolt = remarks.back().cuts = true, remarks.back().crash = crash;
    }
}

void outrage(const game::PedHandle& ped) {
    remarks.erase(std::remove_if(remarks.begin(), remarks.end(), [&](const Remark& r) { return same(r.ped, ped); }), remarks.end());
    say(ped, toTheft(), kSpreadMs, "word about the stolen luggage");
    remarks.back().cuts = true;
}

void update() {
    for (std::size_t i = 0; i < remarks.size();) {
        // Someone's goodbye after their reaction, not over it.
        const bool waits = !remarks[i].jolt && std::any_of(remarks.begin(), remarks.end(), [&](const Remark& o) { return o.jolt && same(o.ped, remarks[i].ped); });
        if (remarks[i].after && remarks[i].step == Remark::Step::Due && !remarks[i].since) {  // everyone else's first
            const std::uint64_t t = game::milliseconds();
            if (t > remarks[i].stale) {
                remarks.erase(remarks.begin() + static_cast<std::ptrdiff_t>(i));
                continue;
            }
            if (std::any_of(remarks.begin(), remarks.end(), [](const Remark& o) { return o.jolt; })) {
                remarks[i].at = t + kAfterCrashMs;
                i++;
                continue;
            }
        }
        // The driver's hello goes first, also while it is still to come.
        const bool second = !remarks[i].driver && remarks[i].what == kHello &&
                            std::any_of(remarks.begin(), remarks.end(), [](const Remark& o) { return o.driver && o.what == kHello; });
        if (!waits && !second && go(remarks[i])) remarks.erase(remarks.begin() + static_cast<std::ptrdiff_t>(i));
        else i++;
    }
}

bool any() { return !remarks.empty(); }
bool reacting() {
    return game::milliseconds() < calmAt || std::any_of(remarks.begin(), remarks.end(), [](const Remark& r) { return r.holds(); });
}
void forget() {
    remarks.erase(std::remove_if(remarks.begin(), remarks.end(), [](const Remark& r) { return r.holds(); }), remarks.end());
    calmAt = 0;
}

}  // namespace remarks
