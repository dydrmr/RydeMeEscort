// Tips, stars and reviews, from the ride score (ridescore.h: 100 points less what went wrong).
//
// 1. Stars: ridescore::stars of the points left.
// 2. The review is about the part that cost the most points, or praise when none cost 3.
// 3. No tip below 35 points; above it the chance grows with the score and the passenger's wealth (0..3). The amount is a
//    share of the base fare (never of surge or fees): about 10% at 50, 17.5% at 80, 27.5% at 95, 30% at 100, moved
//    up by wealth, with a floor by wealth ($1 / $2 / $3 / $5), times the passenger's temperament and TipScale, then
//    rounded to what people give ($3, $5, $8, $10, $15 ...).
// 4. Temperament, rolled at the request and hidden: generosity 0.7..1.3; 4% never tip, 5% are big tippers (x1.8).
// Several passengers: one of them pays and tips, with the pickup's wealth (option A of the design).
#pragma once
#include <cstdint>
#include <string>

#include "ridescore.h"

namespace tips {

void configure(float scale);  // TipScale: all tips x this

struct Temperament {
    float generosity = 1;
    bool neverTips = false, bigTipper = false;
};
Temperament roll();

// What a finished ride is judged by.
struct Ride {
    ridescore::Parts parts;  // the points off
    bool dirtWorst = false;  // the car's weakest point is dirt (not damage): which reviews it gets
    float carWorst = 1;      // that weakest point alone: what the review is about (a filthy car is "filthy")
};
// The car's condition (game::CarCondition values): body 1 down to 0.2 at half health, engine 1 down to 0.3 when it
// smokes (40%), dirt 1 up to 75% dirty (it doesn't matter until then) down to 0.4 when filthy; together a weighted geometric mean (body 0.4,
// engine 0.35, dirt 0.25). DIRTWORST: dirt is the weakest of the three; WORST: the weakest one's value.
float carCondition(float body, float engine, float dirt, bool* dirtWorst = nullptr, float* worst = nullptr);
// The kind of review: the part that cost the most (rough driving and crashes together), or praise when none cost 3.
enum class Review { Smooth, Great, Bumpy, Rough, BitLate, VeryLate, SlowToArrive, LongWait, DropAway, DropFar,
                    BitDirty, Filthy, BitBattered, Wreck };
Review reviewOf(const Ride& r);
std::string note(const Ride& r);       // the kind's short name: "A bit late" (log, debug window)
// What the passenger writes: one of 55 lines for that kind (reviews_data.h), not one used in the last 20 of its kind.
std::string review(const Ride& r);

// The worst collision of the ride (ridescore.h grades them; scrapes and being hit while stopped don't count), and
// whether the review is about it. The harder it was the likelier: bump 50%, crash 80%, bad crash and wreck always.
// When something else was bad too (late, the wait, the drop-off, the car: half its points or more), a bump isn't mentioned and a
// crash half the time. Only the words: stars and tips don't change.
enum class Crash { None, Bump, Crash, Bad, Wreck };
Crash crashToMention(Crash worst, const Ride& r);  // None: the review is about the rest of the ride
std::string crashReview(Crash crash);                 // 55 lines for each, none of the last 20 of its kind again
std::string luggageReview();                          // the driver left with their suitcase
const char* crashName(Crash crash);                   // "bad crash" (log)

struct Tip {
    enum class Why { Tipped, Unhappy, NeverTips, Skipped } why = Why::Unhappy;  // Skipped: the chance roll said no
    float percent = 0;  // of the base fare, before rounding (0: no tip)
    int dollars = 0;
};
// BASE: the fare without surge or fees. Uses the mod's random numbers (whether they tip).
// SCORE: the points left, 0..100.
Tip decide(float score, int base, int wealth, const Temperament& t);
int roundTip(float dollars);  // to an amount people hand over
// A first name for the passenger who pays (the rating panel's "from Dana"), by their look: MALE 1, 0 female, -1 not
// known (names that suit anyone). 186 / 173 / 88 names; none of the last 40 handed out is used again.
std::string passengerName(int male = -1);

}  // namespace tips
