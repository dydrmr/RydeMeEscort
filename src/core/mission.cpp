#include "mission.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <map>

#include "bags.h"
#include "waits.h"
#include "categories.h"
#include "departures.h"
#include "dispatch.h"
#include "areas.h"
#include "tips.h"
#include "remarks.h"
#include "ridescore.h"
#include "gforce.h"
#include "pace.h"
#include "pages.h"
#include "premium.h"
#include "promos.h"
#include "records.h"
#include "regions.h"
#include "stories.h"
#include "calls.h"
#include "talk_plan.h"
#include "streets.h"
#include "fare.h"
#include "geometry.h"
#include "gates.h"
#include "hazards.h"
#include "held_up.h"
#include "hud.h"
#include "locations.h"
#include "messages.h"
#include "random.h"
#include "ryde_range.h"
#include "seating.h"
#include "spawner.h"
#include "surge.h"
#include "trunk.h"
#include "ui.h"

namespace mission {
namespace {

using game::Position;
using locations::Location;
using locations::Pose;

// Distances in metres, times in milliseconds.
constexpr float kSpawnRange = 250;
// Beyond this a new passenger is held still until the player is closer and the ground has loaded.
constexpr float kHoldRange = 110;
constexpr float kRepositioned = 0.25f, kRepositionTurn = 0.35f;  // metres, radians: the car counts as moved
// Arriving: within this of the marker, the chime plays and "Stop at the marker" shows (pickup and drop-off alike).
constexpr float kArriveRange = 30;
constexpr float kStopPickup = 70, kStopDestination = 75;  // then stopping anywhere this close counts
// None of them count from another level: the airport's departures road is 6.7 m above arrivals. Slopes, and heights saved
// a little off, stay within this.
constexpr float kSameLevel = 4;
constexpr float kBoardRange = 9, kNudge = 2, kDoorRange = 4.5f;  // kDoorRange: from here to their own car door
constexpr float kStoppedSpeed = 0.6f;  // m/s
constexpr std::uint64_t kOnFootLimit = 30000, kHonkCooldown = 750, kWarpGrace = 3000, kLeavePatience = 6000,
                        kApproachPatience = 90000, kRespawnDelay = 2000;
// How long a passenger has to get in: longer the further off they are, then they are put in their seat.
constexpr std::uint64_t kBoardLeast = 45000, kBoardMost = 120000, kBoardPerMetre = 2000;
constexpr int kSpawnAttempts = 2, kRespawns = 4;
constexpr float kImmuneSpeed = 2.2352f;   // 5 mph, in m/s
constexpr float kHazardSpeed = 4.4704f;   // 10 mph
constexpr std::uint64_t kHazardLingerMs = 4000;  // hazards stay on this long after the last passenger is out
// The bag goes when their car door opens with them this close; or once they have been at the door for a while and it
// stays shut, or haven't moved for a while near the car (the bag may be why).
constexpr float kBagOpening = 2.5f, kBagAtDoor = 1.5f, kBagNearCar = 10, kBagStill = 0.3f;
constexpr std::uint64_t kBagStillMs = 2500, kBagAtDoorMs = 4000;
// Suitcases go in the trunk. A Ryder has this long to get there (again when the car moves), or takes theirs along to the door.
constexpr std::uint64_t kTrunkPatience = 20000, kTrunkFaceMs = 700;
// At the open trunk: they reach in for about a second (each a little different), and stay a moment with the suitcase in or in hand.
constexpr int kReachFromMs = 800, kReachToMs = 1500;
constexpr std::uint64_t kPutInMs = 700, kTakenOutMs = 1300;  // the second from when it is on its way to their hand (about 0.5 s)
constexpr float kAtTrunk = 0.9f, kNearlyAtTrunk = 2;     // from where they are to stand; the second once they stand still
constexpr float kTrunkApart = 0.75f;                     // beside each other behind the car
constexpr float kDrivesOff = 4;                          // the car rolling and this far from there: they shout after it
constexpr float kDroveOff = 20;                          // the car this far from where they got out: gone with their suitcase
constexpr std::uint64_t kUnloadMost = 45000;             // however often the car is moved
constexpr int kFareIfKept = 100;                         // in 100 of the fare: what is still paid then (no tip, one star)
// In the rain: how often it is checked whether a passenger is under cover, and how old the last look may be to count at all.
constexpr std::uint64_t kLookUpMs = 200, kLookUpStaleMs = 2000;
constexpr int kCashTipsInTen = 4;  // how often a tip is handed over in cash, all of it; the rest are tipped in the app, with the fare

struct Passenger {
    enum class State { Waiting, Spawning, Present, Virtual };
    State state = State::Waiting;
    Pose spot{};
    spawner::Ticket ticket = 0;
    int attempts = 0, blip = 0;
    game::PedHandle ped;
    game::Seat seat = game::Seat::RearRight;
    bool held = false, entering = false, toDoor = false, wasSeated = false, warped = false, out = false, forcedOut = false;
    bool bagBack = false;      // out of the car, and given back the bag they came with, if any
    bool bagRolled = false;    // whether they carry a bag or luggage: rolled once they stand on loaded ground
    Position bagAt{};          // boarding with a bag: where they were last seen moving, and when
    std::uint64_t bagMovedAt = 0, bagDoorAt = 0;  // bagDoorAt: at their car door since (0: not there)
    // Their suitcase and the trunk: on the way there with it, in there, on the way there to get it.
    enum class Case { None, ToLoad, Loaded, ToUnload } luggage = Case::None;
    bool trunkClose = false;   // sent to their place behind the car, not just to the car
    float trunkSide = 0;       // that place: metres to the right of the middle
    Position trunkCar{}, trunkLast{}, unloadCar{};  // where the car stood when they were sent, where they were last seen moving, where the car stood when they got out
    std::uint64_t trunkUntil = 0, trunkMovedAt = 0, trunkAt = 0, unloadUntil = 0;  // trunkAt: at the trunk since (0: not there)
    std::uint64_t reachUntil = 0, putInAt = 0, takenOutAt = 0;
    bool shouted = false;      // after the car that leaves with their suitcase
    // at the open trunk: busy until; when the suitcase went in, and came out (0: not yet)
    bool covered = false, coverSeen = false;  // in the rain: something over their head; what the last look up said
    std::uint64_t lookedUpAt = 0;
    bool greetRolled = false;  // the hello: rolled on first being seated
    std::uint64_t retryAt = 0, doorUntil = 0, boardBy = 0, leaveAt = 0, outAt = 0;
};

struct Fare {
    Location pickup, destination;
    float surgeDemand = 0, surgeMultiplier = 1;  // rolled at dispatch (wealth 0 never rides with a surge on)
    int wealth = 0;  // the passengers' wealth, rolled at dispatch: at least the pickup's (its minimum)
    std::vector<Passenger> passengers;
    game::GroupHandle group;
    std::vector<game::PedHandle> arrived;  // out of the car, to be seen off together
    float paceGiven = 1;                   // the pace the walk to the car was ordered at (rain changes it)
    Pose dropSpot{};
    bool hasDropSpot = false;
    fare::Quote quote{};
    float healthAtPickup = 1;
    float progressSpan = 0;
    // The driving distance pickup to drop-off from the game's route planner, measured before the request shows (0: not
    // known, the straight line x RouteFactor is used); the ticket while it is being measured.
    float roadMetres = 0;
    int routeTicket = 0;  // the progress bar's whole length: the trip, or more if the player is ever further away
    // Where the car stood when the passengers were told where to go: if it moves, they are told again.
    Position orderedCar{};
    float orderedHeading = 0;
    std::uint64_t orderedAt = 0;
    int pickupHour = 12;
    std::uint64_t offeredAt = 0;  // the request is up, waiting to be accepted (0: not, or accepted)
    std::uint64_t pickedUpAt = 0, arrivedAt = 0;
    std::uint64_t requestedAt = 0, atPickupAt = 0;  // the request, and reaching the pickup (30 m): the pickup wait
    std::uint64_t heldUpMs = 0, pickupHeldUpMs = 0;  // of the ride and of that wait, standing at red lights and behind other cars
    float stopMetres = -1;                          // how far from the drop-off marker the car stopped (-1: not yet)
    tips::Temperament temperament;                  // rolled at the request, hidden
    std::string payer;                              // the passenger who pays and rates: "Dana"
    game::CarCondition car;                         // the car as the passengers found it getting in
    bool carRead = false;
    talkplan::Plan talk;       // a story or a phone call on the way (talk_plan.h)
    bool talkDecided = false;
    std::uint64_t roughAt = 0;  // the last crash or hard driving (0: none)
    int felt[2] = {0, 0};  // the bumps and crashes they have answered
    bool driverGreeted = false, driverSaidBye = false;
    int roughCount = 0;
    bool luggageKept = false;  // the driver left before they had their suitcases back
    std::string storyShared;   // what their voices have together, read at the pickup (empty: not known yet)
    std::uint64_t spawnedAt = 0, voicesAskedAt = 0;  // all of them there since; their voices last asked
};

config::Settings settings;
std::vector<std::pair<std::string, std::string>> settingsToSave;  // changed in the phone app, not in the ini yet (saveSettings)
std::uint64_t settingsChangedAt = 0;  // when the last of them was
bool on;
Stage current = Stage::Standby;
std::uint64_t stageSince, nextFareAt, lastInCar, lastHonk;
// This session (since the latest log on): fares and tips in dollars, and the summary shown after logging off.
long long sessionFares, sessionTips;
int sessionRydes;
std::uint64_t summaryUntil;
// The record as the shift began, for the summary: the rating, the rydes rated, the five-star ones, the distance.
float shiftStartRating = 5;
long long shiftStartRated = 0, shiftStartFive = 0, shiftStartMetres = 0;
// Shift length in game time: the game clock's minutes of the week, added up while logged on.
int shiftClock;
long long shiftGameMinutes;
// Time driven (the app's lifetime stat, in records): game minutes with passengers aboard, from pickup to drop-off.
int rideClock = -1;  // the week minute the ride in progress started; -1: no passengers aboard
double rideMetres = 0;  // driven so far on the ride in progress
Position rideLast{};    // where the car was at the last count
bool rideLastSet = false;

// Each tick with passengers aboard: the distance since the last tick (jumps of over 60 m in a tick, a teleport or a
// reload, don't count).
void countDistance(const Position& at) {
    if (rideClock < 0) {
        rideLastSet = false;
        return;
    }
    if (rideLastSet) {
        const double dx = at.x - rideLast.x, dy = at.y - rideLast.y, dz = at.z - rideLast.z;
        const double step = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (step < 60) rideMetres += step;
    }
    rideLast = at;
    rideLastSet = true;
}

int weekMinute() {
    int h, m;
    game::clockTime(h, m);
    return (game::dayOfWeek() * 24 + h) * 60 + m;
}

// Minutes of the ride in progress so far (0 with no passengers aboard).
long long rideMinutesSoFar(int nowClock) { return rideClock < 0 ? 0 : ((nowClock - rideClock) % 10080 + 10080) % 10080; }

// The ride's minutes so far, and the ride over (dropped off, or the passengers left). -1: no ride was going.
long long endRide() {
    if (rideClock < 0) return -1;
    const long long minutes = rideMinutesSoFar(weekMinute());
    rideClock = -1;
    return minutes;
}

void countShift() {
    const int nowClock = weekMinute();
    shiftGameMinutes += ((nowClock - shiftClock) % 10080 + 10080) % 10080;  // across midnight and Sunday too
    shiftClock = nowClock;
}
// The shift summary on the phone after logging off, for this long; logging on waits until it is over.
constexpr std::uint64_t kSummaryMs = 7000;
constexpr float kSurgeNearMetres = 3000;  // the phone's surge pills: places within this of you
Fare job;
// Premium Ryders are pickier: x the points off.
float strictness() { return job.quote.premium > 0 ? premium::kStrictness : 1; }
bool immune;  // the player is currently shielded
std::uint64_t immuneAt;
std::string dispatchText;
// The request panel (a fare offered, kOfferMs to accept): when it showed, and when it closed (it shrinks away), and how.
constexpr std::uint64_t kOfferMs = 15000;
std::uint64_t requestShownAt = 0, requestClosedAt = 0;
enum class RequestEnd { Folded, Accepted, Declined };  // Folded: timed out, or gone with the shift
RequestEnd requestEnd = RequestEnd::Folded;
ui::RequestPanel lastRequest;  // as last drawn: drawn closing
// The current fare's ends, for the panels and the debug window: the zone (the game's own regions) and the street and crossing there.
struct EndInfo {
    regions::Area area;
    std::string line;  // its area: "Ocean Beach, Vice Beach"
    std::uint32_t street = 0, crossing = 0;
    std::string shown() const { return streets::inFront(street, crossing, line); }  // on the panels, under the stop's name
};
EndInfo pickupEnd, dropEnd;
std::uint64_t streetsTriedAt;  // the street call again every few seconds while an end has none (roads far off load later)


// Speed, measured from the player's own movement.
Position lastPosition;
std::uint64_t lastSample;
float speed;

std::uint64_t now() { return game::milliseconds(); }
constexpr int kGreetChance = 80;      // in 100, for each passenger
constexpr int kGreetPauseMs = 1000;   // the most a hello waits after they sit down (2000 at first)
constexpr std::uint64_t kForcedCallMs = 4000;     // a forced call: that long after everyone got in
constexpr std::uint64_t kStoryPatienceMs = 6000;  // the most it waits for everyone to be seated and done with their hellos
constexpr int kByeChance = 80;        // in 100, for each passenger
constexpr int kDriverByeMs = 1300;    // the driver's own goodbye after the door opens: after theirs, if they say one
constexpr int kDriverHelloMs = 1000;  // the driver's hello after the first passenger's door begins to open
constexpr float kAtDoor = 1.8f;       // m from their car door: at it
constexpr int kByePauseMs = 1000;     // the most a goodbye waits after they open the door (2000 at first)

// How fast passengers out in the open go to the car: their usual walk in the dry, hurrying in the rain (pace.h).
float rainPace() { return pace::forRain(game::rainLevel()); }

// The same for this one: they only hurry where the rain reaches them. After the first look, two in a row
// must agree before it changes: a gap in an awning or a wire overhead is no reason to change pace.
float paceOf(Passenger& p) {
    const float speed = rainPace();
    if (speed <= pace::kWalk) return speed;
    if (!p.lookedUpAt || now() - p.lookedUpAt >= kLookUpMs) {
        const game::Sky sky = game::skyAbove(p.ped);
        const bool under = sky == game::Sky::Covered;  // no answer: as in the open
        const bool fresh = p.lookedUpAt && now() - p.lookedUpAt < kLookUpStaleMs;
        if (!fresh || under == p.coverSeen) p.covered = under;
        p.coverSeen = under;
        p.lookedUpAt = now();
    }
    return p.covered ? pace::kWalk : speed;
}

void lookUpStreets() {
    streetsTriedAt = now();
    for (auto [end, at] : {std::pair<EndInfo*, Position>{&pickupEnd, job.pickup.stop.position},
                           std::pair<EndInfo*, Position>{&dropEnd, job.destination.stop.position}})
        if (!end->street) game::streetAt(at, end->street, end->crossing);
}

int hour() {
    int h, m;
    game::clockTime(h, m);
    return h;
}

void enter(Stage next) {
    current = next;
    stageSince = now();
    game::log(std::string("stage: ") + name(next));
}

void clearBlip() { game::clearRoute(); }

void setTarget(const Position& at) {
    clearBlip();
    game::setRoute(at);
}

bool inCar() {
    game::VehicleStatus v;
    return game::vehicleStatus(v);
}

float carHealth() {
    game::VehicleStatus v;
    return game::vehicleStatus(v) ? v.health : 1;
}

// The ryde score's chart: 4 points a second, the last minute (the panel shows the last 30 s of it).
constexpr std::uint64_t kScoreEveryMs = 250;
constexpr std::size_t kScoreKept = 240, kScoreShown = 120;
std::vector<float> scoreHistory;
std::uint64_t scoreAt = 0;

// While passengers are aboard: each new g-force sample into the ride score.
void measureRide() {
    static std::uint64_t seen = 0;
    if (gforce::samples() == seen) return;
    seen = gforce::samples();
    if (game::paused() || !gforce::recording() || gforce::history(gforce::X).empty()) return;
    ridescore::sample(now(), gforce::history(gforce::X).back(), gforce::history(gforce::Y).back(),
                      gforce::history(gforce::Z).back(), gforce::speed());
}

// The late timer and the pickup wait: while the car stands at a red light or behind another car, only a sixth of the time
// counts (held_up.h).
heldup::Why heldUp = heldup::Why::No;  // now
void measureWaiting(const Position& player) {
    static std::uint64_t last = 0, waited = 0;  // the last tick, and how long this time already
    static bool standing = false;
    const std::uint64_t t = now(), elapsed = last && t > last ? t - last : 0;
    last = t;
    const heldup::Why was = heldUp;
    heldUp = heldup::Why::No;
    game::Motion m;
    std::uint64_t* const total = current == Stage::Driving ? &job.heldUpMs : current == Stage::DrivingToPickup ? &job.pickupHeldUpMs : nullptr;
    const bool timed = total && game::vehicleMotion(m);
    if (!timed) standing = false;
    if (timed && heldup::stands(std::hypot(m.velocity.x, m.velocity.y), standing))
        heldUp = heldup::look(player, m.forward, game::carsNear(heldup::kWitnesses), game::lightAhead());
    else if (was != heldup::Why::No || timed)
        game::forgetTraffic();
    if (heldUp != heldup::Why::No) {
        if (was == heldup::Why::No) waited = 0;
        waited += elapsed;
        *total += elapsed;
    } else if (was != heldup::Why::No && waited >= 1000) {
        char text[96];
        std::snprintf(text, sizeof(text), "late timer: %.0f s held up (last: %s) counted as %.1f s", waited / 1000.0, heldup::name(was),
                      (waited - heldup::forgiven(waited)) / 1000.0);
        game::log(text);
    }
}
// The ride so far, or all of it: by the clock, and as the late timer counts it.
std::uint64_t rideMs() {
    const std::uint64_t end = job.arrivedAt ? job.arrivedAt : now();
    return job.pickedUpAt && end > job.pickedUpAt ? end - job.pickedUpAt : 0;
}
std::uint64_t countedMs() {
    const std::uint64_t ride = rideMs(), off = heldup::forgiven(job.heldUpMs);
    return ride > off ? ride - off : 0;
}
// The pickup wait so far, or all of it, as it is counted.
std::uint64_t pickupMs() {
    const std::uint64_t end = job.atPickupAt ? job.atPickupAt : now(), off = heldup::forgiven(job.pickupHeldUpMs);
    return end > job.requestedAt + off ? end - job.requestedAt - off : 0;
}

bool stopped() { return inCar() && speed < kStoppedSpeed; }

bool atStop(const Position& player, const Position& stop, float metres) {
    return geometry::withinOnLevel(player, stop, metres, kSameLevel);
}

bool many() { return job.passengers.size() > 1; }

// While stopped in the car on a mission nobody in the world reacts to the player, so a hotel's valet
// doesn't keep telling them to leave. Set again every 2 s, as the game may take it back.
void updateImmunity() {
    const bool want = on && settings.stopImmunity && inCar() && speed < kImmuneSpeed;
    if (want == immune && !(want && now() - immuneAt > 2000)) return;
    immune = want;
    immuneAt = now();
    game::setImmunity(want);
}

// The hazard lights at the pickup and the drop-off: on once slow within the arrival range (or once the passengers move),
// off when the ryde drives on, kHazardLingerMs after everyone is out, when the shift ends or the car leaves the stop.
bool hazardStop;
std::uint64_t hazardsUntil;  // the drop-off is over: on until then, 0 otherwise
bool hazardLeaving;          // the last frame was passengers getting out
void updateHazards(const Position* player) {
    const bool pickup = current == Stage::StoppingAtPickup || current == Stage::Approaching || current == Stage::Boarding;
    const bool dropOff = current == Stage::StoppingAtDestination || current == Stage::Leaving;
    if (hazardLeaving && hazardStop && current == Stage::Standby) hazardsUntil = now() + kHazardLingerMs;
    hazardLeaving = current == Stage::Leaving;
    if (!on || !player || !settings.hazardsAtStops || !(pickup || dropOff)) {
        const bool linger = on && player && settings.hazardsAtStops && current == Stage::Standby && now() < hazardsUntil;
        if (!linger) hazardsUntil = 0;
        hazardStop = linger;
    } else {
        const Position& stop = (pickup ? job.pickup : job.destination).stop.position;
        const bool moving = current == Stage::StoppingAtPickup || current == Stage::StoppingAtDestination;
        if (!atStop(*player, stop, pickup ? kStopPickup : kStopDestination)) hazardStop = false;
        else if (inCar() && speed < kHazardSpeed && (!moving || atStop(*player, stop, kArriveRange))) hazardStop = true;
    }
    hazards::update(hazardStop);
}

void sample(const Position& player) {
    const std::uint64_t t = now(), elapsed = t - lastSample;
    if (lastSample && elapsed < 200) return;
    speed = lastSample && elapsed < 2000 ? geometry::distance(player, lastPosition) * 1000 / static_cast<float>(elapsed) : 99;
    lastPosition = player;
    lastSample = t;
}

// ---- Passengers ---------------------------------------------------------------

// Everyone waits together, around one of the recorded spawn points.
std::vector<Passenger> passengersFor(const Location& at, int count) {
    Pose spot;
    if (!at.pedSpawns.empty()) {
        spot = at.pedSpawns[static_cast<std::size_t>(rnd::between(0, static_cast<int>(at.pedSpawns.size()) - 1))];
    } else {  // none recorded: 4 m to the right of the parked taxi, facing it
        const float h = at.stop.heading;
        const Position p = at.stop.position;
        spot = {{p.x + 4 * std::cos(h), p.y + 4 * std::sin(h), p.z}, h + geometry::kPi / 2};
    }
    static const float offsets[] = {0, 0.9f, -0.9f};
    std::vector<Passenger> out(static_cast<std::size_t>(count));
    for (std::size_t i = 0; i < out.size(); i++) {
        out[i].spot = spot;
        out[i].spot.position.x += offsets[i % 3] * std::cos(spot.heading);
        out[i].spot.position.y += offsets[i % 3] * std::sin(spot.heading);
    }
    return out;
}

bool passengersReady() {
    return std::all_of(job.passengers.begin(), job.passengers.end(), [](const Passenger& p) {
        return p.state == Passenger::State::Present || p.state == Passenger::State::Virtual;
    });
}

std::vector<game::PedHandle> presentPeds() {
    std::vector<game::PedHandle> peds;
    for (const auto& p : job.passengers)
        if (p.state == Passenger::State::Present) peds.push_back(p.ped);
    return peds;
}

void disband() {
    if (job.group.a || job.group.b) game::ungroup(job.group);
    job.group = {};
}

void group(const std::vector<game::PedHandle>& peds) {
    if (peds.size() > 1 && !job.group.a && !job.group.b)
        job.group = game::groupPeds(peds.data(), static_cast<int>(peds.size()));
}

void updateSpawns(const Position& player) {
    bool arrivedNow = false;
    for (auto& p : job.passengers) {
        if (p.state == Passenger::State::Waiting) {
            if (now() < p.retryAt) continue;
            p.ticket = spawner::request({p.spot.position, p.spot.heading, job.wealth});
            p.attempts++;
            p.state = Passenger::State::Spawning;
        } else if (p.state == Passenger::State::Spawning) {
            const spawner::Result r = spawner::take(p.ticket);
            if (r.state == spawner::State::Pending) continue;
            if (r.state == spawner::State::Ready) {
                p.ped = r.ped;
                p.bagRolled = false;
                p.state = Passenger::State::Present;
                game::makePassenger(p.ped);
                game::standStill(p.ped, 600000);
                p.held = geometry::distance(player, p.spot.position) > kHoldRange;
                if (p.held) game::holdPed(p.ped, true);
                arrivedNow = true;
            } else if (geometry::distance(player, p.spot.position) > kHoldRange) {
                p.state = Passenger::State::Waiting;  // probably too far off yet: try again closer in
                p.retryAt = now() + kRespawnDelay;
                p.attempts = 0;
            } else if (p.attempts < kSpawnAttempts) {
                p.state = Passenger::State::Waiting;
            } else {
                p.state = Passenger::State::Virtual;  // the fare still works, with nobody to see
                game::notify("A passenger could not be created: see ViceHook.log");
            }
        } else if (p.state == Passenger::State::Present && p.held &&
                   geometry::distance(player, p.spot.position) <= kHoldRange) {
            p.held = false;
            game::holdPed(p.ped, false);
            if (std::fabs(game::pedStatus(p.ped).position.z - p.spot.position.z) > 3) game::movePed(p.ped, p.spot.position);
        }
        if (p.state == Passenger::State::Present && !p.held && !p.bagRolled) {
            p.bagRolled = true;
            static constexpr bags::Kind kForced[] = {bags::Kind::None, bags::Kind::Suitcase, bags::Kind::Briefcase, bags::Kind::Duffle};
            const bags::Kind bag = settings.forceLuggage ? kForced[settings.forceLuggage] : bags::roll(job.pickup, job.destination);
            if (bag != bags::Kind::None)
                bags::give(p.ped, bag);  // they just stand: most waits need that hand
            else if (current == Stage::DrivingToPickup)
                waits::begin(p.ped, job.pickup.types, hour(), game::rainLevel());
        }
    }
    if (arrivedNow && passengersReady()) group(presentPeds());
}

void clearPassengerBlips() {
    for (auto& p : job.passengers) {
        if (p.blip) game::removeBlip(p.blip);
        p.blip = 0;
    }
}

// Passengers still in the car when a fare is dropped (the missions turned off, say): asked to get out, and let go
// once they are out, so nobody is left sitting in the player's car.
struct Exiting {
    game::PedHandle ped;
    std::uint64_t since = 0, outAt = 0;
    bool forced = false;
};
std::vector<Exiting> exiting;

void updateExits() {
    if (exiting.empty()) return;
    for (auto e = exiting.begin(); e != exiting.end();) {
        const game::PedStatus s = game::pedStatus(e->ped);
        bool done = !s.exists || s.dead;
        if (!done && s.seated) {
            e->outAt = 0;
            if (!e->forced && now() - e->since > kLeavePatience) {
                game::leaveVehicle(e->ped, true);
                e->forced = true;
                e->since = now();
            } else if (e->forced && now() - e->since > 3000) {
                done = true;  // stuck: let the game have them
            }
        } else if (!done) {
            if (!e->outAt) e->outAt = now();
            done = now() - e->outAt >= 250;  // fully out of the door before they are let go
        }
        if (!done) {
            ++e;
            continue;
        }
        if (s.exists && !s.dead && !s.seated) {
            // Out of the car: walk away from it before being let go (beside it, some try to take it back).
            Position car;
            float heading;
            if (!game::vehiclePose(car, heading)) game::playerPosition(car);
            departures::walkAway(e->ped, car);
        } else {
            game::releasePed(e->ped);
        }
        e = exiting.erase(e);
        if (exiting.empty()) game::closePassengerDoors();
    }
}

void releaseExits() {
    for (const auto& e : exiting) game::releasePed(e.ped);
    exiting.clear();
}

// Lets go of every ped and marker belonging to the fare.
void dropFare() {
    if (const long long cut = endRide(); cut >= 0) {  // a ride cut short: its time and distance count, and it counts as cancelled
        records::current().minutes += cut;
        records::current().metres += static_cast<long long>(rideMetres);
        records::addCancelled();
    }
    for (const auto& p : job.passengers)  // (those dropped off keep theirs)
        if (p.state == Passenger::State::Present) bags::take(p.ped), waits::forget(p.ped);
    for (const auto& ped : job.arrived) bags::take(ped);
    trunk::letGo();
    ridescore::stop();
    remarks::forget();
    if (job.routeTicket) game::roadDistanceCancel(job.routeTicket);
    job.routeTicket = 0;
    clearPassengerBlips();
    disband();
    for (auto& p : job.passengers) {
        if (p.state == Passenger::State::Spawning) spawner::cancel(p.ticket);
        if (p.state == Passenger::State::Present) {
            if (p.held) game::holdPed(p.ped, false);
            if (game::pedStatus(p.ped).seated) {
                game::leaveVehicle(p.ped, false);
                exiting.push_back({p.ped, now()});
            } else if (p.held) {
                game::releasePed(p.ped);  // still where they spawned, away from the car
            } else {
                // On their way to the car (or getting in): they turn and walk away from it instead.
                Position car;
                float heading;
                if (!game::vehiclePose(car, heading)) game::playerPosition(car);
                departures::walkAway(p.ped, car);
            }
        }
    }
    for (const auto& ped : job.arrived) game::releasePed(ped);
    job = Fare{};
    clearBlip();
}

// ---- Starting and ending ------------------------------------------------------

// How busy it is where the player is now (no pickup chosen yet: the next one will be near): for the wait before the
// next request.
float demandHere() {
    Position p;
    if (!game::playerPosition(p)) return 1;
    const surge::Profile area = areas::profileAt(p.x, p.y);
    return surge::demand(game::dayOfWeek(), hour(), area, 0, game::rainLevel()) * surge::wobble(area, now());
}

bool warnedThisShift = false;  // the low-rating warning, once a shift

// The wait before the next request: by how busy it is here, then by the rating (sooner when well rated).
std::uint64_t waitMs(float busy) {
    return static_cast<std::uint64_t>(static_cast<double>(dispatch::nextFareWaitMs(busy)) *
                                      records::waitFactor(records::rating(records::current())));
}

void standby() {
    dropFare();
    const float busy = demandHere();
    nextFareAt = now() + waitMs(busy);
    dispatchText = "Searching for Ryders...";
    enter(Stage::Standby);
}


void end(const std::string& why) {
    if (!why.empty()) game::notify(why);
    if (job.offeredAt) requestClosedAt = now(), requestEnd = RequestEnd::Folded;  // a request up: it closes with the shift
    dropFare();
    on = false;
    updateImmunity();
    updateHazards(nullptr);
    current = Stage::Standby;
    game::playSound(game::Sound::LogOff);
    countShift();
    records::save();
    summaryUntil = now() + kSummaryMs;  // the session's earnings; logging on waits until it is gone
}

dispatch::Limits limits() { return {settings.minDistance, settings.maxDistance}; }

// Dispatch's index of the saved locations, rebuilt when they change (a load or an editor save).
const dispatch::Index& locationIndex() {
    static std::optional<dispatch::Index> index;
    static int builtFor = -1;
    if (!index || builtFor != locations::version()) {
        index.emplace(locations::all());
        builtFor = locations::version();
    }
    return *index;
}

// Whether the player's car is a premium one (premium.h), in at least this condition.
bool premiumCar(float least = premium::kGoodCondition) {
    game::CarPrice price;
    game::CarCondition car;
    return settings.premiumCarPrice > 0 && game::carPrice(price) && game::carCondition(car) &&
           premium::qualifies(price.dollars, price.item, settings.premiumCarPrice, tips::carCondition(car.body, car.engine, car.dirt), least);
}

// The busy time it is now: the notice on Home, and more rides to and from the beaches on a beach day.
surge::Event busyEvent() {
    return surge::eventAt(game::dayOfWeek(), hour(), surge::beachWeather(game::weather().state, game::rainLevel()));
}
int beachShare() { return busyEvent() == surge::Event::BeachDay ? dispatch::kBeachDayPercent : dispatch::kAsAnyPlace; }

bool chooseDestination() {
    const auto to = dispatch::destination(locationIndex(), job.pickup, hour(), limits(), settings.airportDepartures,
                                          settings.hotelAttractions, beachShare());
    if (!to) return false;
    job.destination = *to;
    return true;
}

// The surge for a request from PICKUP, rolled now: the demand there and the multiplier (1: no surge).
void rollSurge(const Location& pickup, float& demand, float& m) {
    demand = 0;
    m = 1;
    if (!settings.surge) return;
    const surge::Profile area = areas::profileAt(pickup.stop.position.x, pickup.stop.position.y);
    demand = surge::demand(game::dayOfWeek(), hour(), area, categories::of(pickup.types), game::rainLevel()) *
             surge::wobble(area, now());
    m = surge::multiplier(demand, settings.surgeMax);
}

void dispatchFare(const Position& player) {
    // A pickup with nowhere it may go (an airport with no hotel, home or office saved, say): another pickup. The surge
    // is rolled here, with the pickup: passengers of wealth 0 never pay a surge, so one of them gives up and another
    // pickup is tried (in a quiet spell, with no surge, they ride as usual).
    bool found = false, priced = false;
    for (int attempt = 0; attempt < 8 && !found; attempt++) {
        const auto from = dispatch::pickup(locationIndex(), player, hour(), limits(), beachShare());
        if (!from) break;
        job = Fare{};
        job.pickup = *from;
        rollSurge(job.pickup, job.surgeDemand, job.surgeMultiplier);
        job.wealth = locations::passengerWealth(job.pickup.wealth, rnd::between(0, 999));  // the location's is a minimum
        if (job.wealth == 0 && job.surgeMultiplier > 1) {
            priced = true;
            game::log("surge " + std::to_string(job.surgeMultiplier).substr(0, 3) + "x at " + job.pickup.name +
                      ": a wealth 0 passenger, won't pay it; another pickup");
            continue;
        }
        // The rating leans who requests you: the well-rated see fewer of the poorest, the badly rated fewer of the
        // well-off and of the airport and cruise trips.
        bool bigTrip = false;
        for (const std::string& type : job.pickup.types) bigTrip = bigTrip || categories::isAirport(type) || categories::isCruise(type);
        const float take = records::acceptance(records::tone(records::rating(records::current())), job.wealth, bigTrip);
        if (take < 1 && rnd::between(1, 1000) > static_cast<int>(take * 1000)) continue;
        found = chooseDestination();
    }
    if (!found && priced) {  // only surge-shy passengers this time: the next request comes a little later
        job = Fare{};
        nextFareAt = now() + waitMs(demandHere());
        return;
    }
    if (!found) {
        dispatchText = "Save at least 2 locations first";
        nextFareAt = now() + 10000;
        return;
    }
    int ryders = dispatch::passengerCount();
    if (settings.forceRyders) ryders = settings.forceRyders;
    else if (settings.forceIncomingCall || settings.forceOutgoingCall) ryders = 1;  // only a Ryder alone makes a call
    job.passengers = passengersFor(job.pickup, ryders);
    // Both ends' zones (from the region outlines) and streets, for the debug window and the log.
    pickupEnd = EndInfo{};
    dropEnd = EndInfo{};
    pickupEnd.area = regions::areaAt(job.pickup.stop.position.x, job.pickup.stop.position.y);
    dropEnd.area = regions::areaAt(job.destination.stop.position.x, job.destination.stop.position.y);
    pickupEnd.line = regions::line(pickupEnd.area);
    dropEnd.line = regions::line(dropEnd.area);
    lookUpStreets();
    const auto described = [](const EndInfo& e) {
        const auto part = [](const std::string& s) { return s.empty() ? std::string("-") : s; };
        return part(e.area.neighbourhood) + " / " + part(e.area.city) + " / " + part(e.area.county) + "; street " +
               streets::name(e.street) + ", crossing " + streets::name(e.crossing);
    };
    game::log("zones: pickup " + job.pickup.name + ": " + described(pickupEnd) + "; drop-off " + job.destination.name +
              ": " + described(dropEnd));
    // The road distance is measured first (a few seconds at most, while "Searching" stays up); offerFare() follows.
    job.routeTicket = game::roadDistanceStart(job.pickup.stop.position, job.destination.stop.position);
}

// The request, once the road distance is known (or known not to be): fare, surge, sound and the pickup target.
void offerFare(game::RouteState state, float metres, const std::string& why) {
    job.routeTicket = 0;
    const float straight = geometry::distance(job.pickup.stop.position, job.destination.stop.position);
    if (state == game::RouteState::Done) {
        job.roadMetres = metres;
        job.quote = fare::quoteRoad(metres, settings.rates);
        game::log("road distance " + job.pickup.name + " -> " + job.destination.name + ": " + why + "; straight " +
                  std::to_string(static_cast<int>(straight)) + " m");
    } else {
        job.roadMetres = 0;
        job.quote = fare::quote(straight, settings.rates);
        // Stops off the main roads (car parks, hotel drives, the airport) are the likely ones: logged to be checked.
        game::log("road distance " + job.pickup.name + " -> " + job.destination.name + ": NONE (" + why +
                  "), straight line x " + std::to_string(settings.rates.routeFactor).substr(0, 4) + " used");
    }
    if (settings.surge) {  // rolled at dispatch, with the pickup
        const surge::Profile area = areas::profileAt(job.pickup.stop.position.x, job.pickup.stop.position.y);
        const float demand = job.surgeDemand, m = job.surgeMultiplier;
        job.quote.surge = surge::surcharge(job.quote.price, m);
        if (job.quote.surge > 0)
            game::log("surge " + std::to_string(m).substr(0, 3) + "x: +$" + std::to_string(job.quote.surge) + " on $" +
                      std::to_string(job.quote.price) + " (demand " + std::to_string(demand).substr(0, 4) + ", " +
                      surge::profileName(area) + ")");
    }
    if (job.wealth >= premium::kLeastWealth && premiumCar()) {
        job.quote.premium = premium::charge(job.quote.price);
        game::log("premium service charge: +$" + std::to_string(job.quote.premium) + " on $" + std::to_string(job.quote.price));
    }
    job.quote.fees = fare::fees(job.pickup.types, job.destination.types);
    for (const auto& f : job.quote.fees) game::log(f.label + " $" + std::to_string(f.amount));
    // Offered, not started: the request panel under the driver panel, kOfferMs to accept with the
    // mission key; the driver panel keeps searching meanwhile.
    game::playSound(game::Sound::RideRequest);
    job.offeredAt = now();
    requestShownAt = now(), requestClosedAt = 0;
    game::log("request: " + job.pickup.name + " -> " + job.destination.name + ", $" + std::to_string(job.quote.price) +
              (job.quote.surge > 0 ? " + $" + std::to_string(job.quote.surge) + " surge" : "") +
              (job.quote.premium > 0 ? " + $" + std::to_string(job.quote.premium) + " premium" : "") + "; " +
              std::to_string(kOfferMs / 1000) + " s to accept");
}

// The request accepted (the mission key): the panel closes and the ryde begins as before.
bool justAccepted = false;  // the drive to the pickup starts on the next tick (it is shown first)

void acceptOffer() {
    justAccepted = true;
    job.offeredAt = 0;
    requestClosedAt = now(), requestEnd = RequestEnd::Accepted;
    game::playSound(game::Sound::RydeAccepted);
    dispatchText = "Drive to the pickup";
    setTarget(job.pickup.stop.position);
    job.requestedAt = now();
    job.temperament = tips::roll();
    job.temperament.generosity *= records::generosity(records::tone(records::rating(records::current())));  // they see your rating
    game::log("request accepted");
    enter(Stage::DrivingToPickup);
}

// Not accepted in time, or turned down with the decline key: no sound, the panel closes, and searching goes on (the next request as after a ryde).
void declineOffer(const char* why, RequestEnd how = RequestEnd::Folded) {
    job = Fare{};
    requestClosedAt = now(), requestEnd = how;
    nextFareAt = now() + waitMs(demandHere());
    game::log(std::string("request declined: ") + why);
}

// ---- Whether the car and the company suit --------------------------------------
enum class CanLogOn { Ok, NoCar, NotDriver, Companion, SeatTaken, FewSeats, NoRearDoors, Suspended, OutsideArea, NoApp };

// The player's side of it: at the wheel, alone, in a car that 3 passengers can get into. Asked at log-on,
// for each request and as it is accepted.
CanLogOn carProblem() {
    game::VehicleStatus v;
    if (!game::vehicleStatus(v)) return CanLogOn::NoCar;
    if (!v.driver) return CanLogOn::NotDriver;
    if (v.companion) return CanLogOn::Companion;
    if (v.seatTaken) return CanLogOn::SeatTaken;
    if (v.passengerSeats > 0 && v.passengerSeats < 3) return CanLogOn::FewSeats;
    // Back seats reached past the front ones: peds get stuck. With no doors at all (an open car) they can climb in.
    // The model's door bones say; the game's own door list only when they don't (it let the '85 Sentinel through).
    const unsigned doors = (v.doorBones & 3u) ? v.doorBones : v.sideDoors;
    if ((doors & 3u) && !(doors & 28u)) return CanLogOn::NoRearDoors;
    return CanLogOn::Ok;
}

// As a notice, for the phone, and shortest for the panel.
std::string carNotice(CanLogOn problem) {
    switch (problem) {
        case CanLogOn::NotDriver: return "You need to be in the driver's seat to start RydeMe Escort.";
        case CanLogOn::Companion: return "RydeMe Escort is a solo job. Part ways with your companion first.";
        case CanLogOn::SeatTaken: return "Someone is already in your car. RydeMe Escort needs the passenger seats empty.";
        case CanLogOn::NoRearDoors: return "RydeMe Escort needs a vehicle with rear doors. Passengers can't get in the back of this one.";
        default: return "RydeMe Escort needs a vehicle that can seat 3 passengers.";
    }
}
const char* carHint(CanLogOn problem) {
    switch (problem) {
        case CanLogOn::NotDriver: return "Get in the driver's seat first";
        case CanLogOn::Companion: return "Part ways with your companion first";
        case CanLogOn::SeatTaken: return "Your passenger seats must be empty";
        case CanLogOn::NoRearDoors: return "This car won't do: it has no rear doors";
        default: return "This car is too small: it needs room for 3 passengers";
    }
}
const char* carStatus(CanLogOn problem) {  // the panel's headline: about 26 characters fit
    switch (problem) {
        case CanLogOn::NotDriver: return "Get in the driver's seat";
        case CanLogOn::Companion: return "Leave your companion";
        case CanLogOn::SeatTaken: return "Empty your car first";
        case CanLogOn::NoRearDoors: return "Car needs rear doors";
        default: return "Car needs 4 seats";
    }
}
bool carHeld = false;  // searching is on hold: the car or the company doesn't suit
void logCar(CanLogOn problem) {
    game::VehicleStatus v;
    if (!game::vehicleStatus(v)) return;
    char model[24];
    std::snprintf(model, sizeof(model), "%016llX", static_cast<unsigned long long>(v.model));
    game::log(std::string("car check: ") + (problem == CanLogOn::Ok ? "suits" : carStatus(problem)) + ": model " + model + ", " +
              std::to_string(v.passengerSeats) + " passenger seats, door bones " + std::to_string(v.doorBones) + ", door list " +
              std::to_string(v.sideDoors) + " (1 FL, 2 FR, 4 RL, 8 RR, 16 middle), " + std::to_string(v.doorCount) + " doors, driver " + std::to_string(v.driver) + ", companion " + std::to_string(v.companion) +
              ", seat taken " + std::to_string(v.seatTaken));
    game::CarPrice price;
    game::CarCondition c;
    if (!game::carPricesKnown()) {
        game::log("car price: not known in this version of the game, so no Premium Escort");
    } else if (game::carPrice(price) && game::carCondition(c)) {
        char line[160];
        std::snprintf(line, sizeof line, "car price: $%d (item %08X%s), condition %.2f: %s", price.dollars, static_cast<unsigned>(price.item),
                      premium::workVehicle(price.item) ? ", a work vehicle" : "", tips::carCondition(c.body, c.engine, c.dirt),
                      premiumCar() ? "premium" : "not premium");
        game::log(line);
    } else {
        game::log("car price: not in the game's list, so not premium");
    }
}

// ---- Stages ------------------------------------------------------------------

void driveToPickup(const Position& player) {
    if (geometry::distance(player, job.pickup.stop.position) < kSpawnRange) updateSpawns(player);
    if (atStop(player, job.pickup.stop.position, kArriveRange)) {
        if (!job.atPickupAt) job.atPickupAt = now();  // the end of the pickup wait
        dispatchText = "Stop at the marker";
        game::playSound(game::Sound::Pickup);
        enter(Stage::StoppingAtPickup);
    }
}

// The car's place when orders are given; carMoved() says whether it has since been driven or turned noticeably, once it
// stands still again: orders given all the way (a dozen a second in one log) start their walk over each time.
void noteCar() {
    float heading;
    game::vehiclePose(job.orderedCar, heading);
    job.orderedHeading = heading;
    job.orderedAt = now();
}

bool carMoved() {
    if (!stopped() || now() - job.orderedAt < 1000) return false;
    Position car;
    float heading;
    if (!game::vehiclePose(car, heading)) return false;
    float turn = std::fabs(heading - job.orderedHeading);
    if (turn > 3.14159265f) turn = 2 * 3.14159265f - turn;
    return geometry::distance(car, job.orderedCar) > kRepositioned || turn > kRepositionTurn;
}

void stopAtPickup(const Position& player) {
    updateSpawns(player);
    dispatchText = "Stop at the marker";
    if (!passengersReady() || !stopped() || !atStop(player, job.pickup.stop.position, kStopPickup)) return;
    for (const auto& p : job.passengers)  // they take their bag standing still, then walk (bags.cpp gives up after some seconds)
        if (p.state == Passenger::State::Present && !bags::settled(p.ped)) return;
    bool busy = false;
    for (const auto& p : job.passengers) {  // what they do is cut short first (waits.cpp: well under a second)
        if (p.state != Passenger::State::Present) continue;
        waits::finish(p.ped);
        busy = busy || !waits::done(p.ped);
    }
    dispatchText = many() ? "Ryders on the way" : "Ryder on the way";
    if (busy) return;
    for (auto& p : job.passengers) {
        if (p.state != Passenger::State::Present) continue;
        if (p.held) game::holdPed(p.ped, false);
        p.held = false;
        waits::forget(p.ped);
        game::walkToPlayer(p.ped, paceOf(p));
    }
    job.paceGiven = rainPace();
    noteCar();
    job.healthAtPickup = carHealth();
    clearBlip();
    enter(Stage::Approaching);
}

// True if the passengers refused the car, which ends the missions.
bool refused(float closest) {
    if (!inCar()) return false;
    if (closest < 4 && carHealth() < 0.75f) {
        end(many() ? messages::pick(messages::kDamagedMany) : messages::pick(messages::kDamagedOne));
        return true;
    }
    if (closest < 3 && game::deadBodyAboard()) {
        game::notify("You may want to do something about that dead body in your car...");
        end(messages::pick(messages::kDeadBody));
        return true;
    }
    return false;
}

float closestPassenger(const Position& player) {
    float closest = 1e9f;
    for (const auto& p : job.passengers)
        if (p.state == Passenger::State::Present)
            closest = std::min(closest, geometry::distance(player, game::pedStatus(p.ped).position));
    return closest;
}

std::uint64_t remaining(std::uint64_t until) { return until > now() ? until - now() : 1000; }

// A passenger's bag goes when their car door opens (a trial: whether the game lets them open it with a full
// hand isn't known), or when they don't get that far with it. True when they need the order to get in again.
bool putBagAway(Passenger& p, const Position& at, const Position& car, float heading) {
    if (!bags::holding(p.ped)) return false;
    if (!p.bagMovedAt || geometry::distance(at, p.bagAt) > kBagStill) p.bagAt = at, p.bagMovedAt = now();
    const float toDoor = geometry::distance(at, seating::doorPoint(car, heading, p.seat));
    if (toDoor > kBagAtDoor) p.bagDoorAt = 0;
    else if (!p.bagDoorAt) p.bagDoorAt = now();
    const bool opens = toDoor < kBagOpening && game::seatDoorOpen(p.seat);
    const bool stands = now() - p.bagMovedAt > kBagStillMs && geometry::distance(at, car) < kBagNearCar;
    const bool waits = p.bagDoorAt && now() - p.bagDoorAt > kBagAtDoorMs;
    if (!opens && !stands && !waits) return false;
    char text[128];
    std::snprintf(text, sizeof text, "bag: put away %.1f m from the car door, %llu ms after getting there: %s", toDoor,
                  static_cast<unsigned long long>(p.bagDoorAt ? now() - p.bagDoorAt : 0),
                  opens ? "the door opens" : stands ? "they stood still" : "the door stayed shut");
    game::log(text);
    return bags::stow(p.ped) && !opens;  // (a door that opens: they are getting in, a new order would start it over)
}

void getIn(Passenger& p) {
    p.entering = true;
    game::enterVehicle(p.ped, p.seat, static_cast<int>(remaining(p.boardBy)), paceOf(p));
}

// One of a party on the way to their own car door. The order to walk to a point only for the last few metres: given 9 m
// from the car with a fence between, they stopped where they were (seen in game), though the order to walk to
// the player had been taking them round to the gate.
void walkToDoor(Passenger& p, const Position& at, const Position& car, float heading) {
    p.toDoor = geometry::distance(at, car) < kDoorRange;
    if (p.toDoor)
        game::walkTo(p.ped, seating::doorPoint(car, heading, p.seat), paceOf(p));
    else
        game::walkToPlayer(p.ped, paceOf(p));
}

// Where a passenger stands to reach the trunk, and the way there: like the car door, only the last metres are ordered to the point.
Position trunkPlace(const Passenger& p, const game::Trunk& t) {
    return {t.behind.x + p.trunkSide * std::cos(t.heading), t.behind.y + p.trunkSide * std::sin(t.heading), t.behind.z};
}
float flat(const Position& a, const Position& b) { return std::hypot(a.x - b.x, a.y - b.y); }

void walkToTrunk(Passenger& p, const Position& at, const game::Trunk& t) {
    p.trunkClose = flat(at, t.car) < kDoorRange || !inCar();
    p.trunkCar = t.car;
    p.trunkAt = 0;
    p.trunkLast = at;
    p.trunkMovedAt = now();
    p.trunkUntil = now() + kTrunkPatience;
    if (p.trunkClose) game::walkTo(p.ped, trunkPlace(p, t), paceOf(p));
    else game::walkToPlayer(p.ped, paceOf(p));
}

// On the way to the trunk: true once they stand at it, turned to it, it is open, and they have reached in for a while.
bool atOpenTrunk(Passenger& p, const Position& at, const game::Trunk& t) {
    if (!p.trunkAt) {
        if (flat(at, p.trunkLast) > kBagStill) p.trunkLast = at, p.trunkMovedAt = now();
        if (!p.trunkClose && flat(at, t.car) < kDoorRange) {
            const std::uint64_t until = p.trunkUntil;
            walkToTrunk(p, at, t);
            p.trunkUntil = until;
        }
        const float off = flat(at, trunkPlace(p, t));
        if (off > kAtTrunk && !(off < kNearlyAtTrunk && now() - p.trunkMovedAt > 1000)) return false;
        p.trunkAt = now();
        p.reachUntil = 0;
        game::standStill(p.ped, 15000);
        game::faceTowards(p.ped, t.car, 1500);
    }
    if (!trunk::open() || now() - p.trunkAt < kTrunkFaceMs) return false;
    if (!p.reachUntil) p.reachUntil = now() + static_cast<std::uint64_t>(rnd::between(kReachFromMs, kReachToMs));
    return now() >= p.reachUntil;
}

// True once their hands are free: the suitcase is in the trunk, or they gave up on it (it goes at the car door then, as bags do).
bool suitcaseLoaded(Passenger& p, const Position& at, const game::Trunk& t) {
    if (p.putInAt) {
        if (now() - p.putInAt < kPutInMs) return false;
        p.luggage = Passenger::Case::Loaded;
        return true;
    }
    p.luggage = Passenger::Case::None;
    if (!bags::holding(p.ped)) return true;
    if (!t.usable || (!p.trunkAt && now() >= p.trunkUntil)) {
        game::log("trunk: not reached in time, the suitcase goes in by the door");
        return true;
    }
    p.luggage = Passenger::Case::ToLoad;
    if (!atOpenTrunk(p, at, t)) return false;
    bags::stow(p.ped);
    p.putInAt = now();
    game::log("trunk: a suitcase put in");
    return false;
}

// Those holding a suitcase put it in the trunk first, side by side, if the car has one.
void planLoading(const std::vector<Passenger*>& here, const std::vector<Position>& where) {
    game::Trunk t;
    std::vector<std::size_t> loading;
    for (std::size_t i = 0; i < here.size(); i++)
        if (bags::isSuitcase(here[i]->ped) && bags::holding(here[i]->ped)) loading.push_back(i);
    if (loading.empty()) return;
    if (!game::trunk(t) || !t.usable) {
        game::log("trunk: none at the back of this car, suitcases go in by the door");
        return;
    }
    // Left to right as they stand, so that they don't cross.
    const auto side = [&](std::size_t i) {
        return (where[i].x - t.car.x) * std::cos(t.heading) + (where[i].y - t.car.y) * std::sin(t.heading);
    };
    std::sort(loading.begin(), loading.end(), [&](std::size_t a, std::size_t b) { return side(a) < side(b); });
    for (std::size_t k = 0; k < loading.size(); k++) {
        Passenger& p = *here[loading[k]];
        p.trunkSide = (static_cast<float>(k) - static_cast<float>(loading.size() - 1) / 2) * kTrunkApart;
        p.luggage = Passenger::Case::ToLoad;
        walkToTrunk(p, where[loading[k]], t);
    }
}

// Their hands free after the trunk: on to their seat.
void onToSeat(Passenger& p, const Position& at, const Position& car, float heading) {
    p.boardBy = std::max(p.boardBy, now() + kBoardLeast);
    if (job.passengers.size() == 1) {
        getIn(p);
    } else {
        walkToDoor(p, at, car, heading);
        p.doorUntil = now() + kBoardLeast * 2 / 3;
    }
}

// Seats are chosen from where everyone stands. A party walks to its own doors first, so nobody
// gets in by another's and drags them out.
void board() {
    Position car;
    float heading;
    if (!game::vehiclePose(car, heading)) return;
    std::vector<Passenger*> here;
    std::vector<Position> where;
    for (auto& p : job.passengers) {
        if (p.state != Passenger::State::Present) continue;
        here.push_back(&p);
        where.push_back(game::pedStatus(p.ped).position);
    }
    disband();  // group members would follow their leader to the same door
    const std::vector<game::Seat> seats = seating::assign(car, heading, where);
    planLoading(here, where);
    for (std::size_t i = 0; i < here.size(); i++) {
        Passenger& p = *here[i];
        p.seat = seats[i];
        const float d = geometry::distance(where[i], car);
        const auto patience = std::min(kBoardMost, std::max(kBoardLeast, static_cast<std::uint64_t>(d) * kBoardPerMetre));
        p.boardBy = now() + patience;
        if (p.luggage == Passenger::Case::ToLoad) continue;
        if (here.size() == 1) {
            getIn(p);
        } else {
            walkToDoor(p, where[i], car, heading);
            p.doorUntil = now() + patience * 2 / 3;
        }
    }
    noteCar();
    enter(Stage::Boarding);
}

void approach(const Position& player) {
    const float closest = closestPassenger(player);
    if (refused(closest) || !on || !inCar()) return;
    // The car was moved while they walked over: walk to where it is now (they would head for the old spot and wait).
    if (carMoved()) {
        noteCar();
        for (auto& p : job.passengers)
            if (p.state == Passenger::State::Present) game::walkToPlayer(p.ped, paceOf(p));
        job.paceGiven = rainPace();
        game::log("car moved: passengers walk to its new place");
    }
    // Rain started or got heavier (or eased) on the way over: the same walk at the new pace.
    if (std::fabs(rainPace() - job.paceGiven) > 0.2f) {
        job.paceGiven = rainPace();
        for (auto& p : job.passengers)
            if (p.state == Passenger::State::Present) game::walkToPlayer(p.ped, paceOf(p));
    }
    const bool anyone = closest < 1e9f;
    // A passenger who can't find a way to the car is told to get in from where they are.
    if (!anyone || closest < kBoardRange || (now() - stageSince > kApproachPatience && closest < kStopPickup)) board();
}

// In the rain, every tick: the walk to the car (and to their door) at the rain's pace, or at their usual one while under
// cover. In the dry nothing is set, so they walk as they always have.
void hurryInRain() {
    const float speed = rainPace();
    if (speed <= pace::kWalk) return;
    for (auto& p : job.passengers)
        if (p.state == Passenger::State::Present && !game::pedStatus(p.ped).seated) game::setPace(p.ped, paceOf(p));
    static std::uint64_t loggedFor = 0;  // once each walk over
    if (current == Stage::Approaching && loggedFor != stageSince) {
        loggedFor = stageSince;
        char text[64];
        std::snprintf(text, sizeof(text), "rain %.2f: pace %.2f in the open", game::rainLevel(), speed);
        game::log(text);
    }
}

void startRide() {
    job.pickedUpAt = now();
    job.pickupHour = hour();  // (promotions: a late-night pickup)
    rideClock = weekMinute();  // time and distance driven count from here to the drop-off
    rideMetres = 0;
    rideLastSet = false;
    clearPassengerBlips();
    setTarget(job.destination.stop.position);
    dispatchText = "Drive to the drop off";
    if (job.quote.premium > 0 && !premiumCar(premium::kStillPremium)) {  // another car than was asked for, or a wrecked one
        job.quote.premium = 0;
        game::log("premium service charge dropped: the car isn't premium now");
        game::notify("Your Ryder expected a premium car. The premium service charge is off.");
    }
    ridescore::start(strictness());
    scoreHistory.clear();
    {  // who pays and writes the review: the first passenger, named by their look
        int male = -1;
        for (const auto& p : job.passengers)
            if (p.state == Passenger::State::Present) {
                male = game::pedIsMale(p.ped);
                break;
            }
        job.payer = tips::passengerName(male);
    }
    job.carRead = game::carCondition(job.car);  // the car as they found it; damage during the ride is the crashes'
    enter(Stage::Driving);
}


void greet();
void driverGreets(const Position& car, float heading);

void boarding(const Position& player) {
    if (refused(closestPassenger(player)) || !on || !inCar()) return;
    Position car;
    float heading;
    const bool posed = game::vehiclePose(car, heading);
    if (posed) driverGreets(car, heading);  // (first, so that theirs comes after it)
    greet();
    if (!posed) return;
    // The car was moved during boarding: new orders from its new place, and more time for the longer walk.
    const bool moved = carMoved();
    if (moved) {
        noteCar();
        game::log("car moved: passengers sent to its new place");
    }
    bool waiting = false, loading = false;
    game::Trunk rear;
    game::trunk(rear);
    for (auto& p : job.passengers) {
        if (p.state != Passenger::State::Present) {
            waiting = waiting || now() - stageSince < kWarpGrace;  // nobody to see: a short pause
            continue;
        }
        const game::PedStatus s = game::pedStatus(p.ped);
        if (s.seated) {
            if (bags::stow(p.ped)) game::log("bag: put away once they sat in the car");
            p.wasSeated = true;
            if (p.luggage == Passenger::Case::ToLoad) p.luggage = p.putInAt ? Passenger::Case::Loaded : Passenger::Case::None;
            continue;
        }
        if (p.luggage == Passenger::Case::ToLoad) {
            waiting = true;
            if (moved && !p.putInAt) walkToTrunk(p, s.position, rear);
            if (suitcaseLoaded(p, s.position, rear)) onToSeat(p, s.position, car, heading);
            else loading = true;
            continue;
        }
        if (p.wasSeated) {  // pulled back out: send them in again
            p.wasSeated = false;
            getIn(p);
        }
        if (moved && !p.warped) {
            const float d = geometry::distance(s.position, car);
            const auto patience = std::min(kBoardMost, std::max(kBoardLeast, static_cast<std::uint64_t>(d) * kBoardPerMetre));
            p.boardBy = std::max(p.boardBy, now() + patience);
            if (p.entering) {
                getIn(p);  // the get-in order follows the car again
            } else {
                walkToDoor(p, s.position, car, heading);
                p.doorUntil = now() + patience * 2 / 3;
            }
        }
        if (putBagAway(p, s.position, car, heading)) {  // their hands are free: the order again
            if (p.entering) getIn(p);
            else walkToDoor(p, s.position, car, heading);
        }
        if (!p.entering && !p.toDoor && geometry::distance(s.position, car) < kDoorRange) walkToDoor(p, s.position, car, heading);
        if (!p.entering &&
            (geometry::distance(s.position, seating::doorPoint(car, heading, p.seat)) < 1.3f || now() >= p.doorUntil))
            getIn(p);
        if (now() >= p.boardBy && !p.warped) {
            bags::stow(p.ped);
            game::placeInSeat(p.ped, p.seat);
            p.warped = true;
            game::log("passenger placed in their seat after waiting");
        }
        // Carry on even if the game never reports them seated.
        waiting = waiting || !p.warped || now() < p.boardBy + kWarpGrace;
    }
    if (!loading) trunk::shut();  // open until the last suitcase is in
    if (!waiting) startRide();
}

// Each passenger, on first being seated, has a kGreetChance in 100 of saying hello, after a random pause of
// up to kGreetPauseMs.
void greet() {
    for (auto& p : job.passengers) {
        if (p.state != Passenger::State::Present || p.greetRolled || !game::pedStatus(p.ped).seated) continue;
        p.greetRolled = true;
        if (rnd::between(1, 100) <= kGreetChance) remarks::say(p.ped, remarks::hellos(game::playerCharacter()), kGreetPauseMs, "hello");
    }
}

// The driver says hello to the first one to get in, as they do.
void driverGreets(const Position& car, float heading) {
    if (job.driverGreeted) return;
    for (const auto& p : job.passengers) {
        if (p.state != Passenger::State::Present || !p.entering) continue;
        const game::PedStatus s = game::pedStatus(p.ped);
        // Their door opening, with them at it, is the get-in animation begun (on foot beside the car they are not in yet).
        const bool opening = game::seatDoorOpen(p.seat) && geometry::distance(s.position, seating::doorPoint(car, heading, p.seat)) <= kAtDoor;
        if (!s.seated && !opening) continue;
        job.driverGreeted = true;
        remarks::driverSays(p.ped, remarks::driverHellos(), s.seated ? 0 : kDriverHelloMs, "hello");
        game::log(s.seated ? "driver: hello as the first passenger is seated" : "driver: the first passenger opens the door, hello in a second");
        return;
    }
}

// Every bump and every crash the ryde score notices makes everyone aboard say something. A story or a phone call waits,
// then goes on with its next line.
void reactToJolts() {
    const ridescore::Score& s = ridescore::score();
    const bool bump = s.felt[0] > job.felt[0], crash = s.felt[1] > job.felt[1];
    std::copy(std::begin(s.felt), std::end(s.felt), job.felt);
    if (!bump && !crash) return;
    std::vector<game::PedHandle> aboard;
    for (const auto& p : job.passengers)
        if (p.state == Passenger::State::Present && game::pedStatus(p.ped).seated) aboard.push_back(p.ped);
    if (aboard.empty()) return;
    stories::interrupt();
    calls::interrupt();
    remarks::react(aboard, crash ? remarks::Jolt::Crash : remarks::Jolt::Bump);
}

void tellShared(const std::string& found, const std::string& when) {
    if (found == job.storyShared) return;
    job.storyShared = found;
    game::log("story: " + found + " (" + when + ")");
}

// As soon as all of them stand at the pickup and their voices answer: what they have together. Read again as the drive
// begins, which is what counts.
void readVoices() {
    if (!job.storyShared.empty() || current == Stage::Standby || now() - job.voicesAskedAt < 250) return;
    for (const auto& p : job.passengers)
        if (p.state != Passenger::State::Present && p.state != Passenger::State::Virtual) return;
    const auto peds = presentPeds();
    if (peds.size() < 2) return;
    if (!job.spawnedAt) job.spawnedAt = now();
    job.voicesAskedAt = now();
    const std::string found = stories::shared(peds);
    if (!found.empty()) tellShared(found, "known " + std::to_string(now() - job.spawnedAt) + " ms after the last one appeared");
}

// Progress, 0..1: how much nearer the drop-off the player is than the pickup was (straight lines). Further away than that
// (a detour, or a pickup behind the car), the whole length grows to that distance, never shrinks.
float wayDone(const Position& player) {
    const float trip = geometry::distance(job.pickup.stop.position, job.destination.stop.position);
    if (trip <= 1) return 0;
    const float left = geometry::distance(player, job.destination.stop.position);
    job.progressSpan = std::max({job.progressSpan, trip, left});
    return 1 - left / job.progressSpan;
}

// The drive left: by the fare's fair time (its ETA without the 20% slack) and, once some of the way is done, by the pace so far.
std::uint64_t driveLeftMs(float done) {
    float whole = static_cast<float>(job.quote.etaMs) / 1.2f;
    if (done > 0.15f) whole = (whole + static_cast<float>(now() - stageSince) / done) / 2;
    return static_cast<std::uint64_t>(whole * (1 - done));
}

void noteRough() {  // crashes and bumps, and hard or violent driving; firm cornering and braking are everyday
    const ridescore::Score& s = ridescore::score();
    const int count = s.incidents[1] + s.incidents[2] + s.hits[1] + s.hits[2] + s.hits[3] + s.hits[4];
    if (count > job.roughCount) job.roughAt = now();
    job.roughCount = count;
}

// Two Ryders or more: one tells another a story. One alone makes a phone call. Once a ride at most: whether and when is
// decided once everyone is seated and the hellos are over.
void tellStory(const Position& player) {
    noteRough();
    if (job.talkDecided && job.talk.state != talkplan::State::Planned) return;
    const bool late = now() - stageSince >= kStoryPatienceMs;
    std::vector<game::PedHandle> aboard;
    bool ready = !remarks::any();
    for (const auto& p : job.passengers) {
        if (p.state != Passenger::State::Present) continue;
        const bool seated = game::pedStatus(p.ped).seated;
        if (seated) aboard.push_back(p.ped);
        ready = ready && seated && !game::speaking(p.ped);
    }
    if (!ready && !late) return;
    const bool alone = aboard.size() == 1 && presentPeds().size() == 1;
    const float done = wayDone(player);
    const talkplan::Tuning& tune = talkplan::tuning;
    if (!job.talkDecided) {
        const stories::Kind kind = !alone ? stories::has(aboard) : calls::can(aboard[0]) ? stories::Kind::Story : stories::Kind::Nothing;
        if (kind == stories::Kind::Nothing && !late) return;  // a voice can take a moment to be there
        job.talkDecided = true;
        if (aboard.empty() || (aboard.size() == 1 && !alone)) return;
        if (!alone) {
            const std::string found = stories::shared(aboard);
            if (!found.empty()) tellShared(found, "as the drive began");
        }
        if (kind == stories::Kind::Nothing) {
            job.talk.note = "none: nothing they could say";
        } else if (settings.forceConversation || (alone && (settings.forceIncomingCall || settings.forceOutgoingCall))) {
            job.talk = talkplan::force();
        } else {
            job.talk = talkplan::make(alone ? tune.callChance : tune.storyChance, rnd::between(1, 100), static_cast<float>(rnd::between(0, 1000)) / 1000,
                                      alone ? tune.callMs : kind == stories::Kind::Story ? tune.storyMs : tune.smallTalkMs, driveLeftMs(done));
        }
        game::log(std::string("conversation: ") + (alone ? "phone call, " : "") + job.talk.note);
    }
    if (job.talk.state != talkplan::State::Planned || remarks::reacting()) return;
    if (alone && job.talk.forced && now() - stageSince < kForcedCallMs) return;
    const bool begins = talkplan::due(job.talk, done, driveLeftMs(done), job.roughAt ? now() - job.roughAt : tune.calmMs);
    if (job.talk.state != talkplan::State::Planned) game::log("conversation: " + job.talk.note);
    if (!begins) return;
    const bool in = settings.forceIncomingCall, out = settings.forceOutgoingCall;
    if (alone) calls::begin(aboard[0], driveLeftMs(done), in == out ? calls::Way::Any : in ? calls::Way::In : calls::Way::Out);
    else tellShared(stories::begin(aboard), "as it began");
}

void drive(const Position& player) {
    greet();
    tellStory(player);
    if (!atStop(player, job.destination.stop.position, kArriveRange)) return;
    job.arrivedAt = now();
    dispatchText = "Stop at the marker";
    game::playSound(game::Sound::RideComplete);  // on arriving, as the pickup chime does
    enter(Stage::StoppingAtDestination);
}

void stopAtDestination(const Position& player) {
    if (!stopped() || !atStop(player, job.destination.stop.position, kStopDestination)) return;
    if (!job.destination.pedSpawns.empty()) {
        const auto& spots = job.destination.pedSpawns;
        job.dropSpot = spots[static_cast<std::size_t>(rnd::between(0, static_cast<int>(spots.size()) - 1))];
        job.hasDropSpot = true;
    }
    static const int delay[][2] = {{200, 900}, {200, 1200}, {1000, 1400}};
    for (std::size_t i = 0; i < job.passengers.size(); i++)
        job.passengers[i].leaveAt = now() + static_cast<std::uint64_t>(rnd::between(delay[i % 3][0], delay[i % 3][1]));
    // For the tip: how far from the drop-off marker (the car's stop) the car stopped, not the spot they walk to.
    job.stopMetres = geometry::distance(player, job.destination.stop.position);
    clearBlip();
    dispatchText = "Ride complete";
    ridescore::stop();
    enter(Stage::Leaving);
}

void credit(game::Account account, long long dollars) {
    if (dollars <= 0) return;
    if (!game::payPlayer(account, dollars)) game::log("this game build can't take payments: kept in RydeMeEscort.json only");
}

// ---- Promotions (promos.h): offered while online, finished by rydes, paid to BuckMe --------------------------------

// Neighbourhoods busy enough for an area promotion (6 or more saved stops), and whether any stop is an airport.
const std::vector<std::string>& promoAreas(bool& airports) {
    static std::vector<std::string> areas;
    static bool anyAirport = false;
    static std::size_t counted = static_cast<std::size_t>(-1);
    const auto& all = locations::all();
    if (counted != all.size()) {
        counted = all.size();
        std::map<std::string, int> count;
        anyAirport = false;
        for (const locations::Location& l : all) {
            const std::string n = regions::areaAt(l.stop.position.x, l.stop.position.y).neighbourhood;
            if (!n.empty()) count[n]++;
            for (const std::string& t : l.types) anyAirport = anyAirport || categories::isAirport(t);
        }
        areas.clear();
        for (const auto& [n, c] : count)
            if (c >= 6) areas.push_back(n);
    }
    airports = anyAirport;
    return areas;
}

// Promotions just earned, shown under the rating panel (ui::bonusPanel) while it is up, and at least kBonusMs.
struct Bonus {
    std::string title;
    long long dollars = 0;
    std::uint64_t at = 0;
};
std::vector<Bonus> bonuses;

void promoOutcomes(const std::vector<promos::Outcome>& done) {
    if (done.empty()) return;
    for (const promos::Outcome& o : done) {
        const std::string name = promos::title(o.promo);
        if (o.earned) {
            credit(game::Account::BuckMe, o.promo.reward);
            records::addBonus(o.promo.reward);
            bonuses.push_back({name, o.promo.reward, now()});  // the panel under the rating (no notice)
            game::log("promotion earned: " + name + ", $" + std::to_string(o.promo.reward));
        } else {
            game::log("promotion missed: " + name);  // (no notice: those stay few)
        }
    }
    records::save();
}

// Once a game minute or so: the character's book set up, ended ones taken off, new ones offered while online.
void updatePromos() {
    static std::uint64_t at = 0;
    if (at && now() - at < 2000 && now() >= at) return;
    at = now();
    records::Character& me = records::current();
    promos::Book& book = me.promos;
    const std::size_t before = book.active.size();
    const int firstBefore = book.first;
    promos::start(book, me.rydes);
    bool airports = false;
    const std::vector<std::string>& areas = promoAreas(airports);
    std::vector<promos::Promo> offered;
    const std::vector<promos::Promo> ended =
        promos::refresh(book, records::gameMinutes(game::clockDate()), on, areas, airports, &offered);
    for (const promos::Promo& p : ended) game::log("promotion ended unfinished: " + promos::title(p));
    for (const promos::Promo& p : offered) {  // (no notice: Home and the Promotions tab show them)
        game::log("promotion offered: " + promos::title(p) + " (" + promos::kindName(p.kind) + ", " +
                  std::to_string(p.target) + ", $" + std::to_string(p.reward) + ")");
    }
    if (book.active.size() != before || book.first != firstBefore || !offered.empty() || !ended.empty()) records::save();
}

// What this ride is judged by, as far as it is known now (during the ride: so far), in whole points.
tips::Ride judged() {
    const ridescore::Score& s = ridescore::score();
    tips::Ride r;
    ridescore::Parts p;
    p.driving = s.driving;
    p.crashes = s.crashes;
    p.late = ridescore::late(countedMs(), job.quote.etaMs);
    p.wait = ridescore::wait(pickupMs());
    p.dropOff = job.stopMetres >= 0 ? ridescore::dropOff(job.stopMetres) : 0;
    if (job.carRead) p.car = ridescore::car(tips::carCondition(job.car.body, job.car.engine, job.car.dirt, &r.dirtWorst, &r.carWorst));
    r.parts = p.stricter(strictness()).rounded();
    if (job.luggageKept) r.parts.luggage = ridescore::kLuggagePoints;
    return r;
}
ridescore::Parts lastParts;  // the last paid ride's
bool anyPaid = false;

void noteScore() {
    if (game::paused() || !ridescore::score().riding || (!scoreHistory.empty() && now() - scoreAt < kScoreEveryMs)) return;
    scoreAt = now();
    if (scoreHistory.size() >= kScoreKept) scoreHistory.erase(scoreHistory.begin());
    scoreHistory.push_back(judged().parts.total());
}

// The rating panel after a ride: shown for kRatingMs (15 s) under the info panel.
constexpr std::uint64_t kRatingMs = 15000;
ui::RatingPanel rating;
std::uint64_t ratingAt = 0, ratingUntil = 0;
tips::Crash reviewCrash = tips::Crash::None;  // the collision this ride's review is about
bool cashTip = false;  // this payment's whole tip goes to pocket cash (decided once, shown and paid alike)

bool tipInCashFor(const tips::Tip& t) {
    // With FarePaidTo=Cash the fare is cash too, so a tip paid with it is cash either way.
    cashTip = t.dollars > 0 && (settings.faresToCash || rnd::between(1, 10) <= kCashTipsInTen);
    return cashTip;
}

std::string clock(std::uint64_t ms) {  // "7:42"
    char text[16];
    std::snprintf(text, sizeof(text), "%d:%02d", static_cast<int>(ms / 60000), static_cast<int>(ms / 1000 % 60));
    return text;
}

// "0:38 late  -4"; nothing added when it cost nothing.
ui::RatingPanel::Part ratingPart(const char* label, const std::string& figure, float points, float most) {
    const int off = static_cast<int>(points);
    std::string text = figure;
    if (off > 0) text += (text.empty() ? "-" : "  -") + std::to_string(off);
    return {label, text, 1 - points / most};
}

void showRating(const tips::Ride& ride, const tips::Tip& t, bool cash) {
    ui::RatingPanel r;
    const ridescore::Parts& p = ride.parts;
    r.score = static_cast<int>(p.total());
    r.stars = ridescore::stars(p.total());
    const tips::Crash worst = p.crashes > 0 ? static_cast<tips::Crash>(ridescore::worstHit()) : tips::Crash::None;
    reviewCrash = p.luggage > 0 ? tips::Crash::None : tips::crashToMention(worst, ride);
    r.review = p.luggage > 0 ? tips::luggageReview() : reviewCrash == tips::Crash::None ? tips::review(ride) : tips::crashReview(reviewCrash);
    game::log(std::string("review: worst collision ") + tips::crashName(worst) + ", about " +
              (p.luggage > 0 ? std::string("their suitcase") : reviewCrash == tips::Crash::None ? tips::note(ride) : tips::crashName(reviewCrash)) + ": " + r.review);
    r.from = job.payer.empty() ? tips::passengerName() : job.payer;
    const std::uint64_t trip = countedMs();  // (the duration shown is the real one)
    r.tripDuration = clock(rideMs());
    char text[48];
    r.parts[0] = ratingPart("Driving", p.driving > 0 ? "" : "Smooth", p.driving, ridescore::kDrivingMost);
    r.parts[1] = ratingPart("Crashes", p.crashes > 0 ? "" : "None", p.crashes, ridescore::kCrashMost);
    r.parts[2] = ratingPart("On time", trip <= job.quote.etaMs ? clock(job.quote.etaMs - trip) + " spare" : clock(trip - job.quote.etaMs) + " late",
                            p.late, ridescore::kLateMost);
    r.parts[3] = ratingPart("Pickup", clock(pickupMs()) + " wait", p.wait,
                            ridescore::kWaitMost);
    std::snprintf(text, sizeof(text), "%.0f m", job.stopMetres < 0 ? 0 : job.stopMetres);
    r.parts[4] = ratingPart("Drop-off", text, p.dropOff, ridescore::kDropOffMost);
    if (p.luggage > 0) r.parts[4] = ratingPart("Drop-off", "Kept luggage", p.luggage, ridescore::kLuggagePoints);
    std::string car = "-";  // the car's weakest point
    if (job.carRead && ride.carWorst >= 1) car = "Good";
    else if (job.carRead) {
        float alone = 1;
        tips::carCondition(1, job.car.engine, 0, nullptr, &alone);
        const bool engine = !ride.dirtWorst && alone <= ride.carWorst;
        std::snprintf(text, sizeof(text), "%s %.0f%%", ride.dirtWorst ? "Dirt" : engine ? "Engine" : "Body",
                      (ride.dirtWorst ? job.car.dirt : engine ? job.car.engine : job.car.body) * 100);
        car = text;
    }
    r.parts[5] = ratingPart("Car", car, p.car, ridescore::kCarMost);
    r.tipped = t.dollars > 0;
    if (r.tipped) {
        r.tip = "$" + std::to_string(t.dollars);
        const int share = job.quote.price > 0 ? static_cast<int>(std::lround(100.0 * t.dollars / job.quote.price)) : 0;
        r.tipShare = std::to_string(share) + "%";
        r.tipPaidBy = cash ? "Cash" : "BuckMe";
    } else {
        r.tip = "None";
        r.tipNote = t.why == tips::Tip::Why::NeverTips ? "doesn't tip" : t.why == tips::Tip::Why::Skipped ? "didn't tip this time" : "too unhappy";
    }
    rating = r;
    ratingAt = now();
    ratingUntil = ratingAt + kRatingMs;
}

long long gameNow() { return records::gameMinutes(game::clockDate()); }

// "Sat 15:31": when a suspension ends.
std::string suspensionEnd() {
    const long long until = records::current().suspendedUntil, left = until - gameNow();
    const game::ClockDate d = game::clockDate();
    const long long at = d.hours * 60 + d.minutes + left;  // minutes from today's midnight
    static const char* const kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    const int day = static_cast<int>(((d.weekday + at / 1440) % 7 + 7) % 7);
    char text[24];
    std::snprintf(text, sizeof text, "%s %02d:%02d", kDays[day], static_cast<int>(at % 1440 / 60), static_cast<int>(at % 60));
    return text;
}

std::string firstName() {
    const std::string full = records::fullName(records::characterKey());
    return full.substr(0, full.find(' '));
}

// What a finished ryde means for the Inbox: an email about the standing at once, the others queued.
void mailAfterRide(const records::RideResult& rr, records::Standing standing, long long bestTipBefore) {
    records::Character& me = records::current();
    mail::Box& box = me.mail;
    if (!box.started) return;  // (the first tick sends the welcome)
    mail::Ride r;
    r.firstName = firstName();
    r.from = rr.from, r.to = rr.to, r.review = rr.review;
    r.aboutCrash = reviewCrash != tips::Crash::None;
    r.rydes = me.rydes;
    r.fare = rr.fare, r.tip = rr.tip, r.stars = rr.stars, r.minutes = rr.minutes;
    r.bestTipBefore = bestTipBefore;
    mail::onRide(box, r, gameNow(), game::clockDate().weekday);
    const float rating = records::rating(me);
    mail::Words words{{"first name", r.firstName.empty() ? "Partner" : r.firstName}, {"rating", mail::ratingText(rating)}};
    const bool judged = static_cast<int>(me.window.size()) >= records::kMinRated;
    if (standing == records::Standing::Terminated) {
        mail::send(box, "terminated", words, gameNow());
        box.graceOver = true, box.warned = false;
    } else if (standing == records::Standing::Suspended) {
        words["until"] = suspensionEnd();
        mail::send(box, me.strikes >= 2 ? "suspended2" : "suspended1", words, gameNow());
        box.graceOver = true, box.warned = false;
    } else if (standing == records::Standing::Warned) {
        if (!box.warned) mail::send(box, settings.ratingSuspension ? "warning" : "warninglenient", words, gameNow());
        box.graceOver = box.warned = true;
    } else if (judged) {
        if (!box.graceOver) mail::send(box, "graceover", words, gameNow());
        box.graceOver = true;
        if (rating >= mail::kWarnedClear) box.warned = false;
    } else if (rr.stars > 0) {  // still the grace period: a word from HQ if it isn't going well
        if (const char* kind = records::graceWarning(me, settings.ratingSuspension)) {
            words["done"] = std::to_string(me.window.size());
            words["left"] = std::to_string(records::kMinRated - static_cast<int>(me.window.size()));
            mail::send(box, kind, words, gameNow());
        }
    }
    records::save();
}

// A suspension or termination that has run out: the account back, HQ's email and a notice.
void reinstateIfDue() {
    records::Character& me = records::current();
    const bool fired = me.terminated;
    if (!records::reinstate(me, gameNow())) return;
    if (me.mail.started) {
        mail::send(me.mail, fired ? "rehired" : "reinstated", {{"first name", firstName().empty() ? "Partner" : firstName()}}, gameNow());
        me.mail.warned = false;
        records::save();
    }
    game::notify(fired ? "RydeMe has taken you back, with a fresh rating. Check your inbox."
                       : "Your RydeMe account is active again, with a fresh rating. Drive safe!");
}

// Every couple of seconds: the welcome (once through the welcome pages, or logged on without them), and whatever email is due.
void updateMail() {
    static std::uint64_t at = 0;
    if (at && now() - at < 2000 && now() >= at) return;
    at = now();
    records::Character& me = records::current();
    bool changed = false;
    if (!me.mail.started && (me.onboarded || me.rydes > 0 || on || settings.onboarding == 0)) {
        mail::start(me.mail, gameNow(), firstName(), me.rydes > 0, static_cast<int>(me.window.size()), records::rating(me),
                    settings.ratingSuspension);
        changed = true;
    }
    if (settings.premiumCarPrice > 0 && game::carPricesKnown() && !me.terminated && mail::premiumOffer(me.mail, gameNow(), firstName()))
        changed = true;
    reinstateIfDue();
    const bool good = me.suspendedUntil <= 0 && records::rating(me) >= records::kWarnBelow;
    if (mail::tick(me.mail, gameNow(), game::clockDate().weekday, firstName(), me.terminated, good)) changed = true;
    if (changed) records::save();
}

// The mailbox the Inbox shows: the character's own, or one of every email (InboxPreview=1).
mail::Box& shownBox() {
    static mail::Box preview;
    if (!settings.inboxPreview) return records::current().mail;
    if (!preview.started) preview = mail::samples(gameNow(), firstName());
    return preview;
}

std::string pendingSuspension;  // the notice, once the passengers are out: the shift ends then

void pay() {
    const long long minutes = std::max(0LL, endRide());
    const float health = carHealth();
    const int price = fare::settle(job.quote, job.healthAtPickup, health) * (job.luggageKept ? kFareIfKept : 100) / 100;
    const tips::Ride judgement = judged();
    const ridescore::Parts& parts = judgement.parts;
    const float score = parts.total();
    const tips::Tip decided = tips::decide(score, job.quote.price, job.wealth, job.temperament);
    lastParts = parts;
    anyPaid = true;
    struct {
        int price, tip;
    } payment{price, decided.dollars};
    {
        const ridescore::Score& s = ridescore::score();
        char line[400];
        std::snprintf(line, sizeof(line), "score: %.0f points, %d stars: driving -%.0f (firm %d, hard %d, violent %d, earned back %.1f), "
                      "crashes -%.0f (scrapes %d, bumps %d, crashes %d, bad %d, wrecks %d, while stopped %d), late -%.0f, car -%.0f, "
                      "wait -%.0f, drop-off -%.0f; ride %d s, %d s of it held up in traffic (to the pickup %d s)",
                      score, ridescore::stars(score), parts.driving, s.incidents[0], s.incidents[1], s.incidents[2], s.earned, parts.crashes,
                      s.hits[0], s.hits[1], s.hits[2], s.hits[3], s.hits[4], s.excused, parts.late, parts.car, parts.wait, parts.dropOff,
                      static_cast<int>(rideMs() / 1000), static_cast<int>(job.heldUpMs / 1000),
                      static_cast<int>(job.pickupHeldUpMs / 1000));
        game::log(line);
        std::snprintf(line, sizeof(line), "tip: score %.0f, wealth %d temper %.1f%s -> %.0f%% = $%d", score, job.wealth,
                      job.temperament.generosity, job.temperament.neverTips ? " never" : job.temperament.bigTipper ? " big" : "",
                      decided.percent, decided.dollars);
        game::log(line);
    }
    showRating(judgement, decided, tipInCashFor(decided));  // decides cash or BuckMe for the tip too
    const fare::Ride ride = fare::judge(job.healthAtPickup, health);
    if (ride == fare::Ride::Wreck) game::notify(messages::kWreck);
    if (ride == fare::Ride::Rough) game::notify(messages::pick(messages::kRoughRide));
    const bool tipInCash = cashTip;
    const game::Account main = settings.faresToCash ? game::Account::Cash : game::Account::BuckMe;
    sessionRydes++;
    sessionFares += payment.price;
    sessionTips += payment.tip;
    // A tip is never split: in the app, it is part of the fare's payment; in cash, all of it is.
    credit(main, payment.price + (tipInCash ? 0 : payment.tip));
    if (tipInCash) credit(game::Account::Cash, payment.tip);
    // Into the record of whoever is driving (Jason, Lucia), with what the rating now means.
    records::RideResult rr;
    rr.fare = payment.price;
    rr.surge = std::min(job.quote.surge, payment.price);
    rr.premium = std::min(job.quote.premium, payment.price);
    rr.fees = std::min(job.quote.feeTotal(), payment.price);
    rr.tip = payment.tip;
    rr.stars = ridescore::stars(score);
    rr.minutes = static_cast<int>(minutes);
    rr.metres = static_cast<long long>(rideMetres);
    rr.fareInCash = main == game::Account::Cash;
    rr.tipInCash = tipInCash;
    rr.from = job.pickup.name;
    rr.to = job.destination.name;
    rr.area = regions::line(regions::areaAt(job.pickup.stop.position.x, job.pickup.stop.position.y));
    rr.review = rating.review;
    rr.rider = rating.from;
    const long long bestTipBefore = records::current().bestTip;
    const records::Standing standing = records::addRide(rr, records::gameMinutes(game::clockDate()), settings.ratingSuspension);
    {  // what the ryde did for the promotions running: the ones finished paid (or, for the first escort, missed)
        promos::RideInfo info;
        info.pickupNeighbourhood = regions::areaAt(job.pickup.stop.position.x, job.pickup.stop.position.y).neighbourhood;
        for (const locations::Location* l : {&job.pickup, &job.destination})
            for (const std::string& t : l->types) info.airport = info.airport || categories::isAirport(t);
        info.pickupHour = job.pickupHour;
        info.stars = rr.stars;
        promoOutcomes(promos::onRide(records::current().promos, info));
    }
    mailAfterRide(rr, standing, bestTipBefore);
    const std::string now_rating = mail::ratingText(records::rating(records::current()));
    char line[200];
    if (standing == records::Standing::Terminated) {
        std::snprintf(line, sizeof line, "Your RydeMe rating fell to %s, for the third time. HQ has terminated your partnership.", now_rating.c_str());
        pendingSuspension = line;
    } else if (standing == records::Standing::Suspended) {
        std::snprintf(line, sizeof line, "Your RydeMe rating fell to %s. Your account is suspended for a day.", now_rating.c_str());
        pendingSuspension = line;
    } else if (standing == records::Standing::Warned && !warnedThisShift) {
        warnedThisShift = true;
        if (settings.ratingSuspension)
            std::snprintf(line, sizeof line, "Your RydeMe rating is %s. Below %.2f your account will be suspended.", now_rating.c_str(),
                          records::kSuspendBelow);
        else
            std::snprintf(line, sizeof line, "Your RydeMe rating is %s. Ryders notice: fewer good fares come your way.", now_rating.c_str());
        game::notify(line);
    }
    // The game shows the payment itself (HUD and sound), so there is no notice; the log keeps the breakdown.
    game::log("fare $" + std::to_string(payment.price) + ", tip $" + std::to_string(payment.tip) + (tipInCash ? " (cash)" : ""));
}

void stepOut(Passenger& p) {
    if (p.state != Passenger::State::Present) return;
    job.arrived.push_back(p.ped);
    p.state = Passenger::State::Virtual;
    if (job.hasDropSpot) game::walkTo(p.ped, job.dropSpot.position);
}

// Out of the car, with a suitcase in the trunk: they go and get it.
void toUnload(Passenger& p, const Position& at) {
    game::Trunk t;
    p.luggage = Passenger::Case::ToUnload;
    p.unloadUntil = now() + kUnloadMost;
    if (!game::trunk(t)) return;
    p.unloadCar = t.car;
    walkToTrunk(p, at, t);
    game::closePassengerDoors();
    dispatchText = many() ? "Ryders are unloading" : "Ryder is unloading";
}

// Each tick until they have it, one way or the other.
void unload(Passenger& p, const Position& at) {
    game::Trunk t;
    const bool car = game::trunk(t);
    const float gone = car ? flat(t.car, p.unloadCar) : 0;
    if (!p.shouted && (gone > kDroveOff || (gone > kDrivesOff && inCar() && !stopped()))) {
        p.shouted = true;
        remarks::outrage(p.ped);
    }
    if (gone > kDroveOff) {
        job.luggageKept = true;
        game::log("trunk: the car left with a Ryder's suitcase");
        bags::take(p.ped);
        p.luggage = Passenger::Case::None;
        return;
    }
    if (car && t.usable && now() < p.unloadUntil) {
        if (flat(t.car, p.trunkCar) > kRepositioned) {  // moved a little: once it stands again they follow it
            p.trunkAt = 0;
            p.trunkUntil = now() + kTrunkPatience;
            if (stopped()) walkToTrunk(p, at, t);
            return;
        }
        if ((p.trunkAt || now() < p.trunkUntil) && !atOpenTrunk(p, at, t)) return;
    }
    game::log(p.trunkAt ? "trunk: a suitcase taken out" : "trunk: not reached in time, they get the suitcase where they stand");
    p.luggage = Passenger::Case::None;
    game::standStill(p.ped, 15000);
    p.takenOutAt = now();
    bags::giveBack(p.ped);
}

void leave() {
    bool waiting = false;
    for (auto& p : job.passengers) {
        if (p.state != Passenger::State::Present) continue;
        const game::PedStatus s = game::pedStatus(p.ped);
        const bool seated = s.seated;
        if (now() < p.leaveAt) {
            waiting = true;
        } else if (!p.out) {
            game::leaveVehicle(p.ped, false);
            // As they open the door: a goodbye that fits the ryde, kByeChance in 100, after a pause of up to kByePauseMs.
            const int stars = ridescore::stars(judged().parts.total());
            if (rnd::between(1, 100) <= kByeChance) {
                remarks::say(p.ped, remarks::goodbyes(stars), kByePauseMs, "goodbye after " + std::to_string(stars) + " stars");
            }
            if (const auto byes = remarks::driverGoodbyes(stars, game::pedIsMale(p.ped) == 1); !byes.empty() && !job.driverSaidBye) {
                job.driverSaidBye = true;  // the driver's own, once, to the first one out
                remarks::driverSays(p.ped, byes, kDriverByeMs, "goodbye after " + std::to_string(stars) + " stars");
            }
            p.out = true;
            p.outAt = now();
            waiting = true;
        } else if (seated && now() - p.outAt < kLeavePatience) {
            waiting = true;
        } else if (seated && !p.forcedOut) {
            game::leaveVehicle(p.ped, true);
            p.forcedOut = true;
            p.outAt = now();
            waiting = true;
        } else if (!seated && now() - p.outAt < 250) {
            waiting = true;
        } else if (!seated && !p.bagBack) {
            p.bagBack = true;
            if (p.luggage == Passenger::Case::Loaded) waiting = true, toUnload(p, s.position);
            else if (bags::giveBack(p.ped)) waiting = true;
            else stepOut(p);
        } else if (p.luggage == Passenger::Case::ToUnload) {
            waiting = true;
            unload(p, s.position);
        } else if (!bags::settled(p.ped) || (p.takenOutAt && now() - p.takenOutAt < kTakenOutMs)) {
            waiting = true;  // they take it standing, then walk off (bags.cpp gives up after some seconds)
        } else {
            stepOut(p);
        }
    }
    if (waiting || !trunk::shut()) return;  // the lid shuts after the last suitcase; then the fare
    group(job.arrived);
    departures::add(job.arrived, job.hasDropSpot ? &job.dropSpot.position : nullptr, job.dropSpot.heading);
    job.arrived.clear();
    job.group = {};  // they keep it
    game::closePassengerDoors();
    pay();
    standby();
}

// Things that end the missions whatever the stage. True if they did.
bool interrupted() {
    if (game::playerDead()) {
        end("");
        return true;
    }
    if (game::wantedLevel() > 0) {
        end("You're wanted by the police.");
        return true;
    }
    if (inCar()) {
        lastInCar = now();
    } else if (now() - lastInCar > kOnFootLimit) {
        end(job.passengers.empty() ? "" : many() ? "Your passengers decided to look for another ride."
                                                 : "Your passenger decided to look for another ride.");
        return true;
    }
    if (current == Stage::Driving && inCar() && carHealth() < 0.7f) {
        end("Your car is too badly damaged to carry on.");
        return true;
    }
    for (auto& p : job.passengers) {
        if (p.state != Passenger::State::Present) continue;
        const game::PedStatus s = game::pedStatus(p.ped);
        // Lost before the player got there: make them again.
        if (!s.exists && current == Stage::DrivingToPickup && p.attempts < kRespawns) {
            game::releasePed(p.ped);
            p.state = Passenger::State::Waiting;
            continue;
        }
        if (s.dead) {
            end(many() ? "One of your passengers has died." : "Your passenger has died.");
            return true;
        }
        const bool pickingUp = current == Stage::StoppingAtPickup || current == Stage::Approaching;
        if (!s.exists || (s.fleeing && pickingUp)) {
            end(s.exists ? "Your customer seems to be fleeing..." : "Your customer has disappeared.");
            return true;
        }
    }
    return false;
}

void reportLocations() {
    const auto& all = locations::all();
    int pickups = 0;
    std::string unknown;
    for (const auto& l : all) {
        if (!l.pedSpawns.empty()) pickups++;
        for (const auto& t : l.types)
            if (!categories::parse(t) && unknown.find("'" + t + "'") == std::string::npos) unknown += " '" + t + "'";
    }
    // On screen only with debug=true; the log always has them.
    const std::string loaded = std::to_string(all.size()) + " locations loaded, " + std::to_string(pickups) + " with passenger spots";
    game::log(loaded);
    if (settings.debug) game::notify(loaded);
    if (unknown.empty()) return;
    game::log("location types the mod doesn't know:" + unknown);
    if (settings.debug) game::notify("Some location types aren't recognised: see ViceHook.log");
}

// A blip on each passenger still on foot and on the way.
void updatePassengerBlips() {
    const bool walking = current == Stage::Approaching || current == Stage::Boarding;
    for (auto& p : job.passengers) {
        const bool want = on && walking && p.state == Passenger::State::Present && !game::pedStatus(p.ped).seated;
        if (want && !p.blip) p.blip = game::addPedBlip(p.ped);
        if (!want && p.blip) {
            game::removeBlip(p.blip);
            p.blip = 0;
        }
    }
}

}  // namespace

const char* name(Stage s) {
    static const char* const names[] = {"Standby", "DrivingToPickup",
                                        "StoppingAtPickup", "Approaching", "Boarding", "Driving",
                                        "StoppingAtDestination", "Leaving"};
    return names[static_cast<int>(s)];
}

void start(const config::Settings& s) {
    settings = s;
    settingsToSave.clear();  // (read again from the file: what it says counts)
    spawner::reset();
    bags::takeAll();
    trunk::letGo();
    waits::forgetAll();
    on = false;
    current = Stage::Standby;
    job = Fare{};
    departures::releaseAll();
    releaseExits();
    summaryUntil = 0;
    requestShownAt = requestClosedAt = 0, requestEnd = RequestEnd::Folded, justAccepted = false;
    sessionFares = sessionTips = 0;
    sessionRydes = 0;
    if (immune) game::setImmunity(false);
    immune = false;
    hazardStop = hazardLeaving = false;
    hazardsUntil = 0;
    hazards::reset();
    lastSample = 0;
    records::load();
    records::setRideLog(settings.rideLog);
}

// Why the player can't log on right now, or Ok. The car's own reasons are carProblem's.

// The game's RydeMe app (with BuckMe) comes with the story: RydeMe Escort waits for it. Whether it is
// on the phone is read from the game's home screen as the phone opens, and kept in the character's record for the next
// session until then. Never looked: allowed for a record with rydes (they had it), not for a new one.
bool appAvailable() {
    records::Character& me = records::current();
    const int seen = game::gameRydeMeOnPhone();
    if (seen >= 0 && seen != me.appOnPhone) {
        me.appOnPhone = seen;
        records::save();
    }
    const int known = seen >= 0 ? seen : me.appOnPhone;
    return known >= 0 ? known == 1 : me.rydes > 0;
}

// The service area: within kServiceMetres of a saved location (any stop). Checked at most once a second.
constexpr float kServiceMetres = 1500;
bool inServiceArea() {
    static std::uint64_t checkedAt = 0;
    static bool inside = true;
    static int seenChanges = -1;
    if (now() - checkedAt < 1000 && seenChanges == locations::version() && checkedAt) return inside;
    checkedAt = now();
    seenChanges = locations::version();
    Position p;
    if (!game::playerPosition(p)) return inside;
    inside = false;
    for (const Location& l : locations::all()) {
        const float dx = l.stop.position.x - p.x, dy = l.stop.position.y - p.y;
        if (dx * dx + dy * dy <= kServiceMetres * kServiceMetres) {
            inside = true;
            break;
        }
    }
    return inside;
}

// What the app says out there: cheeky, in the RydeMe tone. One is picked each time you leave the area.
const char* const kOutsideLines[] = {
    "Our escorts don't make house calls this far out. Service is coming soon, we promise.",
    "Nobody out here wants a ride. Yet. Coming soon to a swamp near you.",
    "This is a no-pickup zone. Even we have standards. Expansion coming soon.",
    "Out of range, out of luck. Head back to civilization and we'll take it from there.",
    "We cover Vice City, not the gators. Coming soon to the middle of nowhere.",
    "Our escorts get nervous past the city limits. Give us a little time out here.",
};
CanLogOn canLogOn() {
    reinstateIfDue();
    if (!appAvailable()) return CanLogOn::NoApp;
    if (records::suspended(records::current(), gameNow())) return CanLogOn::Suspended;
    if (!inServiceArea()) return CanLogOn::OutsideArea;
    return carProblem();
}

void toggle(bool quiet) {
    if (on && job.offeredAt && !quiet) {  // the mission key while a request is up: accept it (not log off)
        const CanLogOn problem = carProblem();
        if (problem == CanLogOn::Ok) acceptOffer();
        else if (problem != CanLogOn::NoCar) game::notify(carNotice(problem));
        return;
    }
    if (on) {
        end("");
        return;
    }
    if (now() < summaryUntil) return;  // the last shift's summary is still up
    const CanLogOn can = canLogOn();
    if (can != CanLogOn::Ok) {  // never on without a car that suits
        logCar(can);
        if (!quiet)
            game::notify(can == CanLogOn::NoApp         ? std::string("RydeMe isn't on your phone yet. Escorting starts once it is.")
                         : can == CanLogOn::Suspended ? (records::current().terminated ? "RydeMe has let you go. HQ may feel lonely around " : "Your RydeMe account is suspended until ") + suspensionEnd() + "."
                         : can == CanLogOn::OutsideArea ? std::string("You're outside the RydeMe Escort zone. Head back toward the city.")
                                                        : carNotice(can));
        return;
    }
    logCar(can);
    if (!locations::load()) game::notify(locations::loadProblem());
    reportLocations();
    locationIndex().prepare(limits());  // the "has a ride within the limits" answers, now rather than at the first request
    on = true;
    {
        const records::Character& me = records::current();
        shiftStartRating = records::rating(me);
        shiftStartRated = me.rated();
        shiftStartFive = me.stars[4];
        shiftStartMetres = me.metres;
    }
    warnedThisShift = false;
    pendingSuspension.clear();
    sessionFares = sessionTips = 0;
    sessionRydes = 0;
    shiftGameMinutes = 0;
    shiftClock = weekMinute();
    lastInCar = now();
    job = Fare{};
    // The first request waits until the log-on chime (1.15 s) is over, so the two chimes don't run together.
    // At least 3 s (the log-on chime is 1.15 s), sooner than usual when it is busy here.
    nextFareAt = now() + std::max<std::uint64_t>(3000, waitMs(demandHere()) * 8 / 20);
    dispatchText = "Searching for Ryders...";
    carHeld = false;
    enter(Stage::Standby);
    game::playSound(game::Sound::LogOn);
}

void decline() {
    if (on && job.offeredAt) declineOffer("by key", RequestEnd::Declined);
}

void honk() {
    if (!on || now() - lastHonk < kHonkCooldown || !inCar()) return;
    lastHonk = now();
    Position player;
    if (!game::playerPosition(player)) return;
    for (auto& p : job.passengers) {
        if (p.state != Passenger::State::Present) continue;
        const game::PedStatus s = game::pedStatus(p.ped);
        if (current == Stage::Approaching) {
            game::movePed(p.ped, geometry::towards(s.position, player, kNudge));
            game::walkToPlayer(p.ped, paceOf(p));
        } else if (current == Stage::Boarding && !s.seated) {
            p.boardBy = std::max(p.boardBy, now() + 20000);
            game::Trunk t;
            if (p.luggage != Passenger::Case::ToLoad) getIn(p);
            else if (!p.trunkAt && game::trunk(t)) walkToTrunk(p, s.position, t);
        }
    }
}

// Locked gates and doors open for passengers walking to the car, or to their spot after the drop-off, and are put back
// once all are in or there (or the ryde is off).
void updateGates() {
    std::vector<gates::Walker> walkers;
    Position car{};
    float heading = 0;
    const bool walking = on && inCar() && game::vehiclePose(car, heading);
    if (!walking) game::playerPosition(car);
    if (on && (current == Stage::Approaching || current == Stage::Boarding))
        for (const auto& p : job.passengers) {
            if (p.state != Passenger::State::Present || p.warped) continue;
            const game::PedStatus s = game::pedStatus(p.ped);
            if (s.exists && !s.dead && !s.seated) walkers.push_back({p.ped, s.position, car});
        }
    for (const auto& w : departures::onFoot()) walkers.push_back({w.ped, w.at, w.spot, true});
    for (const game::PedHandle& ped : gates::update(walkers)) {
        departures::sendOn(ped);
        for (auto& p : job.passengers) {
            if (p.ped.a != ped.a || p.ped.b != ped.b || !walking) continue;  // (out of the car: nowhere to send them)
            if (current == Stage::Approaching)
                game::walkToPlayer(p.ped, paceOf(p));
            else if (game::Trunk t; p.luggage == Passenger::Case::ToLoad && game::trunk(t))
                walkToTrunk(p, game::pedStatus(p.ped).position, t);
            else
                getIn(p);  // (the get-in order finds its own way, also for one of a party)
        }
    }
}

void saveSettings();  // below, with the phone app

void update() {
    departures::update();
    bags::update();
    waits::update();
    saveSettings();
    updateExits();
    updateGates();
    remarks::update();
    if (!on || (current != Stage::Driving && current != Stage::StoppingAtDestination)) stories::stop();
    stories::update(remarks::reacting());
    if (current == Stage::StoppingAtDestination) calls::wrapUp();  // the phone away before they get out
    if (!on || (current != Stage::Driving && current != Stage::StoppingAtDestination)) calls::stop();
    calls::update(remarks::reacting());
    if (appAvailable()) updatePromos(), updateMail();
    if (!on) {
        updateImmunity();
        return;
    }
    Position player;
    if (!game::playerPosition(player)) return;
    sample(player);
    countDistance(player);
    countShift();
    updateImmunity();
    if (!pendingSuspension.empty() && current == Stage::Standby) {  // suspended: the shift ends once the passengers are out
        const std::string why = pendingSuspension;
        pendingSuspension.clear();
        end(why);
        return;
    }
    if (interrupted()) return;
    if ((current != Stage::Standby || job.offeredAt) && (!pickupEnd.street || !dropEnd.street) && now() - streetsTriedAt > 3000)
        lookUpStreets();  // a far end's roads may load as you get nearer
    if (current == Stage::Approaching || current == Stage::Boarding) hurryInRain();
    if (current < Stage::Driving) readVoices();
    measureWaiting(player);
    if (current == Stage::Driving || current == Stage::StoppingAtDestination) {
        measureRide();
        reactToJolts();
        noteScore();
    }
    if (justAccepted) {
        justAccepted = false;
        return;
    }
    switch (current) {
        case Stage::Standby:
            if (job.offeredAt) {  // a request up: it times out
                if (now() - job.offeredAt >= kOfferMs) declineOffer("timed out");
            } else if (job.routeTicket) {  // measuring the road distance of the fare about to be offered
                float metres = 0;
                std::string why;
                const game::RouteState r = game::roadDistance(job.routeTicket, metres, why);
                if (r != game::RouteState::Pending) offerFare(r, metres, why);
            } else if (now() >= nextFareAt && inCar()) {
                const CanLogOn problem = carProblem();  // no request the car or the company can't take: the panel says why
                static CanLogOn logged = CanLogOn::Ok;
                if (problem != logged) logCar(problem);
                logged = problem;
                carHeld = problem != CanLogOn::Ok;
                if (!carHeld) {
                    dispatchText = "Searching for Ryders...";
                    dispatchFare(player);
                } else {
                    dispatchText = carStatus(problem);
                }
            }
            break;
        case Stage::DrivingToPickup: driveToPickup(player); break;
        case Stage::StoppingAtPickup: stopAtPickup(player); break;
        case Stage::Approaching: approach(player); break;
        case Stage::Boarding: boarding(player); break;
        case Stage::Driving: drive(player); break;
        case Stage::StoppingAtDestination: stopAtDestination(player); break;
        case Stage::Leaving: leave(); break;
    }
    updateHazards(&player);  // after the stage moved on, so they go off with the last door
    updatePassengerBlips();
}

// The app on the phone, open like the game's own apps: selecting the tile opens it (hovering the tile shows the game's
// home screen); while open its navigation is ours (game::phoneAppCapture). Pages: Home (the Log On / Off button and an
// "All stats" row, Up / Down between them, Select presses one) and Stats (the lifetime figures as a list, Up / Down
// moves through them, Back returns). Back on Home closes the app; so does the tile losing focus or the phone closing.
struct AppView {
    bool open = false;
    int page = 0;      // 0 Home, 1 Stats; onboarding: 2 welcome, 3 checklist, 4 the agreement; 5 Earnings, 6 an email,
                       // 7 Settings, 8 Ratings, 9 Ryde history, 10 a ryde's receipt
    std::uint64_t pageSince = 0;  // when the page opened (the onboarding's and the Earnings page's animations)
    int agreementTop = 0;         // the agreement's first line shown
    int tab = 0;       // the open tab: 0 Home, 1 Hot Zones, 2 Promotions, 3 Inbox, 4 Me (Left / Right)
    int focus = 0;     // Home: 0 the button, 1 the hot zone card, 2 the promotion card
    int promoRow = 0;  // Promotions: the highlighted one
    long long mailId = 0;  // Inbox: the highlighted email, or the open one (page 6); 0: the newest
    int mailTop = 0;       // the open email's first line shown
    int meRow = 0;     // Me: the highlighted row
    int settingRow = 0;  // Settings: the highlighted one (SettingRow)
    bool allTime = false;    // Earnings: the whole record, not the last 7 days
    long long rydeNo = 0;    // Ratings, Ryde history: the highlighted ryde, or the open one (page 10), counted from the
                             // escort's first, so a new one coming in doesn't move it; 0: the newest
    int receiptFrom = 9;     // the page the receipt was opened from
    int zoneRow = 0;   // Hot Zones: the highlighted place
    std::vector<std::string> zones;  // Hot Zones: the places listed (areas names), kept while the tab is open
    std::uint64_t zonesAt = 0;       // when they were looked up (again every 15 s, keeping the highlighted one)
    std::uint64_t zoneSetAt = 0;     // when a waypoint was set from the tab (its confirmation animation), and to which
    int zoneSetRow = -1;
    std::uint64_t promoSetAt = 0;    // the same from a neighbourhood's promotion on the Promotions tab
    long long promoSetId = 0;
    int statsRow = 0;  // Stats: the highlighted row
    int statsRows = 0;  // how many there are (from the last draw)
    bool buttonOn = true;  // Home's button can be focused now (from the last draw)
    bool rowOn = true;     // the "All stats" row is shown now (not during the shift summary)
};
AppView view;

// The map waypoint to the middle of a neighbourhood (Hot Zones, a neighbourhood's promotion): true when set (the page
// confirms it itself: no notice), else a notice says why not (during a ryde; a place with no middle known).
bool waypointToArea(const std::string& name) {
    const std::string shown = regions::shown(name);
    float x = 0, y = 0;
    if (current != Stage::Standby) {
        game::notify("Finish the ryde you're on first. Ryders notice when you look elsewhere.");
        return false;
    }
    if (!regions::centre(name, x, y)) {  // a whole city: nowhere to put the waypoint
        game::notify("Couldn't set a waypoint to " + shown + ": it's too big to point at.");
        return false;
    }
    game::Position at{};
    game::playerPosition(at);  // (its height: the waypoint is on the map)
    at.x = x, at.y = y;
    if (!game::setWaypoint(at)) {
        game::notify("Couldn't set a waypoint to " + shown + ".");
        return false;
    }
    game::log("phone app: waypoint set to " + shown);
    return true;
}

// The Inbox row of the highlighted email (0 the newest): it stays on its email when a new one comes in above.
int mailRow(const mail::Box& box) {
    for (std::size_t i = 0; i < box.mails.size(); i++)
        if (box.mails[i].id == view.mailId) return static_cast<int>(box.mails.size() - 1 - i);
    return 0;
}

// Settings changed in the app count at once and go into the ini a second after the last press, or on leaving the page.
// Only the ones changed are written.
void changed(const char* key, const std::string& value) {
    settingsChangedAt = now();
    for (auto& [k, v] : settingsToSave)
        if (k == key) return void(v = value);
    settingsToSave.push_back({key, value});
}
void saveSettings() {
    if (settingsToSave.empty() || (view.open && view.page == 7 && now() - settingsChangedAt < 1000)) return;
    const auto values = std::move(settingsToSave);
    settingsToSave.clear();
    std::string line;
    for (const auto& [key, value] : values) line += " " + key + "=" + value;
    if (config::save(values))
        game::log("phone app: settings saved:" + line);
    else
        game::notify("Couldn't save the settings: RydeMeEscort.ini can't be written. They count until you quit.");
}

// The Settings page's rows, in order.
enum SettingRow { kShortest, kLongest, kUnits, kClock, kVolume, kHudSize, kHazards, kStrictness, kSettingRows };

// Ryder strictness: DrivingSensitivity and CollisionSensitivity together.
struct Strictness { const char* name; float sensitivity; const char* ini; };
constexpr Strictness kStrictnesses[] = {{"Relaxed", 0.5f, "0.5"}, {"Normal", 1, "1.0"}, {"Strict", 2, "2.0"}};
int strictnessPicked() {  // -1: neither, set by hand in the ini
    for (int i = 0; i < 3; i++)
        if (settings.drivingSensitivity == kStrictnesses[i].sensitivity && settings.collisionSensitivity == kStrictnesses[i].sensitivity) return i;
    return -1;
}

// The next multiple of STEP from VALUE (the ini may hold one in between), kept between LEAST and MOST.
int stepped(int value, int by, int step, int least, int most) {
    const int to = by > 0 ? (value / step + 1) * step : ((value + step - 1) / step - 1) * step;
    return std::clamp(to, least, most);
}

// Left (-1) or Right (1) on a row. A choice of two has the first on the left.
void changeSetting(int row, int by) {
    switch (row) {
        case kShortest:
        case kLongest: {
            const auto metres = [](float m) { return m > 0 ? std::to_string(std::lround(m)) : std::string(); };  // empty: no limit
            const dispatch::Limits l = ryderange::stepped(limits(), row == kLongest, by, settings.miles);
            if (l == limits()) return;
            settings.minDistance = l.minimum, settings.maxDistance = l.maximum;
            changed("MinDistance", metres(l.minimum));
            changed("MaxDistance", metres(l.maximum));
            return;
        }
        case kUnits: {
            if (settings.miles == (by < 0)) return;
            settings.miles = by < 0;
            changed("Units", settings.miles ? "MI" : "KM");
            // AverageSpeed is in the file's units: written over in the new ones, so the time a ryde may take stays the same.
            char speed[16];
            std::snprintf(speed, sizeof speed, "%.4g", settings.rates.averageKmh / (settings.miles ? 1.609344f : 1.0f));
            changed("AverageSpeed", speed);
            return;
        }
        case kClock:
            if (settings.clock12h == (by < 0)) return;
            settings.clock12h = by < 0;
            changed("Clock12h", settings.clock12h ? "1" : "0");
            return;
        case kVolume: {
            const int to = stepped(settings.soundVolume, by, 10, 0, 100);
            if (to == settings.soundVolume) return;
            settings.soundVolume = to;
            game::setSoundVolume(to);
            game::stopSounds();
            game::playSound(game::Sound::Pickup);  // how loud that is (the shortest of the sounds)
            changed("SoundVolume", std::to_string(to));
            return;
        }
        case kHudSize: {
            const int to = stepped(settings.hudSize, by, 5, config::kLeastHud, config::kMostHud);
            if (to == settings.hudSize) return;
            settings.hudSize = to;
            ui::setHudScale(static_cast<float>(to) / 100);
            changed("HudSize", std::to_string(to));
            return;
        }
        case kHazards:
            if (settings.hazardsAtStops == (by > 0)) return;
            settings.hazardsAtStops = by > 0;
            changed("HazardsAtStops", settings.hazardsAtStops ? "1" : "0");
            return;
        case kStrictness: {
            const int was = strictnessPicked(), to = was < 0 ? (by < 0 ? 0 : 2) : std::clamp(was + by, 0, 2);
            if (to == was) return;
            const Strictness& s = kStrictnesses[to];
            settings.drivingSensitivity = settings.collisionSensitivity = s.sensitivity;
            ridescore::setSensitivity(s.sensitivity, s.sensitivity);
            changed("DrivingSensitivity", s.ini);
            changed("CollisionSensitivity", s.ini);
            return;
        }
    }
}

// What the limits leave of the pickup spots, for the distance rows.
void distanceNote(ui::AppCard& app, const dispatch::Limits& l) {
    // Counted again only when the limits or the locations change: every location is looked at.
    static dispatch::Limits countedFor{-1, -1};
    static int countedVersion = -1, spots = 0, fitting = 0;
    if (!(countedFor == l) || countedVersion != locations::version()) {
        const dispatch::Index& index = locationIndex();
        countedFor = l, countedVersion = locations::version();
        spots = fitting = 0;
        for (std::size_t i = 0; i < index.all().size(); i++) {
            if (index.anySpawns() && index.all()[i].pedSpawns.empty()) continue;
            spots++;
            fitting += index.hasRide(i, l);
        }
    }
    app.settingsWarn = spots > 0 && fitting == 0;
    if (l.minimum <= 0 && l.maximum <= 0) app.settingsNote = "No limits. You'll go as far as they want.";
    else if (app.settingsWarn) app.settingsNote = "No ryde fits that. Until one does, you'll get rydes of any length.";
    else app.settingsNote = std::to_string(fitting) + " of " + std::to_string(spots) + " pickup spots have a ryde that fits.";
    app.settingsMore = "In a straight line, so the trip by road is usually longer. Counts from your next request.";
}

// The Settings page's rows, and what the highlighted one does.
void settingsPage(ui::AppCard& app) {
    const dispatch::Limits l = limits();
    const float least = ryderange::along(l.minimum, false, settings.miles), most = ryderange::along(l.maximum, true, settings.miles);
    const auto same = [&](bool longest, int by) { return ryderange::stepped(l, longest, by, settings.miles) == l; };
    const auto choice = [](const char* group, const char* label, const std::string& value, bool less, bool more) {
        return ui::AppCard::Setting{group, label, value, false, 0, 0, 0, less, more};
    };
    const auto slider = [](const char* group, const char* label, const std::string& value, int at, int from, int to) {
        const float along = static_cast<float>(at - from) / static_cast<float>(to - from);
        return ui::AppCard::Setting{group, label, value, true, 0, along, along, at > from, at < to};
    };
    const int strict = strictnessPicked();
    app.settings = {{"RYDES", "Shortest ryde", ryderange::text(l.minimum, settings.miles), true, least, 1, least, !same(false, -1), !same(false, 1)},
                    {"", "Longest ryde", ryderange::text(l.maximum, settings.miles), true, 0, most, most, !same(true, -1), !same(true, 1)},
                    choice("DISPLAY AND SOUND", "Distance units", settings.miles ? "Miles" : "Km", !settings.miles, settings.miles),
                    choice("", "Clock", settings.clock12h ? "12-hour" : "24-hour", !settings.clock12h, settings.clock12h),
                    slider("", "Volume", settings.soundVolume > 0 ? std::to_string(settings.soundVolume) + "%" : "Off", settings.soundVolume, 0, 100),
                    slider("", "HUD size", std::to_string(settings.hudSize) + "%", settings.hudSize, config::kLeastHud, config::kMostHud),
                    choice("DRIVING", "Auto hazard lights", settings.hazardsAtStops ? "On" : "Off", settings.hazardsAtStops, !settings.hazardsAtStops),
                    choice("", "Ryder strictness", strict < 0 ? "Custom" : kStrictnesses[strict].name, strict != 0, strict != 2)};
    app.settingRow = view.settingRow;
    switch (view.settingRow) {
        case kShortest:
        case kLongest: distanceNote(app, l); break;
        case kUnits:
            app.settingsNote = settings.miles ? "Miles and feet." : "Kilometers and meters.";
            app.settingsMore = "Fares stay the same either way.";
            break;
        case kClock: app.settingsNote = "For the time on the panel and in this app."; break;
        case kVolume:
            app.settingsNote = settings.soundVolume > 0 ? "How loud RydeMe Escort's sounds are." : "You won't hear requests come in.";
            break;
        case kHudSize:
            app.settingsNote = "The panels at the top left of your screen.";
            app.settingsMore = on ? "They change as you do." : "Log on to see them change as you do.";
            break;
        case kHazards:
            app.settingsNote = settings.hazardsAtStops ? "They come on as you slow down at a stop." : "Your hazard lights are up to you.";
            break;
        case kStrictness:
            app.settingsNote = strict == 0   ? "Rough driving and crashes cost half the points."
                               : strict == 1 ? "Rough driving and crashes cost the usual points."
                               : strict == 2 ? "Rough driving and crashes cost double the points."
                                             : "Set by hand in RydeMeEscort.ini.";
            app.settingsMore = strict < 0 ? "Left or Right replaces what you set there." : "Points lost mean fewer stars and smaller tips.";
            break;
    }
}

// The highlighted ryde's row on Ratings and Ryde history, 0 the newest.
int rydeRow(const records::Character& me) {
    const long long last = static_cast<long long>(me.recent.size()) - 1;
    return view.rydeNo <= 0 ? 0 : static_cast<int>(std::clamp(me.rydes - view.rydeNo, 0LL, std::max(0LL, last)));
}

const char* pageName() {
    static const char* const kNames[] = {"Home", "Stats", "Welcome", "Checklist", "Agreement", "Earnings", "Email", "Settings", "Ratings", "Ryde history", "Receipt"};
    return view.page >= 0 && view.page < 11 ? kNames[view.page] : "?";
}

void appInput(game::Input::Kind kind) {
    using I = game::Input;
    if (kind == I::PhoneToggle && !view.open) {  // the tile selected: the app opens on Home (a new escort: onboarding)
        view = AppView{};
        view.open = true;
        const records::Character& me = records::current();
        const bool onboard = settings.onboarding == 2 || (settings.onboarding == 1 && !me.onboarded && me.rydes == 0);
        if (onboard) view.page = 2, view.pageSince = now();
        game::log(onboard ? "phone app: open on the welcome pages (a new escort)" : "phone app: open on Home");
        return;
    }
    if (!view.open) return;
    if (kind == I::PhoneToggle) kind = I::AppSelect;  // (a select the hook read as the tile's)
    const auto go = [](int page) {
        view.page = page;
        view.pageSince = now();
        view.agreementTop = 0;
    };
    if (view.page >= 2 && view.page <= 4) {  // onboarding: Select moves on (once each page is ready), Back goes back (or closes)
        if (kind == I::AppBack) {
            if (view.page == 2) view.open = false;
            else go(view.page - 1);
        } else if (view.page == 2 && kind == I::AppSelect) {
            go(3);
        } else if (view.page == 3 && kind == I::AppSelect && now() - view.pageSince >= ui::kChecklistDoneMs) {
            go(4);
        } else if (view.page == 4) {
            const int most = ui::agreementScrollMax();
            if (kind == I::AppDown) view.agreementTop = std::min(most, view.agreementTop + 1);
            else if (kind == I::AppUp) view.agreementTop = std::max(0, view.agreementTop - 1);
            else if (kind == I::AppSelect && view.agreementTop >= most) {  // agreed: onto the app itself
                records::Character& me = records::current();
                me.onboarded = true;
                records::save();
                view.page = 0, view.focus = 0;
                game::log("phone app: the agreement agreed to: onboarded");
            }
        }
    } else if (view.page == 0) {
        // The tabs: Left / Right between them; Back goes to Home, then closes. Home: Up / Down between the button and
        // the hot zone card. Me: Up / Down through its rows.
        if (kind == I::AppLeft) view.tab = std::max(0, view.tab - 1);
        else if (kind == I::AppRight) view.tab = std::min(4, view.tab + 1);
        else if (kind == I::AppBack) {
            if (view.tab != 0) view.tab = 0;
            else view.open = false;
        } else if (view.tab == 0) {
            const int most = records::current().promos.active.empty() ? 1 : 2;
            if (kind == I::AppUp) view.focus = view.focus == 2 ? 1 : view.buttonOn ? 0 : view.focus;
            else if (kind == I::AppDown && view.rowOn) view.focus = std::min(most, view.focus + 1);
            else if (kind == I::AppSelect && view.focus == 2 && view.rowOn) {  // the promotion card: its tab, on it
                const int n = static_cast<int>(records::current().promos.active.size());
                view.tab = 2;
                view.promoRow = n > 0 ? static_cast<int>(((now() + 2500) / 5000) % static_cast<std::uint64_t>(n)) : 0;
            }
            else if (kind == I::AppSelect && view.focus == 0 && view.buttonOn) toggle(true);  // the app already says why not
            else if (kind == I::AppSelect && view.focus == 1 && view.rowOn) {
                // The Hot Zones tab, on the place the card was showing.
                const int n = static_cast<int>(view.zones.size());
                view.tab = 1;
                view.zoneRow = n > 0 ? static_cast<int>((now() / 5000) % static_cast<std::uint64_t>(n)) : 0;
                view.zoneSetAt = 0, view.zoneSetRow = -1;
            }
        } else if (view.tab == 1) {
            const int n = static_cast<int>(view.zones.size());
            if (kind == I::AppUp) view.zoneRow = std::max(0, view.zoneRow - 1);
            else if (kind == I::AppDown) view.zoneRow = std::min(std::max(0, n - 1), view.zoneRow + 1);
            else if (kind == I::AppSelect && view.zoneRow < n &&
                     waypointToArea(view.zones[static_cast<std::size_t>(view.zoneRow)]))
                view.zoneSetAt = now(), view.zoneSetRow = view.zoneRow;
        } else if (view.tab == 2) {
            const auto& active = records::current().promos.active;
            const int n = static_cast<int>(active.size());
            if (kind == I::AppUp) view.promoRow = std::max(0, view.promoRow - 1);
            else if (kind == I::AppDown) view.promoRow = std::min(std::max(0, n - 1), view.promoRow + 1);
            else if (kind == I::AppSelect && view.promoRow < n) {  // a neighbourhood's promotion: a waypoint there
                const promos::Promo& p = active[static_cast<std::size_t>(view.promoRow)];
                if (p.kind == promos::Kind::Area && waypointToArea(p.area)) view.promoSetAt = now(), view.promoSetId = p.id;
            }
        } else if (view.tab == 3) {  // the Inbox, newest first
            mail::Box& box = shownBox();
            const int n = static_cast<int>(box.mails.size());
            int row = mailRow(box);
            if (n > 0) {
                if (kind == I::AppUp) row = std::max(0, row - 1);
                else if (kind == I::AppDown) row = std::min(n - 1, row + 1);
                mail::Mail& m = box.mails[static_cast<std::size_t>(n - 1 - row)];
                view.mailId = m.id;
                if (kind == I::AppSelect) {
                    view.page = 6, view.mailTop = 0;
                    if (!m.read) {
                        m.read = true;
                        if (!settings.inboxPreview) records::save();
                    }
                }
            }
        } else if (view.tab == 4) {
            if (kind == I::AppUp) view.meRow = std::max(0, view.meRow - 1);
            else if (kind == I::AppDown) view.meRow = std::min(ui::kMeRows - 1, view.meRow + 1);
            else if (kind == I::AppSelect && view.meRow == ui::kMeStats && view.rowOn) view.page = 1, view.statsRow = 0;
            else if (kind == I::AppSelect && view.meRow == ui::kMeEarnings) go(5), view.allTime = false;
            else if (kind == I::AppSelect && view.meRow == ui::kMeRatings) view.page = 8, view.rydeNo = 0;
            else if (kind == I::AppSelect && view.meRow == ui::kMeHistory) view.page = 9, view.rydeNo = 0;
            else if (kind == I::AppSelect && view.meRow == ui::kMeSettings) view.page = 7, view.settingRow = 0;
        }
    } else if (view.page == 6) {  // an email: Up / Down scroll, Back returns to the list
        if (kind == I::AppUp) view.mailTop = std::max(0, view.mailTop - 1);
        else if (kind == I::AppDown) view.mailTop = std::min(ui::mailScrollMax(), view.mailTop + 1);
        else if (kind == I::AppBack || kind == I::AppLeft) view.page = 0;
    } else if (view.page == 7) {  // Settings: Up / Down pick, Left / Right change, Back returns
        if (kind == I::AppUp) view.settingRow = std::max(0, view.settingRow - 1);
        else if (kind == I::AppDown) view.settingRow = std::min(kSettingRows - 1, view.settingRow + 1);
        else if (kind == I::AppBack) view.page = 0;
        else if (kind == I::AppLeft || kind == I::AppRight) changeSetting(view.settingRow, kind == I::AppRight ? 1 : -1);
    } else if (view.page >= 8) {  // Ratings, Ryde history and a receipt: Up / Down through the rydes, Select opens one
        const records::Character& me = records::current();
        const int n = static_cast<int>(me.recent.size()), row = rydeRow(me);
        const auto pick = [&](int to) { view.rydeNo = me.rydes - std::clamp(to, 0, std::max(0, n - 1)); };
        if (kind == I::AppBack || kind == I::AppLeft) view.page = view.page == 10 ? view.receiptFrom : 0;
        else if (n == 0) {
        } else if (kind == I::AppUp) pick(row - 1);
        else if (kind == I::AppDown) pick(row + 1);
        else if (kind == I::AppSelect && view.page != 10) pick(row), view.receiptFrom = view.page, view.page = 10;
    } else if (view.page == 5) {
        if ((kind == I::AppUp && view.allTime) || (kind == I::AppDown && !view.allTime)) go(5), view.allTime = !view.allTime;
        else if (kind == I::AppBack || kind == I::AppLeft) view.page = 0;
    } else {
        if (kind == I::AppUp) view.statsRow = std::max(0, view.statsRow - 1);
        else if (kind == I::AppDown) view.statsRow = std::min(std::max(0, view.statsRows - 1), view.statsRow + 1);
        else if (kind == I::AppBack || kind == I::AppLeft) view.page = 0;
    }
    char line[96];
    std::snprintf(line, sizeof line, "phone app: now %s (focus %d, row %d)%s", view.open ? pageName() : "closed", view.page == 4 ? view.agreementTop : view.page == 0 && view.tab == 1 ? view.zoneRow : view.focus,
                  view.statsRow, view.open ? "" : ": back to the home screen");
    game::log(line);
}

// Where the escort ranks among Leonida's (made-up) escorts in the city they're in: a pretend table of 40 to 160 rivals
// for each city, which the escort climbs with their rating and their rydes, and which drifts a little day to day
// (it should fluctuate and evolve). Its move since the last look is kept in the record.
int g_rankSeen = 0;          // the rank Home showed this time, noted in the record as the app closes: the next
std::string g_rankSeenCity;  // look shows how far it moved since
void noteRank() {
    if (g_rankSeen <= 0) return;
    records::Character& rec = records::current();
    if (rec.lastRank == g_rankSeen && rec.rankCity == g_rankSeenCity) return;
    rec.lastRank = g_rankSeen, rec.rankCity = g_rankSeenCity;
    records::save();
}

int rankIn(const std::string& city, const records::Character& me, int day, int* size) {
    std::uint32_t h = 2166136261u;
    for (const char ch : city) h = (h ^ static_cast<unsigned char>(ch)) * 16777619u;
    const int rivals = 40 + static_cast<int>(h % 121);
    if (size) *size = rivals;
    const float rating = std::clamp((records::rating(me) - 4.0f) / 1.0f, 0.0f, 1.0f);
    const float busy = std::min(1.0f, std::log10(1.0f + static_cast<float>(me.rydes)) / 3.0f);  // 1000 rydes: the most
    const std::uint32_t d = (h ^ static_cast<std::uint32_t>(day) * 2654435761u) * 2246822519u;
    const float drift = (static_cast<float>(d % 1000) / 1000.0f - 0.5f) * 0.08f;  // the rivals have nights too
    const float standing = std::clamp(0.55f * rating + 0.45f * busy + drift, 0.0f, 1.0f);
    return 1 + static_cast<int>(std::lround((1 - standing) * static_cast<float>(rivals - 1)));
}

std::string dayText();

// What Home says of a busy time. PLACE: where it is, for the "up to" figure (Generic: the busiest places near you).
struct Notice {
    game::Icon icon;
    std::string title, line, inRain;
    surge::Profile place = surge::Profile::Generic;
};
Notice noticeOf(surge::Event event) {
    using I = game::Icon;
    using P = surge::Profile;
    switch (event) {
        case surge::Event::WeekendEvening:
            return {I::AlertEvening, dayText() + " evening surge", "Everyone's going out.", dayText() + " evening, too."};
        case surge::Event::BeachDay: return {I::AlertBeach, "Beach day", "Sand in your seats.", "", P::NightlifeBeach};
        case surge::Event::CruiseDay: return {I::AlertCruise, "Cruise day at the port", "Fresh sunburns.", "Cruise day, too.", P::Port};
        case surge::Event::AirportRush: return {I::AlertAirport, "Airport rush", "Flights are landing.", "Airport rush, too.", P::Airport};
        case surge::Event::RushHour: return {I::AlertRush, "Rush hour", "Everyone's late.", "Rush hour, too."};
        case surge::Event::None: break;
    }
    return {I::AlertRain, "", "", ""};
}

// Home's header rank, the "Tonight" line while online, and a notice when it rains or at a busy time (the hot zones fill
// the rest).
void homeExtras(ui::AppCard& app, const records::Character& me) {
    Position p{};
    const bool located = game::playerPosition(p);
    const regions::Area area = located ? regions::areaAt(p.x, p.y) : regions::Area{};
    const std::string city = !area.city.empty() ? regions::shown(area.city) : !area.county.empty() ? regions::shown(area.county) : "Leonida";
    const game::ClockDate d = game::clockDate();
    const int day = d.year * 400 + d.month * 32 + d.day;
    const int rank = rankIn(city, me, day, nullptr);
    app.rank = "#" + std::to_string(rank) + " in " + city;
    const records::Character& rec = records::current();
    if (rec.rankCity == city && rec.lastRank > 0) app.rankDelta = rec.lastRank - rank;  // up: a smaller number
    g_rankSeen = rank, g_rankSeenCity = city;
    if (on) {
        app.tonightMoney = hud::money(sessionFares + sessionTips);
        app.tonightLine = std::to_string(sessionRydes) + (sessionRydes == 1 ? " ryde" : " rydes") + " \xC2\xB7 " +
                          hud::duration(static_cast<std::uint64_t>(shiftGameMinutes) * 60000);
        const long long rated = me.rated() - shiftStartRated;
        if (rated > 0 && static_cast<long long>(me.window.size()) >= rated) {
            float sum = 0;
            for (std::size_t i = me.window.size() - static_cast<std::size_t>(rated); i < me.window.size(); i++) sum += static_cast<float>(me.window[i] - '0');
            char s[8];
            std::snprintf(s, sizeof s, "%.1f", sum / static_cast<float>(rated));
            app.tonightStars = s;
        }
    }
    const Notice busy = noticeOf(settings.surge ? busyEvent() : surge::Event::None);
    if (game::rainLevel() >= 0.25f) {
        const std::string where = !area.neighbourhood.empty() ? regions::shown(area.neighbourhood) : city;
        app.alertTitle = "Rain over " + where;
        app.alertLine = busy.inRain.empty() ? "Nobody wants wet hair." : busy.inRain;
    } else if (!busy.title.empty()) {
        app.alertIcon = busy.icon;
        app.alertTitle = busy.title;
        app.alertLine = busy.line;
        if (busy.place != surge::Profile::Generic)
            app.alertUpTo = areas::surgeUpTo(surge::demand(game::dayOfWeek(), hour(), busy.place, 0, game::rainLevel()) *
                                                 surge::wobble(busy.place, now()), settings.surgeMax);
    }
}

// The game's weekday, "Friday", and time of day, "14:05", or "2:05 pm" with Clock12h=1.
std::string dayText() {
    static const char* const kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    return kDays[game::dayOfWeek()];  // always 0-6
}
std::string timeText() {
    int h = 0, mi = 0;
    game::clockTime(h, mi);
    char text[16];
    if (settings.clock12h) std::snprintf(text, sizeof(text), "%d:%02d %s", (h + 11) % 12 + 1, mi, h < 12 ? "am" : "pm");
    else std::snprintf(text, sizeof(text), "%02d:%02d", h, mi);
    return text;
}

// The RydeMe Escort app, while its tile has focus on the phone: drawn on the
// phone's own screen (ViceHook 0.24.0).
void drawApp() {
    // Asked every frame, open or not: the hook reads the tile's select press only while this last said yes (the
    // first test build asked only while open, so selecting the tile never opened it).
    const bool available = appAvailable();
    game::showPhoneTile(available);  // no tile until the game's RydeMe app is on the phone
    game::phoneTileDot(mail::unread(shownBox()) > 0);  // until every email has been opened
    const bool focused = available && game::phoneAppFocused();
    if (view.open && !focused) {  // the phone put away (or the tile left some other way): closed
        view.open = false;
        game::log("phone app: closed with the phone");
    }
    game::phoneAppCapture(view.open);
    static bool wasOpen = false;
    if (wasOpen && !view.open) noteRank();  // the rank as last seen: the next look shows its move
    wasOpen = view.open;
    if (!view.open) {
        // The game's own screen until the app is selected; while the tile has focus, with the app's name on it.
        if (!focused) {
            game::phoneScreenHide();
        } else if (game::phoneScreenBegin()) {
            ui::phoneName("RydeMe Escort");
            game::phoneScreenEnd();
        }
        return;
    }
    const long long minutes = records::current().minutes + rideMinutesSoFar(weekMinute());  // with passengers aboard
    ui::AppCard app;
    app.online = on;
    app.day = settings.clock12h ? dayText().substr(0, 3) : dayText();  // (no room for "Wednesday 12:05 pm")
    app.time = timeText();
    app.button = on ? "Log Off" : "Log On";
    if (!on && now() < summaryUntil) {  // the shift that just ended, in place of the button and the stats
        const records::Character& me = records::current();
        ui::AppCard::Summary& s = app.summary;
        s.shown = true;
        s.left = static_cast<float>(summaryUntil - now()) / kSummaryMs;
        static std::uint64_t seen = 0, seenAt = 0;  // which shift's it is, and when the phone first showed it
        if (seen != summaryUntil) seen = summaryUntil, seenAt = now();
        s.ms = now() - seenAt;
        s.online = hud::duration(static_cast<std::uint64_t>(shiftGameMinutes) * 60000);
        s.earned = hud::money(sessionFares + sessionTips);
        s.tiles = {{"Fares", hud::money(sessionFares)}, {"Tips", hud::money(sessionTips)},
                   {"Rydes", std::to_string(sessionRydes)},
                   {"Distance", hud::distanceText(static_cast<float>(me.metres - shiftStartMetres), settings.miles)}};
        s.ratingBefore = shiftStartRating;
        s.ratingAfter = records::rating(me);
        s.ratedThisShift = static_cast<int>(me.rated() - shiftStartRated);
        s.fiveStars = static_cast<int>(me.stars[4] - shiftStartFive);
    }
    if (!on && !app.button.empty()) {  // logging on needs a car that suits: dimmed until then, and why
        const CanLogOn can = canLogOn();
        app.buttonDimmed = can != CanLogOn::Ok;
        if (can == CanLogOn::NoCar) app.hint = "Get in your car and start earning!";
        else if (can == CanLogOn::Suspended) app.hint = (records::current().terminated ? "Terminated. HQ may feel lonely around " : "Suspended for a low rating until ") + suspensionEnd();
        else if (can != CanLogOn::Ok && can != CanLogOn::OutsideArea) app.hint = carHint(can);
        else if (can == CanLogOn::Ok && premiumCar()) app.hint = "You're eligible for premium escort earnings!";
        static bool wasOutside = false;
        static std::size_t line = 0;
        if (can == CanLogOn::OutsideArea) {  // no button: a message, in place of it
            if (!wasOutside) line = static_cast<std::size_t>(rnd::between(0, static_cast<int>(std::size(kOutsideLines)) - 1));
            app.outsideTitle = "You're outside our escorting zone";
            app.outsideLine = kOutsideLines[line];
        }
        wasOutside = can == CanLogOn::OutsideArea;
    }
    const records::Character& me = records::current();  // the character being played: their own record
    const double metres = static_cast<double>(me.metres) + (rideClock >= 0 ? rideMetres : 0);
    app.rating = records::rating(me);
    app.rated = me.rated();
    const std::string key = records::characterKey();
    app.character = records::fullName(key);
    app.avatar = key == "jason" ? game::Icon::PhoneJason : key == "lucia" ? game::Icon::PhoneLucia : game::Icon::PhoneOther;
    app.surgeShown = settings.surge;
    app.clock = now();
    if (settings.surge) {  // up to 3 places surging near you, and how far a fare there can surge; the list kept for a
                           // round of turns (3 s each), so it doesn't change under the slide
        static std::vector<std::pair<std::string, std::string>> surges;
        static std::uint64_t until = 0;
        if (now() >= until || until - now() > 9000) {  // (or the clock went back: a reload)
            surges.clear();
            Position p{};
            game::playerPosition(p);
            for (const areas::Hot& hot : areas::surgingNear(game::dayOfWeek(), hour(), game::rainLevel(), now(), p.x, p.y, 3,
                                                            kSurgeNearMetres, settings.surgeMax)) {
                char m[16];
                std::snprintf(m, sizeof m, "%.1f\xC3\x97", areas::surgeUpTo(hot.demand, settings.surgeMax));  // "1.8×"
                surges.push_back({regions::shown(hot.name), m});
            }
            // Until the end of a full round (3 s each), on the 3 s beat the screen counts in.
            const std::uint64_t round = 3000 * std::max<std::uint64_t>(1, surges.size());
            until = (now() / round + 1) * round;
        }
        app.surges = surges;
    }
    // The app's own navigation: which item is highlighted, and the Stats page's list.
    view.rowOn = !app.summary.shown;
    view.buttonOn = !app.summary.shown && !app.button.empty() && app.outsideTitle.empty();
    if (view.focus == 0 && !view.buttonOn) view.focus = 1;
    if (view.focus >= 1 && !view.rowOn) view.focus = 0;
    if (view.page == 1 && !view.rowOn) view.page = 0;
    app.page = view.page;
    app.tab = view.tab;
    app.meRow = view.meRow;
    {  // the promotions running: Home's second card and the Promotions tab
        for (const promos::Promo& p : me.promos.active) {
            ui::AppCard::Promo v;
            if (p.kind == promos::Kind::FirstEscort) {
                v.kicker = "COMPLETE YOUR FIRST ESCORT";
            } else {
                char k[48];
                std::snprintf(k, sizeof k, "PROMOTION \xC2\xB7 ENDS %02lld:%02lld", (p.endsAt / 60) % 24, p.endsAt % 60);
                v.kicker = k;
            }
            v.title = promos::title(p);
            v.line = promos::line(p);
            v.progress = std::to_string(std::min(p.progress, p.target)) + "/" + std::to_string(p.target);
            v.reward = hud::money(p.reward);
            v.done = static_cast<float>(p.progress) / static_cast<float>(std::max(1, p.target));
            v.waypoint = p.kind == promos::Kind::Area;
            if (view.promoSetAt && p.id == view.promoSetId) v.setMs = now() - view.promoSetAt;
            app.promos.push_back(v);
        }
        view.promoRow = std::min(view.promoRow, std::max(0, static_cast<int>(app.promos.size()) - 1));
        app.promoRow = view.promoRow;
        if (me.promos.earned > 0)
            app.earnedLine = std::to_string(me.promos.earned) + " earned \xC2\xB7 " + hud::money(me.promos.earnedDollars) + " in bonuses";
    }
    {  // the Inbox: the count on its tab, the list, the open email
        mail::Box& box = shownBox();
        const game::ClockDate today = game::clockDate();
        app.unread = mail::unread(box);
        const auto shown = [&](const mail::Mail& m) {
            const mail::Text t = mail::text(m);
            ui::AppCard::Mail v;
            v.from = t.from, v.subject = t.subject, v.body = t.body;
            v.when = mail::when(m.sent, today);
            v.unread = !m.read;
            return v;
        };
        if (view.page == 0 && view.tab == 3) {
            for (auto m = box.mails.rbegin(); m != box.mails.rend(); ++m) app.mails.push_back(shown(*m));
            app.mailRow = mailRow(box);
        } else if (view.page == 6) {
            if (const mail::Mail* m = mail::find(box, view.mailId)) app.mails.push_back(shown(*m));
            else view.page = app.page = 0;  // gone (another character): back to the list
            app.mailTop = view.mailTop;
        }
    }
    if (view.page == 0 && view.tab == 0) homeExtras(app, me);
    if (view.page == 0 && view.tab <= 1) {  // the places surging near you, every 15 s
        Position p{};
        float heading = 0;
        const bool located = game::playerPosition(p) && game::playerHeading(heading);
        if (!view.zonesAt || now() - view.zonesAt > 15000 || now() < view.zonesAt) {
            const std::string keep = view.zoneRow < static_cast<int>(view.zones.size()) ? view.zones[static_cast<std::size_t>(view.zoneRow)] : "";
            view.zones.clear();
            for (const areas::Hot& hot : areas::surgingNear(game::dayOfWeek(), hour(), game::rainLevel(), now(), p.x, p.y, 3,
                                                            kSurgeNearMetres, settings.surgeMax))
                view.zones.push_back(hot.name);
            view.zoneRow = 0;
            for (std::size_t i = 0; i < view.zones.size(); i++)
                if (view.zones[i] == keep) view.zoneRow = static_cast<int>(i);
            view.zonesAt = now();
        }
        for (const std::string& name : view.zones) {
            ui::AppCard::Zone z;
            z.name = regions::shown(name);
            float demand = 0;  // now (the list is kept; the figures move with the moment)
            for (const areas::Hot& hot : areas::surgingNear(game::dayOfWeek(), hour(), game::rainLevel(), now(), p.x, p.y, 99,
                                                            1e9f, settings.surgeMax))
                if (hot.name == name) demand = hot.demand;
            const float up = areas::surgeUpTo(demand, settings.surgeMax);
            char m[16];
            std::snprintf(m, sizeof m, "%.1f\xC3\x97", std::max(1.0f, up));
            z.multiplier = m;
            z.heat = settings.surgeMax > 1 ? std::clamp((up - 1) / (settings.surgeMax - 1), 0.0f, 1.0f) : 0;
            z.hot = up >= 1.5f;
            float cx = 0, cy = 0;
            if (located && regions::centre(name, cx, cy)) {
                const Position c{cx, cy, p.z};
                const float d = geometry::distance(p, c);
                const int left = static_cast<int>(std::lround(geometry::bearing(p, heading, c) / (geometry::kPi / 4)));
                z.arrow = ((8 - left) % 8 + 8) % 8;
                // Rough drive time: roads ~1.35 x the straight line, ~30 mph across town.
                const int minutes = std::max(1, static_cast<int>(std::lround(d * 1.35f / 13.4f / 60)));
                z.distance = hud::distanceText(d, settings.miles) + " \xC2\xB7 " + std::to_string(minutes) + " min";
            }
            app.zones.push_back(z);
        }
        app.zoneRow = view.zoneRow;
        if (view.tab == 0 && !app.alertTitle.empty()) {  // Home: the notice's figure, the most a place can surge
            float most = app.alertUpTo;  // at the port, say; else near you
            if (most <= 0)
                for (const ui::AppCard::Zone& z : app.zones) most = std::max(most, std::strtof(z.multiplier.c_str(), nullptr));
            char t[32] = "Expect busy streets.";
            if (most > 1) std::snprintf(t, sizeof t, "Surge up to %.1f\xC3\x97", most);
            app.alertLine += std::string(" ") + t;
        }
        if (view.zoneSetAt && view.zoneSetRow >= 0) app.zoneSetMs = now() - view.zoneSetAt, app.zoneSetRow = view.zoneSetRow;
        app.zoneReady = current == Stage::Standby;
        app.zoneButton = app.zoneReady ? "Set waypoint" : "Finish your ryde first";
    }
    if (view.page == 7) settingsPage(app);
    if (view.page >= 8 || view.page == 5) {
        pages::Look look{game::clockDate(), settings.clock12h, settings.miles, settings.ratingSuspension, ""};
        if (records::suspended(me, gameNow())) look.suspendedUntil = suspensionEnd();
        const int n = static_cast<int>(me.recent.size()), row = rydeRow(me);
        if (view.page == 5) {
            app.earnings = pages::earnings(me, view.allTime, look);
            app.earnings.ms = now() - view.pageSince;
        } else if (view.page == 10) {
            if (n > 0) app.rydes.push_back(pages::ryde(me, row, look));
            else view.page = app.page = view.receiptFrom;  // gone (another character): back to the list
            app.receiptBack = view.receiptFrom == 8 ? "Ratings" : "Ryde history";
        } else {
            for (int i = 0; i < n; i++) app.rydes.push_back(pages::ryde(me, i, look));
            app.rydeRow = row;
            app.rydesLine = pages::historyLine(me);
            pages::ratings(app, me, look);
        }
    }
    app.onboardMs = now() - view.pageSince;
    app.agreementTop = view.agreementTop;
    {
        const std::string full = records::fullName(records::characterKey());
        app.firstName = full.substr(0, full.find(' '));
    }
    if (view.focus == 2 && me.promos.active.empty()) view.focus = 1;
    app.focus = view.page == 0 && view.tab == 0
                    ? (view.focus == 0 && view.buttonOn ? 1 : view.focus >= 1 && view.rowOn ? view.focus + 1 : 0)
                    : 0;
    {
        char rating[16];
        std::snprintf(rating, sizeof rating, "%.2f", records::rating(me));
        char fiveStar[16];
        std::snprintf(fiveStar, sizeof fiveStar, "%lld", me.stars[4]);
        app.stats = {{"Rating", rating},
                     {"Rated rydes", std::to_string(me.rated())},
                     {"Five-star rydes", fiveStar},
                     {"Rydes", std::to_string(me.rydes)},
                     {"Cancelled", std::to_string(me.cancelled)},
                     {"Time driven", hud::duration(static_cast<std::uint64_t>(minutes) * 60000)},
                     {"Longest ryde", hud::duration(static_cast<std::uint64_t>(me.longestMinutes) * 60000)},
                     {"Distance", hud::distanceText(static_cast<float>(metres), settings.miles)},
                     {"Earnings", hud::money(me.earnings() + me.promos.earnedDollars)},
                     {"Fares", hud::money(me.faresCash + me.faresBuckMe)},
                     {"Premium service", hud::money(me.premium)},
                     {"Surge", hud::money(me.surge)},
                     {"Tips", hud::money(me.tipsCash + me.tipsBuckMe)},
                     {"Promotion bonuses", hud::money(me.promos.earnedDollars)},
                     {"Best tip", hud::money(me.bestTip)}};
    }
    view.statsRows = static_cast<int>(app.stats.size());
    view.statsRow = std::min(view.statsRow, std::max(0, view.statsRows - 1));
    app.statsRow = view.statsRow;
    if (game::phoneScreenBegin()) {  // recorded again each frame: a layer whose calls didn't change isn't repainted
        ui::phoneScreen(app);
        game::phoneScreenEnd();
    }
}

// The driver panel or the shift summary; returns its height (design px), 0 when nothing is shown.
// The info panel while logged on; returns its height (0: not shown).
float drawInfo() {
    if (!on) return 0;
    hud::View view;
    game::VehicleStatus v;
    const bool driving = game::vehicleStatus(v);
    view.title = "RydeMe Escort";
    view.clock = dayText() + " " + timeText();
    view.miles = settings.miles;
    view.showDirection = settings.showDirection;
    view.targetMarker = settings.targetMarker;
    view.passengerMarkers = settings.passengerMarkers;
    view.targetScale = settings.markerScale;
    view.passengerScale = settings.passengerMarkerScale;
    if (current == Stage::Approaching || current == Stage::Boarding)
        for (const auto& p : job.passengers) {
            if (p.state != Passenger::State::Present) continue;
            const game::PedStatus s = game::pedStatus(p.ped);
            if (!s.seated) view.walkers.push_back(s.position);
        }
    view.status = dispatchText;
    view.stopHere = current == Stage::StoppingAtPickup || current == Stage::StoppingAtDestination;
    view.searching = current == Stage::Standby && driving && !carHeld;
    view.warning = !driving;
    if (!driving) view.status = "Return to your vehicle";

    const bool pickingUp = current == Stage::DrivingToPickup || current == Stage::StoppingAtPickup;
    const bool riding = current == Stage::Driving || current == Stage::StoppingAtDestination;
    const bool meeting = current == Stage::Approaching || current == Stage::Boarding;
    if (pickingUp || riding || meeting || current == Stage::Leaving) {
        view.pickup = job.pickup.name;
        view.pickupArea = pickupEnd.shown();
        view.destinationArea = dropEnd.shown();
        view.destination = job.destination.name;
        view.pickupActive = pickingUp || meeting;
        view.destinationActive = riding || current == Stage::Leaving;
        view.pickedUp = riding || current == Stage::Leaving;
        view.fare = job.quote.price;
        view.surge = job.quote.surge;
        view.premium = job.quote.premium;
        for (const auto& f : job.quote.fees) view.fees.push_back({f.label, f.amount});
        const float trip = geometry::distance(job.pickup.stop.position, job.destination.stop.position);
        view.tripMetres = job.roadMetres > 0 ? job.roadMetres : trip;  // the trip by road when known
        float progress = 0;
        Position player;
        if (current == Stage::Driving && game::playerPosition(player)) progress = wayDone(player);
        if (current == Stage::StoppingAtDestination || current == Stage::Leaving) progress = 1;
        view.progress = std::max(0.0f, std::min(1.0f, progress));
        if (settings.showComfort && riding && ridescore::score().riding) {  // the last 30 s of the ryde score
            const std::vector<float>& h = scoreHistory;
            view.score.assign(h.size() > kScoreShown ? h.end() - kScoreShown : h.begin(), h.end());
            const ridescore::Score& s = ridescore::score();
            if (s.lastAt && now() - s.lastAt < ui::kScoreNoteMs) view.scoreNote = s.last, view.scoreNoteMs = now() - s.lastAt;
        }
        if (pickingUp) view.target = job.pickup.stop.position;
        if (riding) view.target = job.destination.stop.position;
    }
    return hud::draw(view);
}

// The panels at the top left, each under the one above: info, a request, then the last ride's rating (for 10 s) and any
// promotion just earned. (The shift summary is on the phone.)
void drawPanel() {
    constexpr float kStackGap = 14;
    float bottom = drawInfo();
    const auto below = [&]() { return bottom > 0 ? bottom + kStackGap : 0; };
    {  // the request panel: opening, up with its countdown, or closing (450 ms; "Accepted" or "Declined" shows for 350 ms first)
        constexpr std::uint64_t kOpen = 400, kCollapse = 450, kHold = 350;
        const std::uint64_t hold = requestEnd != RequestEnd::Folded ? kHold : 0, kClose = hold + kCollapse;
        const bool up = on && job.offeredAt;
        if (up) {
            ui::RequestPanel& r = lastRequest;
            r = ui::RequestPanel{};
            r.pickup = job.pickup.name;
            r.pickupArea = pickupEnd.shown();
            r.dropoff = job.destination.name;
            r.dropoffArea = dropEnd.shown();
            Position p{};
            if (game::playerPosition(p))
                r.away = hud::distanceText(geometry::distance(p, job.pickup.stop.position), settings.miles) + " away";
            r.trip = hud::distanceText(job.roadMetres > 0 ? job.roadMetres
                                                          : geometry::distance(job.pickup.stop.position, job.destination.stop.position),
                                       settings.miles) + " trip";
            r.charges.push_back({"Fare", hud::money(job.quote.price)});
            long long total = job.quote.price;
            if (job.quote.premium > 0) r.charges.push_back({"Premium service charge", hud::money(job.quote.premium)}), total += job.quote.premium;
            for (const auto& f : job.quote.fees) r.charges.push_back({f.label, hud::money(f.amount)}), total += f.amount;
            if (job.quote.surge > 0) r.charges.push_back({"Surge", hud::money(job.quote.surge), true}), total += job.quote.surge;
            r.total = hud::money(total);
            r.key = settings.missionKey;
            r.declineKey = settings.declineKey;
            r.riders = static_cast<int>(job.passengers.size());
            const std::uint64_t left = kOfferMs - std::min(kOfferMs, now() - job.offeredAt);
            r.left = static_cast<float>(left) / static_cast<float>(kOfferMs);
            r.seconds = static_cast<int>((left + 999) / 1000);
            r.tick = static_cast<float>((1000 - left % 1000) % 1000) / 1000;
            r.open = std::min(1.0f, static_cast<float>(now() - requestShownAt) / kOpen);
        } else if (requestClosedAt && now() - requestClosedAt < kClose) {
            const std::uint64_t since = now() - requestClosedAt;
            lastRequest.open = since < hold ? 1.0f : 1 - static_cast<float>(since - hold) / kCollapse;
            lastRequest.closedMs = since;
            lastRequest.accepted = requestEnd == RequestEnd::Accepted;
            lastRequest.declined = requestEnd == RequestEnd::Declined;
        }
        if (up || (requestClosedAt && now() - requestClosedAt < kClose)) {
            const float top = below();
            bottom = top + ui::requestPanel(lastRequest, top);
        }
    }
    if (now() < ratingUntil) {
        const float top = below();
        rating.ms = now() - ratingAt;
        bottom = top + ui::ratingPanel(rating, top);
    }
    for (auto b = bonuses.begin(); b != bonuses.end();) {  // a promotion just earned: under the rating
        if (now() >= ratingUntil && now() - b->at > ui::kBonusMs) {
            b = bonuses.erase(b);
            continue;
        }
        const float top = below();
        bottom = top + ui::bonusPanel({b->title, b->dollars, now() - b->at}, top);
        ++b;
    }
}

void draw() {
    drawPanel();
    drawApp();
}

bool active() { return on; }

game::DriverApp driverApp() {
    const records::Character& me = records::current();
    return {on, me.faresBuckMe + me.tipsBuckMe, me.faresCash + me.tipsCash, static_cast<int>(me.rydes),
            static_cast<int>(std::lround(records::rating(me) * 10))};
}

Stage stage() { return current; }
bool requestUp() { return on && job.offeredAt != 0; }

// The debug window's sections for the mission: Ride, Demand here, Ryde score, Conversation, Pickup, Drop-off, Car.
void addDebugLines(std::vector<ui::DebugSection>& sections) {
    char text[64];
    ui::DebugSection ride{"Ride", {}};
    ride.rows.push_back({"Stage", on ? name(current) : "off"});
    if (on) {
        std::snprintf(text, sizeof(text), "%.1f m/s", speed < 99 ? speed : 0);
        ride.rows.push_back({"Speed", text});
        int present = 0, seated = 0;
        for (const auto& p : job.passengers)
            if (p.state == Passenger::State::Present) {
                present++;
                seated += game::pedStatus(p.ped).seated ? 1 : 0;
            }
        ride.rows.push_back({"Peds", std::to_string(present) + " (" + std::to_string(seated) + " seated)"});
    }
    if (on && current != Stage::Standby) {
        const float straight = geometry::distance(job.pickup.stop.position, job.destination.stop.position);
        ride.rows.push_back({"Straight line", std::to_string(static_cast<int>(straight)) + " m"});
        ride.rows.push_back({"Route", job.roadMetres > 0 ? std::to_string(static_cast<int>(job.roadMetres)) + " m" : "none",
                             false, job.roadMetres > 0 ? 0u : ui::kDebugAlert});
    }
    sections.push_back(ride);


    {  // the driver's standing: whose record, the rating and what it leans
        const records::Character& me = records::current();
        ui::DebugSection rs{"Rating", {}};
        const std::string who = records::fullName(records::characterKey());
        rs.rows.push_back({"Record", who.empty() ? "other (" + game::playerCharacter() + ")" : who});
        const float r = records::rating(me);
        std::snprintf(text, sizeof(text), "%.2f (%zu of %zu)", r, me.window.size(), records::kWindow);
        rs.rows.push_back({"Rating", text, false, r < records::kWarnBelow && me.window.size() >= records::kMinRated ? ui::kDebugAlert : 0u});
        std::snprintf(text, sizeof(text), "%+.2f", records::tone(r));
        rs.rows.push_back({"Tone", text, true});
        std::snprintf(text, sizeof(text), "x%.2f", records::waitFactor(r));
        rs.rows.push_back({"Wait", text, true});
        std::snprintf(text, sizeof(text), "%lld / %lld", me.rydes, me.cancelled);
        rs.rows.push_back({"Rydes / cancelled", text, true});
        if (records::suspended(me, gameNow())) rs.rows.push_back({me.terminated ? "Terminated until" : "Suspended until", suspensionEnd(), false, ui::kDebugAlert});
        sections.push_back(rs);
    }
    {  // how busy it is where you are: the total, then its parts (area x random wobble + rain, as the surge uses it)
        Position p;
        if (game::playerPosition(p)) {
            ui::DebugSection demand{"Demand here", {}};
            const surge::Profile area = areas::profileAt(p.x, p.y);
            const float base = surge::demand(game::dayOfWeek(), hour(), area, 0, 0);
            const float rain = surge::rainDemand(game::rainLevel());
            const float w = surge::wobble(area, now());
            const float total = (base + rain) * w;
            std::snprintf(text, sizeof(text), "%.2f", total);
            demand.rows.push_back({"Total", text, false, total > 1.0f ? ui::kDebugAlert : 0u});
            // Where you are, as the pickup and drop-off sections name it: "Ocean Beach, Vice Beach".
            const std::string here = regions::line(regions::areaAt(p.x, p.y));
            if (!here.empty()) demand.rows.push_back({"Area", here});
            else demand.rows.push_back({"Area", "in no region", false, ui::kDebugAlert});
            demand.rows.push_back({"Area type", surge::profileName(area), true});
            std::snprintf(text, sizeof(text), "%.2f", base);
            demand.rows.push_back({"Base demand", text, true});
            std::snprintf(text, sizeof(text), "%+.2f", rain);
            demand.rows.push_back({"Rain", text, true});
            std::snprintf(text, sizeof(text), "x%.2f", w);  // the wobble multiplies: total = (base + rain) x random
            demand.rows.push_back({"Random", text, true});
            sections.push_back(demand);
        }
    }

    const bool scoring = on && current != Stage::Standby;
    if (scoring || anyPaid) {  // the ryde score so far, or the last paid ryde's: what each part has cost
        const ridescore::Score& s = ridescore::score();
        const tips::Ride r = scoring ? judged() : tips::Ride{};
        const ridescore::Parts& p = scoring ? r.parts : lastParts;
        const float total = p.total();
        ui::DebugSection rs{scoring ? "Ryde score" : "Ryde score (last)", {}};
        std::snprintf(text, sizeof(text), "%.0f  %d stars", total, ridescore::stars(total));
        rs.rows.push_back({"Score", text, false, gforce::colour((100 - total) / 25)});
        const auto off = [&](const char* label, float points, const std::string& extra = "") {
            std::snprintf(text, sizeof(text), "%s-%.0f", scoring ? extra.c_str() : "", points);
            rs.rows.push_back({label, text, true});
        };
        off("Rough driving", p.driving, std::to_string(s.incidents[0] + s.incidents[1] + s.incidents[2]) + " incidents  ");
        off("Crashes", p.crashes);
        off("Late", p.late, clock(countedMs()) + " of " + clock(job.quote.etaMs) + "  ");
        if (scoring) rs.rows.push_back({"Held up", clock(job.pickedUpAt ? job.heldUpMs : job.pickupHeldUpMs) + (heldUp == heldup::Why::No ? "" : std::string("  ") + heldup::name(heldUp) + ", timer slowed"), true});
        char car[48] = "(not yet) ";
        if (job.carRead)
            std::snprintf(car, sizeof(car), "B%.0f E%.0f D%.0f  ", job.car.body * 100, job.car.engine * 100, job.car.dirt * 100);
        off("Car", p.car, car);
        off("Pickup wait", p.wait, clock(pickupMs()) + "  ");
        off("Drop-off", p.dropOff, job.stopMetres >= 0 ? "" : "(not yet) ");
        if (scoring) {
            rs.rows.push_back({"Last loss", s.last, true});
            rs.rows.push_back({"Review", tips::note(r), true});
            const tips::Temperament& t = job.temperament;
            std::snprintf(text, sizeof(text), "x%.2f%s, wealth %d", t.generosity, t.neverTips ? ", never tips" : t.bigTipper ? ", big tipper" : "",
                          job.wealth);
            rs.rows.push_back({"Temperament", text, true});
        }
        if (scoring && !scoreHistory.empty()) {
            ui::DebugChart chart;
            chart.label = "Score, last 60 s";
            chart.points = scoreHistory;
            for (float v : chart.points) chart.colours.push_back(gforce::colour((100 - v) / 25));
            std::snprintf(text, sizeof(text), "%.0f", chart.points.back());
            chart.value = text;
            chart.valueColour = chart.colours.back();
            chart.low = 0;
            chart.high = 100;
            chart.guide = 85;  // five stars from here
            chart.slots = static_cast<int>(kScoreKept);
            chart.height = 44;
            rs.charts.push_back(chart);
        }
        sections.push_back(rs);
    }

    if (on && current != Stage::Standby && !presentPeds().empty()) {  // what the Ryders' voices have to tell each other
        ui::DebugSection talk{"Conversation", {}};
        const bool several = presentPeds().size() > 1;
        const bool none = job.storyShared.rfind("Ryders share no", 0) == 0;
        talk.rows.push_back({"Together", !several ? "one Ryder: a phone call" : job.storyShared.empty() ? "asking their voices" : job.storyShared.substr(7), false,
                             none ? ui::kDebugAlert : 0u});
        talk.rows.push_back({"Plan", job.talk.note});
        if (!job.storyShared.empty()) {
            const stories::Report& r = stories::report();
            talk.rows.push_back({"Now", job.talk.state != talkplan::State::Begun || r.now.empty() ? "not begun" : r.now});
            for (std::size_t i = 0; i < r.voices.size(); i++) {
                const std::string who = "Ryder " + std::to_string(i + 1);
                talk.rows.push_back({who + " tells", r.voices[i].first, true});
                talk.rows.push_back({who + " answers", r.voices[i].second, true});
            }
        }
        if (!several) {
            const auto alone = presentPeds()[0];
            talk.rows.push_back({"Now", job.talk.state == talkplan::State::Begun && !calls::now().empty() ? calls::now() : "not begun"});
            const int phone = game::phoneState(alone);
            talk.rows.push_back({"Phone", phone < 0 ? "none" : "state " + std::to_string(phone), true});
            std::string tells;
            for (const auto& s : stories::tellable(alone)) tells += (tells.empty() ? "" : ", ") + stories::plain(s);
            talk.rows.push_back({"Ryder tells", tells.empty() ? "none" : tells, true});
        }
        sections.push_back(talk);
    }

    if (on && current != Stage::Standby) {  // each end: the place, its area and county, its street and crossing
        const auto end = [&](const char* what, const locations::Location& at, const EndInfo& e) {
            ui::DebugSection sec{what, {}};
            sec.rows.push_back({"Place", at.name});
            if (!e.line.empty()) sec.rows.push_back({"Area", e.line});
            else sec.rows.push_back({"Area", "in no region", false, ui::kDebugAlert});
            if (!e.area.county.empty()) sec.rows.push_back({"County", e.area.county, true});
            sec.rows.push_back({"Street", streets::name(e.street), true, e.street ? 0u : ui::kDebugAlert});
            sec.rows.push_back({"Crossing", streets::name(e.crossing), true});
            sections.push_back(sec);
        };
        end("Pickup", job.pickup, pickupEnd);
        end("Drop-off", job.destination, dropEnd);
    }

    game::VehicleStatus v;
    if (game::vehicleStatus(v)) {
        char model[24], state[48];
        std::snprintf(model, sizeof(model), "%016llX", static_cast<unsigned long long>(v.model));
        std::snprintf(state, sizeof(state), "%d seats / %.0f%%", v.passengerSeats, v.health * 100);
        const auto named = [](unsigned bits) {
            static const char* const kDoors[] = {"FL", "FR", "RL", "RR", "mid"};
            std::string out;
            for (int i = 0; i < 5; i++)
                if (bits & (1u << i)) out += (out.empty() ? "" : " ") + std::string(kDoors[i]);
            return out.empty() ? std::string("none") : out;
        };
        const std::string doors = named(v.doorBones) + " / " + named(v.sideDoors) + " / " + std::to_string(v.doorCount);
        const std::string company = std::string(v.driver ? "driver" : "not driver") + (v.companion ? ", companion" : "") +
                                    (v.seatTaken ? ", seat taken" : "");
        sections.push_back({"Car", {{"Model", model}, {"Seats / health", state}, {"Side doors", doors},
                                    {"Aboard", company}}});
    }
}

}  // namespace mission
