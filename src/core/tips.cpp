#include "tips.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <vector>

#include "random.h"
#include "reviews_data.h"

namespace tips {
namespace {

float g_scale = 1;

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
float lerp(float a, float b, float t) { return a + (b - a) * t; }

}  // namespace

void configure(float scale) { g_scale = scale; }

Temperament roll() {
    Temperament t;
    const int r = rnd::between(1, 100);
    if (r <= 4) t.neverTips = true;
    else if (r <= 9) t.bigTipper = true;
    t.generosity = static_cast<float>(rnd::between(70, 130)) / 100;
    return t;
}

float carCondition(float body, float engine, float dirt, bool* dirtWorst, float* worst) {
    const float b = body >= 0.95f ? 1 : body <= 0.5f ? std::max(0.1f, 0.2f * body / 0.5f) : lerp(0.2f, 1, (body - 0.5f) / 0.45f);
    const float e = engine >= 0.9f ? 1 : engine <= 0.4f ? std::max(0.05f, 0.3f * engine / 0.4f) : lerp(0.3f, 1, (engine - 0.4f) / 0.5f);
    const float d = dirt <= 0.75f ? 1 : lerp(1, 0.4f, clamp01((dirt - 0.75f) / 0.25f));  // no matter until 75% dirty
    if (dirtWorst) *dirtWorst = d < b && d < e;
    if (worst) *worst = std::min({b, e, d});
    return std::exp(0.4f * std::log(std::max(0.05f, b)) + 0.35f * std::log(std::max(0.05f, e)) + 0.25f * std::log(std::max(0.05f, d)));
}

namespace {
// The car's share of the review: by its worst point, so that a filthy but sound car is still "filthy".
float carPoints(const Ride& r) { return std::max(r.parts.car, ridescore::car(r.carWorst)); }
}  // namespace

Review reviewOf(const Ride& r) {
    constexpr float kWorthSaying = 3;
    const float driving = r.parts.driving + r.parts.crashes;
    const struct {
        float points, most;
        Review mild, bad;
    } parts[] = {{driving, ridescore::kDrivingMost, Review::Bumpy, Review::Rough},
                 {r.parts.late, ridescore::kLateMost, Review::BitLate, Review::VeryLate},
                 {r.parts.wait, ridescore::kWaitMost, Review::SlowToArrive, Review::LongWait},
                 {r.parts.dropOff, ridescore::kDropOffMost, Review::DropAway, Review::DropFar},
                 {carPoints(r), ridescore::kCarMost, r.dirtWorst ? Review::BitDirty : Review::BitBattered,
                  r.dirtWorst ? Review::Filthy : Review::Wreck}};
    const auto* most = &parts[0];
    for (const auto& p : parts)
        if (p.points > most->points) most = &p;
    if (most->points < kWorthSaying) return driving < 1 ? Review::Smooth : Review::Great;
    return most->points >= most->most / 2 ? most->bad : most->mild;
}

std::string note(const Ride& r) {
    static const char* const kNames[] = {"Smooth ride", "Great ride", "A bit bumpy", "Rough ride", "A bit late",
                                         "Very late", "Slow to arrive", "Long wait at pickup", "Dropped off a way off",
                                         "Dropped off far away", "Car a bit dirty", "Car filthy",
                                         "Car a bit battered", "Car a wreck"};
    return kNames[static_cast<int>(reviewOf(r))];
}

namespace {
// Picks from LIST (N items) one not in RECENT, and remembers it (at most KEEP remembered).
template <std::size_t N>
std::string fresh(const char* const (&list)[N], std::vector<int>& recent, std::size_t keep) {
    int pick = 0;
    for (int tries = 0; tries < 50; tries++) {
        pick = rnd::between(0, static_cast<int>(N) - 1);
        if (std::find(recent.begin(), recent.end(), pick) == recent.end()) break;
    }
    recent.push_back(pick);
    if (recent.size() > keep) recent.erase(recent.begin());
    return list[pick];
}
}  // namespace

std::string review(const Ride& r) {
    static std::vector<int> recent[14];
    const int kind = static_cast<int>(reviewOf(r));
    return fresh(reviews_data::kReviews[kind], recent[kind], 20);
}

Crash crashToMention(Crash worst, const Ride& r) {
    static const int kChance[] = {0, 50, 80, 100, 100}, kChanceIfBad[] = {0, 0, 50, 100, 100};
    const bool bad = r.parts.late >= ridescore::kLateMost / 2 || r.parts.wait >= ridescore::kWaitMost / 2 ||
                     r.parts.dropOff >= ridescore::kDropOffMost / 2 || carPoints(r) >= ridescore::kCarMost / 2;
    return rnd::between(1, 100) <= (bad ? kChanceIfBad : kChance)[static_cast<int>(worst)] ? worst : Crash::None;
}

std::string crashReview(Crash crash) {
    static std::vector<int> recent[4];
    if (crash == Crash::None) return {};
    const int kind = static_cast<int>(crash) - 1;
    return fresh(reviews_data::kCrashReviews[kind], recent[kind], 20);
}

std::string luggageReview() {
    static std::vector<int> recent;
    return fresh(reviews_data::kLuggageReviews, recent, 12);
}

const char* crashName(Crash crash) {
    static const char* const kNames[] = {"no crash", "bump", "crash", "bad crash", "wreck"};
    return kNames[static_cast<int>(crash)];
}

int roundTip(float dollars) {
    if (dollars < 0.5f) return 0;
    if (dollars < 5) return static_cast<int>(std::lround(dollars));
    if (dollars <= 20) {  // the notes and round amounts people hand over
        static const int kSteps[] = {5, 6, 8, 10, 12, 15, 20};
        int best = kSteps[0];
        for (int s : kSteps)
            if (std::fabs(static_cast<float>(s) - dollars) < std::fabs(static_cast<float>(best) - dollars)) best = s;
        return best;
    }
    return static_cast<int>(std::lround(dollars / 5)) * 5;
}

Tip decide(float score, int base, int wealth, const Temperament& t) {
    Tip tip;
    const float left = clamp01(score / 100);
    const int w = std::clamp(wealth, 0, 3);
    constexpr float kThreshold = 0.35f;
    if (t.neverTips) {
        tip.why = Tip::Why::NeverTips;
        return tip;
    }
    if (left < kThreshold || base <= 0) return tip;  // Unhappy
    // Whether they tip at all: likelier the happier and the richer they are.
    static const float kLowChance[] = {0.30f, 0.50f, 0.70f, 0.85f}, kHighChance[] = {0.75f, 0.90f, 0.97f, 1.0f};
    const float chance = lerp(kLowChance[w], kHighChance[w], (left - kThreshold) / (1 - kThreshold));
    if (rnd::between(1, 1000) > static_cast<int>(chance * 1000)) {
        tip.why = Tip::Why::Skipped;
        return tip;
    }
    tip.why = Tip::Why::Tipped;
    // How much: a share of the base fare along the curve, moved up by wealth.
    static const float kAt[][2] = {{0.35f, 0.05f}, {0.5f, 0.10f}, {0.8f, 0.175f}, {0.95f, 0.275f}, {1.0f, 0.30f}};
    float share = kAt[0][1];
    for (int i = 1; i < 5; i++)
        if (left <= kAt[i][0]) {
            share = lerp(kAt[i - 1][1], kAt[i][1], (left - kAt[i - 1][0]) / (kAt[i][0] - kAt[i - 1][0]));
            break;
        }
    static const float kWealth[] = {0.85f, 1.0f, 1.15f, 1.3f};
    static const int kMinimum[] = {1, 2, 3, 5};
    share *= kWealth[w] * t.generosity * (t.bigTipper ? 1.8f : 1.0f) * g_scale;
    tip.percent = share * 100;
    tip.dollars = std::max(kMinimum[w], roundTip(static_cast<float>(base) * share));
    if (g_scale <= 0) tip.dollars = 0, tip.percent = 0, tip.why = Tip::Why::Skipped;
    return tip;
}

std::string passengerName(int male) {
    static std::vector<int> recent[3];
    if (male == 1) return fresh(reviews_data::kMaleNames, recent[0], 40);
    if (male == 0) return fresh(reviews_data::kFemaleNames, recent[1], 40);
    return fresh(reviews_data::kNeutralNames, recent[2], 40);
}

}  // namespace tips
