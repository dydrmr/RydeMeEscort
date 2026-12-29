// The driver's record, kept apart for Jason and Lucia (and "other" for a character the mod doesn't know), in
// RydeMeEscort.json beside the .asi. Built to stay the same size however many rydes are driven: lifetime totals and
// star counts, the stars of the last 100 rated rydes (the rating), the last 50 rides in detail, the takings of the last
// week's days, and earnings by neighbourhood (92 at most) and by hour of the week (168). Saved at each drop-off and at log off; the first save of
// a session copies the file to RydeMeEscort.json.bak first, and deletes that once the new file is on the disk. Optional RideLog=1: one CSV line per ride appended to
// RydeMeRides.csv (never read back).
//
// The rating counts: records::tone() (from the rating) leans who requests you (wealthier and airport/cruise trips
// when well rated), how long between requests and how generous passengers start out. Below 4.6 the app warns; below
// 4.3 (RatingSuspension=1) the account is suspended for a game day, then reinstated with a fresh rating. Both wait
// for kMinRated rated rydes. The third suspension is a termination: kTerminatedDays, then rehired with none counted.
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "mail.h"
#include "promos.h"

#include "game.h"

namespace records {

constexpr std::size_t kWindow = 100;  // rated rydes the rating is the average of
constexpr std::size_t kRecent = 50;   // rides kept in detail
constexpr int kMinRated = mail::kGraceRydes;  // rated rydes before the rating counts: the grace period
constexpr int kGraceWarnFrom = 5, kGraceLastFrom = 8;  // rated rydes before HQ's first and last warning during it
constexpr float kWarnBelow = 4.6f, kSuspendBelow = 4.3f;
constexpr int kStrikes = 3;           // the suspension that is a termination
constexpr int kTerminatedDays = 3;    // game days until rehired

struct Ride {
    std::string when;     // game date and time: "2026-12-17 15:31"
    std::string from, to; // the pickup and drop-off places
    std::string review;   // the passenger's review line
    int fare = 0, tip = 0, stars = 0, minutes = 0;
    // Not known for rydes from an early version (empty, 0, -1):
    std::string rider;                      // who paid and wrote the review: "Dana"
    int surge = 0, premium = 0, fees = 0;   // parts of FARE
    long long metres = 0;
    int tipInCash = -1;                     // 1 cash, 0 BuckMe
};
// A game day's takings, for the Earnings page.
struct Day {
    long long day = 0;  // dayOf(gameMinutes)
    long long rydes = 0, fares = 0, tips = 0, bonuses = 0;
};
constexpr int kDays = 7;  // the days the Earnings page shows, today the last
struct Earned {
    long long rydes = 0, dollars = 0;
};

struct Character {
    long long rydes = 0, minutes = 0;          // rydes completed; game minutes with passengers aboard
    long long metres = 0;                      // distance driven with passengers aboard
    long long fares = 0, surge = 0, fees = 0;  // fares as paid (surge and fees are parts of them)
    long long premium = 0;                     // premium service charges, a part of the fares too
    long long tipsCash = 0, tipsBuckMe = 0, faresCash = 0, faresBuckMe = 0;
    long long bestTip = 0, longestMinutes = 0, cancelled = 0, suspensions = 0;
    std::array<long long, 5> stars{};  // rydes rated 1 to 5 stars, all time
    std::string window;                // the last kWindow ratings, oldest first: "5545..."
    long long suspendedUntil = 0;      // game minutes (records::gameMinutes); 0: not suspended
    int strikes = 0;                   // suspensions towards a termination (SUSPENSIONS counts them all, for ever)
    bool terminated = false;           // SUSPENDEDUNTIL is when they are rehired
    bool onboarded = false;            // went through the app's welcome pages (shown to a new escort, once)
    std::string rankCity;              // the city of the last rank seen on the app's home page, and that rank
    int lastRank = 0;
    promos::Book promos;               // RydeMe promotions: the running ones, the first escort's, what was earned
    mail::Box mail;                    // the Inbox: emails from HQ
    int appOnPhone = -1;               // the game's RydeMe app was on this character's phone when last looked: 1 yes,
                                       // 0 no, -1 never looked (the guess until the phone is opened this session)
    std::vector<Ride> recent;          // oldest first, kRecent at most
    std::vector<Day> days;             // the days with takings within a week of the last one
    std::map<std::string, Earned> areas;
    std::array<Earned, 168> hours{};   // by hour of the week, Sunday 00:00 first

    long long earnings() const { return faresCash + faresBuckMe + tipsCash + tipsBuckMe; }
    long long rated() const { return stars[0] + stars[1] + stars[2] + stars[3] + stars[4]; }
};

// "jason", "lucia" or "other", from game::playerCharacter().
std::string characterKey();
// "Jason Duval", "Lucia Caminos", or "" for another character.
std::string fullName(const std::string& key);
Character& current();  // the record of the character being played (made on first use)

void load();               // at start: the file, or nothing (a fresh record)
bool save();               // the whole file (atomic: game::writeFile writes a temp file and swaps it in)
void setRideLog(bool on);  // RideLog in the ini

// The game clock as minutes since 2000-01-01, for suspensions across days.
long long gameMinutes(const game::ClockDate& d);
long long dayOf(long long minutes);  // its day number
// Ride::when back as game minutes; -1 when it can't be read.
long long whenMinutes(const std::string& when);

float rating(const Character& c);   // the average of the window; 5.0 while it is empty
// How the rating leans things: -1 at 4.0 or below, 0 at 4.5, +1 at 5.0.
float tone(float rating);
// How likely a request from a pickup of WEALTH (0..3) is taken through, AIRPORT_OR_CRUISE for those trips: the
// well-rated get fewer of the poorest and more of the rest; the badly rated the other way round.
float acceptance(float tone, int wealth, bool airportOrCruise);
float waitFactor(float rating);     // x the wait between requests: 0.85 at 4.9+, 1 at 4.5, 1.3 at 4.0
float generosity(float tone);       // x passengers' generosity: 0.9 .. 1.1

struct RideResult {
    int fare = 0, surge = 0, premium = 0, fees = 0, tip = 0, stars = 0, minutes = 0;
    long long metres = 0;
    bool fareInCash = false, tipInCash = false;
    std::string from, to, area, review, rider;  // AREA: the pickup's neighbourhood line; RIDER: who wrote the review
};
// What a ride's end means for the account.
enum class Standing { Fine, Warned, Suspended, Terminated };
// Adds the ride to the current character's record, saves, and says whether the rating now warns or suspends
// (SUSPEND: RatingSuspension). NOW: game minutes.
Standing addRide(const RideResult& r, long long now, bool suspend);
void addBonus(long long dollars);  // a promotion's bonus paid, into the day's takings (the caller saves)
void addCancelled();               // a ride given up after the pickup (passengers aboard)
bool suspended(const Character& c, long long now);
// The grace period (the first kMinRated rated rydes, and again after each reinstatement): HQ's emails when the rating
// isn't good enough so far. Below kWarnBelow from the kGraceWarnFrom-th: one; below kSuspendBelow from the
// kGraceLastFrom-th: a last one. The email that is due after a ryde, counted as sent, or null. SUSPEND: RatingSuspension.
const char* graceWarning(Character& c, bool suspend);
// Ends a suspension or termination that has run out: a fresh rating (the window cleared). True when it just ended.
bool reinstate(Character& c, long long now);

}  // namespace records
