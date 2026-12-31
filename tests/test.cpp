// Offline test of the mod logic against a stand-in game. Runs on any OS:
//   g++ -std=c++17 -Isrc/core -Ithird_party src/core/*.cpp tests/test.cpp -o test && ./test
#include "nlohmann/json.hpp"
#include "mail.h"
#include "promos.h"
#include "random.h"
#include "records.h"
#include "ui.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <set>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <vector>

#include "bags.h"
#include "hang.h"
#include "trunk.h"
#include "waits.h"
#include "categories.h"
#include "dispatch.h"
#include "areas.h"
#include "reviews_data.h"
#include "tips.h"
#include "remarks.h"
#include "walla.h"
#include "ridescore.h"
#include "pace.h"
#include "premium.h"
#include "gforce.h"
#include "regions.h"
#include "streets.h"
#include "fare.h"
#include "game.h"
#include "geometry.h"
#include "gates.h"
#include "departures.h"
#include "doorlines.h"
#include "editor.h"
#include "hazards.h"
#include "held_up.h"
#include "key_guard.h"
#include "phone_focus.h"
#include "hud.h"
#include "locations.h"
#include "mission.h"
#include "mod.h"
#include "config.h"
#include "ryde_range.h"
#include "seating.h"
#include "stories.h"
#include "calls.h"
#include "talk_plan.h"
#include "surge.h"

static std::deque<game::Input> keys;
static std::vector<std::string> drawn, notes;
static std::map<std::string, float> drawnAt;  // the lowest y each text was drawn at this frame
struct Box { float x, y, h; };
static std::vector<Box> boxes;          // this frame's boxes, in drawing order
static std::vector<std::size_t> titles;  // boxes.size() when each "RydeMe Escort" title was drawn
static int soundVolume = 100, requestSounds, logOnSounds, logOffSounds, pickupSounds, completeSounds;
static std::uint64_t logOnAt, requestAt;
static std::string file, ini, stats;
static bool exists, iniExists, canWrite = true, captured, driving = true;
static std::uint64_t now = 1000;
static game::Position here{100, -456.7f, 21};
static bool dump;

struct FakePed {
    game::Position at;
    bool released = false, seated = false, dead = false, friendly = false, fleeing = false, held = false;
    int seat = -1;
    game::Position born{};
    int walks = 0;  // orders to walk to the player: the first gets them only 8 m from the car
};
static std::map<std::uint64_t, FakePed> peds;
static std::uint64_t nextPed = 1;
static bool spawnFails, enterWorks = true, frozen;
static bool waypoint, route;
static long long paidBuck, paidCash;
static std::vector<std::pair<game::Account, long long>> payments;
static game::DriverApp published;
static game::Position waypointAt, routeAt;
static int immunityOn, immunityOff, waypointSets, routeSets, markerMoves, blips, pedBlips, markerCount, seatsSought, groupsMade, followers;
static std::uint64_t markerId;
static float health = 1;
static int seats = 3, wanted = 0;
static unsigned doors = 15, doorBones = 0;
static bool atWheel = true, companion = false, seatTaken = false;

static int released() { int n = 0; for (auto& p : peds) n += p.second.released; return n; }
static int alive() { return static_cast<int>(peds.size()) - released(); }

namespace game {
bool vehiclePose(Position& p, float& h) { p = here; h = 1.5708f; return driving; }
bool playerPosition(Position& p) { p = here; return true; }
bool playerHeading(float& h) { h = 3.0f; return true; }
bool playerDead() { return false; }
int wantedLevel() { return wanted; }
bool vehicleStatus(VehicleStatus& v) { v = {0x1234, seats, health, doors, doorBones, 0, atWheel, companion, seatTaken}; return driving; }
bool deadBodyAboard() { return false; }
void setImmunity(bool on) {
    static bool now_;
    if (on != now_) (on ? immunityOn : immunityOff)++;
    now_ = on;
}
void closePassengerDoors() {}
// World doors: what the mod asked for, in order. A door swings shut only when it isn't locked and isn't jammed.
struct FakeDoor {
    Position at;
    bool locked = true, gameLocks = true, jammed = false;
    float open = 0;
    std::string asked;  // u unlock, o open, s shut, b lock given back, l lock
    bool unlisted = false;  // doorsNear can't find it
};
std::map<std::uint64_t, FakeDoor> worldDoors;
std::vector<Thing> worldThings;
int passedThrough;
void passThrough(const PedHandle&, const Thing&) { passedThrough++; }
std::vector<Door> doorsNear(const std::vector<Position>& around, float range, std::vector<Thing>& things) {
    things = worldThings;
    std::vector<Door> found;
    for (const auto& d : worldDoors)
        for (const Position& p : around)
            if (!d.second.unlisted && geometry::distance(p, d.second.at) < range) {
                found.push_back({d.first, d.second.at, {d.second.locked, d.second.open}});
                break;
            }
    return found;
}
Felt feelAround(const PedHandle&, const Position& at, int rays, std::vector<Door>& doors, std::vector<Thing>&) {
    Felt f;
    for (const auto& d : worldDoors)
        if (d.second.unlisted && geometry::distance(at, d.second.at) < kFeel &&
            std::none_of(doors.begin(), doors.end(), [&](const Door& o) { return o.id == d.first; }))  // each once
            doors.push_back({d.first, d.second.at, {d.second.locked, d.second.open}}), f.objects = 1;
    f.walls = rays - f.objects;
    return f;
}
bool doorState(std::uint64_t id, DoorState& out) {
    const auto d = worldDoors.find(id);
    if (d == worldDoors.end()) return false;
    out = {d->second.locked, d->second.open};
    return true;
}
void unlockDoor(std::uint64_t id) { worldDoors[id].locked = false, worldDoors[id].asked += 'u'; }
void openDoor(std::uint64_t id) {
    worldDoors[id].asked += 'o';
    if (!worldDoors[id].locked) worldDoors[id].open = 1;
}
void shutDoor(std::uint64_t id) {
    FakeDoor& d = worldDoors[id];
    d.asked += 's';
    if (!d.locked && !d.jammed) d.open = 0;
}
void giveBackLock(std::uint64_t id) { worldDoors[id].locked = worldDoors[id].gameLocks, worldDoors[id].asked += 'b'; }
void lockDoor(std::uint64_t id) { worldDoors[id].locked = true, worldDoors[id].asked += 'l'; }
// What the debug drawings find: by the object's handle.
struct FakeDoorObject {
    DoorObject door;
    DoorLook look;
    std::uint64_t id = 0;  // told by doorId
};
std::vector<FakeDoorObject> doorObjects;
int doorLooks, doorsAsked;
std::uint64_t doorId(const DoorObject& door) {
    doorsAsked++;
    for (const auto& d : doorObjects)
        if (d.door.a == door.a) return d.id;
    return 0;
}
std::vector<DoorObject> doorObjectsNear(const Position& around, float range) {
    std::vector<DoorObject> found;
    for (const auto& d : doorObjects)
        if (geometry::distance(around, d.door.at) < range) found.push_back(d.door);
    return found;
}
bool doorLook(const DoorObject& door, DoorLook& out) {
    doorLooks++;
    for (const auto& d : doorObjects)
        if (d.door.a == door.a) return out = d.look, out.hasState = out.hasState && door.id, true;
    return false;
}
// The car's hazards as seen in game: switching holds them on, the mod's off lets go, the game's menu leaves them held.
HazardState lights;
int hazardsOn, hazardsOff;
bool hazardCarGone;
bool hazardState(HazardState& out) { out = lights; return !hazardCarGone; }
bool switchHazards(bool on) {
    if (hazardCarGone) return false;
    (on ? hazardsOn : hazardsOff)++;
    lights = {on, on, false};
    return true;
}
void forgetHazards() {}
void publishDriverApp(const DriverApp& a) { published = a; }
void screenSize(int& w, int& h) { w = 1920; h = 1080; }
extern bool phoneRecording;
static std::vector<std::string> onPhone;  // text drawn on the phone's screen this frame
void drawBox(float x, float y, float w, float h, uint32_t c) {
    if (phoneRecording) return;  // the phone's canvas
    boxes.push_back({x, y, h});
    if (dump) std::printf("R %f %f %f %f %u\n", x, y, w, h, c); }
float textWidth(const std::string& t, float size) { return static_cast<float>(t.size()) * size * 0.3f; }
static int icons;
static int blurs = 0;
void drawBlur(float, float, float, float, float) { blurs++; }
bool drawRounded(float x, float y, float w, float h, std::uint32_t from, std::uint32_t, bool, float, float) {
    drawBox(x, y, w, h, from);
    return true;
}
bool drawIcon(Icon icon, float, float y, float, float, float) {
    if (phoneRecording) {
        if (icon == Icon::NamePill) onPhone.push_back("RydeMe Escort");
        return true;
    }
    icons++;
    // The route's badges on the driver panel, by name.
    if (icon == Icon::BadgePickup) drawn.push_back("<pickup badge>");
    if (icon == Icon::BadgePickedUp) drawn.push_back("<picked up badge>");
    if (icon == Icon::BadgeDropoffNext) drawn.push_back("<next drop-off badge>");
    if (icon == Icon::BadgeDropoff) drawn.push_back("<drop-off badge>");
    if (icon == Icon::PhoneLogo) {  // the panel's title is the logo now: counted as the title text was
        drawn.push_back("RydeMe Escort");
        drawnAt["RydeMe Escort"] = std::max(drawnAt["RydeMe Escort"], y);
        if (titles.empty() || titles.back() != boxes.size()) titles.push_back(boxes.size());
    }
    return true;
}
static bool appFocused;
static int focusAsked;  // phoneAppFocused calls: the hook reads the tile's select only while it last said yes
bool phoneAppFocused() { focusAsked++; return appFocused; }
static int testRydeMe = 1;  // the game's RydeMe app on the phone: 1, 0, or -1 not known yet
int gameRydeMeOnPhone() { return testRydeMe; }
static bool tileShown;
void showPhoneTile(bool shown) { tileShown = shown; }
static bool tileDot;  // the red dot on it
void phoneTileDot(bool on) { tileDot = on; }
static bool appCaptured;  // the open app has the phone's navigation (phoneAppCapture)
void phoneAppCapture(bool on) { appCaptured = on; }

static std::string testCharacter = "Jason";
std::string playerCharacter() { return testCharacter; }
float testRain = 0;
bool testInCarMotion = false;
Motion testMotion{{0, 0, 0}, {0, 1, 0}};
Light testLight = Light::Unknown;
std::vector<NearCar> testCars;
Light lightAhead() { return testLight; }
const std::vector<NearCar>& carsNear(float) { return testCars; }
void forgetTraffic() {}
bool vehicleMotion(Motion& out) {
    if (!testInCarMotion) return false;
    out = testMotion;
    return true;
}
int streetCalls = 0;
std::uint32_t testStreet = 0;  // set: the street everywhere
bool streetAt(const Position& at, std::uint32_t& street, std::uint32_t& crossing) {
    streetCalls++;
    street = testStreet ? testStreet : at.x > 1000 ? 0x0070DF99u : 0;  // far ones: none yet
    crossing = at.x > 1000 ? 0x12345678u : 0;
    return true;
}
float rainLevel() { return testRain; }
static Sky testSky = Sky::Open;
static int looksUp = 0;
Sky skyAbove(const PedHandle&) { return looksUp++, testSky; }
std::string testWeather = "Clouds > Rain 42%";
WeatherText weather() { return {testWeather, "0.35", "4.2 m/s"}; }
static bool phoneHas(const std::string& t) { return std::find(onPhone.begin(), onPhone.end(), t) != onPhone.end(); }
// The world seen from above, 200 m across, when a test asks for it; a point's height moves it up a little.
struct WorldLine { float x1, y1, x2, y2; std::uint32_t colour; };
static std::vector<WorldLine> worldLines;
static std::vector<std::pair<std::string, std::uint32_t>> worldTexts;
static bool worldSeen = false;
static float worldRight = 1;  // the screen's right edge
bool toScreen(const Position& at, float& x, float& y) {
    x = 0.5f + (at.x - here.x) / 200, y = 0.5f - (at.y - here.y) / 200 - at.z / 1000;
    return worldSeen && x >= 0 && x <= worldRight && y >= 0 && y <= 1;
}
void drawLine(float x1, float y1, float x2, float y2, float, std::uint32_t c) { worldLines.push_back({x1, y1, x2, y2, c}); }
void drawText(const char* t, float x, float y, float size, uint32_t c, bool right) {
    if (worldSeen) worldTexts.push_back({t, c});
    if (phoneRecording) {  // the phone's own canvas: not where the panels are
        onPhone.push_back(t);
        return;
    }
    drawn.push_back(t);
    drawnAt[t] = std::max(drawnAt[t], y);
    if (std::string(t) == "RydeMe Escort" && (titles.empty() || titles.back() != boxes.size()))  // bold draws twice
        titles.push_back(boxes.size());
    if (dump) std::printf("T %f %f %f %u %d %s\n", x, y, size, c, right ? 1 : 0, t);
}
int addPedBlip(const PedHandle&) { pedBlips++; return 100000 + ++blips; }
void removeBlip(int b) { if (b > 100000) pedBlips--; }
bool createMarker(const Position&, float, float, MarkerHandle& out) { out = {++markerId, 0}; markerCount++; return true; }
bool moveMarker(MarkerHandle&, const Position&, float, float) { markerMoves++; return true; }
void clearOldMarkers() {}
void tune(const Tuning&) {}
bool setWaypoint(const Position& at) { waypoint = true; waypointAt = at; waypointSets++; return true; }
void setRoute(const Position& at) { route = true; routeAt = at; routeSets++; }
void clearRoute() { route = false; }
void removeMarker(const MarkerHandle&) { markerCount--; }
bool paused() { return frozen; }
void holdPed(const PedHandle& h, bool hold) { peds.at(h.a).held = hold; }
void useSeat(const PedHandle&, const Position&, float, int) { seatsSought++; }
bool usingSeat(const PedHandle&) { return false; }
GroupHandle groupPeds(const PedHandle*, int n) { assert(n > 1); groupsMade++; return {1, 0}; }
void ungroup(GroupHandle) {}
void releaseFollower(const PedHandle& h, const PedHandle&) { peds.at(h.a).released = true; followers++; }
bool payPlayer(Account a, long long d) {
    (a == Account::Cash ? paidCash : paidBuck) += d;
    payments.push_back({a, d});
    return true;
}
void paymentsTick() {}
long long balance(Account) { return -1; }  // payments.cpp has a test of its own
bool deposit(Account, long long) { return false; }
static std::string takenKey;  // refused, as one that is already another action's
bool bindKey(Input::Kind, const std::string& name) { return name != "nonsense" && name != takenKey; }
static int testDay = 3, testHour = 15;
static int testMinute = 31;
void clockTime(int& h, int& m) { h = testHour; m = testMinute; }
int dayOfWeek() { return testDay; }
ClockDate clockDate() { return {2026, 11, 17, testDay, testHour, testMinute, 0}; }
std::uint64_t milliseconds() { return now; }
bool spawnPed(const Position& at, float, int, PedHandle& out) {
    if (spawnFails) return false;
    out = {nextPed, 0, 0};
    peds[nextPed] = {at};
    peds[nextPed++].born = at;
    return true;
}
PedHandle playerPed() { return {777, 0}; }
PedStatus pedStatus(const PedHandle& h) {
    if (h.a == 777) return {true, false, false, true, true, {}};
    const FakePed& p = peds.at(h.a);
    return {true, p.dead, p.fleeing, p.seated, true, p.at};
}
// Hellos, goodbyes and reactions (remarks.h): remarkVoice says which of them a ped has; one takes 1.5 s.
struct FakeRemark { std::uint64_t ped = 0; std::uint32_t line = 0; std::uint64_t at = 0; bool insisted = false; };
std::vector<FakeRemark> remarksSaid;
const std::vector<std::string> kRemarks = {
    "greet_friendly", "greet_friendly_male", "greet_friendly_female", "goodbye_response", "thanks_friendly", "generic_disappointed",
    "insult_mutter", "go_to_hell", "generic_outrage_callout", "generic_outrage_insult", "bump", "bump_agitated", "generic_shocked",
    "generic_shocked_high", "incoming_reaction", "generic_frightened", "generic_frightened_high",
    "generic_outrage_driving", "generic_curse_to_self", "fuck_you_back"};
std::function<std::vector<std::string>(std::uint64_t)> remarkVoice = [](std::uint64_t) { return kRemarks; };
bool remarksShy = false;  // a remark has to be insisted on
std::vector<std::uint64_t> hushes;
// What the driver says: driverMute has the lines not in their voice.
struct DriverLine { std::uint64_t to = 0; std::uint32_t line = 0; std::uint64_t at = 0; };
std::vector<DriverLine> driverSaid;
std::set<std::uint32_t> driverMute;
bool driverChecks = false;  // the check of a voice knows the driver's
int driverOver = 0;  // spoke while the one spoken to did
bool driverSpeaking(std::uint32_t line = 0) {
    return !driverSaid.empty() && (!line || driverSaid.back().line == line) && milliseconds() - driverSaid.back().at < 1500;
}
bool fits(const remarks::Names& names, std::uint32_t line) {
    return std::any_of(names.begin(), names.end(), [&](const char* n) { return remarks::lineOf(n) == line; });
}
bool isRemark(std::uint32_t line) {
    return std::any_of(kRemarks.begin(), kRemarks.end(), [&](const std::string& n) { return stories::lineId(n.c_str()) == line; });
}
std::string remarkName(std::uint32_t line) {
    for (const auto& n : kRemarks) if (stories::lineId(n.c_str()) == line) return n;
    return "?";
}
bool sayLine(const PedHandle& h, std::uint32_t line, bool insist) {
    if (!isRemark(line)) return true;  // (a phone call's last try)
    if (remarksShy && !insist) return false;
    const auto voice = remarkVoice(h.a);
    assert(std::any_of(voice.begin(), voice.end(), [&](const std::string& n) { return stories::lineId(n.c_str()) == line; }));
    remarksSaid.push_back({h.a, line, milliseconds(), insist});
    return true;
}
bool remarking(const PedHandle& h, std::uint32_t line = 0) {
    return std::any_of(remarksSaid.begin(), remarksSaid.end(),
                       [&](const FakeRemark& r) { return r.ped == h.a && (!line || r.line == line) && milliseconds() - r.at < 1500; });
}
// Stories: storyVoice says which lines a ped has; a line takes 3 s.
struct FakeLine { std::uint64_t ped = 0, to = 0, at = 0; std::uint32_t line = 0; bool insisted = false; int take = -1; };
std::vector<FakeLine> storyLines;
constexpr std::uint32_t kChatter = 0xC4F11994u;
int chatterTakes = 0;  // recordings of the calls' chatter in every voice; 0: not in the voice
int storyAsks = 0;
bool storyOnRide = true, storyShy = false;  // shy: a line has to be insisted on
std::vector<std::string> storyParts(const std::string& topic, const char* side, int count) {
    std::vector<std::string> out;
    for (int i = 1; i <= count; i++) out.push_back(topic + "_" + side + "_part" + std::to_string(i));
    return out;
}
std::vector<std::string> both(std::vector<std::string> a, const std::vector<std::string>& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
std::function<std::vector<std::string>(std::uint64_t)> storyVoice = [](std::uint64_t) {
    return both({"generic_greet"}, both(storyParts("group_vc_party_scene", "initiate", 4), storyParts("group_vc_party_scene", "respond", 4)));
};
std::map<std::uint64_t, std::uint64_t> voiceAsked;  // a voice answers 500 ms after it is first asked
std::map<std::uint64_t, std::uint64_t> phones;  // who has one out, since when
std::map<std::uint64_t, int> phoneStates;
bool ringing = false;  // a Ryder's phone
bool phonesWork = true, phonesLookable = true, phonesRaise = true;
int phonesOut = 0, phonesRefused = 0;  // refused: that many orders to come
int phoneLoadMs = 300, phonesLoaded = 0;
std::uint64_t phoneAsked = 0;
bool loadPhone(const PedHandle&) {
    if (!phoneAsked) phoneAsked = milliseconds(), phonesLoaded++;
    return milliseconds() - phoneAsked >= static_cast<std::uint64_t>(phoneLoadMs);
}
void unloadPhone() { if (phoneAsked) phoneAsked = 0, phonesLoaded--; }
std::string phoneFacts(const PedHandle&) { return "facts"; }
void phoneOut(const PedHandle& h, int state) {
    assert((state == 4 || state == 7) && peds.at(h.a).seated);
    if (phonesRefused > 0) { phonesRefused--, phonesOut++; return; }
    if (phonesWork && (state == 7 || phonesLookable)) phones[h.a] = milliseconds(), phoneStates[h.a] = state;
    phonesOut++;
}
void phoneTo(const PedHandle& h, int state) {
    assert(state == 7 && phones.count(h.a) && phoneStates[h.a] == 4);
    if (phonesRaise) phoneStates[h.a] = state;
}
void phoneAway(const PedHandle& h) { phones.erase(h.a); }
int phoneState(const PedHandle& h) { return phones.count(h.a) ? phoneStates[h.a] : -1; }
void hush(const PedHandle& h) {
    hushes.push_back(h.a);
    for (auto& l : storyLines) if (l.ped == h.a && milliseconds() - l.at < 3000) l.at = milliseconds() - 3000;
    for (auto& r : remarksSaid) if (r.ped == h.a && milliseconds() - r.at < 1500) r.at = milliseconds() - 1500;
}
bool speaking(const PedHandle& h) {
    if (h.a == 777) return driverSpeaking();
    return remarking(h) || std::any_of(storyLines.begin(), storyLines.end(), [&](const FakeLine& l) { return l.ped == h.a && milliseconds() - l.at < 3000; });
}
bool saying(const PedHandle& h, std::uint32_t line) {
    if (h.a == 777) return driverSpeaking(line);
    return remarking(h, line) || std::any_of(storyLines.begin(), storyLines.end(), [&](const FakeLine& l) { return l.ped == h.a && l.line == line && milliseconds() - l.at < 3000; });
}
bool hasLine(const PedHandle& h, std::uint32_t line) {
    if (h.a == 777) return driverChecks && !driverMute.count(line);
    if (storyOnRide && milliseconds() - voiceAsked.emplace(h.a, milliseconds()).first->second < 500) return false;
    if (line == kChatter) return chatterTakes > 0;
    auto voice = storyVoice(h.a);
    if (storyOnRide || line != stories::lineId("goodbye_response")) voice = both(voice, remarkVoice(h.a));  // (a phone call ends with that one)
    return std::any_of(voice.begin(), voice.end(), [&](const std::string& n) { return stories::lineId(n.c_str()) == line; });
}
bool sayTo(const PedHandle& h, const PedHandle& to, std::uint32_t line, bool insist, int take) {
    if (h.a == 777) {
        if (driverMute.count(line)) return true;  // accepted, and nothing heard
        driverOver += speaking(to);
        if (insist && !driverSaid.empty() && driverSaid.back().to == to.a && driverSaid.back().line == line) driverSaid.pop_back();  // asked again after a jump in time
        driverSaid.push_back({to.a, line, milliseconds()});
        return true;
    }
    storyAsks++;
    // On a ride only between setting off and stopping at the drop-off, and only by people in the car.
    assert(!storyOnRide || mission::stage() == mission::Stage::Driving || mission::stage() == mission::Stage::StoppingAtDestination);
    assert(h.a != to.a && peds.at(h.a).seated && (!to.a || peds.at(to.a).seated));
    assert(!ringing && (to.a || !phonesWork || phoneStates[h.a] == 7 || !phonesRaise));
    assert(!phonesWork || (phones.count(h.a) > 0) == !to.a);  // to nobody here: on the phone
    if (storyShy && !insist) return false;
    if (!hasLine(h, line)) return false;
    if (line == kChatter && take > chatterTakes) return true;  // accepted, and nothing heard
    storyLines.push_back({h.a, to.a, milliseconds(), line, insist, take});
    return true;
}
void makePassenger(const PedHandle& h) { peds.at(h.a).friendly = true; }
// Shopping bags: how many are in the world, and who holds one. In hand 300 ms after it is handed over.
struct FakeBag { std::uint64_t ped = 0, handedAt = 0; };
std::map<std::uint64_t, FakeBag> worldBags;
int bagsMade = 0, bagsHanded = 0;
bool bagsFail = false, bagsRefused = false, bagsLoad = true, bagsStop = false, bagsKeepShut = false;
std::map<std::uint64_t, int> openingDoor;  // peds with a bag who have their car door open, and which seat's
bool seatDoorOpen(Seat s) {
    return std::any_of(openingDoor.begin(), openingDoor.end(), [&](const auto& o) { return o.second == static_cast<int>(s); });
}
void (*whileMakingBag)() = nullptr;
std::vector<std::string> bagModels;  // made, in order
void prepareBag(const BagModel&, const PedHandle&) {}
bool bagReady(const BagModel&, const PedHandle&) { return bagsLoad; }
bool makeBag(const BagModel& m, const PedHandle&, BagHandle& out) {
    if (whileMakingBag) whileMakingBag();
    if (bagsFail) return false;
    bagModels.push_back(m.name);
    worldBags[out.a = static_cast<std::uint64_t>(++bagsMade)] = {};
    return true;
}
void handOverBag(const BagModel&, const BagHandle& b, const PedHandle& p) { worldBags.at(b.a) = {p.a, now}, bagsHanded++; }
bool holdsBag(const BagHandle& b, const PedHandle& p) {
    const auto it = worldBags.find(b.a);
    return it != worldBags.end() && !bagsRefused && it->second.ped == p.a && now - it->second.handedAt >= 300;
}
void removeBag(const BagHandle& b) {
    const auto bag = worldBags.find(b.a);
    assert(bag != worldBags.end());
    if (openingDoor.erase(bag->second.ped) && enterWorks) peds.at(bag->second.ped).seated = true;  // their hand is free: they get in
    worldBags.erase(bag);
}
// The trunk: half a second to open or shut.
bool trunkUsable = true, trunkSticks = false, noTrunkWalk = false;
bool lidWanted = false;
std::uint64_t lidAt = 0;
int lidsOpened = 0, lidsShut = 0;
bool trunk(Trunk& t) {
    const float part = trunkSticks ? 0 : std::min(1.0f, static_cast<float>(now - lidAt) / 500);
    t = {trunkUsable, lidWanted ? part : lidAt ? 1 - part : 0, here, {here.x + 3 * std::sin(1.5708f), here.y - 3 * std::cos(1.5708f), here.z}, 1.5708f};
    return true;
}
void moveTrunk(bool open) {
    assert(open != lidWanted);
    lidWanted = open, lidAt = now;
    (open ? lidsOpened : lidsShut)++;
}
void faceTowards(const PedHandle& h, const Position&, int) { assert(peds.count(h.a)); }
// Scenarios: begun 400 ms after the order, over 900 ms after they are asked to end it.
struct FakeScenario { std::uint32_t id = 0; std::uint64_t from = 0, until = 0; };
std::map<std::uint64_t, FakeScenario> scenarios;
std::vector<std::uint32_t> scenariosBegun;
bool scenariosFail = false, scenariosStick = false;
int scenariosEnded = 0, tasksStopped = 0;
void startScenario(const PedHandle& h, std::uint32_t id) {
    for (const auto& b : worldBags) assert(b.second.ped != h.a);  // never one with a bag
    assert(!peds.at(h.a).held);
    scenariosBegun.push_back(id);
    if (!scenariosFail) scenarios[h.a] = {id, now + 400, 0};
}
bool inScenario(const PedHandle& h) {
    const auto s = scenarios.find(h.a);
    return s != scenarios.end() && now >= s->second.from && (!s->second.until || now < s->second.until);
}
// What a scenario puts in their hand: there while it lasts, then on the ground.
std::map<std::uint64_t, bool> heldThings;  // by the ped's number: hidden or not
int thingsHidden = 0, thingsRemoved = 0;
std::vector<HeldThing> inHands(const PedHandle& h) {
    if (!inScenario(h)) return {};
    heldThings.emplace(h.a, false);
    return {{h.a, 7}};
}
void hideThing(const HeldThing& t) { thingsHidden++, heldThings.at(t.a) = true; }
void removeThing(const HeldThing& t) {
    assert(heldThings.at(t.a) && !inScenario({t.a, 0, 0}));  // out of sight first, and the scenario is over
    heldThings.erase(t.a), thingsRemoved++;
}
void cutScenario(const PedHandle& h) {
    assert(!inScenario(h) || (heldThings.count(h.a) && heldThings[h.a]));  // else it falls in plain view
    scenariosEnded++;
    const auto s = scenarios.find(h.a);
    if (!scenariosStick && s != scenarios.end()) s->second.until = now + 50;
}
void stopTasks(const PedHandle& h) { tasksStopped++, scenarios.erase(h.a); }
void standStill(const PedHandle& h, int) { scenarios.erase(h.a); }
float lastPace = 0;
int farWalks = 0;  // 8 m from the car, and told to come on
void walkToPlayer(const PedHandle& h, float speed) {
    assert(!inScenario(h));  // never sent off with the phone still out
    FakePed& p = peds.at(h.a);
    p.at = here;
    if (++p.walks == 1) p.at.x += 8;
    farWalks += p.walks == 2;
    lastPace = speed;
}
float farthestToDoor = 0;  // the longest walk ordered to a point beside the car
void walkTo(const PedHandle& h, const Position& at, float) {
    if (noTrunkWalk && std::fabs(geometry::distance(at, here) - 3) < 0.4f) return;
    if (geometry::distance(at, here) < 2.5f) farthestToDoor = std::max(farthestToDoor, geometry::distance(peds.at(h.a).at, at));
    peds.at(h.a).at = at;
}
void movePed(const PedHandle&, const Position&) {}
float framePace = 0;
int pedIsMale(const PedHandle&) { return 1; }
CarCondition testCar;
Collision testCollision;
float testIntensity = 0.6f;  // of the bump in every test ride
bool carCollision(Collision& out) { out = testCollision; return true; }
bool phoneRecording = false, phoneShowing = false;
int phoneRecordings = 0;
bool phoneScreenBegin() {
    onPhone.clear();
    return phoneRecording = true;
}
void phoneScreenEnd() { phoneRecording = false, phoneShowing = true, phoneRecordings++; }
void phoneScreenHide() { phoneShowing = false; }
bool carCondition(CarCondition& out) { out = testCar; return true; }
static CarPrice testPrice;         // below 0: a car that isn't in the list
static bool pricesKnown = false;
bool carPrice(CarPrice& out) { out = testPrice; return pricesKnown && driving && testPrice.dollars >= 0; }
bool carPricesKnown() { return pricesKnown; }
void setPace(const PedHandle&, float speed) { framePace = speed; }
float enterPace = 0;
void enterVehicle(const PedHandle& h, Seat s, int, float speed) {
    enterPace = speed;
    bool full = false;  // with a bag in hand they get as far as the door, or (bagsStop) don't set out
    for (const auto& b : worldBags) full = full || (b.second.ped == h.a && !bagsRefused);
    if (full) peds.at(h.a).at = bagsStop ? Position{here.x + 6, here.y, here.z} : seating::doorPoint(here, 1.5708f, s);
    if (full && !bagsStop && !bagsKeepShut) openingDoor[h.a] = static_cast<int>(s);
    if (enterWorks && !full) peds.at(h.a).seated = true;
    peds.at(h.a).seat = static_cast<int>(s);
}
void placeInSeat(const PedHandle& h, Seat) { peds.at(h.a).seated = true; }
void leaveVehicle(const PedHandle& h, bool) { peds.at(h.a).seated = false, peds.at(h.a).at = here; }
static int roadPolls, roadFails;
static std::map<int, std::pair<Position, Position>> roads;
int roadDistanceStart(const Position& a, const Position& b) {
    static int n;
    roads[++n] = {a, b};
    return n;
}
RouteState roadDistance(int t, float& m, std::string& why) {
    if (++roadPolls % 3) return RouteState::Pending;  // a few frames, like the game
    const auto r = roads.at(t);
    roads.erase(t);
    if (roadFails) {
        roadFails--;
        why = "test: no route";
        return RouteState::Failed;
    }
    const float dx = r.first.x - r.second.x, dy = r.first.y - r.second.y;
    m = std::sqrt(dx * dx + dy * dy) * 1.3f;
    why = "test";
    return RouteState::Done;
}
void roadDistanceCancel(int t) { roads.erase(t); }
void releasePed(const PedHandle& h) { peds.at(h.a).released = true; }
bool nextInput(Input& out) {
    if (keys.empty()) return false;
    out = keys.front();
    keys.pop_front();
    return true;
}
void captureKeyboard() { captured = true; }
static std::string rideLog, recordsBak, unreadable, iniBak;
static std::string noWrite, garbled;  // a file that can't be written; one that ends up on the disk differently
static std::vector<std::string> bakWrites;  // what the .bak files were given
static std::string* store(const char* name) {
    const std::string n = name;
    return n == "RydeMeEscort.ini" ? &ini : n == "RydeMeEscort.json" ? &stats : n == "RydeMeEscort.ini.bak" ? &iniBak
         : n == "RydeMeEscort.json.bak" ? &recordsBak : n == "RydeMeEscort.json.unreadable" ? &unreadable : &file;
}
bool appendFile(const char*, const std::string& text, const std::string& header) {
    rideLog += (rideLog.empty() ? header : std::string()) + text;
    return true;
}
Read readFile(const char* name, std::string& out) {
    out = *store(name);
    const bool there = store(name) == &ini ? iniExists : store(name) == &file ? exists : !out.empty();
    return there ? Read::Ok : Read::Missing;
}
bool writeFile(const char* name, const std::string& content) {
    std::string* s = store(name);
    if (noWrite == name) return false;
    if (s == &iniBak || s == &recordsBak) bakWrites.push_back(content);
    if (s == &ini) iniExists = true;
    if (s == &file && !canWrite) return false;
    if (s == &file) exists = true;
    *s = garbled == name ? content.substr(0, content.size() / 2) : content;
    return true;
}
void deleteFile(const char* name) {
    assert(std::string(name) == "RydeMeEscort.ini.bak" || std::string(name) == "RydeMeEscort.json.bak");  // nothing else, ever
    store(name)->clear();
}
void notify(const std::string& t) {
    assert(t.find("New RydeMe promotion") == std::string::npos);  // new promotions come quietly
    notes.push_back(t);
}
void setSoundVolume(int v) { soundVolume = v; }
int acceptedSounds = 0;
std::vector<Sound> callSounds;
int callEnds = 0;
Sound ringsNow = Sound::Ringtone;
void playSound(Sound s) {
    if (soundVolume <= 0) return;
    if (s == Sound::RideRequest) { requestSounds++; requestAt = now; }
    if (s == Sound::LogOn) { logOnSounds++; logOnAt = now; }
    if (s == Sound::LogOff) logOffSounds++;
    if (s == Sound::Pickup) pickupSounds++;
    if (s == Sound::RideComplete) completeSounds++;
    if (s == Sound::RydeAccepted) acceptedSounds++;
    if (s == Sound::CallEnd) { callEnds++; return; }
    if (s >= Sound::CallDial) callSounds.push_back(s), ringing = s >= Sound::Ringtone || ringing;
    assert(static_cast<int>(s) < static_cast<int>(Sound::Ringtone) + kRingtones);
    if (s >= Sound::Ringtone) ringsNow = s;
}
void stopSound(Sound s) { ringing = ringing && s != ringsNow; }
void stopSounds() {}
std::vector<std::pair<int, std::uint64_t>> wallas;  // the other end's phrases, and when
int wallaStops = 0;
Position phoneAt{};
void phoneSoundsAt(const Position& at) { phoneAt = at; }
void playWalla(int phrase) { wallas.push_back({phrase, now}); }
void stopWalla() { wallaStops++; }
void log(const std::string&) {}
}  // namespace game

using I = game::Input;
// Logging on waits out the 5 s session summary of the last log off; most tests just let the time pass.
static bool waitOutSummary = true;
static void press(I::Kind kind, const char* text = "") {
    if (kind == I::MissionKey && waitOutSummary && !mission::active()) now += 7000;
    keys.push_back({kind, text});
    captured = false;
    drawn.clear();
    drawnAt.clear();
    mod::tick();
}
static void type(const char* text) {
    press(I::Text, text);
    press(I::Enter);
}
static std::size_t spawns(int i) { return locations::all()[i].pedSpawns.size(); }

static int sprintChecks = 0, gatesOpened = 0, coverChecks = 0;
// Wherever charges are listed: fare, premium, fees, surge (this order). surgeLast counts those with the surge after another add-on.
static int surgeLast = 0;
static void chargesInOrder(const std::vector<std::string>& texts) {
    int last = 0;
    for (const std::string& t : texts) {
        const auto is = [&](const char* label) { return t == label || t == std::string(label) + " " || t.rfind(std::string(label) + " $", 0) == 0; };
        const int rank = is("Fare") || is("Fares") || is("Base fares") ? 0
                         : is("Premium service charge") || is("Premium service") ? 1
                         : is("Airport fee") || is("Port fee") || is("Airport and port fees") ? 2 : is("Surge") ? 3 : -1;
        if (rank < 0) continue;
        assert(!rank || rank >= last);  // (bold text is there twice)
        surgeLast += rank == 3 && (last == 1 || last == 2);
        last = rank;
    }
}

int main() {
    assert(bags::chances.luggage == 70 && bags::chances.briefcase == 70 && bags::chances.shopping == 60);
    bags::chances.luggage = bags::chances.briefcase = bags::chances.goingHome = 0;  // on in their own part, at the end
    {  // debug: off and not in the file written; added by hand it works, and survives rewrites and the phone app's saves
        ini.clear();
        assert(!config::load().debug && !ini.empty() && ini.find("ebug") == std::string::npos);
        assert(!config::load().debug);
        const std::string added = ini + "\r\n[Debug]\r\nDebug=1\r\n";
        ini = added;
        assert(config::load().debug && ini == added);  // left alone
        assert(config::save({{"MinDistance", "805"}}) && ini.find("[Debug]\r\nDebug=1\r\n") != std::string::npos);
        ini += "CheckSeats=0\r\n";  // retired: the file is rewritten
        assert(config::load().debug && ini.find("CheckSeats") == std::string::npos &&
               ini.find("\r\n[Debug]\r\nDebug=1\r\n") != std::string::npos && ini.find("MinDistance=805\r\n") != std::string::npos);
        const std::string settled = ini;
        assert(config::load().debug && ini == settled);
        ini = "[Debug]\r\nDebug=1\r\n";  // nothing else in it
        assert(config::load().debug && config::load().debug && config::missingKeys(ini).empty());
        const std::string force = "ForceRyders=2\r\nForceLuggage=3\r\nForceConversation=1\r\nForceIncomingCall=1\r\nForceOutgoingCall=0\r\n";
        ini = "[Debug]\r\nDebug=1\r\n" + force;  // kept as the file is rewritten and saved, like Debug
        for (int i = 0; i < 2; i++) {
            const auto s = config::load();
            assert(s.debug && s.forceRyders == 2 && s.forceLuggage == 3 && s.forceConversation && s.forceIncomingCall && !s.forceOutgoingCall);
            assert(ini.find("[Debug]\r\nDebug=1\r\n" + force) != std::string::npos && config::save({{"MinDistance", "805"}}));
        }
        ini = "Debug=0\r\n" + force;  // nothing without Debug
        assert(!config::load().forceRyders && !config::load().forceLuggage && !config::load().forceConversation && ini.find("Force") == std::string::npos);
        ini = "[Debug]\r\nDebug=0\r\n";
        assert(!config::load().debug && ini.find("ebug") == std::string::npos);
        ini = "Debug=1\r\n";  // the checks below use the debug tools
    }
    {  // the locations built into the .asi, and the file that replaces them
        const auto noted = [](const char* what) {
            return std::any_of(notes.begin(), notes.end(), [&](const std::string& n) { return n.find(what) != std::string::npos; });
        };
        notes.clear();
        mod::start();  // no file
        const std::size_t many = locations::all().size();
        assert(!exists && locations::usingBuiltIn() && many == locations::builtInCount() && many > 2000 && notes.empty());
        const int version = locations::version();
        assert(locations::load() && locations::version() == version);  // nothing new: the ride index is kept
        for (const auto& l : locations::all()) {
            assert(!l.name.empty() && !l.types.empty() && !l.pedSpawns.empty() && l.wealth >= 0 && l.wealth <= 3 && !l.line);
            for (const auto& t : l.types) assert(categories::parse(t));
        }
        // A file with a mistake: the built-in ones, a notification, and the file left alone (by an edit too).
        exists = true, file = "{ broken";
        mod::start();
        assert(locations::usingBuiltIn() && locations::all().size() == many && file == "{ broken");
        assert(noted("can't be used: line 1, column") && noted("built-in locations instead"));
        assert(!locations::add(locations::all()[0]) && file == "{ broken" && locations::all().size() == many);
        // A good one replaces them all; a mistake made in it later brings the built-in ones back at the next load only.
        file = R"({"locations": [{"name": "Mine", "types": ["bar"], "stop": {"x": 1, "y": 2, "z": 3, "heading": 0}}]})";
        notes.clear();
        mod::start();
        assert(!locations::usingBuiltIn() && locations::all().size() == 1 && locations::all()[0].name == "Mine" && notes.empty());
        const std::string mine = file;
        file += "]";
        assert(!locations::addSpawn(locations::all()[0], {{1, 1, 1}, 0}) && locations::all().size() == 1);
        assert(!locations::load() && locations::all().size() == many);
        file = mine;
        assert(locations::load() && locations::all().size() == 1);
        exists = false;  // deleted
        assert(locations::load() && locations::usingBuiltIn() && locations::all().size() == many);
        // The first place added without a file: written with all the built-in ones, which read back the same.
        const std::vector<locations::Location> before = locations::all();
        locations::Location extra = before[0];
        extra.name = "Extra";
        assert(locations::add(extra) && exists && !locations::usingBuiltIn() && locations::load() && locations::all().size() == many + 1);
        for (std::size_t i = 0; i < many; i++) {
            const locations::Location &a = before[i], &b = locations::all()[i];
            assert(a.name == b.name && a.types == b.types && a.wealth == b.wealth && a.pedSpawns.size() == b.pedSpawns.size() &&
                   a.stop.position.x == b.stop.position.x && a.stop.position.y == b.stop.position.y &&
                   a.stop.position.z == b.stop.position.z && a.stop.heading == b.stop.heading);
        }
        notes.clear();
        file = R"({"locations": []})";  // the checks below start with none
    }
    mod::start();
    press(I::NewStopKey);
    assert(captured);
    type("Depot");
    type("Hotel, Restaurant ,");
    type("lots");  // refused
    assert(captured && locations::all().empty());
    type("High");
    assert(!captured && locations::all().size() == 1);
    assert(locations::all()[0].wealth == 2 && locations::all()[0].types.size() == 2);

    press(I::AddSpawnKey);  // refused in the car
    assert(spawns(0) == 0);
    driving = false;
    here.x = 145;  // 45 m away on foot: still the active stop
    press(I::AddSpawnKey);
    press(I::AddSpawnKey);
    press(I::UndoKey);
    assert(spawns(0) == 1);

    here.x = 500;  // nothing nearby
    press(I::AddSpawnKey);
    assert(spawns(0) == 1);
    driving = true;
    press(I::NewStopKey);
    type("Club");
    type("Danceclub");
    type("3");
    assert(locations::all().size() == 2);
    here.x = 110;  // driving back picks the first one again
    driving = false;
    press(I::AddSpawnKey);
    assert(spawns(0) == 2 && spawns(1) == 0);

    mod::start();  // reload from the file
    assert(locations::all().size() == 2 && spawns(0) == 2);
    {  // a location added to the file by hand is picked up by the next reload
        const std::string before = file;
        const auto at = file.rfind(']');
        file = file.substr(0, at) + R"(, {"name": "By hand", "stop": {"x": 5, "y": 5, "z": 1, "heading": 0}})" + file.substr(at);
        mod::start();
        assert(locations::all().size() == 3 && locations::all()[2].name == "By hand");
        file = before;
        mod::start();
        assert(locations::all().size() == 2);
    }
    {  // the debug drawings: the active stop, its spawns and their range, and the five nearest others within 200 m
        const std::string before = file;
        const auto at = file.rfind(']');
        std::string more;
        for (const int x : {250, 60, 190, 40, 75, 90, 165, 320})  // 250: 140 m off; 320: 210 m off
            more += R"(, {"name": "Stop )" + std::to_string(x) + R"(", "stop": {"x": )" + std::to_string(x) +
                    R"(, "y": -456.7, "z": 21, "heading": 0}, "pedSpawns": [{"x": 0, "y": 0, "z": 0, "heading": 0}]})";
        file = file.substr(0, at) + more + file.substr(at);
        mod::start();
        assert(locations::all().size() == 10);
        editor::update();  // Depot, 10 m away
        using Text = std::pair<std::string, std::uint32_t>;
        const auto draw = [] {
            game::worldLines.clear(), game::worldTexts.clear();
            game::worldSeen = true;
            editor::drawWorld();
            game::worldSeen = false;
        };
        const auto lines = [](std::uint32_t colour) {
            return std::count_if(game::worldLines.begin(), game::worldLines.end(), [&](const auto& l) { return l.colour == colour; });
        };
        // The line of a location's name in the file as it is now.
        const auto lineOf = [](const std::string& name) {
            const auto found = file.find("\"name\": \"" + name + "\"");
            assert(found != std::string::npos);
            return 1 + static_cast<int>(std::count(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(found), '\n'));
        };
        const auto linesRight = [&] {
            for (const auto& l : locations::all()) assert(l.line == lineOf(l.name));
        };
        linesRight();  // (the ones added above share a line)
        draw();
        const std::vector<Text> want = {{"Stop 90", 0xC0C0C026}, {"Stop 75", 0xC0C0C026}, {"Stop 60", 0xC0C0C026}, {"Stop 165", 0xC0C0C026},
                                        {"Stop 40", 0xC0C0C026}, {"line " + std::to_string(lineOf("Depot")), 0xFF00FF80}, {"Depot", 0xFF00FF80}, {"1", 0x00FFFF80}, {"2", 0x00FFFF80}};
        assert(game::worldTexts == want);
        assert(lines(0xFF00FF80) == 22 && lines(0x00FFFF80) == 2 * 17 && lines(0xC0C0C026) == 5 * 22 && lines(0xFFFF0080) == 72);
        {  // the last spawn's arrow, the way it was saved facing (3 radians: nearly south, a little west)
            const auto& shaft = game::worldLines[game::worldLines.size() - 3];
            const float east = (shaft.x2 - shaft.x1) * 200, north = -(shaft.y2 - shaft.y1) * 200;
            assert(std::fabs(east + 1.2f * std::sin(3.0f)) < 0.01f && std::fabs(north - 1.2f * std::cos(3.0f)) < 0.01f);
            const auto& left = game::worldLines[game::worldLines.size() - 2];
            const auto& right = game::worldLines.back();
            assert(left.x2 == shaft.x2 && right.x1 == shaft.x2 && left.y2 == shaft.y2 && right.y1 == shaft.y2);  // the head is at the tip
        }
        float left = 1, right = 0;
        for (const auto& l : game::worldLines)
            if (l.colour == 0xFFFF0080) left = std::min(left, l.x1), right = std::max(right, l.x1);
        assert(std::fabs(right - left - 0.6f) < 0.001f);  // 60 m each way: as far as a spawn can be added
        game::worldRight = 0.6f;                          // the circle is cut at the edge of the view
        draw();
        game::worldRight = 1;
        right = 0;
        for (const auto& l : game::worldLines) right = std::max({right, l.x1, l.x2});
        assert(right <= 0.6f && right > 0.599f && lines(0xFFFF0080) < 72);
        here.x = 5000;  // nothing near: nothing drawn
        editor::update();
        draw();
        assert(game::worldLines.empty() && game::worldTexts.empty());
        here.x = 110;
        editor::update();
        press(I::AddSpawnKey);  // the mod writes the file anew, its own way: other lines
        linesRight();
        assert(locations::all()[1].line > locations::all()[0].line + 20);
        press(I::AddSpawnKey);
        press(I::UndoKey);
        linesRight();
        file = "{\r\n\"other\": [[{\"name\": 1}]], \"note\": \"a \\\" { [ \",\r\n\"locations\": [\r\n{\"stop\": {\"x\": 1, \"y\": 2, \"z\": 3, "
               "\"heading\": 0, \"name\": 5},\r\n\r\n\"name\": \"By } hand\"},\r\n{\"name\": \"Next\", \"types\": [\"name\"], \"stop\": {\"x\": 1, "
               "\"y\": 2, \"z\": 3, \"heading\": 0}}]}";  // written by hand, any way that is valid
        assert(locations::load() && locations::all().size() == 2 && locations::all()[0].line == 6 && locations::all()[1].line == 7);
        file = before;
        mod::start();
        editor::update();
    }
    {  // the doors and gates around the player: an outline in the colour of the lock, the state over it
        using Text = std::pair<std::string, std::uint32_t>;
        const game::Position before = here;
        here = {1000, 1000, 10};
        const auto add = [](std::uint64_t handle, float east, game::DoorState state, bool hasState = true) {
            const game::Position at{here.x + east, here.y, here.z};
            game::DoorLook look{hasState, state, true, {at, {at.x + 1, at.y, at.z}, {at.x + 1, at.y, at.z + 2}, {at.x, at.y, at.z + 2}}};
            game::doorObjects.push_back({{handle, 0, 0, 1, at}, look, hasState ? 0xAB00 + handle : 0});
        };
        const auto draw = [] {
            game::worldLines.clear(), game::worldTexts.clear();
            game::worldSeen = true;
            doorlines::draw();
            game::worldSeen = false;
        };
        const auto state = [](bool locked, float open = 0, bool barred = false, bool stuck = false, bool ours = false, bool broken = false) {
            return game::DoorState{locked, open, barred, stuck, ours, broken};
        };
        add(1, 5, state(true, 0, true));
        add(2, 20, state(false, -0.5f));  // they swing both ways
        add(3, 21, state(false, 0, false, false, true));
        add(4, 22, state(false, 0, false, true));
        add(5, 23, {}, false);
        add(6, 24, state(false, 0, false, false, true, true));
        add(7, 55, state(true));  // too far to be found
        add(8, 40, state(true));  // too far to ask the game about its lock
        for (int i = 0; i < 30; i++) draw();
        assert(game::doorsAsked == 6);  // each once
        const std::vector<Text> want = {{"000000000000AB01", 0xFF303080}, {"LOCKED, barred", 0xFF303080}, {"unlocked, open 50%", 0x30FF3080},
                                        {"unlocked by the mod", 0x4090FF80}, {"unlocked, stuck", 0xFF900080}, {"no lock info", 0xC0C0C080},
                                        {"unlocked by the mod, broken", 0xFF900080}, {"come closer for its lock", 0xC0C0C080}};
        assert(game::worldTexts == want);
        assert(game::worldLines.size() == 7 * 8);
        assert(game::worldLines[0].x1 == game::worldLines[7].x2 && game::worldLines[0].y1 == game::worldLines[7].y2);  // closed
        // Unlocked meanwhile: seen within four frames, and each door looked at once in those.
        game::doorObjects[0].look.state = state(false, 0, false, false, true);
        game::doorLooks = 0;
        for (int i = 0; i < 4; i++) draw();
        assert(game::doorLooks == 7 || game::doorLooks == 8);  // (the one without an id is asked for it again now and then)
        assert(game::worldTexts[1] == Text("unlocked by the mod", 0x4090FF80));
        here.x += 12;  // the far one is found; the others stay
        draw();
        assert(game::worldTexts.size() == 13 && game::worldLines.size() == 8 * 8);  // five ids now, 7 to 12 m off
        game::doorObjects.erase(game::doorObjects.begin());  // one is gone
        for (int i = 0; i < 4; i++) draw();
        assert(game::worldLines.size() == 7 * 8);
        for (int i = 0; i < 20; i++) add(100 + i, 1.0f + i, state(true));  // many: the nearest twelve
        draw();
        assert(game::worldLines.size() == 12 * 8);
        // A driveway gate behind all of those is drawn all the same, also when the game doesn't call it a door.
        add(200, 30, {}, false);
        game::doorObjects.back().door.isDoor = false, game::doorObjects.back().door.name = "prop_am_gate_res_04a_l";
        draw();
        assert(game::worldLines.size() == 13 * 8 && game::worldTexts.back() == Text("no lock, not a door to the game", 0xC0C0C080));
        here.x += 20;  // its name close by
        draw();
        assert(std::count(game::worldTexts.begin(), game::worldTexts.end(), Text("gate_res_04a_l", 0xC0C0C080)) == 1);
        here.x += 500;
        draw();
        assert(game::worldLines.empty() && game::worldTexts.empty());
        game::doorObjects.clear();
        here = before;
    }
    const std::string good = file;
    file = "{ broken";
    press(I::AddSpawnKey);
    assert(file == "{ broken");  // never overwritten
    assert(locations::lastError().rfind("line 1, column", 0) == 0);  // where the mistake is
    file = "{\n  \"locations\": [\n    {\"name\": \"A\", \"stop\": {\"x\": 1, \"y\": 2, \"z\": 3, \"heading\": 0}},\n  ]\n}";
    assert(!locations::load() && locations::lastError().rfind("line 4, column", 0) == 0);  // a trailing comma
    file = R"({"locations": [{"name": "A"}]})";
    assert(!locations::load() && locations::lastError().find("location 1") == 0 &&
           locations::lastError().find("stop") != std::string::npos);  // a missing field, named
    std::fprintf(stderr, "errors e.g.: %s\n", locations::lastError().c_str());
    file = good;
    assert(locations::load());
    canWrite = false;
    press(I::AddSpawnKey);
    assert(spawns(0) == 2 && file == good && locations::lastError().find("can't be written") != std::string::npos);

    canWrite = true;
    assert(iniExists);  // defaults written on first start

    // ---- pure rules
    assert(categories::parse("Fast Food") && categories::parse("Danceclub") == categories::parse("bar"));
    assert(categories::parse("Hotel") && !categories::parse("spaceport"));
    fare::Rates rates;
    rates.averageKmh = 65;
    rates.routeFactor = 1.3f;
    const fare::Quote q = fare::quote(10000, rates);  // 13 km of road
    assert(q.price == 168);
    assert(std::llabs(static_cast<long long>(q.etaMs) - 864000) < 1000);  // 13 km at 65 km/h = 12 min, + 20% slack
    assert(fare::settle(q, 1, 0.5f) == 84 && fare::settle(q, 1, 1) == 168);  // a wrecked car: half the fare
    {  // Premium Escort: which cars, the charge, and the pickier Ryders
        const std::uint32_t rebla = 0xAF9D338Fu, airportBus = 0x6BE1FC10u;
        assert(premium::qualifies(76500, rebla, 50000, 1) && premium::qualifies(50000, rebla, 50000, 1));
        assert(!premium::qualifies(49999, rebla, 50000, 1) && !premium::qualifies(-1, rebla, 50000, 1));
        assert(!premium::qualifies(76500, rebla, 0, 1));             // off
        assert(!premium::qualifies(129000, airportBus, 50000, 1));  // a work vehicle
        const auto condition = [&](float body, float engine, float dirt) {
            return premium::qualifies(76500, rebla, 50000, tips::carCondition(body, engine, dirt));
        };
        assert(condition(1, 1, 0) && condition(0.9f, 1, 0.5f) && !condition(0.6f, 1, 0) && !condition(1, 0.35f, 0) && !condition(1, 1, 1));
        fare::Quote p = q;
        p.premium = premium::charge(q.price);
        p.fees = {{"Airport fee", 5}};
        assert(p.premium == 84 && premium::charge(0) == 0);
        assert(fare::settle(p, 1, 1) == 168 + 84 + 5 && fare::settle(p, 1, 0.5f) == 126 + 5);  // cut with the fare, not the fees
        const ridescore::Parts strict = ridescore::Parts{8, 5, 8, 4, 14, 2}.stricter(1.25f);
        assert(strict.driving == 8 && strict.crashes == 5 && strict.late == 10 && strict.car == 5);  // (those two: as they are charged)
        assert(strict.wait == ridescore::kWaitMost && strict.dropOff == 2.5f);
        const auto crashed = [](float strictness) {
            ridescore::start(strictness);
            ridescore::collision(1000, 6000);
            ridescore::stop();
            return ridescore::score().crashes;
        };
        assert(crashed(1) == 18 && crashed(premium::kStrictness) == 22.5f && crashed(1) == 18);
    }
    {  // tips
        tips::configure(1);
        const auto ride = [](float driving, float crashes, float late, float car = 0, float wait = 0, float dropOff = 0) {
            tips::Ride r;
            r.parts = {driving, crashes, late, car, wait, dropOff};
            return r;
        };
        // The review is about what cost the most; praise when nothing cost 3 points.
        assert(tips::note(ride(0, 0, 5)) == "A bit late" && tips::note(ride(0, 0, 20)) == "Very late");
        assert(tips::note(ride(0, 0, 0)) == "Smooth ride" && tips::note(ride(2, 0, 2)) == "Great ride");
        assert(tips::note(ride(9, 0, 5)) == "A bit bumpy" && tips::note(ride(20, 0, 5)) == "Rough ride");
        assert(tips::note(ride(0, 32, 5)) == "Rough ride");  // a crash the review doesn't mention: never praise
        assert(tips::note(ride(0, 0, 0, 0, 4)) == "Slow to arrive" && tips::note(ride(0, 0, 0, 0, 12)) == "Long wait at pickup");
        assert(tips::note(ride(0, 0, 0, 0, 0, 4)) == "Dropped off a way off" && tips::note(ride(0, 0, 0, 0, 0, 9)) == "Dropped off far away");
        {  // the car's condition: like new is 1; dirt, dents and a smoking engine pull it down; reviews by the worst
            assert(tips::carCondition(1, 1, 0) == 1 && tips::carCondition(0.97f, 0.95f, 0.1f) == 1);
            bool dirtWorst = false;
            const float filthy = tips::carCondition(1, 1, 1, &dirtWorst);
            assert(filthy > 0.75f && filthy < 0.85f && dirtWorst);
            const float smoking = tips::carCondition(1, 0.35f, 0, &dirtWorst);
            assert(smoking < 0.7f && !dirtWorst);
            assert(tips::carCondition(0.6f, 1, 0) < tips::carCondition(0.8f, 1, 0));
            assert(tips::carCondition(1, 1, 0.75f) == 1 && tips::carCondition(1, 1, 0.85f) < 1);  // dirt counts from 75%
            tips::Ride dirty;  // filthy alone: a few points, but the review says so
            dirty.parts.car = ridescore::car(tips::carCondition(1, 1, 1, &dirty.dirtWorst, &dirty.carWorst));
            assert(tips::note(dirty) == "Car filthy" && dirty.parts.total() > 90);
            tips::Ride f;
            f.parts.car = 6;
            assert(tips::note(f) == "Car a bit battered");
            f.dirtWorst = true;
            assert(tips::note(f) == "Car a bit dirty");
            f.parts.car = 14;
            assert(tips::note(f) == "Car filthy");
            f.dirtWorst = false;
            assert(tips::note(f) == "Car a wreck");
        }
        {  // review lines: 55 a kind, all different, each fits one line; no repeats among the last 20 of a kind
            std::set<std::string> all;
            for (const auto& kind : reviews_data::kReviews)
                for (const char* line : kind) {
                    assert(line && std::strlen(line) > 0 && std::strlen(line) <= 42);
                    all.insert(line);
                }
            assert(all.size() == 14 * 55);
            std::vector<std::string> last;
            for (int i = 0; i < 200; i++) {
                const std::string r = tips::review(ride(0, 0, 5));  // "A bit late" lines
                bool inKind = false;
                for (const char* line : reviews_data::kReviews[static_cast<int>(tips::Review::BitLate)]) inKind = inKind || r == line;
                assert(inKind);
                for (std::size_t k = last.size() > 20 ? last.size() - 20 : 0; k < last.size(); k++) assert(last[k] != r);
                last.push_back(r);
            }
            const auto numbers = rnd::engine();  // put back after: later checks are tied to the numbers they get
            for (const auto& kind : reviews_data::kCrashReviews)
                for (const char* line : kind) {
                    assert(line && std::strlen(line) > 0 && std::strlen(line) <= 42);
                    all.insert(line);
                }
            assert(all.size() == (14 + 4) * 55);
            // About a collision: by how hard it was; never for a scrape; less when something else was bad.
            const auto mentions = [](tips::Crash worst, const tips::Ride& f) {
                int n = 0;
                for (int i = 0; i < 2000; i++) {
                    const tips::Crash c = tips::crashToMention(worst, f);
                    assert(c == worst || c == tips::Crash::None);
                    n += c != tips::Crash::None;
                }
                return n;
            };
            const tips::Ride good, veryLate = ride(0, 0, 20);
            assert(mentions(tips::Crash::None, good) == 0 && tips::crashReview(tips::Crash::None).empty());
            const int bump = mentions(tips::Crash::Bump, good), crash = mentions(tips::Crash::Crash, good);
            assert(bump > 850 && bump < 1150 && crash > 1450 && crash < 1750);
            assert(mentions(tips::Crash::Wreck, good) == 2000 && mentions(tips::Crash::Bad, veryLate) == 2000);
            const int lateCrash = mentions(tips::Crash::Crash, veryLate);
            assert(mentions(tips::Crash::Bump, veryLate) == 0 && lateCrash > 850 && lateCrash < 1150);
            for (int k = 1; k <= 4; k++) {
                std::vector<std::string> lines;
                for (int i = 0; i < 200; i++) {
                    const std::string r = tips::crashReview(static_cast<tips::Crash>(k));
                    bool inKind = false;
                    for (const char* line : reviews_data::kCrashReviews[k - 1]) inKind = inKind || r == line;
                    assert(inKind);
                    for (std::size_t j = lines.size() > 20 ? lines.size() - 20 : 0; j < lines.size(); j++) assert(lines[j] != r);
                    lines.push_back(r);
                }
            }
            rnd::engine() = numbers;
            std::vector<std::string> names;
            for (int i = 0; i < 300; i++) {
                const std::string n = tips::passengerName(i % 3 == 0 ? 1 : i % 3 == 1 ? 0 : -1);
                names.push_back(n);
            }
            for (std::size_t i = 3; i < names.size(); i += 3) {  // the same look: no repeat within the last 40
                for (std::size_t k = (i >= 120 ? i - 117 : 0); k < i; k += 3) assert(names[k] != names[i]);
            }
            bool male = false;
            for (const char* n : reviews_data::kMaleNames) male = male || names[0] == n;
            assert(male);
            assert(std::size(reviews_data::kMaleNames) >= 150 && std::size(reviews_data::kFemaleNames) >= 150 &&
                   std::size(reviews_data::kNeutralNames) >= 80);
        }
        assert(tips::roundTip(7.38f) == 8 && tips::roundTip(3.4f) == 3 && tips::roundTip(13.6f) == 15 &&
               tips::roundTip(27) == 25 && tips::roundTip(0.3f) == 0);
        const tips::Temperament plain;
        // Below 35 points: never a tip. A great ride with a wealthy passenger: always, about 30% of the base fare.
        for (int i = 0; i < 200; i++) assert(tips::decide(34, 40, 3, plain).dollars == 0);
        int sum = 0;
        for (int i = 0; i < 200; i++) {
            const tips::Tip t = tips::decide(100, 40, 3, plain);
            assert(t.dollars > 0);
            sum += t.dollars;
        }
        assert(sum / 200 >= 12 && sum / 200 <= 20);  // 40 x 30% x 1.3 = 15.6 -> $15
        int skipped = 0;  // a poor passenger sometimes skips the tip even after a good ride
        for (int i = 0; i < 1000; i++) skipped += tips::decide(93, 40, 0, plain).dollars == 0;
        assert(skipped > 100 && skipped < 400);
        tips::Temperament never;
        never.neverTips = true;
        assert(tips::decide(100, 40, 3, never).dollars == 0);
        assert(tips::decide(100, 4, 3, plain).dollars >= 5);  // the wealthiest never hand over $2
        tips::configure(0);  // TipScale 0: no tips
        assert(tips::decide(100, 40, 3, plain).dollars == 0);
        tips::configure(1);
        int big = 0, nevers = 0;
        for (int i = 0; i < 2000; i++) {
            const tips::Temperament t = tips::roll();
            big += t.bigTipper, nevers += t.neverTips;
            assert(t.generosity >= 0.7f && t.generosity <= 1.3f);
        }
        assert(big > 50 && big < 180 && nevers > 40 && nevers < 140);
    }
    assert(std::fabs(geometry::bearing({0, 0, 0}, 0, {0, 10, 0})) < 0.001f);
    assert(geometry::bearing({0, 0, 0}, 0, {-10, 0, 0}) > 1.5f);  // -x is to the left

    // ---- seats and doors
    using game::Seat;
    const game::Position car{0, 0, 0};  // heading 0: faces +y, so +x is its right
    assert(seating::assign(car, 0, {{-5, 0, 0}})[0] == Seat::RearLeft);
    assert(seating::assign(car, 0, {{5, 0, 0}})[0] == Seat::RearRight);
    const auto two = seating::assign(car, 0, {{6, 0, 0}, {5, 0, 0}});
    assert(two[0] == Seat::RearRight && two[1] == Seat::RearLeft);
    const auto three = seating::assign(car, 0, {{5, 3, 0}, {4, 0, 0}, {6, -1, 0}});
    assert(three[0] == Seat::FrontPassenger && three[1] == Seat::RearLeft && three[2] == Seat::RearRight);
    assert(seating::doorPoint(car, 0, Seat::RearLeft).x < 0 && seating::doorPoint(car, 0, Seat::RearRight).x > 0);
    for (const char* word : {"retail", "hospital", "grocery", "airportprivate", "spa", "supermarket", "marina",
                             "clinic", "bank", "convenience", "liquor", "venue", "pawn", "guns", "industry", "gallery",
                             "cruise", "sculpture", "government", "leisure"})
        assert(categories::parse(word));
    for (int h = 0; h < 24; h++) assert(categories::pickupsAt(h) & categories::parse("hospital"));
    for (int h = 0; h < 24; h++) {  // departures: 4 am to 11 pm, with hotel guests to take there all that time
        const bool flying = h >= 4 && h < 23;
        assert(((categories::dropOffsAt(h) & categories::parse("airportdeparture")) != 0) == flying);
        assert(!flying || (categories::pickupsAt(h) & categories::parse("hotel")));
    }
    // Clinics: their own type, open 7 am to 9 pm only.
    assert(categories::parse("clinic") != categories::parse("hospital") && categories::parse("clinic") != categories::parse("hotel"));
    for (int h = 0; h < 24; h++) {
        const bool open = h >= 7 && h < 21;
        assert(((categories::pickupsAt(h) & categories::parse("clinic")) != 0) == open);
        assert(((categories::dropOffsAt(h) & categories::parse("clinic")) != 0) == open);
        assert(categories::closedAt(categories::parse("clinic"), h) == !open);
        assert(!categories::closedAt(categories::parse("clinic") | categories::parse("hotel"), h));  // a hotel too
        const bool shop = h >= 10 && h < 22;  // retail: 10 am to 10 pm
        assert(((categories::pickupsAt(h) & categories::parse("retail")) != 0) == shop);
        assert(((categories::dropOffsAt(h) & categories::parse("retail")) != 0) == shop);
        assert(categories::closedAt(categories::parse("retail"), h) == !shop);
        assert(categories::closedAt(categories::parse("retail") | categories::parse("clinic"), h) == (!shop && !open));
        assert(!categories::closedAt(categories::parse("shopping"), h));
    }
    assert(categories::parse("retail") != categories::parse("shopping"));
    assert(hud::money(0) == "$0" && hud::money(999) == "$999" && hud::money(1000) == "$1,000" &&
           hud::money(1234567) == "$1,234,567" && hud::money(-45000) == "-$45,000");
    assert(hud::duration(30000) == "under 1 min" && hud::duration(12 * 60000) == "12 min" &&
           hud::duration(65 * 60000) == "1 h 05 min");
    {  // a location's wealth is the least of its passengers': anyone at 0, only High and Max at 2, Max at 3
        int seen[4] = {0, 0, 0, 0};
        for (int r = 0; r < 1000; r++) seen[locations::passengerWealth(0, r)]++;
        assert(seen[0] == 350 && seen[1] == 350 && seen[2] == 200 && seen[3] == 100);
        for (int r = 0; r < 1000; r += 7) assert(locations::passengerWealth(2, r) >= 2 && locations::passengerWealth(3, r) == 3);
        assert(locations::passengerWealth(2, 0) == 2 && locations::passengerWealth(2, 999) == 3);
    }
    {  // ratings to the nearest half star
        assert(ui::starOf(4.3f, 3) == 2 && ui::starOf(4.3f, 4) == 1 && ui::starOf(4.3f, 2) == 2);  // 4.5: 4 full, a half
        assert(ui::starOf(4.8f, 4) == 2 && ui::starOf(4.2f, 4) == 0 && ui::starOf(4.25f, 4) == 1);
        assert(ui::starOf(5, 4) == 2 && ui::starOf(1, 1) == 0 && ui::starOf(1, 0) == 2);
    }
    {  // where it surges now, for the phone
        const areas::Hot hot = areas::busiest(5, 23, 0, 0);  // Friday 23:00: the nightlife
        assert(!hot.name.empty() && hot.demand > 1);
        assert(areas::surgeUpTo(0.9f, 3.5f) == 1.0f && std::fabs(areas::surgeUpTo(1.5f, 3.5f) - 1.7f) < 1e-4f);
        assert(areas::surgeUpTo(4, 3.5f) == 3.5f);
        float cx, cy;
        assert(regions::centre("Ocean Beach", cx, cy) && regions::areaAt(cx, cy).neighbourhood == "Ocean Beach");
        const auto near = areas::surgingNear(5, 23, 0, 0, cx, cy, 3, 3000, 3.5f);  // Friday night, from Ocean Beach
        assert(!near.empty() && near.size() <= 3);
        for (std::size_t i = 1; i < near.size(); i++) assert(near[i - 1].demand >= near[i].demand);
    }
    {  // the driver's record: per character, a 100-ride rating window, effects of the rating, suspension
        const std::string keep = stats;
        stats.clear();
        records::load();
        assert(records::rating(records::current()) == 5.0f && records::current().rydes == 0);
        assert(records::fullName("jason") == "Jason Duval" && records::fullName("lucia") == "Lucia Caminos");
        // The rating leans things: neutral at 4.5, the poorest fewer at 5.0, the rich fewer at 4.0.
        assert(records::tone(4.5f) == 0 && records::tone(5) == 1 && records::tone(3) == -1);
        assert(records::acceptance(1, 0, false) == 0.5f && records::acceptance(1, 3, false) == 1);
        assert(records::acceptance(-1, 3, false) < 0.5f && records::acceptance(-1, 0, false) == 1);
        assert(records::acceptance(-1, 2, true) < records::acceptance(-1, 2, false));
        assert(records::waitFactor(5) == 0.85f && records::waitFactor(4.5f) == 1 && std::fabs(records::waitFactor(4.0f) - 1.3f) < 1e-5f);
        assert(records::generosity(1) > 1 && records::generosity(-1) < 1);
        // Game minutes run on across days and months.
        const long long t0 = records::gameMinutes({2026, 11, 31, 4, 23, 30, 0});  // 31 Dec 23:30
        assert(records::gameMinutes({2027, 0, 1, 5, 0, 30, 0}) - t0 == 60);
        // Rides: the window keeps the last 100; warnings from 10 rated rydes below 4.6; suspension below 4.3.
        records::RideResult r;
        r.fare = 20;
        r.stars = 5;
        for (int i = 0; i < 120; i++) assert(records::addRide(r, 1000, true) == records::Standing::Fine);
        assert(records::current().window.size() == 100 && records::current().rydes == 120 && records::current().recent.size() == 50);
        assert(records::current().rated() == 120);
        r.stars = 1;
        records::Standing st = records::Standing::Fine;
        int ones = 0;
        while (st != records::Standing::Suspended && ones < 100) st = records::addRide(r, 1000, true), ones++;
        assert(st == records::Standing::Suspended && records::rating(records::current()) < 4.3f && ones < 20);
        assert(records::suspended(records::current(), 1000) && records::suspended(records::current(), 1000 + 24 * 60 - 1));
        assert(!records::reinstate(records::current(), 1500));
        assert(records::reinstate(records::current(), 1000 + 24 * 60) && records::rating(records::current()) == 5.0f);
        assert(records::current().suspensions == 1 && !records::suspended(records::current(), 3000));
        // Lucia keeps her own record; the file holds both, and reads back the same.
        game::testCharacter = "Lucia";
        assert(records::current().rydes == 0);
        r.stars = 4;
        records::addRide(r, 5000, false);
        records::load();
        assert(records::current().rydes == 1 && records::rating(records::current()) == 4.0f);
        game::testCharacter = "Jason";
        assert(records::current().rydes == 120 + ones && records::current().suspensions == 1);
        // RatingSuspension=0: warnings only.
        r.stars = 1;
        for (int i = 0; i < 30; i++) st = records::addRide(r, 9000, false);
        assert(st == records::Standing::Warned && !records::suspended(records::current(), 9000));
        stats = keep;
        records::load();
    }
    {  // three suspensions: a termination, three game days, then rehired with none counted
        const std::string keep = stats;
        stats.clear();
        records::load();
        records::RideResult r;
        r.fare = 20, r.stars = 1;
        long long t = 1000;
        for (int strike = 1; strike <= 3; strike++) {
            records::Standing st = records::Standing::Fine;
            for (int i = 1; i <= 10; i++) {
                assert(st == records::Standing::Fine);  // 10 rated rydes of grace each time
                st = records::addRide(r, t, true);
            }
            assert(st == (strike < 3 ? records::Standing::Suspended : records::Standing::Terminated));
            assert(records::current().strikes == strike && records::current().terminated == (strike == 3));
            const long long away = strike < 3 ? 1440 : 3 * 1440;
            assert(records::suspended(records::current(), t + away - 1));
            records::load();  // kept in the file
            assert(records::current().strikes == strike && records::current().terminated == (strike == 3));
            t += away;
            assert(records::reinstate(records::current(), t) && !records::current().terminated);
        }
        assert(records::current().strikes == 0 && records::current().suspensions == 3);
        stats = keep;
        records::load();
    }
    {  // the grace period: HQ's warnings, each once, and again after a suspension
        const std::string keep = stats;
        stats.clear();
        records::load();
        records::Character& c = records::current();
        // What comes after each ryde of STARS: 1 the first warning, 2 the last, L the last without suspensions, . nothing.
        const auto warnings = [&](const std::string& stars, bool suspend) {
            std::string out;
            c.window.clear();
            c.mail.graceWarnings = 0;
            for (const char s : stars) {
                c.window += s;
                const char* kind = records::graceWarning(c, suspend);
                const std::string k = kind ? kind : "";
                out += k == "gracewarning" ? '1' : k == "gracelast" ? '2' : k == "gracelastlenient" ? 'L' : k.empty() ? '.' : '?';
            }
            return out;
        };
        assert(warnings("5555555555", true) == "..........");
        assert(warnings("1111111111", true) == "....1..2..");
        assert(warnings("1111111111", false) == "....1..L..");
        assert(warnings("5555355555", true) == "..........");  // 4.60 at the 5th: not below it
        assert(warnings("5554444444", true) == ".....1....");
        assert(warnings("5555555111", true) == ".......12.");
        assert(warnings("5555551111", true) == "......12..");
        c.window = std::string(9, '1');
        c.suspendedUntil = 500;
        c.mail.graceWarnings = 2;
        records::save();
        records::load();
        assert(records::current().mail.graceWarnings == 2);  // kept in the file
        assert(records::reinstate(records::current(), 500) && records::current().mail.graceWarnings == 0);
        stats = keep;
        records::load();
    }
    {  // the Inbox: every email has its words, dates read right, and the drip keeps its pace
        const game::ClockDate d{2026, 11, 23, 3, 21, 40, 0};  // Wed 23 Dec 21:40
        const long long t0 = records::gameMinutes(d);
        assert(mail::when(t0, d) == "21:40" && mail::when(t0 - 1440, d) == "Tue" && mail::when(t0 - 6 * 1440, d) == "Thu");
        assert(mail::when(t0 - 7 * 1440, d) == "16 Dec" && mail::when(t0 - 23 * 1440, d) == "30 Nov");
        assert(mail::when(records::gameMinutes({2024, 1, 29, 4, 8, 0, 0}), {2024, 2, 20, 3, 8, 0, 0}) == "29 Feb");
        assert(mail::ratingText(4.2966f) == "4.29" && mail::ratingText(4.6f) == "4.60" && mail::ratingText(5) == "5.00");
        std::set<std::string> kinds;
        for (const mail::Mail& m : mail::samples(t0, "Jason").mails) {
            const mail::Text x = mail::text(m);
            assert(kinds.insert(m.kind).second && !x.from.empty() && !x.subject.empty() && x.body.size() > 40);
            const std::string left = x.subject + x.body;  // only the mistaken suspension has a word left unfilled
            assert((left.find('{') == std::string::npos) == (m.kind != "mistake"));
        }
        mail::Mail odd;
        odd.kind = "from a later version";
        assert(!mail::text(odd).body.empty());

        mail::Box b;
        mail::start(b, t0, "Jason", false, 0, 5, true);
        mail::start(b, t0, "Jason", false, 0, 5, true);
        assert(b.mails.size() == 1 && b.mails[0].kind == "welcome" && mail::unread(b) == 1);
        {  // the Premium Escort promotion: a separate email after the welcome, once, and it names no price
            mail::Box p;
            assert(!mail::premiumOffer(p, t0, "Jason") && p.mails.empty());  // never before the welcome
            p = b;
            assert(mail::premiumOffer(p, t0, "Jason") && !mail::premiumOffer(p, t0 + 5, "Jason"));
            assert(p.mails.size() == 2 && p.mails[1].kind == "premium");
            const std::string body = mail::text(p.mails[1]).body;
            assert(body.find("Dear Jason") == 0 && body.find("Premium service charge") != std::string::npos);
            assert(body.find('$') == std::string::npos && body.find("000") == std::string::npos);
        }
        mail::Box late, lenient;
        mail::start(late, t0, "Lucia", true, 40, 4.8f, true);
        assert(mail::text(late.mails[0]).subject == "Welcome aboard (we forgot to send this)" && late.graceOver);
        mail::start(lenient, t0, "", false, 0, 5, false);
        lenient.mails.clear();
        mail::send(lenient, "warninglenient", {{"first name", "Jason"}, {"rating", "4.27"}}, t0);
        assert(mail::text(lenient.mails[0]).body.find("slipped to 4.27") != std::string::npos);
        lenient = {};
        mail::start(lenient, t0, "", false, 0, 5, false);
        assert(mail::text(lenient.mails[0]).body.find("uspended") == std::string::npos && mail::text(lenient.mails[0]).body.find("Dear Partner") == 0);
        // The first ryde's email the same day; a best tip waits for the next.
        mail::Ride r;
        {  // a compliment never quotes a review about a collision
            const auto numbers = rnd::engine();  // put back after: the checks below are tied to the numbers they get
            for (const bool crash : {false, true}) {
                int compliments = 0;
                for (int i = 0; i < 400; i++) {
                    mail::Box b;
                    b.started = true;
                    mail::Ride five;
                    five.review = "Fine", five.rydes = 7, five.stars = 5, five.aboutCrash = crash;
                    mail::onRide(b, five, 1000, 3);
                    for (const mail::Mail& m : b.queue) compliments += m.kind.rfind("compliment", 0) == 0;
                }
                assert(crash ? compliments == 0 : compliments > 10);
            }
            rnd::engine() = numbers;
        }
        r.firstName = "Jason", r.from = "A", r.to = "B", r.review = "Fine", r.rydes = 1, r.fare = 38, r.tip = 140, r.stars = 4, r.minutes = 1;
        mail::onRide(b, r, t0 + 30, 3);
        assert(mail::tick(b, t0 + 31, 3, "Jason", false, true) && b.mails.back().kind == "rydes1");
        assert(mail::text(b.mails.back()).body.find("It lasted 1 minute and earned you $38") != std::string::npos);
        mail::tick(b, t0 + 40, 3, "Jason", false, true);
        assert(b.mails.size() == 2);
        assert(mail::tick(b, t0 + 31 + 1440, 4, "Jason", false, true) && mail::text(b.mails.back()).subject == "About that $140 tip");
        // Forty weeks, a minute at a time: a statement for the one week driven, one other a day at most, none of the
        // company's twice before all have come, follow-ups after their first, 30 kept with the welcome.
        long long lastExtra = 0, lastCompany = 0;
        std::map<std::string, int> count;
        std::vector<std::string> round;
        // Follow-ups, with the email before and the minutes between; and those that wait for another in the same round.
        const std::map<std::string, std::pair<std::string, long long>> followUps = {
            {"dennis2", {"dennis", 60}}, {"leakratings2", {"leakratings", 40}}, {"mistake2", {"mistake", 12}}, {"password2", {"password", 180}},
            {"dog2", {"dog", 7200}}, {"brenda2", {"brenda", 2880}}, {"brenda3", {"brenda2", 5760}}, {"robotcar2", {"robotcar", 4320}},
            {"logo2", {"logo", 300}}, {"leaving2", {"leaving", 50}}};
        const std::vector<std::pair<std::string, std::string>> after = {
            {"cars", "kevin"}, {"dog", "headcount"}, {"gator", "dog"}, {"replyall", "dog"}, {"randy2", "randy"}, {"water", "bottle"},
            {"insurance", "office"}, {"leaving", "office"}, {"leaving", "laptop"}};
        std::map<std::string, long long> cameAt;
        int rounds = 0;
        long long lastId = b.mails.back().id;
        for (long long t = t0 + 2 * 1440; t < t0 + 280 * 1440; t++) {  // two whole rounds of the 49
            const int weekday = static_cast<int>((3 + (t / 1440 - t0 / 1440)) % 7);
            mail::tick(b, t, weekday, "Jason", false, true);
            for (const mail::Mail& m : b.mails) {
                if (m.id <= lastId) continue;
                lastId = m.id;
                count[m.kind]++;
                const auto follow = followUps.find(m.kind);
                cameAt[m.kind] = t;
                if (follow != followUps.end()) {
                    assert(cameAt.count(follow->second.first) && t - cameAt[follow->second.first] == follow->second.second);
                    continue;
                }
                assert(!lastExtra || t - lastExtra >= 1440);
                lastExtra = t;
                if (m.kind == "week") {
                    assert(weekday == 1 ? t % 1440 >= 480 : weekday == 2 && t % 1440 < 480);  // it waits its turn: a day at most
                    assert(mail::text(m).body.find("Best night: Wednesday, $178") != std::string::npos);
                } else {
                    assert(!lastCompany || t - lastCompany >= 2 * 1440);
                    lastCompany = t;
                    if (round.size() == 49) round.clear(), rounds++;
                    assert(std::find(round.begin(), round.end(), m.kind) == round.end());
                    for (const auto& a : after)
                        if (a.first == m.kind) assert(std::find(round.begin(), round.end(), a.second) != round.end());
                    round.push_back(m.kind);
                }
            }
            assert(b.mails.size() <= mail::kKept && b.mails.front().kind == "welcome");
        }
        assert(count["week"] == 1 && rounds >= 2 && count["mistake"] >= 2 && count["mistake2"] == count["mistake"] && b.mails.size() == mail::kKept);
        // Terminated: nothing new. An older save loaded (the clock back): it goes on from there.
        mail::Box held = b;
        for (long long t = t0 + 281 * 1440; t < t0 + 290 * 1440; t += 10) mail::tick(held, t, static_cast<int>((3 + t / 1440 - t0 / 1440) % 7), "Jason", true, true);
        assert(held.nextId <= b.nextId + 1);  // (a follow-up at most)
        bool came = false;
        for (long long t = t0; t < t0 + 4 * 1440; t += 10) came = mail::tick(b, t, static_cast<int>((3 + t / 1440 - t0 / 1440) % 7), "Jason", false, true) && b.nextId > held.nextId ? true : came;
        assert(came);
        // The record keeps the mailbox.
        const std::string keep = stats;
        records::current().mail = b;
        records::save();
        records::load();
        const mail::Box& back = records::current().mail;
        assert(back.mails.size() == b.mails.size() && back.nextId == b.nextId && back.companySent == b.companySent &&
               back.nextCompanyAt == b.nextCompanyAt && back.week.start == b.week.start && back.lastExtra == b.lastExtra);
        assert(mail::text(back.mails.back()).body == mail::text(b.mails.back()).body);
        stats = keep;
        records::load();
    }
    {  // passengers hurry to the car in the rain: walk below 0.05, then in step with the rain, sprint from 0.75
        assert(pace::forRain(0) == pace::kWalk && pace::forRain(0.04f) == pace::kWalk && pace::forRain(-1) == pace::kWalk);
        assert(pace::forRain(0.05f) == pace::kWalk && pace::forRain(0.15f) > 1.2f && pace::forRain(0.15f) < 1.4f);  // brisk
        assert(std::fabs(pace::forRain(0.4f) - pace::kRun) < 0.001f);  // a run
        assert(pace::forRain(0.6f) > pace::forRain(0.4f) && pace::forRain(0.74f) < pace::kSprint);
        assert(pace::forRain(0.75f) == pace::kSprint && pace::forRain(1) == pace::kSprint);
        for (float r = 0; r <= 1.0f; r += 0.01f) assert(pace::forRain(r) >= pace::kWalk);
    }
    {  // the log's list of locations without passenger spots
        const std::string saved = file;
        file = R"({"version": 1, "locations": [
            {"name": "Kiosk", "types": ["shop"], "wealth": 1, "stop": {"x": 1, "y": 2.5, "z": 3, "heading": 0}, "pedSpawns": []},
            {"name": "Diner", "types": ["restaurant"], "wealth": 1, "stop": {"x": 9, "y": 9, "z": 9, "heading": 0},
             "pedSpawns": [{"x": 10, "y": 9, "z": 9, "heading": 0}]},
            {"name": "Bench", "types": ["park"], "wealth": 1, "stop": {"x": -4, "y": 0, "z": 1.25, "heading": 0}}]})";
        assert(locations::load());
        assert(locations::withoutSpots() == "2 without passenger spots: Kiosk (1.00, 2.50, 3.00); Bench (-4.00, 0.00, 1.25)");
        file = R"({"version": 1, "locations": [{"name": "Diner", "types": [], "wealth": 1, "stop": {"x": 9, "y": 9, "z": 9,
            "heading": 0}, "pedSpawns": [{"x": 10, "y": 9, "z": 9, "heading": 0}]}]})";
        assert(locations::load() && locations::withoutSpots().empty());
        file = saved;
        assert(locations::load());
    }
    {  // g-forces: speeding up, braking, a turn, a bump; colours by comfort
        using gforce::Axis;
        gforce::reset();
        game::testInCarMotion = true;
        game::testMotion = {{0, 0, 0}, {0, 1, 0}};  // facing north (+y), still
        const auto run = [](float ax, float ay, float az, int steps) {  // world acceleration, m/s2
            for (int i = 0; i < steps; i++) {
                now += gforce::kSampleMs;
                game::testMotion.velocity.x += ax * 0.05f;
                game::testMotion.velocity.y += ay * 0.05f;
                game::testMotion.velocity.z += az * 0.05f;
                gforce::update();
            }
        };
        gforce::update();
        run(0, 0, 0, 10);
        assert(std::fabs(gforce::history(gforce::Y).back()) < 0.01f && std::fabs(gforce::history(gforce::Z).back() - 1) < 0.01f);
        run(0, 2.94f, 0, 20);  // 0.3 g forward
        assert(std::fabs(gforce::history(gforce::Y).back() - 0.3f) < 0.01f && std::fabs(gforce::history(gforce::X).back()) < 0.01f);
        run(0, -4.9f, 0, 20);  // 0.5 g braking
        assert(std::fabs(gforce::history(gforce::Y).back() + 0.5f) < 0.01f);
        run(1.96f, 0, 0, 20);  // pushed toward the car's right (east, facing north)
        assert(std::fabs(gforce::history(gforce::X).back() - 0.2f) < 0.01f);
        game::testMotion.forward = {1, 0, 0};  // now facing east: the same push is straight ahead
        run(1.96f, 0, 0, 20);
        assert(std::fabs(gforce::history(gforce::Y).back() - 0.2f) < 0.01f && std::fabs(gforce::history(gforce::X).back()) < 0.01f);
        run(0, 0, 2.94f, 20);  // a dip's bottom: heavier
        assert(std::fabs(gforce::history(gforce::Z).back() - 1.3f) < 0.01f);
        assert(gforce::history(gforce::X).size() == static_cast<std::size_t>(gforce::kSamples));  // 5 s kept
        assert(gforce::severity(Axis::X, 0.5f) == 0 && std::fabs(gforce::severity(Axis::Y, -0.7f) - 1) < 0.001f && gforce::severity(Axis::X, 0.9f) == 2);
        assert(gforce::severity(Axis::Z, 1.5f) == 0 && gforce::severity(Axis::Z, 0) == 1);  // the ride score's limits
        assert(gforce::colour(0) == 0x34C759FFu && gforce::colour(1) == 0xFFD60AFFu && gforce::colour(2) == 0xFF3B30FFu);
        game::testInCarMotion = false;
        now += gforce::kSampleMs;
        gforce::update();
        assert(!gforce::recording() && !gforce::history(gforce::X).empty());  // kept, frozen
        gforce::reset();
    }
    {  // area demand profiles (day 0 Sunday .. 6 Saturday)
        using surge::Profile;
        const auto d = [](int day, int hour, Profile p) { return surge::demand(day, hour, p, 0); };
        assert(d(6, 1, Profile::NightlifeBeach) > 1.8f);   // Ocean Beach, Saturday 1 am (Friday night)
        assert(d(0, 1, Profile::NightlifeBeach) > 1.8f);   // Sunday 1 am (Saturday night)
        assert(d(2, 1, Profile::NightlifeBeach) < 1.2f);   // Tuesday 1 am: quieter
        assert(d(6, 14, Profile::NightlifeBeach) > d(3, 14, Profile::NightlifeBeach));  // weekend beach day
        assert(d(3, 5, Profile::NightlifeBeach) < 1.0f);
        assert(d(3, 17, Profile::Business) > 1.4f && d(0, 12, Profile::Business) < 1.0f);  // Downtown
        assert(d(6, 9, Profile::Port) > 2.0f && d(3, 22, Profile::Port) < 0.7f);          // cruise Saturday morning
        assert(d(5, 18, Profile::Airport) > d(3, 13, Profile::Airport));
        assert(d(5, 20, Profile::Cultural) > 1.3f);                                          // Little Cuba, Friday dinner
        for (int day = 0; day < 7; day++)
            for (int h = 0; h < 24; h++) assert(d(day, h, Profile::Rural) < 1.0f);           // never surges on its own
        // Weekend evenings: Friday to Sunday, 7 pm to midnight, busy nearly everywhere.
        for (int day = 0; day < 7; day++)
            for (int h = 0; h < 24; h++)
                assert(surge::weekendEvening(day, h) == ((day == 5 || day == 6 || day == 0) && h >= 19));
        for (const int day : {5, 6, 0})
            for (int h = 19; h < 24; h++)
                for (int i = 0; i < static_cast<int>(Profile::Rural); i++) {
                    const auto p = static_cast<Profile>(i);
                    if (p != Profile::Airport && p != Profile::Port) assert(d(day, h, p) > 1.0f);
                }
        assert(std::fabs(d(5, 20, Profile::Generic) - 1.3f) < 0.001f && d(4, 20, Profile::Generic) == 1.0f);
        assert(d(0, 22, Profile::Port) < 0.7f);
        {  // the busy time Home tells of, and that its place does surge then
            using surge::Event;
            const auto at = [](int day, int hour, bool fine = true) { return surge::eventAt(day, hour, fine); };
            assert(at(6, 9) == Event::CruiseDay && at(6, 10) == Event::BeachDay && at(6, 15) == Event::BeachDay);
            assert(at(6, 16) == Event::None && at(6, 11, false) == Event::CruiseDay && at(6, 12, false) == Event::None);
            assert(at(0, 6) == Event::AirportRush && at(0, 16) == Event::AirportRush && at(0, 19) == Event::WeekendEvening);
            assert(at(5, 6) == Event::AirportRush && at(5, 7) == Event::RushHour && at(5, 9) == Event::AirportRush);
            assert(at(5, 16) == Event::AirportRush && at(5, 18) == Event::RushHour && at(5, 20) == Event::WeekendEvening);
            assert(at(3, 8) == Event::RushHour && at(3, 9) == Event::None && at(3, 12) == Event::None && at(3, 17) == Event::RushHour);
            for (int day = 0; day < 7; day++)
                for (int h = 0; h < 24; h++) {
                    const Event e = at(day, h);
                    if (e == Event::BeachDay) assert(d(day, h, Profile::NightlifeBeach) > 1.25f && d(day, h, Profile::QuietBeach) > 1.1f);
                    if (e == Event::CruiseDay) assert(d(day, h, Profile::Port) > 1.9f);
                    if (e == Event::RushHour) assert(d(day, h, Profile::Business) > 1.3f && d(day, h, Profile::Generic) >= 1.5f);
                    if (e == Event::AirportRush) assert(d(day, h, Profile::Airport) > 1.6f);
                }
            assert(surge::beachWeather("Extrasunny", 0) && surge::beachWeather("0x1234ABCD", 0) && surge::beachWeather("Clouds", 0.05f));
            assert(!surge::beachWeather("Clear", 0.5f) && !surge::beachWeather("Clear > Rain 42%", 0) && !surge::beachWeather("Foggy", 0));
        }
        // A club on a big night adds to its area; rain adds on top.
        const auto club = categories::parse("Club");
        assert(surge::demand(6, 1, Profile::Arts, club) > d(6, 1, Profile::Arts));
        assert(surge::demand(3, 12, Profile::Rural, 0, 1.0f) > d(3, 12, Profile::Rural) + 0.5f);
        // Which area is which.
        assert(areas::profileAt(1812.157f, 164.558f) == Profile::NightlifeBeach);  // an Ocean Beach pharmacy
        assert(areas::profileAt(-1146.3f, 77.1f) == Profile::Cultural);           // Little Cuba
        assert(areas::profileAt(-2762.5f, -3391.8f) == Profile::Suburban);        // Hamlet
        assert(areas::profileAt(90000, 90000) == Profile::Generic);
        // The wobble: within 1 +- SurgeNoise, smooth, different for each area, gone at 0.
        {
            surge::setNoise(0.2f);
            float lo = 9, hi = 0, last = surge::wobble(Profile::NightlifeBeach, 0), jump = 0;
            double sum = 0;
            int differ = 0, n = 0;
            for (std::uint64_t ms = 0; ms < 3600000; ms += 1000, n++) {
                const float w = surge::wobble(Profile::NightlifeBeach, ms);
                lo = std::min(lo, w), hi = std::max(hi, w), sum += w;
                jump = std::max(jump, std::fabs(w - last));
                last = w;
                differ += std::fabs(w - surge::wobble(Profile::Business, ms)) > 0.02f;
            }
            assert(lo >= 0.8f - 1e-4f && hi <= 1.2f + 1e-4f);  // within 20% either way
            assert(hi - lo > 0.15f);                            // and it does move, over an hour
            assert(jump < 0.01f);                               // smoothly: under 1% a second
            assert(std::fabs(sum / n - 1) < 0.05);              // around 1 on average
            assert(differ > n / 2);                             // each area on its own
            surge::setNoise(0);
            assert(surge::wobble(Profile::NightlifeBeach, 123456) == 1.0f);
            surge::setNoise(surge::kDefaultNoise);
        }
        // The wait for the next request: shorter when busy.
        for (int i = 0; i < 500; i++) {
            const auto normal = dispatch::nextFareWaitMs(1), busy = dispatch::nextFareWaitMs(1.5f), packed = dispatch::nextFareWaitMs(2.2f);
            assert(normal >= 3000 && normal <= 20000);
            assert(busy >= 2375 && busy <= 12500);
            assert(packed >= 2000 && packed <= 8000);
        }
    }
    {  // airline and cruise terminals pair only with hotels, homes (and offices, for airlines)
        const auto at = [](const char* name, const char* type, float x) {
            return locations::Location{name, {type}, 1, {{x, 0, 20}, 0}, {{{x + 3, 0, 20}, 0}}};
        };
        const std::vector<locations::Location> set = {
            at("Arrivals", "airportarrival", 0), at("Departures", "Airport Departure", 600), at("Pier", "cruise", 1200),
            at("Hotel", "hotel", 1800), at("Flat", "apartment", 2400), at("House", "house", 3000), at("Office", "office", 3600),
            at("Diner", "restaurant", 4200), at("Bar", "bar", 4800), at("Jet", "airportprivate", 5400), at("Motel", "motel", 6000)};
        const dispatch::Index index(set);
        std::set<std::string> fromAirport, fromCruise, fromDiner, fromOffice;
        for (int i = 0; i < 400; i++) {
            for (int hour : {3, 9, 13, 19}) {
                if (auto t = dispatch::destination(index, set[0], hour)) fromAirport.insert(t->name);
                if (auto t = dispatch::destination(index, set[2], hour)) fromCruise.insert(t->name);
                if (auto t = dispatch::destination(index, set[7], hour)) fromDiner.insert(t->name);
                if (auto t = dispatch::destination(index, set[6], hour)) fromOffice.insert(t->name);
            }
        }
        for (const auto& n : fromAirport) assert(n == "Hotel" || n == "Flat" || n == "House" || n == "Office" || n == "Motel");
        assert(fromAirport.size() == 5);
        for (const auto& n : fromCruise) assert(n == "Hotel" || n == "Flat" || n == "House" || n == "Motel");
        assert(fromCruise.size() == 4);
        for (const auto& n : fromDiner) assert(n != "Arrivals" && n != "Departures" && n != "Pier");  // a diner: no terminal
        assert(fromDiner.count("Jet"));   // a private airfield isn't an airline terminal
        assert(!fromOffice.count("Pier") && fromOffice.count("Departures"));  // an office: the airport, not the cruise
        const std::vector<locations::Location> lonely = {at("Arrivals", "airportarrival", 0), at("Diner", "restaurant", 900)};
        assert(!dispatch::destination(lonely, lonely[0], 12));  // nowhere it may go
    }
    {  // the ride score: incidents, crashes, the other parts
        namespace rs = ridescore;
        std::uint64_t t = 1000000;
        const rs::Score& s = rs::score();
        const auto drive = [&](float secs, float x, float y, float z = 1, float speed = 15) {
            for (int i = 0; i < static_cast<int>(std::lround(secs * 20)); i++) rs::collision(t += 50, 0), rs::sample(t, x, y, z, speed);
        };
        const auto near = [](float a, float b) { return std::fabs(a - b) < 0.05f; };
        rs::setSensitivity(1, 1);
        rs::start();
        drive(60, 0.45f, 0);  // under the limit
        drive(0.3f, 0, -0.95f), drive(5, 0, 0);  // a twitch
        assert(s.driving == 0 && s.earned == 0);
        drive(1, 0, -0.6f);  // firm
        assert(near(s.driving, 2) && s.incidents[0] == 1 && s.last == "Firm braking -2");
        drive(0.5f, 0, -0.8f);  // the same incident gets harder: only the difference
        assert(near(s.driving, 4) && s.incidents[0] == 0 && s.incidents[1] == 1);
        drive(5, 0, 0);  // 1 s of calm ends it, then 4 s earn 1 point
        assert(near(s.driving, 3));
        drive(20, 0, 0, 1, 0);  // standing still earns nothing
        assert(near(s.driving, 3));
        drive(100, 0, 0);
        assert(s.driving == 0 && near(s.earned, 4));
        rs::start();
        drive(7, 0.95f, 0);  // charged again every 3 s: three times
        assert(near(s.driving, 21) && s.incidents[2] == 3 && s.last == "Violent cornering -7");
        drive(60, 0.95f, 0);
        assert(s.driving == 35);  // the most
        rs::start();
        drive(1, 0, 0), drive(0.05f, 0, 0, 2.2f), drive(2, 0, 0);  // one sample of a jolt: free
        assert(s.driving == 0);
        drive(0.15f, 0, 0, 2.2f);  // a landing
        assert(near(s.driving, 4));
        // Crashes: several readings, one price; the braking before it given back, the jolt after it not counted.
        rs::start();
        drive(5, 0, 0), drive(0.6f, 0, -0.95f);
        assert(near(s.driving, 7));
        rs::collision(t += 20, 3000);
        assert(s.driving == 0 && s.crashes == 5 && s.incidents[2] == 0);
        rs::collision(t += 20, 30000), rs::collision(t += 20, 8000);
        assert(s.crashes == 32 && s.last == "Bad crash -32");
        drive(1.4f, 2, -3), drive(100, 0, 0);
        assert(s.driving == 0 && s.crashes == 32 && s.hits[3] == 1);  // never earned back
        rs::collision(t += 20, 150);  // a scrape
        drive(2, 0, 0);
        assert(s.crashes == 32 && s.hits[0] == 1);
        for (int i = 0; i < 2; i++) rs::collision(t += 20, 60000), drive(2, 0, 0);
        assert(s.crashes == 70 && s.hits[4] == 2);  // the most
        rs::start();
        drive(3, 0, 0, 1, 0);
        rs::collision(t += 20, 12000);  // hit while stopped, shoved along: free
        drive(3, 0, 0, 1, 6);
        assert(s.crashes == 0 && s.excused == 1);
        rs::collision(t += 20, 12000);
        assert(rs::worstHit() == 0);  // the excused one doesn't count
        rs::stop();  // a crash still open is counted
        assert(s.crashes == 18 && s.hits[2] == 1 && rs::worstHit() == 2);
        rs::collision(t += 20, 60000), drive(3, 2, 0);
        assert(s.crashes == 18 && s.driving == 0);  // stopped: not counted
        rs::setSensitivity(0.5f, 0);  // each on its own
        rs::start();
        drive(1, 0, -0.95f);
        assert(near(s.driving, 3.5f));
        drive(3, 0, 0);
        rs::collision(t += 20, 60000);
        assert(s.crashes == 0);
        rs::setSensitivity(1, 1);
        assert(rs::late(100, 100) == 0 && rs::late(150, 100) == 12.5f && rs::late(900, 100) == 25);
        {  // held up in traffic: a sixth of the time counts
            using heldup::Why;
            assert(heldup::forgiven(60000) == 50000 && heldup::forgiven(0) == 0);
            bool standing = false;
            assert(!heldup::stands(1.5f, standing) && heldup::stands(0.5f, standing) && heldup::stands(1.5f, standing) && !heldup::stands(2.5f, standing));
            const game::Position me{100, 100, 10}, north{0, 1, 0};
            const auto why = [&](std::vector<game::NearCar> cars, game::Light light = game::Light::Unknown) { return heldup::look(me, north, cars, light); };
            const auto car = [](float side, float ahead, float speed = 0, bool red = false, float y = 1, float up = 0) {
                return game::NearCar{{100 + side, 100 + ahead, 10 + up}, {0, y, 0}, speed, red};
            };
            assert(why({}) == Why::No && why({}, game::Light::Green) == Why::No);
            assert(why({}, game::Light::Red) == Why::RedLight && why({}, game::Light::Amber) == Why::RedLight);
            assert(why({car(0, 8)}) == Why::CarAhead && why({car(1, 8, 2)}, game::Light::Green) == Why::CarAhead);
            assert(why({car(0, 8, 5)}) == Why::No);         // it drives off
            assert(why({car(0, 20)}) == Why::No && why({car(0, -6)}) == Why::No && why({car(3, 8)}) == Why::No);  // far, behind, beside
            assert(why({car(0, 8, 0, false, 1, 6)}) == Why::No);  // on a bridge
            assert(why({car(0, 8, 2, false, -1)}) == Why::No);    // oncoming
            assert(why({car(0, -7, 0, true)}) == Why::RedLight);  // the driver behind waits for the light too
            assert(why({car(3.5f, 0, 0, true)}) == Why::RedLight && why({car(3.5f, 0, 0, true)}, game::Light::Green) == Why::No);
        }
        assert(rs::wait(180000) == 0 && near(rs::wait(390000), 7.5f) && rs::wait(900000) == 15);
        assert(rs::dropOff(8) == 0 && rs::dropOff(75) == 10 && rs::car(1) == 0 && rs::car(0) == 20);
        assert(rs::stars(85) == 5 && rs::stars(84.9f) == 4 && rs::stars(50) == 3 && rs::stars(30) == 2 && rs::stars(0) == 1);
        rs::Parts p;
        assert(p.total() == 100);
        p.crashes = 70, p.driving = 35;
        assert(p.total() == 0);
        p = {4.4f, 5, 2.6f, 0, 0, 0};  // whole points: what is shown adds up
        assert(p.rounded().driving == 4 && p.rounded().late == 3 && p.rounded().total() == 88);
        rs::stop();
    }
    {  // areas from the game's region outlines (built in): each region's own point (ViceHook's place list) lies in it
        assert(regions::count() == 92);
        auto a = regions::areaAt(-1146.3f, 77.1f);  // Little Cuba's point
        assert(a.neighbourhood == "Little Cuba" && a.city == "Vice City" && a.county == "Vice-Dale County");
        assert(regions::line(a) == "Little Cuba, Vice City");
        a = regions::areaAt(1812.157f, 164.558f);  // a pharmacy in Ocean Beach
        assert(regions::line(a) == "Ocean Beach, Vice Beach");
        a = regions::areaAt(-2762.5f, -3391.8f);  // Hamlet's point: a town, no named neighbourhood
        assert(a.neighbourhood.empty() && regions::line(a) == "Hamlet");
        assert(regions::line(regions::Area{"", "", "Kelly County"}) == "Kelly County");  // neither: the county
        assert(regions::line(regions::Area{"Downtown", "", "Vice-Dale County"}) == "Downtown");
        assert(regions::line(regions::Area{"port vc", "Vice City", "Vice-Dale County"}) == "Port Vice City, Vice City");  // shown by its proper name
        assert(regions::line(regions::areaAt(90000, 90000)).empty());
        // a district of our own inside Little Cuba, then a smaller one in that, then one in no region at all
        assert(regions::areaAt(-1146.3f, 77.1f).around.empty());
        const auto keep = regions::custom();
        const auto square = [](float x, float y, float r) {
            return std::vector<std::array<float, 2>>{{{x - r, y - r}}, {{x + r, y - r}}, {{x + r, y + r}}, {{x - r, y + r}}};
        };
        regions::custom() = {{"Lake Bonner", "", square(-1146.3f, 77.1f, 50)}};
        a = regions::areaAt(-1146.3f, 77.1f);
        assert(regions::line(a) == "Lake Bonner, Vice City" && a.around == "Little Cuba");
        assert(areas::profileOf(a) == surge::Profile::Cultural);  // no type: Little Cuba's
        assert(regions::areaAt(-1146.3f, 130).neighbourhood == "Little Cuba");  // just outside it
        regions::custom()[0].type = "suburban";
        assert(areas::profileOf(a) == surge::Profile::Suburban);
        regions::custom().push_back({"Gatehouse", "", square(-1146.3f, 77.1f, 10)});
        a = regions::areaAt(-1146.3f, 77.1f);
        assert(a.neighbourhood == "Gatehouse" && a.around == "Little Cuba");
        regions::custom().push_back({"Far Out", "Nightlife beach", square(90000, 90000, 100)});
        assert(regions::line(regions::areaAt(90000, 90000)) == "Far Out");
        float mx = 0, my = 0;
        assert(regions::centre("Far Out", mx, my) && std::fabs(mx - 90000) < 1 && std::fabs(my - 90000) < 1);
        const auto zones = areas::surgingNear(5, 23, 0, 0, 90000, 90000, 3, 3000, 3.5f);  // Friday night
        assert(zones.size() == 1 && zones[0].name == "Far Out");
        regions::custom() = keep;
        // the districts built in: Catalan Island, in Vice Beach (the game's Catalan Key is another place, 2.5 km south)
        a = regions::areaAt(200, 1181);
        assert(regions::line(a) == "Catalan Island, Vice Beach" && areas::profileOf(a) == surge::Profile::Residential);
        assert(regions::line(regions::areaAt(544, 1255)) == "Vespucci Island, Vice Beach");
        assert(regions::line(regions::areaAt(899, 1346)) == "Casanova Island, Vice Beach");
        a = regions::areaAt(1590, 1765);  // in the game's Washington Beach, a smaller district wins
        assert(regions::line(a) == "Oldby Island, Vice Beach" && a.around == "Washington Beach");
        assert(areas::profileOf(a) == surge::Profile::Residential);
        assert(regions::line(regions::areaAt(455, 1070)) == "Vice Beach");  // the water between Catalan and Vespucci Island
        assert(regions::centre("Catalan Key", mx, my) && regions::areaAt(mx, my).neighbourhood == "Catalan Key");
        // streets: the first and last road of the table, one with an accent, one it doesn't have, none
        assert(streets::name(0x00352E82u) == "Caravel Ct" && streets::name(0x0070DF99u) == "NE 2nd St");
        assert(streets::name(std::prev(std::end(street_names::kRoads))->code) == std::prev(std::end(street_names::kRoads))->name);
        assert(streets::name(0xC07F3CC3u) == "Calle Para\xc3\xadso");
        assert(streets::name(0x00000001u) == "0x00000001" && streets::name(0) == "none");
        // on the panels: in front of the area, never a code, the crossing when that is all there is
        assert(streets::inFront(0x0070DF99u, 0x00352E82u, "Ocean Beach, Vice Beach") == "NE 2nd St, Ocean Beach, Vice Beach");
        assert(streets::inFront(0, 0x00352E82u, "Hamlet") == "Caravel Ct, Hamlet" && streets::inFront(0x0070DF99u, 0, "") == "NE 2nd St");
        assert(streets::inFront(1, 0, "Hamlet") == "Hamlet" && streets::inFront(0, 0, "Hamlet") == "Hamlet" && streets::inFront(0, 0, "").empty());
        assert(std::size(street_names::kRoads) == 409 &&
               std::is_sorted(std::begin(street_names::kRoads), std::end(street_names::kRoads),
                              [](const street_names::Road& x, const street_names::Road& y) { return x.code < y.code; }));
    }
    {  // road distance: the fare from the driving distance itself; the straight line x RouteFactor without one
        fare::Rates r;
        r.routeFactor = 1.5f;
        assert(fare::quoteRoad(1500, r).price == fare::quote(1000, r).price);
        assert(fare::quoteRoad(2000, r).price > fare::quote(1000, r).price);
    }
    {  // surge pricing
        using categories::Category;
        const auto club = categories::bit(Category::Bar), home = categories::bit(Category::Residential);
        assert(surge::demand(3, 12, home) == 1.0f);                     // Wednesday noon: normal
        assert(surge::demand(3, 17, home) > 1.5f);                      // weekday evening rush
        assert(surge::demand(3, 8, home) > 1.4f);                       // morning rush
        assert(surge::demand(0, 8, home) == 1.0f);                      // Sunday morning: no commute
        assert(surge::demand(6, 1, club) > surge::demand(6, 1, home));  // Friday night, at a club
        assert(surge::demand(6, 1, home) > 1.5f && surge::demand(2, 1, home) == 1.0f);
        assert(surge::demand(3, 12, categories::bit(Category::AirportArrive)) > 1.0f);
        assert(surge::demand(3, 12, home, 0.1f) == 1.0f && surge::demand(3, 12, home, 0.05f) == 1.0f);  // light rain
        assert(surge::demand(3, 12, home, 0.55f) > 1.25f && surge::demand(3, 12, home, 0.55f) < 1.35f);  // +0.3
        assert(std::fabs(surge::demand(3, 12, home, 1.0f) - 1.6f) < 0.001f);                          // pouring
        assert(surge::demand(3, 17, home, 1.0f) > surge::demand(3, 17, home));  // adds to the rush hour
        assert(surge::demand(3, 12, home, 7.0f) == surge::demand(3, 12, home, 1.0f));  // out of range: capped
        int surged = 0, quietSurged = 0;
        for (int i = 0; i < 3000; i++) {
            const float m = surge::multiplier(surge::demand(3, 17, home), 2.5f);
            assert(m == 1.0f || (m >= 1.1f && m <= 2.5f));
            assert(std::fabs(m * 10 - std::round(m * 10)) < 1e-3f);  // steps of 0.1
            surged += m > 1.0f;
            quietSurged += surge::multiplier(1.0f, 2.5f) > 1.0f;
            assert(surge::multiplier(3.0f, 1.5f) <= 1.5f);
        }
        assert(surged > 1500 && quietSurged > 50 && quietSurged < 400);
        assert(surge::surcharge(20, 1.0f) == 0 && surge::surcharge(20, 1.5f) == 10);
        fare::Quote q{20, 1000, 7, {}};
        assert(fare::settle(q, 1, 1) == 27);  // fare + surge
        {  // flat fees: once each, either end; cruise is a port, not an airport
            using V = std::vector<std::string>;
            assert(fare::fees(V{"Residential"}, V{"Hotel"}).empty());
            auto f = fare::fees(V{"Airport Arrival"}, V{"Hotel"});
            assert(f.size() == 1 && f[0].label == "Airport fee" && f[0].amount == 5);
            f = fare::fees(V{"airportdeparture"}, V{"AirportPrivate"});
            assert(f.size() == 1);
            f = fare::fees(V{"Hotel"}, V{"cruise"});
            assert(f.size() == 1 && f[0].label == "Port fee");
            f = fare::fees(V{"cruise"}, V{"airportdeparture"});
            assert(f.size() == 2 && f[0].label == "Airport fee" && f[1].label == "Port fee");
            fare::Quote fq = q;
            fq.fees = f;
            assert(fare::settle(fq, 1, 1) == 37);
            assert(fare::settle(fq, 1, 0.5f) == 14 + 10);  // a rough ride: fees still in full
        }
    }
    for (int i = 0; i < 2000; i++) {
        const auto wait = dispatch::nextFareWaitMs();
        assert(wait >= 3000 && wait <= 20000);
    }

    // ---- whole fares, start to payment
    auto loc = [](const char* name, float x, int wealth) {
        return locations::Location{name, {"Residential", "Office", "Restaurant"}, wealth, {{x, 0, 20}, 0},
                                   {{{x + 3, 0, 20}, 0}, {{x + 30, 5, 20}, 0}}};
    };
    {  // a closed clinic is never a pickup or a drop-off
        auto clinic = loc("Clinic", 900, 1);
        clinic.types = {"Clinic"};
        const std::vector<locations::Location> set = {loc("A", 0, 1), clinic, loc("C", 1500, 1)};
        for (int i = 0; i < 300; i++) {
            const auto from = dispatch::pickup(set, {0, 0, 20}, 23);
            assert(from && from->name != "Clinic");
            const auto to = dispatch::destination(set, *from, 23);
            assert(to && to->name != "Clinic");
        }
        bool clinicSeen = false;  // open at noon
        for (int i = 0; i < 300; i++) {
            const auto to = dispatch::destination(set, set[0], 12);
            clinicSeen = clinicSeen || (to && to->name == "Clinic");
        }
        assert(clinicSeen);
    }
    {  // two places with the same name are still two places: a ride between them is fine
        const std::vector<locations::Location> set = {loc("Apartment Building", 0, 1), loc("Apartment Building", 2000, 1)};
        const auto to = dispatch::destination(set, set[0], 12);
        assert(to && to->stop.position.x == 2000);
    }
    {  // one index, many requests; limits spanning many map squares (the grid) give the same answers
        std::vector<locations::Location> set;
        for (int i = 0; i < 400; i++) set.push_back(loc("P", static_cast<float>(i * 37 % 9000), 1));
        const dispatch::Index index(set);
        index.prepare({2000, 2600});
        for (std::size_t i = 0; i < set.size(); i++) {
            bool expect = false;
            for (const auto& o : set) {
                const float d = std::fabs(o.stop.position.x - set[i].stop.position.x);
                expect = expect || (d > 1 && d >= 2000 && d <= 2600);
            }
            assert(index.hasRide(i, {2000, 2600}) == expect);
        }
        for (int i = 0; i < 200; i++) {
            const auto from = dispatch::pickup(index, {0, 0, 20}, 12, {2000, 2600});
            const auto to = dispatch::destination(index, *from, 12, {2000, 2600});
            const float d = std::fabs(to->stop.position.x - from->stop.position.x);
            assert(d >= 2000 && d <= 2600);
        }
    }
    {  // AirportDepartures: the share of rides to departures, among those that could go there
        const auto at = [](const char* name, const char* type, float x) {
            return locations::Location{name, {type}, 1, {{x, 0, 20}, 0}, {{{x + 3, 0, 20}, 0}}};
        };
        std::vector<locations::Location> set = {at("Hotel", "hotel", 0), at("Diner", "restaurant", 100),
                                                at("Near gate", "airportdeparture", 1500), at("Far gate", "airport", 5000),
                                                at("Jet", "airportprivate", 2000), at("Bar", "bar", 1200)};  // the bar: busy at night
        for (int i = 0; i < 60; i++) set.push_back(at("Shop", "shopping", 1000.0f + 50 * static_cast<float>(i)));
        const dispatch::Index index(set);
        const auto share = [&](std::size_t from, int hour, dispatch::Limits limits, int percent, const char* only = nullptr) {
            int flights = 0;
            for (int i = 0; i < 4000; i++) {
                const auto to = dispatch::destination(index, set[from], hour, limits, percent);
                assert(to);
                if (to->name != "Near gate" && to->name != "Far gate") continue;
                assert(!only || to->name == only);
                flights++;
            }
            return static_cast<float>(flights) / 4000;
        };
        assert(share(0, 12, {}, 0) == 0 && share(0, 12, {}, 100) == 1);
        const float some = share(0, 12, {}, 30), plain = share(0, 12, {}, -1);
        assert(some > 0.26f && some < 0.34f);
        assert(plain > 0.01f && plain < 0.07f);                    // 2 of 63 busy places
        assert(share(0, 12, {900, 3000}, 100, "Near gate") == 1);  // only a stop within the limits
        assert(share(0, 12, {2500, 3500}, 100) == 0);              // none within them: never one outside
        assert(share(0, 12, {4500, 0}, 0, "Far gate") == 1);       // nothing else within them
        assert(share(0, 4, {}, 100) == 1 && share(0, 22, {}, 100) == 1 && share(0, 3, {}, 100) == 0);
        assert(share(0, 23, {}, 100) == 0);                        // nobody flies out at night
        assert(share(1, 12, {}, 100) == 0);                        // nor straight from a diner
    }
    {  // a beach day: the share of rides from a beach nearby, and to one
        const auto at = [](const char* name, std::vector<std::string> types, float x) {
            return locations::Location{name, types, 1, {{x, 0, 20}, 0}, {{{x + 3, 0, 20}, 0}}};
        };
        std::vector<locations::Location> set = {at("Hotel", {"hotel"}, 0), at("Beach", {"beach"}, 1500), at("Beach", {"Beach", "park"}, 1700),
                                                at("Sight", {"attraction"}, 1600), at("Gate", {"airportdeparture"}, 2000), at("Park", {"park"}, 900)};
        for (int i = 0; i < 60; i++) set.push_back(at("Shop", {"shopping"}, 100.0f + 50 * static_cast<float>(i)));
        const dispatch::Index index(set);
        const auto near = [](float value, float want) { return std::fabs(value - want) < 0.04f; };
        const auto to = [&](std::size_t from, int hour, dispatch::Limits limits, int attractions, int beaches) {
            int n = 0;
            for (int i = 0; i < 4000; i++) n += dispatch::destination(index, set[from], hour, limits, 0, attractions, beaches)->name == "Beach";
            return static_cast<float>(n) / 4000;
        };
        const auto from = [&](float x, int hour, dispatch::Limits limits, int beaches) {
            int n = 0;
            for (int i = 0; i < 4000; i++) n += dispatch::pickup(index, {x, 0, 20}, hour, limits, beaches)->name == "Beach";
            return static_cast<float>(n) / 4000;
        };
        assert(near(to(6, 12, {}, 40, 25), 0.25f) && near(to(6, 12, {}, 40, -1), 0.03f));
        assert(near(to(0, 12, {}, 40, 25), 0.15f));   // hotel guests: of the 60% who aren't sightseeing
        assert(to(1, 12, {}, 40, 100) < 0.05f);       // from the beach: not to the next one (too near here anyway)
        assert(to(6, 12, {500, 900}, 40, 100) == 0);  // none within the limits
        assert(to(6, 18, {}, 40, 100) == 0);          // nobody goes to the beach in the evening
        assert(from(100, 12, {}, 100) == 1 && near(from(100, 12, {}, 25), 0.25f) && from(100, 12, {}, -1) < 0.05f);
        assert(from(-3000, 12, {}, 100) < 0.1f);      // no beach within reach
        assert(from(100, 22, {}, 100) == 0);          // nor picked up there at night
        assert(from(100, 12, {500, 1000}, 100) == 1 && from(100, 12, {9000, 9999}, 100) < 0.1f);
    }
    {  // HotelAttractions: the share of hotel guests to attractions, after those who fly out
        const auto at = [](const char* name, std::vector<std::string> types, float x) {
            return locations::Location{name, types, 1, {{x, 0, 20}, 0}, {{{x + 3, 0, 20}, 0}}};
        };
        std::vector<locations::Location> set = {
            at("Hotel", {"restaurant", "hotel"}, 0), at("Resort", {"resort"}, 10), at("Motel", {"motel"}, 20),
            at("Flat", {"apartment"}, 30), at("Next door", {"attraction"}, 200), at("Sight", {"retail", "Attraction"}, 1500),
            at("Far sight", {"attraction", "bar"}, 5000), at("Gate", {"airportdeparture"}, 2000),
            at("Museum", {"museum"}, 1600), at("Bar", {"bar"}, 1200)};
        for (int i = 0; i < 60; i++) set.push_back(at("Shop", {"shopping"}, 1000.0f + 50 * static_cast<float>(i)));
        const dispatch::Index index(set);
        struct Shares { float sights, flights; };
        const auto shares = [&](std::size_t from, int hour, dispatch::Limits limits, int departures, int attractions) {
            int sights = 0, flights = 0;
            for (int i = 0; i < 4000; i++) {
                const auto to = dispatch::destination(index, set[from], hour, limits, departures, attractions);
                assert(to && to->name != "Next door");  // too near
                if (to->name == "Far sight") assert(limits.maximum <= 0 || limits.maximum >= 5000);
                sights += to->name == "Sight" || to->name == "Far sight", flights += to->name == "Gate";
            }
            return Shares{static_cast<float>(sights) / 4000, static_cast<float>(flights) / 4000};
        };
        const auto near = [](float value, float want) { return std::fabs(value - want) < 0.04f; };
        for (std::size_t guest : {0, 1, 2}) assert(shares(guest, 12, {}, 0, 100).sights == 1);
        assert(shares(0, 12, {}, 0, 0).sights == 0);
        const Shares both = shares(0, 12, {}, 15, 40);
        assert(near(both.flights, 0.15f) && near(both.sights, 0.34f));  // 40% of the 85% who stay
        assert(shares(0, 12, {}, 100, 100).flights == 1);               // the airport goes first
        assert(near(shares(0, 12, {}, 0, -1).sights, 0.03f));           // empty: 2 of some 63 places
        assert(near(shares(3, 12, {}, 0, 100).sights, 0.03f));          // from a home: as before
        assert(shares(0, 12, {900, 3000}, 0, 100).sights == 1);         // within the limits
        assert(shares(0, 12, {2500, 3500}, 0, 100).sights == 0);        // none within them: never one outside
        assert(shares(0, 6, {}, 0, 100).sights == 1 && shares(0, 23, {}, 0, 100).sights == 1);
        assert(shares(0, 4, {}, 0, 100).sights < 0.6f);  // at night no magnet: the bar at the far one is as good as any
    }
    {  // fare length limits (MinDistance / MaxDistance)
        const std::vector<locations::Location> set = {loc("A", 0, 1), loc("B", 500, 1), loc("C", 1500, 1), loc("D", 3000, 1)};
        const game::Position near{0, 0, 20};
        for (int i = 0; i < 300; i++) {
            const dispatch::Limits longOnly{2600, 0};  // only A-D fits
            const auto from = dispatch::pickup(set, near, 12, longOnly);
            assert(from && (from->name == "A" || from->name == "D"));
            const auto to = dispatch::destination(set, *from, 12, longOnly);
            assert(to && to->name == (from->name == "A" ? "D" : "A"));
            const dispatch::Limits band{900, 1100};  // only B-C (1000 m)
            const auto f2 = dispatch::pickup(set, near, 12, band);
            assert(f2 && (f2->name == "B" || f2->name == "C"));
            const auto t2 = dispatch::destination(set, *f2, 12, band);
            assert(t2 && t2->name == (f2->name == "B" ? "C" : "B"));
            const dispatch::Limits none{99999, 0};  // nothing fits: the usual choice
            const auto f3 = dispatch::pickup(set, near, 12, none);
            assert(f3 && dispatch::destination(set, *f3, 12, none));
        }
    }

    file = R"({"locations": []})";
    mod::start();
    assert(locations::add(loc("Alpha", 0, 1)) && locations::add(loc("Beta", 1000, 2)) && locations::add(loc("Gamma", 2000, 0)));

    auto frame = [](int ms) {
        now += static_cast<std::uint64_t>(ms);
        drawn.clear();
        drawnAt.clear();
        boxes.clear();
        titles.clear();
        mod::spawnTick();
        mod::tick();
        chargesInOrder(drawn), chargesInOrder(game::onPhone);
    };
    auto shows = [](const char* t) { for (auto& l : drawn) if (l.find(t) != std::string::npos) return true; return false; };
    using S = mission::Stage;
    bool autoAccept = true;  // a request offered is accepted (the mission key) while waiting for a stage
    auto until = [&](S s) {
        for (int i = 0; i < 600 && mission::stage() != s; i++) {
            if (autoAccept && mission::requestUp()) { press(game::Input::MissionKey); continue; }
            frame(100);
        }
        if (mission::stage() != s) std::fprintf(stderr, "stuck in %s, wanted %s\n", mission::name(mission::stage()), mission::name(s));
        assert(mission::stage() == s);
    };
    auto stopOf = [&](const std::string& n) {
        for (auto& l : locations::all()) if (l.name == n) return l.stop.position;
        assert(false);
        return game::Position{};
    };
    // The panel's pickup and destination rows.
    auto named = [&](bool second) {
        std::vector<std::string> found;
        for (auto& t : drawn)
            for (auto& l : locations::all())
                if (t == l.name && std::find(found.begin(), found.end(), t) == found.end()) found.push_back(t);
        assert(found.size() >= 2);
        return found[second ? 1 : 0];
    };

    driving = false;
    press(I::MissionKey);
    assert(!mission::active());  // on foot
    driving = true;
    seats = 1;
    press(I::MissionKey);
    assert(!mission::active());  // too few seats
    seats = 3;
    const auto refusedFor = [&](const char* why) {
        notes.clear();
        press(I::MissionKey);
        assert(!mission::active() && !notes.empty() && notes.back().find(why) != std::string::npos);
    };
    doors = 3;  // four seats, two doors
    refusedFor("rear doors");
    doors = 15, doorBones = 3;  // the model's bones win over the door list (the '85 Sentinel)
    refusedFor("rear doors");
    doorBones = 0;
    atWheel = false;
    refusedFor("driver's seat");
    atWheel = true;
    companion = true;
    refusedFor("companion");
    companion = false;
    seatTaken = true;
    refusedFor("already in your car");
    seatTaken = false;
    for (const unsigned suits : {0u, 11u, 19u}) {  // an open car, a van with one sliding door (a rear or a middle one)
        doors = suits & 15u, doorBones = suits;
        press(I::MissionKey);
        assert(mission::active());
        press(I::MissionKey);
        assert(!mission::active());
    }
    doors = 15, doorBones = 0;
    {  // in a shift: no request comes while the car doesn't suit, one does once it does, and accepting asks again
        press(I::MissionKey);
        assert(mission::active());
        doors = 3;
        for (int i = 0; i < 600; i++) frame(100);
        assert(!mission::requestUp());
        const auto headline = [&](const char* t) { frame(100), frame(300); return std::find(drawn.begin(), drawn.end(), t) != drawn.end(); };
        assert(headline("Car needs rear doors"));  // whole, not cut short
        doors = 15, atWheel = false;
        assert(headline("Get in the driver's seat"));
        atWheel = true, companion = true;
        assert(headline("Leave your companion"));
        companion = false, seatTaken = true;
        assert(headline("Empty your car first"));
        seatTaken = false, seats = 1;
        assert(headline("Car needs 4 seats"));
        seats = 3;
        doors = 15;
        for (int i = 0; i < 600 && !mission::requestUp(); i++) frame(100);
        assert(mission::requestUp());
        companion = true;
        notes.clear();
        press(I::MissionKey);
        assert(!notes.empty() && notes.back().find("companion") != std::string::npos && mission::requestUp());
        companion = false;
        press(I::MissionKey);  // accepted
        press(I::MissionKey);  // logged off
        assert(!mission::active());
    }

    {  // whether and when a conversation begins
        using namespace talkplan;
        const Tuning& t = tuning;
        assert(make(50, 51, 0, t.storyMs, 600000).state == State::None && make(50, 50, 0, t.storyMs, 600000).state == State::Planned);
        assert(make(50, 1, 0, t.storyMs, 600000).at == t.from && make(50, 1, 1, t.storyMs, 600000).at == t.to);
        const Plan tight = make(50, 1, 1, 55000, 60000);  // only just long enough: right away
        assert(tight.state == State::Planned && tight.at < 0.09f && tight.at > 0.07f);
        assert(make(50, 1, 0, 55000, 50000).state == State::None && make(50, 1, 0, 55000, 0).state == State::None);
        Plan p = make(50, 1, 0.5f, 55000, 300000);
        assert(!due(p, 0.1f, 270000, 60000) && p.note == "at 25% of the way, now 10%");
        assert(!due(p, 0.3f, 210000, 9000) && p.note.find("waiting for calm") != std::string::npos);
        Plan late = p, early = p;
        assert(due(p, 0.3f, 210000, 10000) && p.state == State::Begun && !due(p, 0.4f, 200000, 60000));
        assert(!due(late, 0.8f, 40000, 5000) && late.note == "skipped: no calm moment in time" && late.state == State::None);
        assert(!due(early, 0.2f, 40000, 60000) && early.note == "skipped: too little drive left");
    }
    // The rides below: always one, right away, but for the one that says otherwise.
    const talkplan::Tuning always{100, 100, 0, 0, 0, 0, 0, 0}, quarter{100, 100, 0.25f, 0.25f, 1000, 1000, 1000, 10000};
    talkplan::tuning = always;
    int waitedFor = 0;
    int parties = 0, talks = 0, talksShown = 0, talksQuiet = 0, called = 0;
    const auto truthy = [](const char* key) { return ini.find(std::string(key) + "=1") != std::string::npos; };
    int ridesSeen = 0, passengersSeen = 0, hellosHeard = 0, byesHeard = 0;
    std::map<std::string, int> remarksHeard;
    int driverByes = 0;
    std::function<void()> driverCheck;
    const auto seconds = [&](const char* label) {  // the figure drawn after the row's label: "1:05 ..."
        frame(100);
        for (std::size_t i = 0; i + 1 < drawn.size(); i++)
            if (drawn[i] == label)
                for (std::size_t j = i + 1; j < drawn.size() && j < i + 4; j++) {
                    int m, s;
                    if (std::sscanf(drawn[j].c_str(), "%d:%d", &m, &s) == 2) return m * 60 + s;
                }
        assert(false);
        return 0;
    };
    auto ride = [&](bool makeDump) {
        const std::uint64_t first = nextPed;
        const auto notesBefore = static_cast<std::ptrdiff_t>(notes.size());
        for (int i = 0; i < 30 && remarks::any(); i++) frame(100);
        if (driverCheck) driverCheck(), driverCheck = nullptr;
        const std::size_t spokenBefore = game::remarksSaid.size();  // the hellos, once seated
        const std::size_t driverBefore = game::driverSaid.size();
        std::vector<std::uint64_t> party;
        here = {300, 300, 20};
        until(S::DrivingToPickup);
        frame(100);
        const std::string from = named(false), to = named(true);
        assert(from != to);
        here = stopOf(from);
        here.x -= 100;
        frame(100);
        frame(100);
        frame(100);
        const int chimes = pickupSounds;
        for (const float level : {6.7f, -6.7f}) {  // right over or under it (departures over arrivals), even standing still
            here = stopOf(from);
            here.z += level;
            for (int i = 0; i < 20; i++) frame(100);
            assert(mission::stage() == S::DrivingToPickup && pickupSounds == chimes && !game::lights.on);
        }
        here = stopOf(from);
        here.z += 3;  // a slope, or a height saved a little off
        if (makeDump) {  // the pickup wait at a red light: 60 s held up count as 10
            const auto wait = [&] { for (int i = 0; i < 600; i++) frame(100); };
            const auto about = [](int a, int b) { return std::abs(a - b) <= 1; };
            const game::Position there = here;
            here.x += 500;  // still on the way
            assert(mission::stage() == S::DrivingToPickup);
            game::testInCarMotion = true;
            game::testMotion.velocity = {0, 0, 0};
            const int waited = seconds("Pickup wait");
            game::testLight = game::Light::Red;
            wait();
            assert(about(seconds("Pickup wait"), waited + 10) && about(seconds("Held up"), 60));
            game::testLight = game::Light::Green;
            wait();
            assert(about(seconds("Pickup wait"), waited + 70) && mission::stage() == S::DrivingToPickup);
            game::testLight = game::Light::Unknown;
            game::testInCarMotion = false;
            here = there;
        }
        until(S::StoppingAtPickup);
        assert(pickupSounds == chimes + 1);  // the pickup chime on arriving near the pickup
        here.z = stopOf(from).z + 6.7f;  // past it and up to the other level: stopping there isn't stopping at the pickup
        for (int i = 0; i < 20; i++) frame(100);
        assert(mission::stage() == S::StoppingAtPickup && !game::lights.on);
        here = stopOf(from);
        if (makeDump) { dump = true; frame(100); dump = false; }
        game::worldDoors.clear();  // a locked gate beside the car, where they come to
        game::worldDoors[7].at = {here.x + 5, here.y, here.z};
        until(S::Approaching);  // needs the car to be standing still
        assert(game::worldDoors[7].asked.empty());  // not before they walk
        assert(game::lastPace == pace::kWalk);  // dry: their usual walk
        if (mission::stage() == S::Approaching) {  // a downpour on the way over: they sprint
            static int downpours = 0;
            const bool covered = ++downpours % 4 == 0;  // every fourth time under an awning: they walk
            const float expected = covered ? pace::kWalk : pace::kSprint;
            game::testRain = 0.8f;
            game::testSky = covered ? game::Sky::Covered : downpours % 4 == 2 ? game::Sky::Unknown : game::Sky::Open;
            game::framePace = 0;
            frame(100);
            game::testSky = game::Sky::Open;
            bool walking = false;  // anyone still on their feet (none when fares run without peds)
            for (auto& p : peds) walking = walking || (!p.second.released && !p.second.seated);
            assert(!walking || game::framePace == expected);
            coverChecks += walking && covered;  // the pace is held every tick
            sprintChecks += walking;
            assert(mission::stage() != S::Approaching || game::lastPace == expected);
            game::testRain = 0;
        }
        frame(100);
        party.clear();
        for (auto& p : peds)
            if (p.first >= first && !p.second.released && std::fabs(p.second.born.x - stopOf(from).x) < 40 && std::fabs(p.second.born.y) < 40)
                party.push_back(p.first);
        for (auto a : party)
            for (auto b : party) assert(geometry::distance(peds[a].born, peds[b].born) <= 1.9f);
        int standing = 0;
        for (auto a : party) standing += !peds[a].seated;
        assert(pedBlips == standing);
        if (mission::stage() != S::Driving) until(S::Boarding);  // (the rain frame above may have gone past it)
        const int asksBefore = game::storyAsks, phonesBefore = game::phonesOut;
        const bool planned = !spawnFails && truthy("Debug") && waitedFor < 4;  // these begin at a quarter of the way
        talkplan::tuning = planned ? quarter : always;
        const auto sharing = [&] { frame(1); return static_cast<int>(shows("share 1 story: party scene")); };  // the debug window
        const auto sharedAtPickup = sharing();
        until(S::Driving);
        frame(100);
        for (int i = 0; i < 40; i++) frame(100);  // the longest pause before a hello, and its end
        for (const auto& b : game::worldBags) assert(!std::count(party.begin(), party.end(), b.second.ped));  // none in the car
        assert(game::worldDoors[7].locked);  // locked again now that everyone is in
        gatesOpened += game::worldDoors[7].asked == "ub";
        assert(game::worldDoors[7].asked.empty() || game::worldDoors[7].asked == "ub");
        {  // each passenger: an 80% chance of one hello; nobody speaks with no peds made (virtual passengers)
            const auto said = [&] {
                std::set<std::uint64_t> who;
                for (std::size_t i = spokenBefore; i < game::remarksSaid.size(); i++) {
                    const std::string name = game::remarkName(game::remarksSaid[i].line);
                    assert(name == "greet_friendly" || name == (game::testCharacter == "Lucia" ? "greet_friendly_female" : "greet_friendly_male"));
                    assert(who.insert(game::remarksSaid[i].ped).second);
                    remarksHeard[name]++;
                }
                return static_cast<int>(who.size());
            };
            const int hellos = said();
            assert(game::driverSaid.size() - driverBefore == (party.empty() ? 0u : 1u));  // the driver's own, to one of them
            if (!party.empty()) {
                const auto& d = game::driverSaid.back();
                assert(std::count(party.begin(), party.end(), d.to) && game::fits(remarks::driverHellos(), d.line));
                for (std::size_t i = spokenBefore; i < game::remarksSaid.size(); i++) assert(game::remarksSaid[i].at >= d.at + 1500);  // theirs after it
            }
            assert(hellos <= (spawnFails ? 0 : static_cast<int>(party.size())));
            for (int i = 0; i < 30; i++) frame(100);
            assert(said() == hellos);  // once each at most
            for (int i = 0; i < 5; i++) frame(100);
            if (planned && !party.empty()) {
                assert(game::storyAsks == asksBefore && game::phonesOut == phonesBefore && shows("at 25% of the way, now 0%"));
                const game::Position start = here, end = stopOf(to);
                const auto along = [&](float part) {
                    here = {start.x + (end.x - start.x) * part, start.y + (end.y - start.y) * part, start.z + (end.z - start.z) * part};
                    for (int i = 0; i < 20; i++) frame(100);
                };
                along(0.2f);
                assert(game::storyAsks == asksBefore && game::phonesOut == phonesBefore && shows("now 20%"));
                along(0.3f);
                assert(shows("begun at 30% of the way"));
                here = start;
                for (int i = 0; i < 5; i++) frame(100);
                waitedFor++;
            }
            const bool several = !spawnFails && party.size() >= 2;  // two or more: always a story, right away; alone: never
            const bool alone = !spawnFails && party.size() == 1;  // a phone call
            for (int i = 0; i < 60 && alone && game::phonesOut == phonesBefore; i++) frame(100);  // (it may ring first)
            assert(game::phonesOut == phonesBefore + alone && game::phones.size() == (alone ? 1u : 0u));
            if (several) assert(game::storyAsks > asksBefore);
            if (!several && !alone) assert(game::storyAsks == asksBefore);
            called += alone;
            const auto told = sharing();
            assert(sharedAtPickup == told);  // known before they are in the car
            assert(told == (several && truthy("Debug") ? 1 : 0));  // on screen with Debug=1 only
            assert(!told || (shows("CONVERSATION") && shows("Ryder 1 tells") && shows("Ryder 2 answers") && shows("line ")));
            for (auto n = notes.begin() + notesBefore; n != notes.end(); ++n) assert(n->find("Ryders share") == std::string::npos);  // no message
            (told ? talksShown : talksQuiet) += several;
            talks += several;
            ridesSeen++, passengersSeen += spawnFails ? 0 : static_cast<int>(party.size()), hellosHeard += hellos;
        }
        assert(shows("Drive to the drop off") || shows(" mi"));
        assert(shows("<picked up badge>") && shows("<drop-off badge>") && !shows("<pickup badge>") && !shows("<next drop-off badge>"));
        assert(!shows("Picked up") && shows("Estimated fare") && shows("Wednesday 15:31") && pedBlips == 0);
        assert(shows("PICKUP") && shows("DROP-OFF") && shows("Area"));  // debug window
        {  // the collision natives, raw: a bump, its intensity and a damage source show up
            game::testCollision = {true, game::testIntensity, true, false, false};
            frame(100);
            game::testCollision = {};
            frame(100);
            assert(ridescore::score().riding);
            assert(shows("COLLISION") && shows("Collided now") && shows("vehicle") && shows("Intensity"));
        }
        static bool stepped = false;
        if (!stepped) {  // the first ride: 10 steps of 20 m with passengers count; a 500 m jump (a teleport) doesn't
            stepped = true;
            const game::Position start = here;
            for (int i = 0; i < 10; i++) {
                here.x += 20;
                frame(100);
            }
            here.x += 500;
            frame(100);
            here = start;
            frame(100);
        }
        {  // FrostedPanels=0 (the default, as HDR pictures can't be blurred): no blur; 1: the game blurred behind them
            int before = game::blurs;
            frame(100);
            assert(game::blurs == before);
            ui::setFrosted(true);
            before = game::blurs;
            frame(100);
            assert(game::blurs >= before + 3);  // a cross of three rectangles, leaving the round corners out
            ui::setFrosted(false);
        }
        assert(shows("RATING") && shows("Jason Duval"));  // the record's card in the debug window
        assert(shows("DEMAND HERE") && shows("Total") && shows("Random") && shows("Area type") && shows("Base demand"));  // demand and its parts
        assert(shows("RYDE SCORE") && shows("Rough driving") && shows("Last loss") && shows("Temperament"));  // the ride's score
        if (makeDump) {  // the late timer at a red light: 60 s held up count as 10; not on an open road, nor while driving (one ride
                         // only: late on all of them, the driver is suspended)
            const auto wait = [&] { for (int i = 0; i < 600; i++) frame(100); };
            const auto about = [](int a, int b) { return std::abs(a - b) <= 1; };
            game::testInCarMotion = true;
            game::testMotion.velocity = {0, 0, 0};
            const int late = seconds("Late"), held = seconds("Held up");
            wait();
            assert(about(seconds("Late"), late + 60) && about(seconds("Held up"), held));
            game::testLight = game::Light::Red;
            wait();
            assert(about(seconds("Late"), late + 70) && about(seconds("Held up"), held + 60) && shows("red light, timer slowed"));
            game::testMotion.velocity = {0, 12, 0};
            wait();
            assert(about(seconds("Late"), late + 130) && about(seconds("Held up"), held + 60));
            game::testLight = game::Light::Unknown;
            game::testMotion.velocity = {0, 0, 0};
            game::testInCarMotion = false;
        }
        {  // an end with no street is asked again every few seconds
            const int before = game::streetCalls;
            frame(3500);
            assert((game::streetCalls > before) == !game::testStreet);  // not once both are known
        }
        game::appFocused = true, press(I::PhoneToggle);  // the tile selected: the app opens, on the phone only
        frame(100);
        assert(titles.size() == 1 && game::phoneShowing);
        game::appFocused = false;
        int taken = 0;
        for (auto a : party) {
            assert(peds[a].seated && !(taken & (1 << peds[a].seat)));
            taken |= 1 << peds[a].seat;
        }
        if (party.size() == 2) assert(taken == 6);  // both rear doors
        if (party.size() == 3) assert(taken == 7);
        if (party.size() > 1) parties++;
        now += 20000;
        if (makeDump) { dump = true; frame(100); dump = false; }
        const int completes = completeSounds;
        static int crashes = 0;  // (on a few rides: the points it costs would end in a suspension)
        bool crashed = false;
        if (!spawnFails && crashes < 3) {  // a crash: everyone aboard, each once
            crashes++;
            for (int i = 0; i < 40; i++) frame(100);
            const std::size_t from = game::remarksSaid.size(), driverFrom = game::driverSaid.size();
            ridescore::collision(now, 6000);
            for (int i = 0; i < 60; i++) frame(100);
            crashed = true;
            assert(game::driverSaid.size() == driverFrom + 1 && game::fits(remarks::driverAfterCrash(), game::driverSaid.back().line));
            for (std::size_t i = from; i < game::remarksSaid.size(); i++) assert(game::driverSaid.back().at >= game::remarksSaid[i].at + 1500);
            std::set<std::uint64_t> who;
            for (std::size_t i = from; i < game::remarksSaid.size(); i++) {
                const std::string name = game::remarkName(game::remarksSaid[i].line);
                assert(name == "incoming_reaction" || name == "generic_frightened" || name == "generic_frightened_high");
                who.insert(game::remarksSaid[i].ped);
            }
            assert(who.size() == party.size() && game::remarksSaid.size() == from + party.size());
        }
        const std::size_t spokenAtDropOff = game::remarksSaid.size();
        assert(!game::lights.on && !game::lights.held);  // the pickup's hazards went off as the ryde began
        const int hazardsBefore = game::hazardsOn;
        here = stopOf(to);
        here.z -= 6.7f;  // the level below the drop-off
        for (int i = 0; i < 20; i++) frame(100);
        assert(mission::stage() == S::Driving && completeSounds == completes && !game::lights.on);
        here.z += 6.7f;
        now += 20000;  // the jump back counts as fast
        here.x += 25;  // 25 m off: within the arrival range, the same as the pickup's (was 11 m)
        until(S::StoppingAtDestination);
        assert(completeSounds == completes + 1);  // the ride complete chime on arriving near the drop-off
        const std::size_t before = notes.size();
        const long long paidBefore = paidBuck + paidCash;
        const records::Character had = records::current();
        payments.clear();
        frame(100);
        assert(!game::lights.on);  // jumped here: too fast
        for (int i = 0; i < 4; i++) here.x -= 0.4f, frame(100);  // 4 m/s, about 9 mph: on while still rolling
        assert(mission::stage() == S::StoppingAtDestination && game::lights.on);
        until(S::Leaving);
        frame(1);
        assert(game::phones.empty());  // put away before they get out
        until(S::Standby);
        assert(game::lights.on);  // everyone out: on for 4 s more
        assert(game::hazardsOn == hazardsBefore + 1);  // on once at the drop-off
        assert(paidBuck + paidCash > paidBefore);
        {  // the tip is never split: in the fare's own BuckMe payment, or all of it in cash
            const records::Character& has = records::current();
            const long long fare = has.faresBuckMe - had.faresBuckMe, app = has.tipsBuckMe - had.tipsBuckMe, cash = has.tipsCash - had.tipsCash;
            assert(app == 0 || cash == 0);
            assert(payments.at(0) == std::make_pair(game::Account::BuckMe, fare + app));
            long long inCash = 0;
            for (const auto& [account, dollars] : payments) inCash += account == game::Account::Cash ? dollars : 0;
            assert(inCash == cash);
        }
        assert(completeSounds == completes + 1);  // not again on stopping
        for (std::size_t i = before; i < notes.size(); i++) assert(notes[i].find("fare") == std::string::npos);  // no fare notice
        if (records::current().terminated) return;  // the shift ends here (tested where it is called)
        frame(100);
        assert(game::lights.on);
        for (int i = 0; i < 21; i++) frame(100);  // a goodbye due after the ride is paid is still said
        assert(game::lights.on);  // 2.2 s after the last one is out; off at 4 s, checked after the first ride
        {  // each passenger: an 80% chance of one goodbye as they open the door
            const auto byes = static_cast<int>(game::remarksSaid.size() - spokenAtDropOff);
            const auto fitting = remarks::goodbyes(records::current().recent.back().stars);
            for (std::size_t i = spokenAtDropOff; i < game::remarksSaid.size(); i++) {
                const std::string name = game::remarkName(game::remarksSaid[i].line);
                assert(std::count(fitting.begin(), fitting.end(), name) == 1);
                remarksHeard[name]++;
            }
            assert(byes <= (spawnFails ? 0 : static_cast<int>(party.size())));
            byesHeard += byes;
            const int given = records::current().recent.back().stars;
            const bool good = given != 3 && !party.empty();
            driverByes += good;
            // The driver's own comes after theirs, up to 4 s after the last one is out: looked at as the next ride begins.
            driverCheck = [&, good, given, crashed, party, driverBefore, ended = now] {
                const auto end = std::find_if(game::driverSaid.begin(), game::driverSaid.end(), [&](const auto& d) {
                    return d.at > ended && game::fits(remarks::driverHellos(), d.line);
                });
                const auto count = static_cast<std::size_t>(end - game::driverSaid.begin()) - driverBefore;  // (not those of rides after this one)
                const auto words = static_cast<std::size_t>(std::count_if(game::driverSaid.begin() + static_cast<std::ptrdiff_t>(driverBefore), end,
                                                                          [](const auto& d) { return game::fits(remarks::driverAfterCrash(), d.line); }));
                assert(words >= static_cast<std::size_t>(crashed));
                assert(count == (party.empty() ? 0u : 1u) + good + words && !game::driverOver);
                if (!good) return;
                const auto& d = *(end - 1);
                assert(std::count(party.begin(), party.end(), d.to));
                assert(game::fits(remarks::driverGoodbyes(given, true), d.line));
            };
        }
        // Everyone who got out headed for the same spot at the destination.
        if (!party.empty()) {
            int together = 0;
            for (auto& l : locations::all())
                for (auto& spot : l.pedSpawns) {
                    bool all = l.name == to;
                    for (auto a : party) all = all && geometry::distance(peds[a].at, spot.position) <= 1.9f;
                    together += all;
                }
            assert(together > 0);
        }
    };
    auto letGo = [&] {  // arrive, wait ten seconds, go
        frame(100);
        now += 20100;
        frame(100);
        assert(alive() == 0 && markerCount <= 1);  // the target
    };

    {  // the request panel's fare rows: the fare alone is just "Estimated fare"; with an add-on the parts are listed
        const auto has = [&](const char* t) { return std::find(drawn.begin(), drawn.end(), t) != drawn.end(); };
        ui::RequestPanel r;
        r.charges = {{"Fare", "$52"}};
        r.total = "$52";
        drawn.clear();
        const float plain = ui::requestPanel(r, 0);
        assert(!has("Fare") && has("Estimated fare") && std::count(drawn.begin(), drawn.end(), "$52") == 2);  // the total only (bold draws twice)
        r.charges.push_back({"Airport fee", "$5"});
        r.total = "$57";
        drawn.clear();
        const float withFee = ui::requestPanel(r, 0);
        assert(has("Press M to accept") && has("Press P to decline"));
        r.declineKey.clear();  // no decline key: accept alone
        drawn.clear();
        ui::requestPanel(r, 0);
        assert(has("Press M to accept") && std::none_of(drawn.begin(), drawn.end(), [](const std::string& t) { return t.find("decline") != std::string::npos; }));
        assert(has("Fare") && has("$52") && has("Airport fee") && has("Estimated fare") && has("$57") && withFee > plain);
        drawn.clear();
        hud::View v;  // all the charges there can be, on the driver panel
        v.fare = 52, v.surge = 16, v.premium = 26, v.fees = {{"Airport fee", 5}, {"Port fee", 5}};
        hud::draw(v);
        const auto at = [](const char* t) {
            return std::find_if(drawn.begin(), drawn.end(), [&](const std::string& d) { return d.rfind(t, 0) == 0; }) - drawn.begin();
        };
        assert(at("Fare $52") < at("Premium service charge $26") && at("Premium service charge $26") < at("Airport fee $5"));
        assert(at("Airport fee $5") < at("Port fee $5") && at("Port fee $5") < at("Surge $16") && at("Surge $16") < static_cast<long>(drawn.size()));
        chargesInOrder(drawn);
        drawn.clear();
    }
    assert(!config::Settings().passengerMarkers && !config::Settings().targetMarker);  // chevrons are for those who ask
    ini = "Debug=1\r\nTargetMarker=1\r\nPassengerMarkers=1\r\n";
    mod::start();
    notes.clear();
    press(I::MissionKey);
    assert(mission::active());
    {  // a fare is offered first: the request panel under the driver panel, 15 s to accept with the mission key
        autoAccept = false;
        const int requests = requestSounds, accepted = game::acceptedSounds, logOffs = logOffSounds;
        for (int i = 0; i < 600 && !mission::requestUp(); i++) frame(100);
        assert(mission::requestUp() && mission::stage() == S::Standby && requestSounds == requests + 1);
        frame(400);  // (opened)
        assert(shows("Ryde Escort request") && shows("Press M to accept") && shows("Press P to decline") && shows("Estimated fare") && shows("Searching for Ryders"));
        assert(shows("15 s") || shows("14 s"));
        now += 15100;  // not accepted in time: declined, no sound, searching goes on
        frame(100);
        assert(!mission::requestUp() && mission::active() && mission::stage() == S::Standby);
        assert(game::acceptedSounds == accepted && logOffSounds == logOffs);
        frame(400);
        assert(!shows("Ryde Escort request"));  // closed
        press(I::DeclineKey);  // no request up: nothing happens
        assert(mission::active() && mission::stage() == S::Standby && !shows("Declined"));
        for (int i = 0; i < 600 && !mission::requestUp(); i++) frame(100);  // the next one: turned down with the key
        assert(mission::requestUp());
        frame(500);
        press(I::DeclineKey);
        assert(!mission::requestUp() && mission::active() && mission::stage() == S::Standby);
        assert(game::acceptedSounds == accepted && logOffSounds == logOffs);
        frame(200);
        assert(shows("Declined") && !shows("Press M to accept") && !shows("Press P to decline") && shows("Searching for Ryders"));
        frame(700);
        assert(!shows("Ryde Escort request") && !mission::requestUp());
        for (int i = 0; i < 600 && !mission::requestUp(); i++) frame(100);  // the next one: accepted
        assert(mission::requestUp());
        // the street in front of the area at both ends (the debug window's rows have no comma), here on the request panel
        const auto streetLines = [&]() {
            std::set<std::string> found;
            for (const auto& l : drawn) if (l.rfind("Shore Dr, ", 0) == 0) found.insert(l);
            return found.size();
        };
        frame(500);
        assert(streetLines() == 0);
        game::testStreet = 0x4C48D460u;  // it loads late: asked again while the request is up
        frame(3100), frame(100);
        assert(mission::requestUp() && streetLines() >= 1);
        press(I::MissionKey);
        assert(mission::active() && mission::stage() == S::DrivingToPickup && game::acceptedSounds == accepted + 1);
        assert(logOffSounds == logOffs);  // the key accepted, not logged off
        frame(200);
        assert(shows("Accepted") && !shows("Press M to accept") && !shows("Press P to decline"));  // "Accepted", then the panel closes; the ryde begun
        frame(700);
        assert(!shows("Ryde Escort request") && streetLines() >= 1);  // and on the driver panel
        autoAccept = true;
    }
    ride(false);
    game::testStreet = 0;
    frame(1700);
    assert(game::lights.on);  // 3.9 s
    frame(200);
    assert(!game::lights.on && !game::lights.held);
    {  // the first escort's promotion: decided by the first ryde, its bonus (if earned) paid to BuckMe on top
        const promos::Book& book = records::current().promos;
        assert(book.first == 1 || book.first == 2);
        assert(book.first == 2 || (book.earned == 1 && book.earnedDollars == promos::kFirstReward));
        assert(paidBuck > 0 && paidBuck == published.buckMe + book.earnedDollars && paidCash == published.cash);
        for (const auto& n : notes) assert(n.find("Promotion complete") == std::string::npos);  // no notice: a panel
        if (book.first == 1) {  // earned: the panel under the rating, the bonus counted up to its full amount
            frame(100);
            assert(shows("BONUS EARNED") && shows("Your First Time") && shows("+$150") && shows("to BuckMe"));
            now += 20000;  // gone with the rating panel (and at least 12 s)
            frame(100);
            assert(!shows("BONUS EARNED"));
        }
    }
    {
        const long long m = nlohmann::json::parse(stats)["characters"]["jason"]["metres"].get<long long>();
        assert(m >= 200 && m < 700);  // the 10 steps (and the walk back), not the jump
    }
    assert(published.online && published.trips == 1 && published.ratingTenths >= 10 && published.ratingTenths <= 50 && published.buckMe > 0);
    {  // the record: Jason's (the fake character), one ryde, its rating in the window, the ride in detail
        const auto j = nlohmann::json::parse(stats);
        assert(j["version"] == 1 && j["characters"].contains("jason") && !j["characters"].contains("lucia"));
        const auto& me = j["characters"]["jason"];
        assert(me["rydes"] == 1 && me["window"].get<std::string>().size() == 1 && me["recent"].size() == 1);
        assert(me["hours"].size() == 168 && me["areas"].is_object());
    }
    letGo();  // everyone has been let go
    for (int i = 0; i < 30; i++) {
        ride(false);
        for (auto& p : peds) assert(p.second.friendly);
    }
    letGo();
    assert(parties > 0 && groupsMade > 0 && followers > 0 && seatsSought > 0);
    assert(routeSets > 30 && waypointSets == 0);              // a route for every leg, the player's waypoint left alone
    press(I::MissionKey);                                     // off: the route and the immunity go
    assert(!mission::active() && !route);
    press(I::MissionKey);
    assert(markerMoves > 100);                                // the chevrons followed the frames
    assert(immunityOn > 0 && immunityOff > 0 && immunityOn <= immunityOff + 1);
    {  // 31 rydes later: some tips came in cash; the window holds them all (under 100); the detail is capped at 50
        const auto root = nlohmann::json::parse(stats);
        const auto& me = root["characters"]["jason"];
        assert(me["tipsCash"].get<long long>() > 0 && me["rydes"] == 31 && me["window"].get<std::string>().size() == 31);
        assert(me["recent"].size() == 31);
        long long counted = 0;
        for (const auto& n : me["stars"]) counted += n.get<long long>();
        assert(counted == 31);
    }

    {  // the standing by email, from the rides themselves: a third suspension terminates, then HQ takes them back
        const records::Character saved = records::current();
        assert(saved.mail.started && std::any_of(saved.mail.mails.begin(), saved.mail.mails.end(), [](const mail::Mail& m) { return m.kind == "rydes1"; }));
        assert(saved.mail.week.rydes == 31);
        {  // in the grace period first: warned by email, once, with what is left
            records::Character& me = records::current();
            me.window = std::string(5, '1');
            me.mail.graceWarnings = 0;
            ride(false);
            frame(100);
            assert(mission::active() && me.window.size() == 6 && me.mail.mails.back().kind == "gracewarning");
            const std::string body = mail::text(me.mail.mails.back()).body;
            assert(body.find("You are 6 rated rydes into") != std::string::npos && body.find("turn it around: 4") != std::string::npos);
            const long long sent = me.mail.nextId;
            me.window = std::string(6, '1');
            ride(false);
            frame(100);
            for (const mail::Mail& m : me.mail.mails) assert(m.id < sent || m.kind != "gracewarning");
        }
        records::current().window = std::string(60, '1');
        records::current().strikes = 2;
        ride(false);
        frame(100);
        records::Character& me = records::current();
        assert(!mission::active() && me.terminated && notes.back().find("for the third time") != std::string::npos);
        assert(me.mail.mails.back().kind == "terminated");
        now += 8000;
        press(I::MissionKey);
        assert(!mission::active() && notes.back().find("RydeMe has let you go") == 0);
        me.suspendedUntil = records::gameMinutes(game::clockDate());  // the three days over
        now += 3000;
        frame(100);
        assert(!me.terminated && me.strikes == 0 && me.mail.mails.back().kind == "rehired" && notes.back().find("taken you back") != std::string::npos);
        me = saved;
        records::save();
        notes.clear();
        press(I::MissionKey);
        assert(mission::active());
    }

    frozen = true;  // paused: nothing is drawn
    frame(100);
    assert(drawn.empty());
    frozen = false;
    frame(100);
    assert(!drawn.empty());

    enterWorks = false;  // boarding falls back to placing them in the seat
    ride(false);
    enterWorks = true;

    game::lights = {};  // a reload: game::unloadCleanup switches the mod's hazards off first
    ini = "Debug=1\r\n";
    mod::start();
    press(I::MissionKey);

    enterWorks = false;  // honking re-issues the order to get in
    here = {300, 300, 20};
    until(S::DrivingToPickup);
    frame(100);
    here = stopOf(named(false));
    until(S::Boarding);
    enterWorks = true;
    now += 1000;
    press(I::HonkKey);
    until(S::Driving);
    frame(300);
    assert(shows("Ryde score") && shows("30 s ago") && shows("now") && !shows("Bad crash -32"));  // ShowComfort: the chart during the ride
    ridescore::collision(now, 30000);
    frame(100);
    assert(shows("Bad crash -32"));  // what it just lost points for, for 4 s
    frame(4100);
    assert(shows("Ryde score") && !shows("<Bad crash -32>"));
    press(I::MissionKey);
    press(I::MissionKey);

    spawnFails = true;  // no peds at all: the fare still works
    ride(false);
    spawnFails = false;

    until(S::DrivingToPickup);  // turning off while a ped is still being created
    frame(100);
    here = stopOf(named(false));
    here.x -= 100;
    now += 100;
    mod::tick();
    press(I::MissionKey);
    assert(!mission::active());
    mod::spawnTick();
    now += 11000;
    frame(100);
    assert(alive() == 0);

    press(I::MissionKey);  // wanted by the police
    until(S::DrivingToPickup);
    wanted = 1;
    frame(100);
    assert(!mission::active() && alive() == 0);
    wanted = 0;

    press(I::MissionKey);  // left the car
    until(S::DrivingToPickup);
    driving = false;
    frame(100);
    frame(300);  // (one headline fades into the next)
    assert(shows("Return to your vehicle"));
    now += 30001;
    frame(100);
    assert(!mission::active());
    driving = true;

    {  // what Ryders do while they wait
        const auto seen = [](std::vector<std::string> types, int hour, float rain) {
            std::map<std::string, int> n;
            for (int i = 0; i < 1000; i++) n[waits::choose(types, hour, rain).name]++;
            return n;
        };
        const auto office = seen({"office"}, 12, 0);
        assert(office.size() == 5 && office.at("phone") > 300 && office.count("smoking") && office.count("drink"));
        assert(seen({"beach"}, 12, 0).at("sunscreen") > 500);
        assert(!seen({"beach"}, 22, 0).count("sunscreen") && !seen({"beach"}, 12, 0.5f).count("sunscreen"));
        assert(seen({"Hotel"}, 12, 0).at("map") > 500 && !office.count("map"));
        assert(seen({"attraction"}, 12, 0).at("taking photos") > 300 && seen({"attraction"}, 12, 0).count("selfie"));
        for (const char* t : {"hospital", "clinic", "gym"}) {
            const auto n = seen({t}, 12, 0);
            assert(n.at(std::string(t) == "gym" ? "worn out" : "ill") > 500 && !n.count("smoking") && !n.count("drink"));
        }
        assert(!seen({"school"}, 12, 0).count("smoking") && seen({"bar"}, 22, 0).at("drink") > office.at("drink"));
        std::vector<const waits::Wait*> taken;  // a party of three: each something else
        for (int i = 0; i < 3; i++) {
            const waits::Wait* w = &waits::choose({"hotel"}, 12, 0, taken);
            assert(std::find(taken.begin(), taken.end(), w) == taken.end());
            taken.push_back(w);
        }
        // Up to here every ride's Ryders did something, and put it away before they walked (walkToPlayer checks).
        assert(!game::scenariosBegun.empty() && game::scenariosEnded > 0 && game::tasksStopped == 0);
        press(I::MissionKey);
        game::scenariosStick = true, ride(false), game::scenariosStick = false;  // one that won't end is stopped
        assert(game::tasksStopped > 0);
        assert(game::thingsHidden > 0 && game::thingsRemoved == game::thingsHidden && game::heldThings.empty());  // nothing left behind
        game::scenariosFail = true, ride(false), game::scenariosFail = false;    // never begins: they come all the same
        here = {300, 300, 20};
        until(S::DrivingToPickup);  // called off while they wait
        frame(100);
        here = stopOf(named(false));
        here.x -= 60;
        for (int i = 0; i < 20; i++) frame(100);
        game::worldTexts.clear(), game::worldSeen = true, waits::drawNames(), game::worldSeen = false;
        assert(!game::worldTexts.empty());
        press(I::MissionKey);
        game::worldTexts.clear(), game::worldSeen = true, waits::drawNames(), game::worldSeen = false;
        assert(!mission::active() && game::worldTexts.empty());
        now += 60000;
        frame(100);
    }

    {  // shopping bags for Ryders picked up at a shop
        assert(game::bagsMade == 0);  // no shops up to here
        using K = bags::Kind;
        assert(bags::from({"retail"}) == K::Shopping && bags::from({"Cafe", "Retail"}) == K::Shopping);
        assert(bags::from({"Supermarket"}) == K::Grocery && bags::from({"cafe", "grocery"}) == K::Grocery);
        assert(bags::from({"retail", "grocery"}) == K::Grocery && bags::from({"convenience", "retail"}) == K::Shopping);
        for (const char* t : {"convenience", "liquor", "pawn", "guns", "restaurant", "house"}) assert(bags::from({t}) == K::None);
        assert(bags::from({}) == K::None);
        const auto typesOf = [](std::vector<std::string> t) {
            for (auto& l : const_cast<std::vector<locations::Location>&>(locations::all())) l.types = t;
        };
        press(I::MissionKey);
        typesOf({"Office", "Retail"});  // after logging on, which reads the file again
        int riders = 0, carriers = 0, mixed = 0;  // of the rides where bags work
        const auto shopRide = [&] {
            const std::uint64_t before = nextPed;
            const int made = game::bagsMade, handed = game::bagsHanded;
            ride(false);
            // Once at the pickup and, for those who had it in hand, again at the drop-off: they walk off with it.
            // Each Ryder has a chance of their own, so some of a party may carry one and others not.
            const bool work = !game::bagsFail && !game::bagsRefused;
            const int people = static_cast<int>(nextPed - before), all = game::bagsMade - made, carry = work ? all / 2 : all, back = work ? carry : 0;
            assert(people > 0 && carry <= people && all == carry + back && (!game::bagsFail || !all));
            if (work) riders += people, carriers += carry, mixed += carry > 0 && carry < people;
            assert(game::bagsHanded - handed == game::bagsMade - made);
            assert(static_cast<int>(game::worldBags.size()) == back);
            if (back) {  // the same ones back
                const auto first = game::bagModels.begin() + made;
                assert(std::multiset<std::string>(first, first + carry) == std::multiset<std::string>(first + carry, game::bagModels.end()));
            }
            const game::Position there = here;
            here.x += 5000;  // the player drives off
            frame(1);
            assert(game::worldBags.empty());
            here = there;
        };
        for (int i = 0; i < 60; i++) shopRide();
        assert(carriers > riders * 45 / 100 && carriers < riders * 75 / 100 && mixed > 0);  // 60 in 100
        assert(std::set<std::string>(game::bagModels.begin(), game::bagModels.end()).size() == 2);  // each in turn
        for (const auto& m : game::bagModels) assert(m.find("store") == std::string::npos);
        typesOf({"Office", "Grocery"});
        shopRide();  // (its request may have been made before the change)
        const std::size_t grocery = game::bagModels.size();
        for (int i = 0; i < 8; i++) shopRide();
        assert(game::bagModels.size() > grocery);
        for (std::size_t i = grocery; i < game::bagModels.size(); i++) assert(game::bagModels[i] == "prop_am_con_bag_player_store_01b");
        typesOf({"Office", "Retail"});
        const auto rides = [&] { for (int i = 0; i < 5; i++) shopRide(); };  // enough for some with a bag
        game::bagsStop = true, rides(), game::bagsStop = false;        // the game won't let them in with it
        game::bagsKeepShut = true, rides(), game::bagsKeepShut = false;  // they get to the door, and don't open it
        game::bagsRefused = true, rides(), game::bagsRefused = false;  // never gets into their hand
        game::bagsLoad = false, rides(), game::bagsLoad = true;        // the way of carrying never loads
        game::bagsFail = true, rides(), game::bagsFail = false;        // can't be made
        enterWorks = false, rides(), enterWorks = true;                // placed in the seat in the end

        for (int i = 0; i < 40 && game::worldBags.empty(); i++) {  // called off with the bag in hand
            if (mission::active()) press(I::MissionKey), now += 60000, frame(100);
            press(I::MissionKey);
            typesOf({"Office", "Retail"});
            until(S::DrivingToPickup);
            frame(100);
            here = stopOf(named(false));
            until(S::Approaching);
        }
        assert(!game::worldBags.empty());
        game::worldTexts.clear(), game::worldSeen = true, bags::drawNames(), game::worldSeen = false;  // Debug=1: its name over the Ryder
        assert(!game::worldTexts.empty() && game::worldTexts[0].first.find("prop_am_") == 0);
        for (const auto& b : game::worldBags) assert(game::holdsBag({b.first, 0}, {b.second.ped, 0, 0}));  // they set off with it
        press(I::MissionKey);
        assert(!mission::active() && game::worldBags.empty());
        now += 60000;
        frame(100);

        static int calls;  // called off while the bag is being made
        calls = 0;
        game::whileMakingBag = [] { calls++, bags::takeAll(); };
        for (int k = 0; k < 40 && !calls; k++) {
            if (mission::active()) press(I::MissionKey), now += 60000, frame(100);
            press(I::MissionKey);
            typesOf({"Office", "Retail"});
            until(S::DrivingToPickup);
            here = stopOf(named(false));
            for (int i = 0; i < 20 && !calls; i++) frame(100);
        }
        assert(calls && game::worldBags.empty());
        game::whileMakingBag = nullptr;
        press(I::MissionKey);
        now += 60000;
        frame(100);
        const int made = game::bagsMade;
        press(I::MissionKey);
        ride(false);  // and none anywhere else
        assert(game::bagsMade == made);
        press(I::MissionKey);
        now += 60000;
        frame(100);
    }

    const long long paidBeforeSession = paidBuck + paidCash;
    press(I::MissionKey);
    game::testCar = {0.9f, 1.0f, 0.5f};  // a dusty car: rated in its own row
    game::testIntensity = 60000;  // and a wreck on the way: the review is about it
    ride(true);
    game::testCar = {};
    game::testIntensity = 0.6f;
    now += 3000;
    frame(100);  // the payment goes through on the spawn fiber
    {
        bool aboutWreck = false;
        for (const char* line : reviews_data::kCrashReviews[3]) aboutWreck = aboutWreck || shows(line);
        assert(aboutWreck);
    }
    assert(shows("Ryde rating") && shows("Trip duration") && shows("On time") && shows("Tip"));  // the rating panel
    assert(shows("Car") && shows("Body 90%  -1") && shows("Crashes") && shows("-55") && shows("Driving") && shows("Smooth"));
    assert(drawnAt["Ryde rating"] > drawnAt["RydeMe Escort"]);  // under the info panel
    now += 8400;  // (ride() waits 2.2 s after the drop-off for the goodbyes)
    frame(100);
    assert(shows("Ryde rating"));  // still up after 13.7 s
    now += 5000;
    frame(100);
    assert(!shows("Ryde rating"));  // gone after 15 s
    press(I::MissionKey);
    game::appFocused = true, press(I::PhoneToggle);  // the tile selected: the app opens  // the shift summary is on the phone, in place of the button and the stats
    frame(100);
    assert(!shows("<drop-off badge>") && !shows("Shift summary"));  // nothing among the panels
    assert(game::phoneHas("SHIFT SUMMARY") && game::phoneHas("earned this shift") && !game::phoneHas("Log On"));
    assert(!game::phoneHas(hud::money(paidBuck + paidCash - paidBeforeSession)) && (game::phoneHas("$0") || game::phoneHas("$1") || game::phoneHas("$2")));  // counting up
    frame(900);
    assert(game::phoneHas(hud::money(paidBuck + paidCash - paidBeforeSession)));  // this session's fares + tips
    assert(game::phoneHas("1") && game::phoneHas("Fares") && game::phoneHas("Tips"));
    assert(game::phoneHas("Your rating went up!") || game::phoneHas("Your rating slipped") || game::phoneHas("Rating held steady"));
    press(I::PhoneToggle);  // 7 s: logging on waits
    frame(100);
    assert(!mission::active() && game::phoneHas("SHIFT SUMMARY"));
    now += 7000;  // then the app is back
    frame(100);
    assert(!mission::active() && !game::phoneHas("SHIFT SUMMARY") && game::phoneHas("Log On"));
    game::appFocused = false;
    frame(100);
    assert(markerCount == 0 && pedBlips == 0);  // no chevrons

    // Logging off mid-ride: the passengers get out first, then are let go.
    ini = "Debug=1\r\n";
    mod::start();
    press(I::MissionKey);
    here = {300, 300, 20};
    for (int tries = 0; tries < 40 && mission::stage() != S::Driving; tries++) {
        until(S::DrivingToPickup);
        frame(100);
        std::string from;
        for (auto& t : drawn)
            for (auto& l : locations::all())
                if (t == l.name && from.empty()) from = t;
        here = stopOf(from);
        until(S::Driving);
    }
    std::vector<std::uint64_t> riders;
    for (auto& p : peds)
        if (!p.second.released && p.second.seated) riders.push_back(p.first);
    assert(!riders.empty());
    assert(!shows("Earned"));  // no earnings readout in the panel
    const auto anyHas = [&](const char* part) {
        for (auto& t : drawn) if (t.find(part) != std::string::npos) return true;
        return false;
    };
    assert(anyHas(" mi") || anyHas(" ft"));  // the direction line, on by default
    press(I::MissionKey);
    assert(!mission::active());
    for (auto r : riders) assert(!peds[r].seated && !peds[r].released);  // asked out, not yet let go
    now += 300;
    frame(100);
    for (auto r : riders) {  // out: sent away from the car, and not let go beside it
        const float dx = peds[r].at.x - here.x, dy = peds[r].at.y - here.y;
        assert(!peds[r].released && std::sqrt(dx * dx + dy * dy) > 15);
    }
    frame(100);  // there (the fake walk is instant): let go
    for (auto r : riders) assert(peds[r].released);

    assert(coverChecks > 0);
    assert(game::looksUp > 0);
    assert(sprintChecks > 0);  // the rain pace was checked with someone walking

    assert(gatesOpened > 0);
    assert(game::farWalks > 0 && game::farthestToDoor > 0 && game::farthestToDoor < 7);  // only the last metres (kDoorRange)
    ini = "Debug=1\r\nShowDirection=0\r\n";
    mod::start();
    notes.clear();
    const int soundsBefore = requestSounds, onBefore = logOnSounds, offBefore = logOffSounds;
    press(I::MissionKey);
    assert(logOnSounds == onBefore + 1 && mission::stage() == S::Standby && requestSounds == soundsBefore);
    bool loadedShown = false;
    for (auto& n : notes) loadedShown = loadedShown || n.find("locations loaded") != std::string::npos;
    assert(loadedShown);  // Debug=1 shows it
    assert(shows("Clouds > Rain 42%") && shows("4.2 m/s"));
    assert(shows("Day of week"));  // the raw GET_CLOCK_DAY_OF_WEEK value under the date  // weather rows in the debug window
    until(S::DrivingToPickup);
    assert(requestSounds == soundsBefore + 1);  // the ride request sound, once per request
    assert(requestAt - logOnAt >= 3000);        // well after the log-on chime
    frame(100);
    for (auto& t : drawn) assert(t != "right" && t != "left" && t != "ahead" && t != "behind" && t.find("ahead ") != 0 && t.find("behind ") != 0);
    assert(shows("Drive to the pickup") || shows("Stop at the marker"));  // the stage, in place of the distance
    press(I::MissionKey);
    assert(logOffSounds == offBefore + 1);
    game::appFocused = true, press(I::PhoneToggle);  // the tile selected: the app opens
    frame(100);
    assert(game::phoneHas("SHIFT SUMMARY") && game::phoneHas("No rated rydes this shift"));  // no rydes this session
    assert(game::phoneHas("0") && game::phoneHas("$0"));
    game::appFocused = false;
    {  // the takings by day: kept over a save, worked out from the rydes in detail for a file without them, old ones dropped
        const std::string before = stats;
        records::Character& me = records::current();
        const long long today = records::dayOf(records::gameMinutes(game::clockDate()));
        assert(records::whenMinutes("2026-12-17 15:31") == records::gameMinutes(game::clockDate()) && records::whenMinutes("?") == -1);
        assert(me.days.size() == 1 && me.days[0].day == today && me.days[0].rydes == me.rydes);
        assert(me.days[0].fares + me.days[0].tips == me.earnings() && me.days[0].bonuses == me.promos.earnedDollars);
        nlohmann::json j = nlohmann::json::parse(stats);
        j["characters"]["jason"].erase("days");
        j["characters"]["jason"]["recent"][0]["when"] = "2026-12-15 10:00";
        stats = j.dump();
        records::load();
        assert(records::current().days.size() == 2 && records::current().days[0].day == today - 2 && records::current().days[0].rydes == 1);
        records::current().days[0].day = today - 7;
        records::addBonus(150);
        assert(records::current().days.size() == 1 && records::current().days[0].bonuses == 150);
        records::save(), records::load();
        assert(records::current().days.size() == 1 && records::current().days[0].bonuses == 150);
        stats = before;
        records::load();
    }
    {  // the shift is in game time: 23:50 Saturday to 00:20 Sunday is 30 min
        game::testDay = 6; game::testHour = 23; game::testMinute = 50;
        press(I::MissionKey);
        frame(100);
        game::testHour = 0; game::testDay = 0; game::testMinute = 5;
        frame(100);
        game::testMinute = 20;
        frame(100);
        const auto minutesNow = [] { return nlohmann::json::parse(stats)["characters"]["jason"]["minutes"].get<long long>(); };
        const long long before = minutesNow();
        press(I::MissionKey);
        game::appFocused = true, press(I::PhoneToggle);  // the tile selected: the app opens
        frame(100);
        assert(game::phoneHas("30 min online"));
        game::appFocused = false;
        assert(minutesNow() == before);  // 30 min logged on, no passengers: no time driven
        game::testDay = 3; game::testHour = 15; game::testMinute = 31;
    }
    {  // the RydeMe Escort app card, while its phone tile has focus
        game::appFocused = true, press(I::PhoneToggle);  // the tile selected: the app opens
        now += 60000;  // past any logged-off summary (60 s at most)
        frame(100);
        assert(!shows("Time driven") && !shows("Select the app to log on"));
        assert(game::phoneShowing && game::phoneRecordings > 0 && !game::phoneRecording);  // on the phone's screen too
        const auto onScreen = [](const char* t) { return std::find(game::onPhone.begin(), game::onPhone.end(), t) != game::onPhone.end(); };
        assert(onScreen("Jason Duval") && onScreen("Log On"));
        assert(onScreen("Wednesday") && onScreen("15:31") && !onScreen("Offline"));  // the header: the game's clock, no pill
        char standing[8];  // below 5.00: the wreck cost stars
        std::snprintf(standing, sizeof standing, "%.2f", records::rating(records::current()));
        assert(records::rating(records::current()) < 5 && records::current().recent.back().stars <= 2);
        assert(onScreen(standing) && onScreen("Home") && onScreen("Hot Zones") && onScreen("Promotions") && !onScreen("Earnings") && onScreen("Me"));  // the rating, the tabs
        {  // the rank, in the city the escort is in ("#37 in Vice Beach")
            bool ranked = false;
            for (const auto& t : game::onPhone) ranked = ranked || (t.rfind("#", 0) == 0 && t.find(" in ") != std::string::npos);
            assert(ranked);
        }
        assert(onScreen("HOT ZONE") || onScreen("HOT ZONES"));                       // the hot zones' card
        for (const auto& t : game::onPhone)  // a multiplier reads "1.8×" (the times sign, not an x)
            if (t.size() > 2 && t.find("\xC3\x97") != std::string::npos) assert(t.back() != 'x');
        assert(!shows("HOT ZONE"));                                                    // not among the panels
        assert(!onScreen("Select the app to log on"));
        driving = false;  // on foot: the button dimmed, the hint says why, and selecting the app does nothing
        frame(100);
        assert(onScreen("Log On") && onScreen("Get in your car and start earning!"));
        press(I::PhoneToggle);
        frame(100);
        assert(onScreen("Log On") && !mission::active());
        driving = true;
        frame(100);
        assert(!onScreen("Get in your car and start earning!"));
        {  // outside the service area (no location within 1.5 km): a cheeky card in place of the button, no logging on
            const game::Position keep = here;
            here.x += 5000;
            now += 1100;  // (checked once a second)
            frame(100);
            assert(onScreen("You're outside our escorting zone") && !onScreen("Log On"));
            notes.clear();
            press(I::MissionKey);
            assert(!mission::active() && !notes.empty() && notes.back().find("outside the RydeMe Escort zone") != std::string::npos);
            here = keep;
            now += 1100;
            frame(100);
            assert(onScreen("Log On") && !onScreen("You're outside our escorting zone"));
        }
        {  // the app's own navigation, while it is open
            assert(game::appCaptured);  // the phone's buttons are the app's
            press(I::AppUp);    // (the button)
            press(I::AppDown);  // Home: the button, then the hot zone card
            frame(100);
            assert(!mission::active());
            press(I::AppSelect);  // the Hot Zones tab: the places surging near, a waypoint to the one picked
            frame(100);
            assert(onScreen("Where Leonida's lonely hearts need a lift") && (onScreen("Set waypoint") || onScreen("Nothing to chase")));
            if (!onScreen("No surge anywhere near.")) {
                const int waypoints = waypointSets;
                notes.clear();
                press(I::AppSelect);
                frame(300);
                if (waypointSets == waypoints + 1) {  // set: shown on the page, no notice
                    assert(notes.empty() && onScreen("\xE2\x9C\x93  Waypoint set"));
                    frame(2000);
                    assert(!onScreen("\xE2\x9C\x93  Waypoint set") && onScreen("Set waypoint"));  // and back
                } else {  // a whole city: why not
                    assert(!notes.empty() && notes.back().find("Couldn't set a waypoint") == 0);
                }
            }
            press(I::AppBack);  // back on Home
            frame(100);
            assert(onScreen("Log On") && !onScreen("Where Leonida's lonely hearts need a lift"));
            press(I::AppRight);  // the first tab beside Home is the same one; the tab bar stays, Left goes back
            frame(100);
            assert(onScreen("Where Leonida's lonely hearts need a lift") && onScreen("Inbox") && onScreen("Me") && !onScreen("Log On"));
            press(I::AppLeft);
            frame(100);
            assert(onScreen("Log On"));
            for (int i = 0; i < 6; i++) press(I::AppRight);  // Me, the last: Earnings, the last 7 days and all time
            press(I::AppDown), press(I::AppSelect);
            frame(100);
            assert(onScreen("What your company is worth") && onScreen("Promotion bonuses") && onScreen("Down: all time \xC2\xB7 Back") && !onScreen("Log On"));
            assert(!onScreen("Inbox"));  // a page of its own: no tabs
            assert(onScreen("Wed") && onScreen("Thu") && !onScreen("Surge"));  // a bar a day, today the last
            press(I::AppDown);
            frame(100);
            assert(onScreen("Base fares") && onScreen("Surge") && onScreen("Up: the last 7 days \xC2\xB7 Back"));
            press(I::AppUp);
            frame(100);
            assert(onScreen("Down: all time \xC2\xB7 Back"));
            press(I::AppBack);  // Me again, still on its row
            press(I::AppUp);
            frame(100);
            assert(onScreen("Lifetime stats") && onScreen("Earnings") && onScreen("Ryde history") && !onScreen("SOON"));
            press(I::AppSelect);  // Lifetime stats: the Stats page
            frame(100);
            assert(onScreen("Lifetime stats") && onScreen("Rating") && !onScreen("Log On") && !onScreen("Best tip"));
            for (int i = 0; i < 20; i++) press(I::AppDown);  // to the end of the list: it scrolls
            frame(100);
            assert(onScreen("Best tip") && !onScreen("Rated rydes"));
            press(I::AppBack);  // Back: the Me tab again
            frame(100);
            assert(onScreen("Ryde history") && game::appCaptured);
            {  // Ratings and Ryde history, and the receipt a ryde opens
                records::Character& me = records::current();
                const records::Character saved = me;
                me.recent.clear();
                for (int i = 1; i <= 9; i++) {
                    records::Ride r;
                    r.when = i == 9 ? "2026-12-17 09:05" : i == 8 ? "2026-12-16 22:14" : "2026-12-02 08:00";
                    r.from = "Pickup " + std::to_string(i), r.to = "Drop " + std::to_string(i), r.review = "Review " + std::to_string(i);
                    r.fare = 40 + i, r.tip = 5, r.stars = 5, r.minutes = 12;
                    if (i == 8) r.rider = "Dana", r.surge = 8, r.fees = 5, r.tipInCash = 1;
                    me.recent.push_back(r);
                }
                me.rydes = 30;
                me.window = "555443";
                press(I::AppDown), press(I::AppDown), press(I::AppSelect);
                frame(100);
                assert(onScreen("Ratings") && onScreen("4.33") && onScreen("6 rydes") && onScreen("\"Review 9\"") && !onScreen("\"Review 5\""));
                bool grace = false;
                for (const auto& t : game::onPhone) grace = grace || t.rfind("Grace period: 6 of 10", 0) == 0;
                assert(grace);
                press(I::AppUp);  // already on the newest
                press(I::AppDown), press(I::AppSelect);
                frame(100);  // 48 with 8 of surge and a 5 fee, and 5 in cash
                assert(onScreen("Receipt") && onScreen("Tue 22:14") && onScreen("from Dana") && onScreen("$35") && onScreen("Tip (cash)") && onScreen("$53"));
                me.recent.push_back(me.recent.back()), me.rydes++;  // one comes in: the open one stays
                frame(100);
                assert(onScreen("Drop 8"));
                press(I::AppUp);
                frame(100);
                assert(onScreen("Drop 9") && onScreen("Today 09:05") && !onScreen("Surge") && onScreen("Tip"));
                press(I::AppBack);
                frame(100);
                assert(onScreen("WHAT RYDERS SAY"));
                press(I::AppBack), press(I::AppDown), press(I::AppSelect);
                frame(100);
                assert(onScreen("Your last 10 of 31 rydes") && onScreen("Drop 9") && !onScreen("Drop 1") && onScreen("Tue 22:14 \xC2\xB7 12 min"));
                for (int i = 0; i < 20; i++) press(I::AppDown);
                frame(100);
                assert(onScreen("Drop 1") && !onScreen("Drop 9") && onScreen("2 Dec 08:00 \xC2\xB7 12 min"));
                me.recent.clear(), me.rydes = 0, me.window.clear();
                press(I::AppSelect);  // nothing to open
                frame(100);
                assert(onScreen("No rydes yet.") && onScreen("Ryde history"));
                me = saved;
                press(I::AppBack), press(I::AppUp), press(I::AppUp), press(I::AppUp);
                frame(100);
                assert(onScreen("Lifetime stats") && game::appCaptured);
            }
            {  // Settings, the last row of Me: the shortest and longest ryde, kept in the ini
                const std::string before = ini;
                for (int i = 0; i < 6; i++) press(I::AppDown);
                press(I::AppSelect);
                frame(100);
                assert(onScreen("Settings") && onScreen("Shortest ryde") && onScreen("Longest ryde") && onScreen("Any"));
                assert(onScreen("No limits. You'll go as far as they want."));
                press(I::AppLeft);  // no limit already: nothing to change, and not back to Me as on the other pages
                frame(2000);
                assert(onScreen("Shortest ryde") && ini == before);
                press(I::AppRight), press(I::AppRight);
                frame(100);
                assert(onScreen("0.50 mi") && ini == before);  // counts at once, saved a second after the last press
                assert(onScreen("3 of 3 pickup spots have a ryde that fits."));
                frame(1000);
                assert(ini.find("\nMinDistance=805\r\n") != std::string::npos && ini.find("\nMaxDistance=\r\n") != std::string::npos);
                press(I::AppDown);
                press(I::AppLeft);  // the longest, from Any to the farthest
                frame(100);
                assert(onScreen("4.00 mi"));
                for (int i = 0; i < 30; i++) press(I::AppLeft);  // down to the least, the shortest pushed along
                frame(100);
                assert(onScreen("0.50 mi") && onScreen("0.25 mi"));
                bool warned = false;  // Alpha, Beta and Gamma are 1000 m apart: none fits
                for (const auto& t : game::onPhone) warned = warned || t.rfind("No ryde fits that.", 0) == 0;
                assert(warned);
                press(I::AppBack);  // saved on leaving, without the wait
                frame(100);
                frame(100);
                assert(onScreen("Lifetime stats") && ini.find("\nMinDistance=402\r\n") != std::string::npos &&
                       ini.find("\nMaxDistance=805\r\n") != std::string::npos);
                assert(config::load().minDistance == 402 && config::load().maxDistance == 805);
                press(I::AppSelect);  // and back to no limits: the file is as it was
                press(I::AppLeft);
                press(I::AppDown);
                for (int i = 0; i < 20; i++) press(I::AppRight);
                game::appFocused = false;  // the phone put away: saved too
                frame(100);
                frame(100);
                assert(ini == before);
                game::appFocused = true;
                press(I::PhoneToggle);
                {  // the rest of the page, a row further down each time
                    for (int i = 0; i < 6; i++) press(I::AppRight);
                    for (int i = 0; i < 6; i++) press(I::AppDown);
                    press(I::AppSelect);
                    const auto row = [&](int n) {
                        for (int i = 0; i < 10; i++) press(I::AppUp);
                        for (int i = 0; i < n; i++) press(I::AppDown);
                    };
                    const auto has = [&](const std::string& line) { return ini.find("\n" + line + "\r\n") != std::string::npos; };
                    row(2);
                    press(I::AppLeft);  // miles already
                    frame(1100);
                    assert(ini == before && onScreen("Miles") && onScreen("DISPLAY AND SOUND"));
                    press(I::AppRight);
                    frame(1100);
                    assert(onScreen("Km") && has("Units=KM") && has("AverageSpeed=48.28"));
                    assert(std::fabs(config::load().rates.averageKmh - 48.28f) < 0.01f);  // the time a ryde may take: as it was
                    press(I::AppLeft);
                    row(3);
                    assert(!config::load().clock12h);
                    press(I::AppLeft);
                    frame(1100);
                    assert(onScreen("12-hour") && onScreen("3:31 pm") && has("Clock12h=1") && has("Units=MI") && has("AverageSpeed=30"));
                    press(I::AppRight);
                    row(4);
                    const int chimes = pickupSounds;
                    press(I::AppRight);  // heard at the new volume
                    frame(1100);
                    assert(onScreen("60%") && soundVolume == 60 && pickupSounds == chimes + 1 && has("SoundVolume=60"));
                    for (int i = 0; i < 12; i++) press(I::AppLeft);
                    frame(1100);
                    assert(soundVolume == 0 && has("SoundVolume=0") && onScreen("You won't hear requests come in."));
                    for (int i = 0; i < 5; i++) press(I::AppRight);
                    row(5);
                    for (int i = 0; i < 20; i++) press(I::AppRight);
                    frame(1100);
                    assert(onScreen("125%") && has("HudSize=125"));
                    for (int i = 0; i < 20; i++) press(I::AppLeft);
                    frame(1100);
                    assert(onScreen("50%") && has("HudSize=50"));
                    for (int i = 0; i < 10; i++) press(I::AppRight);
                    row(6);
                    press(I::AppLeft);
                    frame(1100);
                    assert(onScreen("Off") && has("HazardsAtStops=0") && has("HudSize=100"));
                    press(I::AppRight);
                    row(7);
                    press(I::AppRight);
                    frame(1100);
                    assert(onScreen("Strict") && has("DrivingSensitivity=2.0") && has("CollisionSensitivity=2.0") && onScreen("Rough driving and crashes cost double the") && onScreen("points."));
                    assert(config::load().drivingSensitivity == 2 && config::load().collisionSensitivity == 2);
                    press(I::AppLeft), press(I::AppLeft), press(I::AppLeft);
                    frame(1100);
                    assert(onScreen("Relaxed") && has("CollisionSensitivity=0.5"));
                    press(I::AppRight);
                    press(I::AppBack);
                    frame(100);
                    frame(100);
                    assert(ini == before);  // all of it back: the file is as it was, comments too
                }
                game::appFocused = false;
                frame(100);
                game::appFocused = true;
                press(I::PhoneToggle);
                for (int i = 0; i < 6; i++) press(I::AppRight);
                frame(100);
                assert(onScreen("Ryde history"));
            }
            press(I::AppBack);  // Back on a tab: Home
            frame(100);
            assert(onScreen("Log On") && game::appCaptured);
            {  // a promotion running: Home's second card, and the Promotions tab's list (Down twice, Select)
                promos::Book& book = records::current().promos;
                const auto saved = book.active;
                book.active = {{77, promos::Kind::Airport, "", 2, 1, 280, records::gameMinutes(game::clockDate()) + 300, 0}};
                frame(100);
                assert(onScreen("Airport Quickie") && onScreen("1/2") && onScreen("$280"));
                press(I::AppUp);
                press(I::AppDown);
                press(I::AppDown);
                press(I::AppSelect);
                frame(100);
                assert(onScreen("Bonuses for going the extra mile") && !onScreen("Progress") && onScreen("Airport Quickie") && !onScreen("Log On"));
                press(I::AppSelect);  // not a neighbourhood's: no waypoint
                frame(100);
                assert(!onScreen("Waypoint \xE2\x80\xBA") && !onScreen("\xE2\x9C\x93 Waypoint set"));
                // A neighbourhood's: its chip when highlighted, Select sets a waypoint there and the card confirms it.
                book.active.push_back({78, promos::Kind::Area, "Ocean Beach", 3, 0, 175, records::gameMinutes(game::clockDate()) + 300, 0});
                press(I::AppDown);
                frame(100);
                assert(onScreen("Ocean Beach Late Shift") && onScreen("Waypoint \xE2\x80\xBA"));
                const int waypoints = waypointSets;
                notes.clear();
                press(I::AppSelect);
                frame(100);
                assert(waypointSets == waypoints + 1 && notes.empty() && onScreen("\xE2\x9C\x93 Waypoint set"));
                frame(2000);
                assert(!onScreen("\xE2\x9C\x93 Waypoint set") && onScreen("Waypoint \xE2\x80\xBA"));
                press(I::AppBack);  // Home again
                frame(100);
                book.active = saved;
                assert(onScreen("Log On"));
                press(I::AppUp);  // (from the promotion card: the hot zones, then the button)
                press(I::AppUp);
            }
            {  // the Inbox: the list, an email opened, scrolled, read, and back to the list
                mail::Box& box = records::current().mail;
                assert(box.started && !box.mails.empty());  // the welcome came by itself
                const mail::Box saved = box;
                box.mails.clear();
                frame(100);
                assert(!game::tileDot);  // nothing unread: no red dot on the tile
                mail::send(box, "welcome", {{"first name", "Jason"}}, records::gameMinutes(game::clockDate()));
                mail::send(box, "suspended1", {{"first name", "Jason"}, {"rating", "4.27"}, {"until", "Sat 02:31"}}, records::gameMinutes(game::clockDate()));
                press(I::AppRight), press(I::AppRight), press(I::AppRight);
                frame(100);
                assert(game::tileDot && onScreen("2 unread. HQ can tell.") && onScreen("You've been very bad") && onScreen("Discipline"));
                press(I::AppSelect);  // the newest is highlighted
                frame(100);
                assert(onScreen("Suspended until:") && onScreen("Sat 02:31") && !onScreen("Earnings"));
                press(I::AppBack);
                press(I::AppDown);
                frame(100);
                assert(onScreen("1 unread. HQ can tell."));
                mail::send(box, "randy", {}, records::gameMinutes(game::clockDate()));  // one comes in above: the highlight stays
                press(I::AppSelect);
                frame(100);
                assert(onScreen("gentle.") && onScreen("THE HONEYMOON") && onScreen("Up / Down to scroll"));
                assert(!onScreen("RydeMe HQ"));
                for (int i = 0; i < 80; i++) press(I::AppDown);
                frame(100);
                assert(onScreen("RydeMe HQ") && !onScreen("THE HONEYMOON") && !onScreen("Up / Down to scroll"));
                press(I::AppBack);
                frame(100);
                assert(onScreen("1 unread. HQ can tell.") && onScreen("Escort of the Month (not you)"));
                assert(game::tileDot);  // one still unread
                press(I::AppUp), press(I::AppUp), press(I::AppSelect);
                frame(100);
                assert(!game::tileDot);  // the last one opened
                press(I::AppBack);
                records::load();  // read is kept
                assert(records::current().mail.mails.front().read);
                records::current().mail = saved;
                press(I::AppBack);  // Home again
                frame(100);
                assert(onScreen("Log On"));
            }
            press(I::AppUp);  // the button: Select logs on, Select again logs off
            press(I::AppSelect);
            frame(100);
            assert(mission::active() && onScreen("Log Off"));
            frame(100);
            assert(onScreen("TONIGHT") && onScreen("$0"));  // online: tonight so far
            {  // the Promotions tab with no promotions: "Log on" only while logged off
                promos::Book& book = records::current().promos;
                const promos::Book saved = book;
                book = {};
                book.first = 3;
                book.nextAt = records::gameMinutes(game::clockDate()) + 60;
                press(I::AppRight);
                press(I::AppRight);
                frame(100);
                assert(onScreen("No promotions right now.") && onScreen("Keep ryding: they'll turn up."));
                assert(!onScreen("Log on: HQ hands them out to"));
                press(I::AppBack);
                press(I::AppSelect);  // log off
                frame(100);
                assert(!mission::active());
                now += 8000;  // (the summary of that short shift)
                frame(100);
                press(I::AppRight);
                press(I::AppRight);
                frame(100);
                assert(onScreen("Log on: HQ hands them out to") && !onScreen("Keep ryding: they'll turn up."));
                press(I::AppBack);
                frame(100);
                press(I::AppUp);
                press(I::AppUp);
                press(I::AppSelect);  // on again
                frame(100);
                assert(mission::active() && onScreen("Log Off"));
                book = saved;
            }
            game::testRain = 0.6f;  // rain: a weather alert on Home
            frame(100);
            {
                bool alert = false;
                for (const auto& t : game::onPhone) alert = alert || t.rfind("Rain over ", 0) == 0;
                assert(alert);
            }
            game::testRain = 0;
            frame(100);
            for (const auto& t : game::onPhone) assert(t.rfind("Rain over ", 0) != 0);
            {  // a weekend evening: its notice, sharing the card with the rain's
                const auto clock = now;
                const auto numbers = rnd::engine();  // put back after: later checks are tied to the numbers they get
                const int day = game::testDay, h = game::testHour;
                assert(!onScreen("Friday evening surge"));
                game::testDay = 5, game::testHour = 20;
                frame(100);
                const auto line = [](const std::string& start) {
                    for (const auto& t : game::onPhone)
                        if (t.rfind(start, 0) == 0) return true;
                    return false;
                };
                assert(onScreen("Friday evening surge") && line("Everyone's going out. Surge up to "));
                game::testRain = 0.6f;
                frame(100);
                assert(!onScreen("Friday evening surge") && line("Rain over ") && line("Friday evening, too. Surge up to "));
                game::testRain = 0;
                const auto notice = [&](int d, int hour, const char* title, const char* start) {
                    game::testDay = d, game::testHour = hour;
                    frame(100);
                    if (!onScreen(title) || !line(start)) std::fprintf(stderr, "no notice: %s\n", title);
                    assert(onScreen(title) && line(start));
                };
                notice(3, 17, "Rush hour", "Everyone's late. Surge up to ");
                notice(0, 17, "Airport rush", "Flights are landing. Surge up to ");
                notice(6, 11, "Cruise day at the port", "Fresh sunburns. Surge up to ");  // rain on its way: no beach day
                game::testWeather = "Extrasunny";
                notice(6, 11, "Beach day", "Sand in your seats. Surge up to ");
                game::testRain = 0.6f;
                frame(100);
                assert(!onScreen("Beach day") && line("Rain over ") && line("Cruise day, too. Surge up to "));
                game::testRain = 0;
                game::testWeather = "Clouds > Rain 42%";
                game::testDay = day, game::testHour = h;
                frame(100);
                assert(!onScreen("Friday evening surge"));
                rnd::engine() = numbers;
                now = clock;
            }
            press(I::AppSelect);
            frame(100);
            assert(!mission::active());
            press(I::AppBack);  // Back on Home: the app closes, the game's home screen back
            frame(100);
            assert(!game::appCaptured && game::phoneShowing && !onScreen("Lifetime stats") && !onScreen("Log On"));
            {  // the rank as last seen is kept in the record as the app closes (the next look shows its move)
                const auto rank = nlohmann::json::parse(stats)["characters"]["jason"]["rank"];
                assert(rank.is_object() && rank["rank"].get<int>() >= 1 && !rank["city"].get<std::string>().empty());
            }
            game::onPhone.clear();
            const int asked = game::focusAsked;
            frame(100);
            // The tile still has focus: only its name, on the game's home screen, until it is selected again.
            assert(game::phoneShowing && game::onPhone == std::vector<std::string>{"RydeMe Escort"});
            game::appFocused = false;  // onto another tile: the game's own name for that one
            frame(100);
            assert(!game::phoneShowing);
            game::appFocused = true;
            frame(100);
            assert(game::phoneShowing && !game::appCaptured);
            assert(game::focusAsked > asked);  // asked while closed too: the hook needs it to read the select
            now += 8000;  // (the summary of that short shift)
            press(I::PhoneToggle);
            frame(100);
            assert(game::phoneShowing && game::appCaptured && onScreen("Log On"));
        }
        {  // a new escort: three welcome pages the first time the app opens, then the app itself
            records::Character& me = records::current();
            const long long rydes = me.rydes;
            me.rydes = 0, me.onboarded = false;
            press(I::AppBack);  // closed, then opened afresh
            press(I::PhoneToggle);
            frame(100);
            assert(onScreen("Escort.") && onScreen("Jason, you're") && onScreen("Let's ryde") && onScreen("New"));
            press(I::AppSelect);  // Let's ryde: the checklist
            frame(100);
            assert(onScreen("Fresh meat,") && onScreen("Never ask what's in the bag"));
            press(I::AppSelect);  // not ready until the boxes have ticked
            frame(100);
            assert(onScreen("Fresh meat,"));
            frame(3500);
            press(I::AppSelect);  // I'm ready: the agreement
            frame(100);
            assert(onScreen("we get intimate.") && onScreen("Scroll down: it's legally binding") && !onScreen("I agree (didn't read)"));
            press(I::AppSelect);  // not before the end
            frame(100);
            assert(onScreen("we get intimate.") && !me.onboarded);
            for (int i = 0; i < 80; i++) press(I::AppDown);
            frame(100);
            assert(onScreen("I agree (didn't read)") && onScreen("done that before."));  // the last line in view
            press(I::AppUp);  // back up a line: not at the end any more
            frame(100);
            assert(!onScreen("I agree (didn't read)"));
            press(I::AppDown);
            press(I::AppSelect);  // agreed: the app's home page, and never again for this character
            frame(100);
            assert(onScreen("Me") && onScreen("Log On") && me.onboarded);
            press(I::AppBack);
            press(I::PhoneToggle);
            frame(100);
            assert(onScreen("Me") && !onScreen("Let's ryde"));
            me.rydes = rydes;
        }
        press(I::MissionKey);
        frame(100);
        assert(onScreen("Log Off") && !onScreen("Online"));
        press(I::MissionKey);
        game::appFocused = false;
        frame(100);
        assert(!shows("Time driven") && !game::phoneShowing);  // the game's own phone screen back
    }
    {  // before the story puts RydeMe on the phone: no tile, no logging on, and the record remembers it
        game::testRydeMe = 0;
        now += 60000;
        frame(100);
        assert(!game::tileShown);
        notes.clear();
        press(I::MissionKey);
        assert(!mission::active() && !notes.empty() && notes.back().find("RydeMe isn't on your phone yet") != std::string::npos);
        game::appFocused = true, press(I::PhoneToggle);  // (no tile to select, but even so)
        frame(100);
        assert(!game::phoneShowing && !game::appCaptured);
        game::appFocused = false;
        assert(!nlohmann::json::parse(stats)["characters"]["jason"]["appOnPhone"].get<bool>());
        game::testRydeMe = -1;  // a new session, the phone not opened yet: the record's answer
        frame(100);
        assert(!game::tileShown);
        game::testRydeMe = 1;  // there now
        frame(100);
        assert(game::tileShown && nlohmann::json::parse(stats)["characters"]["jason"]["appOnPhone"].get<bool>());
        press(I::MissionKey);
        assert(mission::active());
        press(I::MissionKey);  // (its summary is up next, as the test below wants)
    }
    waitOutSummary = false;
    press(I::MissionKey);
    assert(!mission::active());  // can't log on while it is up
    waitOutSummary = true;
    now += 7000;
    press(I::MissionKey);
    assert(mission::active());
    press(I::MissionKey);
    press(I::MissionKey);
    now += 5000;
    ini = "SoundVolume=0\r\n";  // silent
    mod::start();
    press(I::MissionKey);
    until(S::DrivingToPickup);
    assert(requestSounds == soundsBefore + 1);
    press(I::MissionKey);

    {  // no route: the request still comes, priced by the straight line
        game::roadFails = 1;
        ini = "Debug=1\r\n";
        mod::start();
        press(I::MissionKey);
        until(S::DrivingToPickup);
        assert(game::roadFails == 0 && mission::active());
        press(I::MissionKey);
    }
    {  // Clock12h=1: the panel's clock in 12-hour time
        ini = "Clock12h=1\r\n";
        mod::start();
        press(I::MissionKey);
        frame(100);
        assert(shows("Wednesday 3:31 pm"));
        press(I::MissionKey);
    }
    // Surge: listed under the fare as "Surge $Y" at rush hour; never with Surge=0.
    for (const char* setting : {"Surge=1\r\n", "Surge=0\r\n"}) {
        ini = setting;
        mod::start();
        game::testHour = 17;
        int withSurge = 0;
        for (int i = 0; i < 20; i++) {
            press(I::MissionKey);
            until(S::DrivingToPickup);
            frame(100);
            for (auto& t : drawn) withSurge += t.rfind("Surge $", 0) == 0;
            press(I::MissionKey);
        }
        assert(setting[6] == '1' ? withSurge > 0 : withSurge == 0);
        game::testHour = 15;
    }

    {  // an old ungrouped ini moves to the grouped layout, keeping its values and dropping retired settings
        const std::string old = "MissionKey=K\r\nFarePerMile=25\r\nWaypointNative=0x43D5F41AED047FF0\r\nHideWhenPaused=0\r\n"
                                "Navigation=Waypoint\r\nRyderPhoneVolume=33\r\nBlipStyle=0\r\nPassengerBlipStyle=0x1\r\ndebug=true\r\nSurgeMax=2.5\r\n";
        const std::string up = config::upgraded(old);
        assert(up.find("[Fares]\r\n") != std::string::npos && up.find("[Debug]\r\n") != std::string::npos);
        assert(up.find("FarePerMile=25\r\n") != std::string::npos && up.find("MissionKey=K\r\n") != std::string::npos);
        assert(up.find("SurgeMax=2.5\r\n") != std::string::npos && up.find("Debug=true\r\n") != std::string::npos);
        assert(up.find("RyderPhoneVolume") == std::string::npos);
        assert(up.find("\nSoundVolume=50\r\n") != std::string::npos);  // a setting the old file lacked: its default
        assert(up.find("WaypointNative") == std::string::npos && up.find("HideWhenPaused") == std::string::npos &&
               up.find("Blip") == std::string::npos);
        assert(up.find("Navigation") == std::string::npos);
        assert(config::upgraded(up) == up);  // the grouped file reads back the same
        ini = old;
        const config::Settings got = config::load();
        assert(ini == up && got.rates.perMile == 25 && got.surgeMax == 2.5f);  // rewritten in place
        assert(game::bakWrites.back() == old && game::iniBak.empty());  // a backup while it was written, then deleted
        config::load();
        assert(ini == up);  // a grouped file is left alone
        // Retired settings go from a grouped file too, everything else kept.
        const std::string stale = up + "\r\n[Troubleshooting]\r\nCheckSeats=0\r\n[Navigation]\r\nRideRoute=GpsRoute\r\nMarkerColor=COLOR_RED\r\n";
        assert(config::retiredKeys(stale) == " CheckSeats RideRoute MarkerColor");
        ini = stale;
        config::load();
        assert(ini == up && game::bakWrites.back() == stale && game::iniBak.empty());
        game::iniBak = "from an earlier version";
        config::load();
        assert(ini == up && game::iniBak.empty());
        game::noWrite = "RydeMeEscort.ini", ini = stale;  // not written: the backup stays
        config::load();
        assert(ini == stale && game::iniBak == stale);
        game::noWrite.clear(), game::garbled = "RydeMeEscort.ini";  // written, but not what was meant
        config::load();
        assert(ini != up && game::iniBak == stale);
        game::garbled.clear(), ini = up;
        config::load();
        assert(game::iniBak.empty());
        {  // the record: the same
            const std::string was = stats;
            records::load();
            assert(records::save());
            const std::string good = stats;
            game::recordsBak = "from an earlier version";
            records::load();
            assert(game::recordsBak.empty() && records::save() && stats == good && game::recordsBak.empty());
            stats = "{ broken", game::recordsBak = good;  // unreadable: set aside, and an older backup isn't touched
            records::load();
            assert(game::unreadable == "{ broken" && records::save() && game::recordsBak == good);
            stats = was, game::recordsBak.clear(), game::unreadable.clear();
            records::load();
        }
    }

    {  // promotions: the first escort, then procedural ones while online
        promos::Book b;
        promos::start(b, 0);
        assert(b.active.size() == 1 && b.active[0].kind == promos::Kind::FirstEscort && b.active[0].endsAt == 0);
        assert(promos::title(b.active[0]) == "Your First Time");
        std::vector<promos::Promo> offered;
        promos::refresh(b, 1000, true, {"ocean beach"}, true, &offered);
        assert(offered.empty() && b.active.size() == 1);  // nothing else while the first is pending
        promos::RideInfo r;
        r.stars = 3;
        auto done = promos::onRide(b, r);  // under 4 stars: missed, no bonus
        assert(done.size() == 1 && !done[0].earned && b.first == 2 && b.earned == 0 && b.active.empty());
        promos::Book good;
        promos::start(good, 0);
        r.stars = 4;
        done = promos::onRide(good, r);
        assert(done.size() == 1 && done[0].earned && good.first == 1 && good.earnedDollars == promos::kFirstReward);
        promos::Book old;  // already escorting: no first-escort promotion
        promos::start(old, 12);
        assert(old.first == 3 && old.active.empty());
        // Procedural: offered online only, a pause between, three at most, each ending.
        promos::refresh(b, 2000, false, {"ocean beach"}, true, &offered);
        assert(offered.empty());
        for (long long t = 2000; t < 2000 + 24 * 60 && b.active.size() < 3; t += 5) promos::refresh(b, t, true, {"Ocean Beach", "Little Havana"}, true, &offered);
        assert(b.active.size() == 3 && offered.size() == 3);
        for (const promos::Promo& p : b.active) {
            assert(p.endsAt > 2000 && p.reward > 0 && p.target >= 1 && !promos::title(p).empty() && !promos::line(p).empty());
            if (p.kind == promos::Kind::Area) assert(promos::line(p).find("Ocean Beach") != std::string::npos ||
                                                     promos::line(p).find("Little Havana") != std::string::npos);
        }
        const auto ended = promos::refresh(b, 2000 + 60 * 48, false, {}, false, nullptr);  // two days on: all ended
        assert(ended.size() == 3 && b.active.empty());
        {  // lulls: some, none longer than kLullMax once the first has come, and most of the time something is running
            promos::Book l;
            l.first = 3;
            int lulls = 0, empty = 0;
            long long since = 0;
            const long long days = 200;
            for (long long t = 1; t < days * 1440; t++) {
                promos::refresh(l, t, true, {"Ocean Beach", "Little Havana"}, true, nullptr);
                if (l.active.empty()) {
                    if (!since) since = t;
                    empty++;
                    assert(t - since <= promos::kLullMax);
                } else if (since) {
                    if (t - since >= promos::kLullMin) lulls++;
                    since = 0;
                }
            }
            std::printf("lulls: %d in %lld game days, %.1f%% of the time\n", lulls, days, 100.0 * empty / (days * 1440));
            assert(lulls > days / 4 && lulls < days * 2 && empty < days * 1440 / 5);
            // All earned early with a lull coming: it starts now, not when they would have ended.
            l.active.clear();
            l.nextAt = 900000;
            promos::refresh(l, 500000, false, {}, false, nullptr);
            assert(l.nextAt >= 500000 + promos::kLullMin && l.nextAt <= 500000 + promos::kLullMax);
        }
        {  // late night: offered only from 20:00 to 03:00, ending at the 05:00 after
            int nights = 0;
            for (int run = 0; run < 400; run++) {
                promos::Book n;
                n.first = 3;
                const long long day = 1440LL * (100 + run), at = day + (run * 37) % 1440;
                std::vector<promos::Promo> got;
                for (long long t = at; t < at + 600 && n.active.size() < 3; t += 5) {
                    const std::size_t before = got.size();
                    promos::refresh(n, t, true, {}, false, &got);
                    if (got.size() > before && got.back().kind == promos::Kind::LateNight) {
                        const long long m = t % 1440;
                        assert(m >= 20 * 60 || m < 3 * 60);
                        assert(got.back().endsAt % 1440 == 5 * 60 && got.back().endsAt > t && got.back().endsAt - t <= 9 * 60);
                        nights++;
                    }
                }
            }
            assert(nights > 0);
        }
        // Progress: an area counts its own pickups; a streak starts over under 4 stars; late night 0-4; airports.
        promos::Book q;
        q.first = 3;
        q.active = {{1, promos::Kind::Area, "ocean beach", 2, 0, 100, 9999, 0}, {2, promos::Kind::Streak, "", 3, 0, 180, 9999, 0},
                    {3, promos::Kind::LateNight, "", 2, 0, 150, 9999, 0}, {4, promos::Kind::Airport, "", 1, 0, 160, 9999, 0}};
        promos::RideInfo here;
        here.pickupNeighbourhood = "ocean beach", here.stars = 5, here.pickupHour = 2;
        promos::onRide(q, here);
        assert(q.active.size() == 4 && q.active[0].progress == 1 && q.active[1].progress == 1 && q.active[2].progress == 1);
        promos::RideInfo bad;
        bad.stars = 3, bad.pickupHour = 14, bad.airport = true;
        done = promos::onRide(q, bad);  // the airport one done; the streak back to 0
        assert(done.size() == 1 && done[0].promo.kind == promos::Kind::Airport && done[0].earned && q.active[1].progress == 0);
        done = promos::onRide(q, here);  // the area (2) and the late nights (2) done
        assert(done.size() == 2 && q.active.size() == 1 && q.earned == 3 && q.earnedDollars == 160 + 100 + 150);
        // "Five-Star Stamina" (the first streak text) takes 5 stars only; "Keep It Smooth" 4 or better.
        promos::Book s;
        s.first = 3;
        s.active = {{1, promos::Kind::Streak, "", 3, 1, 180, 9999, 0}, {2, promos::Kind::Streak, "", 3, 1, 180, 9999, 1}};
        assert(promos::title(s.active[0]) == "Five-Star Stamina" && promos::line(s.active[0]).find("rated 5\xE2\x98\x85.") != std::string::npos);
        promos::RideInfo four;
        four.stars = 4;
        promos::onRide(s, four);
        assert(s.active[0].progress == 0 && s.active[1].progress == 2);
        four.stars = 5;
        done = promos::onRide(s, four);
        assert(s.active.size() == 1 && s.active[0].progress == 1 && done.size() == 1 && done[0].earned);
    }
    {  // locked gates and doors (gates.h)
        auto& doors = game::worldDoors;
        doors.clear();
        using At = std::vector<game::Position>;
        const game::Position far{0, -500, 0};  // the car
        const auto walk = [&](const At& at, int ms = 100) {
            now += ms;
            std::vector<gates::Walker> w;
            for (const auto& p : at) w.push_back({{w.size() + 1, 0, 0}, p, far});
            return gates::update(w).size();
        };
        const game::Position spot{0, 20, 0};
        doors[1].at = {0, 21, 0};     // the house's front door
        doors[2].at = {0, 8, 0};      // the gate
        doors[3].at = {30, 8, 0};     // a neighbour's
        doors[4].at = {1, 8, 0};      // one that isn't locked
        doors[4].locked = doors[4].gameLocks = false;
        doors[5].at = {-1, 8, 0};     // one standing open
        doors[5].open = 1;
        walk({spot});
        assert(doors[1].asked == "u" && doors[2].asked.empty());  // the gate is still too far away
        walk({{0, 14, 0}});
        assert(doors[2].asked == "u" && !doors[2].locked);
        walk({{0, 14, 0}});
        assert(doors[2].asked == "u");  // once
        doors[2].open = 1;              // pushed open
        walk({{0, 1, 0}, {0, 9, 0}}, 5000);
        walk({{0, 1, 0}});              // one is in: it stays open for the other
        assert(doors[2].asked == "u");
        walk({});
        assert(doors[2].asked == "us" && doors[1].asked == "ub");  // (the front door never opened: nothing to shut)
        walk({});
        assert(doors[2].asked == "usb" && doors[2].locked);
        walk({}, 600);
        walk({}, 600);
        assert(doors[2].asked == "usb");
        for (int id : {3, 4, 5}) assert(doors[id].asked.empty());

        // One they don't push open: swung open after 3 s of standing at it, once.
        doors.clear();
        doors[1].at = {0, 21, 0};
        walk({{0, 14, 0}});
        walk({{0, 14, 0}}, 5000);
        assert(doors[1].asked == "u");  // nobody at it
        walk({spot});
        walk({spot}, 2900);
        assert(doors[1].asked == "u");
        walk({spot}, 200);
        assert(doors[1].asked == "uo" && doors[1].open == 1);
        walk({spot}, 5000);
        assert(doors[1].asked == "uo");
        walk({});
        walk({});
        walk({}, 600);
        assert(doors[1].asked == "uosb" && doors[1].locked);

        // A door of a model that isn't in the list: only once a passenger stands before it, then like any other.
        doors.clear();
        doors[1].at = {0, 21, 0}, doors[1].unlisted = true;
        walk({{0, 14, 0}});
        assert(doors[1].asked.empty());
        walk({{0, 40, 0}, spot});  // the second one
        assert(doors[1].asked == "u");
        walk({{0, 40, 0}, spot}, 200);
        walk({{0, 40, 0}, spot}, 3100);
        assert(doors[1].asked == "uo");
        walk({});
        walk({});
        walk({}, 600);
        assert(doors[1].asked == "uosb" && doors[1].locked);

        // Another passenger comes while it is still shutting; then it jams, and its own lock doesn't come back.
        doors.clear();
        doors[2].at = {0, 8, 0};
        walk({{0, 14, 0}});
        doors[2].open = 1, doors[2].jammed = true;
        walk({});
        assert(doors[2].asked == "us");
        walk({{0, 14, 0}});
        doors[2].gameLocks = false;
        walk({});
        assert(doors[2].asked == "uss");
        for (int i = 0; i < 119; i++) walk({});
        const std::string jam = "u" + std::string(7, 's');  // the first passenger's one, now, and every 2 s for 12
        assert(doors[2].asked == jam && !doors[2].locked);
        walk({});
        assert(doors[2].asked == jam + "b");
        walk({}, 600);
        assert(doors[2].asked == jam + "bl" && doors[2].locked);
        walk({}, 600);
        assert(doors[2].asked == jam + "bl");

        // Stuck: standing still for 6 s, far from the car. Sent on once, and through what is beside them until clear of it.
        doors.clear();
        game::worldThings = {{5, 0, 0xAB, {0, 21, 0}, false}, {6, 0, 0xAC, {0, 40, 0}, false}};  // the second too far off
        game::passedThrough = 0;
        walk({});
        assert(walk({spot, {0, 60, 0}}) == 0);
        assert(walk({spot, {0, 55, 0}}, 5900) == 0);
        assert(game::passedThrough == 0);
        assert(walk({spot, {0, 54, 0}}, 200) == 1);  // the first only: the other is walking
        assert(walk({spot, {0, 53, 0}}) == 0 && game::passedThrough == 1);
        assert(walk({{0, 18, 0}, {0, 52, 0}}) == 0 && game::passedThrough == 2);
        walk({{0, 15, 0}, {0, 51, 0}});  // clear of it
        const int through = game::passedThrough;
        walk({{0, 14, 0}, {0, 50, 0}});
        assert(game::passedThrough == through);
        assert(walk({{0, 14, 0}, {0, 49, 0}}, 6200) == 1);  // stuck again further on
        assert(walk({{0, 14, 0}, {0, 48, 0}}, 8100) == 0);  // given up: tried again after another 6 s
        assert(walk({{0, 14, 0}, {0, 47, 0}}, 6200) == 1);
        walk({});
        now += 100;  // beside the car they wait for their turn
        gates::update({{{1, 0, 0}, spot, {0, 16, 0}}});
        now += 9000;
        assert(gates::update({{{1, 0, 0}, spot, {0, 16, 0}}}).empty());
        game::worldThings.clear();
        walk({});

        // After a drop-off: the doors on the way to their spot, and a pickup streets away at the same time. Each group's
        // are locked again when that group is done.
        doors.clear();
        doors[1].at = {0, 21, 0};     // the ones leaving
        doors[2].at = {900, 0, 0};    // the ones coming
        const auto both = [&](bool leaving, bool coming, int ms = 100) {
            now += ms;
            std::vector<gates::Walker> w;
            if (leaving) w.push_back({{1, 0, 0}, spot, {0, 60, 0}, true});
            if (coming) w.push_back({{2, 0, 0}, {900, 5, 0}, {900, -40, 0}});
            return gates::update(w).size();
        };
        both(true, false);
        assert(doors[1].asked == "u" && doors[2].asked.empty());
        both(true, true), both(true, true, 1000);
        assert(doors[2].asked == "u" && doors[1].asked == "u");
        both(false, true), both(false, true);  // (it never opened: nothing to shut)
        assert(doors[1].asked == "ub" && doors[1].locked && doors[2].asked == "u");
        both(false, true, 600);
        both(false, false), both(false, false);
        assert(doors[2].asked == "ub" && doors[2].locked);
        both(false, false, 600);
        // One who stops on the way is sent on; one standing at the spot isn't.
        doors.clear();
        both(true, false);
        assert(both(true, false, 6100) == 1);
        walk({});
        const gates::Walker there{{1, 0, 0}, spot, {0, 21, 0}, true};
        now += 100, gates::update({there});
        now += 9000;
        assert(gates::update({there}).empty());
        walk({});

        {  // departures: who is walking to a spot
            departures::releaseAll();
            const auto near = here;
            game::PedHandle ped{};
            assert(game::spawnPed({here.x + 5, here.y, here.z}, 0, 1, ped));
            const game::Position to{here.x + 40, here.y, here.z};
            departures::add({ped}, &to, 0);
            assert(departures::onFoot().size() == 1 && departures::onFoot()[0].spot.x == to.x);
            departures::releaseAll();
            assert(departures::onFoot().empty());
            departures::walkAway(ped, near);  // cancelled: not helped
            assert(departures::onFoot().empty());
            departures::releaseAll();
        }

        // The door goes away (streamed out) while unlocked: forgotten.
        doors.clear();
        doors[2].at = {0, 8, 0};
        walk({{0, 14, 0}});
        doors.clear();
        walk({});
        assert(doors.empty());
    }
    {  // the hazards at stops (hazards.h)
        hazards::reset();
        game::lights = {};
        game::hazardsOn = game::hazardsOff = 0;
        const auto at = [](bool stop, int ms = 100) { now += ms; hazards::update(stop); };
        at(false), at(true), at(true);
        assert(game::hazardsOn == 1 && game::lights.on);
        at(false), at(false);
        assert(game::hazardsOff == 1 && !game::lights.on);
        game::lights = {true, true, false};  // already on: the player's, left on afterwards
        at(true), at(true), at(false);
        assert(game::hazardsOn == 1 && game::hazardsOff == 1 && game::lights.on);
        game::lights = {};
        at(true);
        game::lights = {false, true, false};  // off in the game's menu: stays off, and on again at the next stop
        at(true), at(true, 5000), at(false);
        assert(game::hazardsOn == 2 && game::hazardsOff == 1);
        at(true);
        assert(game::hazardsOn == 3);
        game::lights = {};  // put out by the game: on again after half a second, once
        at(true), at(true);
        assert(game::hazardsOn == 3);
        at(true, 500);
        assert(game::hazardsOn == 4 && game::lights.on);
        game::lights = {};
        at(true), at(true, 5000), at(false);
        assert(game::hazardsOn == 4 && game::hazardsOff == 1);
        at(true);
        game::lights = {false, false, true};  // the player signals to pull out: not on again
        at(true), at(true, 5000), at(false);
        assert(game::hazardsOn == 5);
        game::lights = {};
        at(true);
        game::lights.on = true, game::hazardCarGone = true;  // the car is gone: nothing to switch off
        at(true), at(false);
        game::hazardCarGone = false;
        assert(game::hazardsOff == 1);
        game::lights = {};
        hazards::reset();
        ini = "[Gameplay]\r\nHazardsAtStops=0\r\n";
        assert(!config::load().hazardsAtStops);
        ini = "[Gameplay]\r\n";
        assert(config::load().hazardsAtStops);
    }
    {  // the new score's two settings: read, kept in range, 1 without the lines
        ini = "[Gameplay]\r\nDrivingSensitivity=0.5\r\nCollisionSensitivity=9\r\n";
        assert(config::load().drivingSensitivity == 0.5f && config::load().collisionSensitivity == 3.0f);
        ini = "[Gameplay]\r\nDrivingSensitivity=0\r\n";
        assert(config::load().drivingSensitivity == 0 && config::load().collisionSensitivity == 1);
    }
    {  // the HUD size: read, kept in range; the panels scale from the corner, the gap to it stays
        for (const auto& [text, want] : std::vector<std::pair<std::string, int>>{{"80", 80}, {"10", 50}, {"300", 125}, {"", 100}, {"big", 100}}) {
            ini = "[Screen]\r\nHudSize=" + text + "\r\n";
            assert(config::load().hudSize == want);
        }
        ini = "[Screen]\r\n";
        assert(config::load().hudSize == 100 && ini.find("HudSize=100\r\n") != std::string::npos);
        ui::Panel p;
        p.headline.text = "Searching";
        const auto extent = [&](float scale) {  // the panel's top and height on the screen
            ui::setHudScale(scale);
            boxes.clear();
            ui::missionPanel(p);
            return std::pair<float, float>(boxes.front().y * 1080, boxes.front().h * 1080);
        };
        const auto whole = extent(1), half = extent(0.5f), large = extent(1.25f);
        assert(std::fabs(whole.first - 24) < 0.01f && std::fabs(half.first - 24) < 0.01f && std::fabs(large.first - 24) < 0.01f);
        assert(std::fabs(half.second - whole.second / 2) < 0.01f && std::fabs(large.second - whole.second * 1.25f) < 0.01f);
        ui::setHudScale(1);
    }
    {  // the panels' animations: each ends where the still panel is, and what counts up isn't there before its turn
        const auto has = [&](const std::string& t) { return std::find(drawn.begin(), drawn.end(), t) != drawn.end(); };
        ui::RatingPanel r;
        r.stars = 5, r.score = 92, r.tip = "$18", r.tipShare = "25%", r.tipPaidBy = "Cash", r.tipped = true;
        r.review = "Lovely", r.tripDuration = "7:42";
        const auto at = [&](std::uint64_t ms) { return drawn.clear(), r.ms = ms, ui::ratingPanel(r, 0); };
        const float whole = at(ui::kSettled);
        assert(has("92 points") && has("$18") && has("25%"));
        assert(at(0) < 2 && !has("Ryde rating"));
        float before = 0;
        for (std::uint64_t ms = 0; ms <= 400; ms += 16) {  // opening: never smaller again
            const float h = at(ms);
            assert(h >= before && h <= whole);
            before = h;
        }
        assert(at(1000) == whole && has("\"Lovely\"") && !has("92 points") && !has("$18"));  // the stars' turn
        at(1950);  // the points are in, the tip not yet
        assert(has("92 points") && !has("$18") && !has("Cash"));
        at(3000);
        assert(has("92 points") && has("$18") && has("Cash"));
        r.tipped = false, r.tip = "None", r.tipNote = "too unhappy";  // no tip: nothing to wait for
        at(1000);
        assert(has("None") && has("too unhappy"));

        now += 5000;
        drawn.clear();
        hud::View v;  // the driver panel: a fare that changes rolls, a new one doesn't; one headline gives way to the next
        v.status = "Drive to the drop off", v.fare = 50, v.premium = 30;
        const auto draw = [&](int ms) { now += static_cast<std::uint64_t>(ms), drawn.clear(), hud::draw(v); };
        draw(0);
        assert(has("$80") && has("Drive to the drop off"));
        v.premium = 0, v.status = "Stop at the marker";
        draw(16);
        assert(has("$80") && has("Drive to the drop off"));
        draw(100);
        assert(!has("$80") && !has("$50"));
        draw(200);
        assert(has("Stop at the marker") && !has("Drive to the drop off"));
        draw(400);
        assert(has("$50"));
        v.fare = -1;
        draw(16);
        v.fare = 120;
        draw(16);
        assert(has("$120"));
        v.fare = 60;  // not drawn for a while: afresh
        draw(5000);
        assert(has("$60"));

        ui::RequestPanel q;  // the countdown's pulse: only in the last five seconds, and it starts and ends at rest
        const auto barHeight = [&](int seconds, float tick) {
            boxes.clear(), q.seconds = seconds, q.tick = tick, ui::requestPanel(q, 0);
            float most = 0;
            for (const Box& b : boxes) if (std::fabs(b.y * 1080 + b.h * 540 - 24 - 40) < 0.01f) most = std::max(most, b.h * 1080);
            return most;
        };
        assert(std::fabs(barHeight(6, 0.12f) - 4) < 0.01f && std::fabs(barHeight(5, 0.12f) - 6) < 0.01f);
        assert(std::fabs(barHeight(5, 0) - 4) < 0.01f && std::fabs(barHeight(5, 0.7f) - 4) < 0.01f);
        drawn.clear(), boxes.clear();
    }
    {  // the Settings page's steps (ryde_range.h)
        using ryderange::stepped;
        for (const bool miles : {true, false}) {
            const ryderange::Scale sc = ryderange::scale(miles);
            for (const bool longest : {false, true})  // every value from one end to the other and back, no step stuck
                for (const int by : {1, -1}) {
                    const bool up = by > 0;
                    dispatch::Limits l = longest ? dispatch::Limits{0, up ? sc.step * sc.leastMax : 0.0f}
                                                 : dispatch::Limits{up ? 0.0f : sc.step * (sc.steps - 1), 0};
                    int moves = 0;
                    for (dispatch::Limits n = stepped(l, longest, by, miles); !(n == l); n = stepped(l, longest, by, miles)) l = n, moves++;
                    assert(moves == (longest ? sc.steps - sc.leastMax + 1 : sc.steps - 1));
                }
            for (float a = 0; a <= 5000; a += 137)  // from anything the ini may hold: a gap between the two, always
                for (float b = 0; b <= 8000; b += 211)
                    for (const bool longest : {false, true})
                        for (const int by : {1, -1}) {
                            const dispatch::Limits l = stepped({a, b}, longest, by, miles);
                            if (!(l == dispatch::Limits{a, b})) assert(l.maximum <= 0 || l.maximum - l.minimum > sc.step - 2);
                        }
        }
        assert(stepped({3000, 0}, false, 1, true).minimum == 3219 && stepped({3000, 0}, false, -1, true).minimum == 2816);
        assert(ryderange::text(805, true) == "0.50 mi" && ryderange::text(1500, false) == "1.5 km" && ryderange::text(0, true) == "Any");
        // Into the file: only those lines change.
        assert(config::withValue("; MinDistance=1\r\n[Fares]\r\nmindistance = 5\r\nX=2", "MinDistance", "9") ==
               "; MinDistance=1\r\n[Fares]\r\nmindistance =9\r\nX=2");
        assert(config::withValue("X=2", "MinDistance", "9") == "X=2\r\nMinDistance=9\r\n");
    }
    {  // settings read, kept in range; a file with settings missing or gone is rewritten
        for (const auto& [text, want] : std::vector<std::pair<std::string, int>>{
                 {"AirportDepartures=40", 40}, {"AirportDepartures=250", 100}, {"AirportDepartures=-5", 0},
                 {"AirportDepartures=", -1}, {"MaxDistance=3000", 15}}) {  // the last: a file from before the setting
            ini = "[Fares]\r\n" + text + "\r\n";
            assert(config::load().airportDepartures == want);
        }
        for (const auto& [text, want] : std::vector<std::pair<std::string, int>>{
                 {"HotelAttractions=70", 70}, {"HotelAttractions=250", 100}, {"HotelAttractions=-5", 0},
                 {"HotelAttractions=", -1}, {"AirportDepartures=20", 40}}) {
            ini = "[Fares]\r\n" + text + "\r\n";
            assert(config::load().hotelAttractions == want);
        }
        ini = "[Surge]\r\nSurgeNoise=0.35\r\n";
        assert(config::load().surgeNoise == 0.35f);
        ini = "[Surge]\r\nSurgeNoise=2\r\n";
        assert(config::load().surgeNoise == 0.5f);
        // A grouped file from before the setting existed gets it added, with its own values kept.
        std::string before = config::upgraded("");
        const auto cut = before.find("CollisionSensitivity=");
        before.erase(cut, before.find('\n', cut) + 1 - cut);
        before.replace(before.find("SurgeMax=3.5"), 12, "SurgeMax=2.5");
        assert(config::missingKeys(before) == " CollisionSensitivity");
        ini = before;
        config::load();
        assert(config::missingKeys(ini).empty() && ini.find("CollisionSensitivity=1.0\r\n") != std::string::npos &&
               ini.find("SurgeMax=2.5\r\n") != std::string::npos);
        const std::string settled = ini;
        config::load();
        assert(ini == settled);  // complete: left alone
        // PremiumCarPrice: 50,000 unless told otherwise, 0 = off; a file from before it gets it added.
        ini = "[Surge]\r\nSurge=1\r\n";
        assert(config::load().premiumCarPrice == 50000 && ini.find("PremiumCarPrice=50000\r\n") != std::string::npos);
        for (const auto& [text, want] : std::vector<std::pair<std::string, int>>{{"80000", 80000}, {"0", 0}, {"", 50000}, {"-5", 0}}) {
            ini = "[Premium]\r\nPremiumCarPrice=" + text + "\r\n";
            assert(config::load().premiumCarPrice == want);
        }
        ini = settled;
        // One with the old scoring's settings: they go, the rest stays.
        ini += "GForceSensitivity=0.5\r\nTipWeightWait=0.2\r\n";
        assert(config::missingKeys(ini).empty() && config::retiredKeys(ini) == " GForceSensitivity TipWeightWait");
        config::load();
        assert(ini == settled && config::retiredKeys(ini).empty());
    }

    {  // the keys: new files get M and P; an ini from before keeps its own key and gains DeclineKey
        ini.clear();
        assert(config::Settings().missionKey == "M" && config::Settings().declineKey == "P");
        const std::string fresh = config::upgraded("");
        assert(fresh.find("MissionKey=M\r\n") != std::string::npos && fresh.find("DeclineKey=P\r\n") != std::string::npos);
        ini = config::upgraded("MissionKey=L\r\nHonkKey=P\r\n");
        ini.erase(ini.find("DeclineKey=P\r\n"), 14);
        assert(config::missingKeys(ini) == " DeclineKey");
        const config::Settings got = config::load();
        assert(got.missionKey == "L" && got.honkKey == "P" && got.declineKey == "P");
        game::takenKey = "P";  // (the honk key has it)
        notes.clear();
        mod::start();
        assert(std::any_of(notes.begin(), notes.end(), [](const std::string& n) { return n.find("Choose another DeclineKey") != std::string::npos; }));
        game::takenKey.clear();
        ini = config::upgraded("DeclineKey=F6\r\n");
        assert(config::load().declineKey == "F6");
    }

    ini = "\xEF\xBB\xBF" "debug = False\r\nMissionKey=nonsense\r\n";
    mod::start();
    drawn.clear();
    const std::size_t before = peds.size();
    mod::spawnTick();
    press(I::NewStopKey);
    assert(peds.size() == before && !captured && drawn.empty());  // debug tools off
    notes.clear();
    press(I::MissionKey);
    assert(shows("RydeMe Escort") && !shows("Heading"));
    for (auto& n : notes) assert(n.find("locations loaded") == std::string::npos);  // debug notices hidden
    {  // Premium Escort in the game: the email, the line under the Log On button, the charge on both panels, what is paid
        const auto onScreen = [](const char* t) { return std::find(game::onPhone.begin(), game::onPhone.end(), t) != game::onPhone.end(); };
        const char* const kEligible = "You're eligible for premium escort earnings!";
        const char* const kCharge = "Premium service charge";
        press(I::MissionKey);
        assert(!mission::active());
        now += 60000;  // (the shift's summary gone)
        ini = "[Debug]\r\nDebug=1\r\n[Surge]\r\nSurge=0\r\n";
        mod::start();
        records::current() = records::Character{};
        records::current().onboarded = true;
        const auto premiumMails = [] {
            const auto& m = records::current().mail.mails;
            return std::count_if(m.begin(), m.end(), [](const mail::Mail& x) { return x.kind == "premium"; });
        };
        game::testCar = {1, 1, 0};
        game::testPrice = {76500, 0xAF9D338Fu};
        frame(2100);
        assert(records::current().mail.started && premiumMails() == 0);  // the prices can't be read in this game version
        game::pricesKnown = true;
        frame(2100), frame(2100), frame(2100);
        assert(premiumMails() == 1 && records::current().mail.mails.back().kind == "premium");
        records::save(), records::load();
        frame(2100);
        assert(premiumMails() == 1);  // remembered
        game::appFocused = true;
        press(I::PhoneToggle);
        const auto eligible = [&] { frame(100); return onScreen(kEligible); };
        assert(eligible() && onScreen("Log On"));
        game::testCar.dirt = 1;
        assert(!eligible());
        game::testCar.dirt = 0;
        game::testPrice.dollars = 42500;
        assert(!eligible());
        game::testPrice = {129000, 0x6BE1FC10u};  // the airport bus
        assert(!eligible());
        game::testPrice = {76500, 0xAF9D338Fu};
        doors = 3;  // two doors: why it won't do comes first
        assert(!eligible());
        doors = 15;
        assert(eligible());
        press(I::AppBack);
        game::appFocused = false;
        frame(100);

        autoAccept = false;
        const auto request = [&] {  // the next request, up and open; whether it has the charge
            for (int i = 0; i < 3000 && !mission::requestUp(); i++) frame(100);
            assert(mission::requestUp());
            frame(500);
            return shows(kCharge);
        };
        const auto decline = [&] {
            now += 15100;
            frame(100), frame(500);
        };
        press(I::MissionKey);
        assert(mission::active());
        int charged = 0, plain = 0;
        for (int i = 0; i < 40; i++) request() ? charged++ : plain++, decline();
        assert(charged > plain);  // most Ryders; those of wealth 0 pay the ordinary fare
        game::testPrice.dollars = 42500;
        for (int i = 0; i < 10; i++) {
            assert(!request());
            decline();
        }
        game::testPrice.dollars = 76500;
        for (const bool swapped : {false, true}) {  // a whole ryde; then one where the car is swapped before the pickup
            here = {300, 300, 20};  // away from every stop, or the pickup could be where the car stands
            while (!request()) decline();
            press(I::MissionKey);
            autoAccept = true;
            frame(900);
            assert(shows(kCharge));  // on the driver panel
            if (swapped) game::testPrice.dollars = 12500;
            notes.clear();
            const long long before = records::current().premium, fares = records::current().fares;
            ride(false);
            const long long got = records::current().premium - before, paid = records::current().fares - fares;
            const bool told = std::any_of(notes.begin(), notes.end(), [](const std::string& n) { return n.find("expected a premium car") != std::string::npos; });
            assert(swapped ? got == 0 && told : got > 0 && got * 3 <= paid + 2 && !told);
            assert(nlohmann::json::parse(stats)["characters"]["jason"]["premium"].get<long long>() == before + got);
            autoAccept = false;
        }
        autoAccept = true;
        game::pricesKnown = false;
    }
    {  // the hellos over all the rides: about 60 in 100 passengers
        std::printf("  goodbyes by the driver: %d\n", driverByes);
        for (const auto& [name, count] : remarksHeard) std::printf("  %s: %d\n", name.c_str(), count);
        std::printf("hellos: %d, goodbyes: %d of %d passengers in %d rides\n", hellosHeard, byesHeard, passengersSeen, ridesSeen);
        std::printf("stories: on %d rides\n", talks);
        std::printf("on screen %d, not %d\n", talksShown, talksQuiet);
        std::printf("calls: on %d rides\n", called);
        assert(waitedFor == 4 && called >= 3 && talks >= 3 && talksShown > 0);
        assert(passengersSeen >= 10 && hellosHeard * 100 >= passengersSeen * 60 && hellosHeard < passengersSeen);
        assert(byesHeard * 100 >= passengersSeen * 60 && byesHeard < passengersSeen);
    }
    {  // stories, on their own: every part in order, the two taking turns, never both at once
        game::storyOnRide = false;
        game::PedHandle one, two, three;
        one.a = 900001, two.a = 900002, three.a = 900004;
        for (const auto& h : {one, two, three}) peds[h.a].seated = true;
        const auto run = [&](std::vector<game::PedHandle> aboard) {
            game::storyLines.clear();
            const std::string found = stories::begin(aboard);
            for (int i = 0; i < 3000 && stories::telling(); i++) now += 100, stories::update();
            assert(!stories::telling());
            return found;
        };
        const auto heard = [&](const std::vector<std::string>& names) {  // these lines, one after the other, the two taking turns
            const auto& l = game::storyLines;
            assert(l.size() == names.size());
            for (std::size_t i = 0; i < l.size(); i++) {
                const bool answers = names[i].find("_respond_") != std::string::npos || names[i] == "listening_relaxed";
                assert(l[i].line == stories::lineId(names[i].c_str()));
                assert((l[i].ped == l[0].ped) == !answers && l[i].to == (answers ? l[0].ped : l[0].to) && (!answers || l[i].ped == l[0].to));
                assert(!i || l[i].at >= l[i - 1].at + 3000);
            }
        };
        const std::string party = "group_vc_party_scene", girls = "group_vc_hookup_girls";
        const auto inTurns = [](const std::string& topic, int parts) {
            std::vector<std::string> out;
            for (int i = 1; i <= parts; i++)
                out.push_back(topic + "_initiate_part" + std::to_string(i)), out.push_back(topic + "_respond_part" + std::to_string(i));
            return out;
        };
        const auto everyone = game::storyVoice;
        for (int i = 0; i < 10; i++) run({one, two}), heard(inTurns(party, 4)), run({one, two, three}), heard(inTurns(party, 4));
        game::storyShy = true;  // refused at first: insisted on
        run({one, two}), heard(inTurns(party, 4));
        assert(game::storyLines[0].insisted);
        game::storyShy = false;
        const auto tells = [](const std::string& t) { return game::storyParts(t, "initiate", 4); };
        const auto answers = [](const std::string& t) { return game::storyParts(t, "respond", 4); };
        // One can tell both stories, the other only answer the second: never the one that would stay unanswered.
        game::storyVoice = [&](std::uint64_t p) {
            return p == one.a ? game::both(tells(party), tells(girls)) : p == two.a ? game::both(tells(party), answers(girls)) : tells(party);
        };
        for (int i = 0; i < 20; i++) {
            assert(run({two, three, one}) == "Ryders share 1 story: hookup girls"), heard(inTurns(girls, 4));
            assert(game::storyLines[0].ped == one.a && game::storyLines[1].ped == two.a);
        }
        // No story together: a remark and its answer, right away.
        game::storyVoice = [&](std::uint64_t p) {
            return p == one.a ? game::both(tells(party), {"listening_setup_relaxed"}) : std::vector<std::string>{"listening_relaxed"};
        };
        const std::uint64_t asked = now;
        assert(run({one, two}) == "Ryders share no story: small talk instead"), heard({"listening_setup_relaxed", "listening_relaxed"});
        assert(game::storyLines[0].at - asked < 1000);
        {  // with chatter: a couple of rounds after it, one tells and the other only answers; no recording and no answer twice; never with a story
            const auto random = rnd::engine();
            const auto small = game::storyVoice;
            const std::vector<std::string> answers6 = {"listening_relaxed", "listening_cool", "listening_bored", "listening_impressed", "generic_interested", "generic_no_idea"};
            for (const bool pair : {true, false})
                for (const int takes : {1, 3, 30}) {
                    game::storyVoice = [&](std::uint64_t p) {
                        return p == one.a && pair ? std::vector<std::string>{"listening_setup_relaxed"} : p == one.a ? tells(party) : answers6;
                    };
                    game::chatterTakes = takes;
                    std::set<std::size_t> lengths;
                    std::set<std::uint32_t> answered;
                    for (int i = 0; i < 100; i++) {
                        assert(run({one, two}) == "Ryders share no story: small talk instead");
                        const auto& l = game::storyLines;
                        std::set<int> said;
                        std::set<std::uint32_t> replies;
                        for (std::size_t k = 0; k < l.size(); k++) {
                            assert(l[k].ped == (k % 2 ? two.a : one.a) && l[k].to == (k % 2 ? one.a : two.a));
                            assert(!k || (l[k].at >= l[k - 1].at + 3000 && l[k].at <= l[k - 1].at + 3000 + 5000));
                            assert((l[k].line == game::kChatter) == (k % 2 == 0 && (!pair || k >= 2)));
                            if (l[k].line == game::kChatter) assert(l[k].take >= 1 && l[k].take <= takes && said.insert(l[k].take).second);
                            if (k % 2) assert(replies.insert(l[k].line).second), answered.insert(l[k].line);
                        }
                        lengths.insert(said.size());
                    }
                    assert(takes < 30 || answered.size() == 6);
                    assert(lengths == (takes == 1 ? std::set<std::size_t>{1} : takes == 3 ? std::set<std::size_t>{2, 3} : std::set<std::size_t>{2, 3, 4, 5}));
                }
            game::storyVoice = [&](std::uint64_t) { return std::vector<std::string>{"listening_bored"}; };  // one answer: again and again
            run({one, two}), assert(game::storyLines.size() >= 4);
            game::storyVoice = everyone;
            run({one, two}), heard(inTurns(party, 4));
            game::storyVoice = small;
            game::chatterTakes = 0;
            rnd::engine() = random;
        }
        game::storyVoice = [&](std::uint64_t) { return tells(party); };  // nobody can answer anything: silence
        assert(run({one, two}) == "Ryders share no story and no small talk"), heard({});
        game::storyVoice = everyone;
        run({one}), heard({});
        game::storyLines.clear();  // stopped, or one gets out: no more lines
        for (const bool out : {false, true}) {
            stories::begin({one, two});
            while (game::storyLines.empty()) now += 100, stories::update();
            if (out) peds[two.a].seated = false; else stories::stop();
            for (int i = 0; i < 200; i++) now += 100, stories::update();
            assert(game::storyLines.size() == 1 && !stories::telling());
            game::storyLines.clear();
        }
        // A phone call: the teller's half alone, with pauses for the other end.
        const auto usual = talkplan::tuning;
        talkplan::tuning.generic = 0;
        const auto call = [&](int stopAfter, std::uint64_t left = 3600000) {
            game::storyLines.clear();
            game::callSounds.clear(), game::callEnds = 0, game::wallas.clear();
            calls::begin(one, left);
            for (int i = 0; i < 3000 && calls::on(); i++) {
                peds[one.a].at.x += 2;  // driving
                now += 100, calls::update();
                assert(game::phoneAt.x == peds[one.a].at.x);
                if (stopAfter && static_cast<int>(game::storyLines.size()) == stopAfter) calls::wrapUp();
            }
            assert(!calls::on() && game::phones.empty() && !game::ringing);
            peds[one.a].at.x += 2, now += 100, calls::update(), assert(game::phoneAt.x == peds[one.a].at.x);  // the beep too
            assert(game::callEnds == !game::storyLines.empty());  // one beep, if there was a call
        };
        const auto said = [&](const std::vector<std::string>& names) {
            assert(game::storyLines.size() == names.size());
            for (std::size_t i = 0; i < names.size(); i++) {
                const auto& l = game::storyLines[i];
                assert(l.ped == one.a && l.line == stories::lineId(names[i].c_str()));
                assert(!i || l.at >= game::storyLines[i - 1].at + 3000 + 1000);
                assert(!i || l.at <= game::storyLines[i - 1].at + 3000 + 15500);
            }
        };
        game::storyVoice = [&](std::uint64_t) { return game::both(game::both(tells(party), answers(girls)), {"whats_up", "goodbye_response"}); };
        call(0), said(game::both(game::both({"whats_up"}, tells(party)), {"goodbye_response"}));
        assert(calls::now() == "over, 6 of 6 lines");
        {  // they ring or are dialed; on a shorter drive fewer lines, and it still ends in time
            using V = std::vector<game::Sound>;
            const V dials{game::Sound::CallDial, game::Sound::CallRingback};
            const auto rang = [] { return game::callSounds.size() == 1 && game::callSounds[0] >= game::Sound::Ringtone; };
            talkplan::tuning.incoming = 100, call(0), assert(rang());
            std::set<game::Sound> tones;  // all of them, and never one twice in a row
            for (int i = 0; i < 300; i++) {
                const auto last = game::ringsNow;
                call(0), assert(rang() && game::ringsNow != last), tones.insert(game::ringsNow);
            }
            assert(tones.size() == game::kRingtones);
            talkplan::tuning.incoming = 0, call(0), assert(game::callSounds == dials);
            talkplan::tuning.incoming = 50;
            int in = 0, row = 0;
            for (int i = 0; i < 400; i++) {
                call(0), assert(rang() || game::callSounds == dials);
                in += rang(), row = rang() ? 0 : row + 1;
                assert(row <= 2);
            }
            assert(in > 190 && in < 270);
            std::size_t before = 0;
            for (const std::uint64_t left : {1000, 55000, 80000, 150000}) {
                std::size_t most = 0;
                for (int i = 0; i < 40; i++) {
                    const std::uint64_t from = now;
                    call(0, left);
                    assert(left == 1000 ? game::storyLines.size() == 3 : now - from <= left + 5000);
                    assert(game::storyLines.back().line == stories::lineId("goodbye_response"));
                    most = std::max(most, game::storyLines.size());
                }
                assert(most >= before);
                before = most;
            }
            assert(before == 6);
            game::phonesLookable = false, call(0), assert(game::storyLines.size() == 6), game::phonesLookable = true;
            game::phonesRaise = false, call(0), assert(game::storyLines.size() == 6), game::phonesRaise = true;
            for (const int ms : {100, 1500, 3000, 5000}) {  // there before it began: the phone away, and quiet
                calls::begin(one, 3600000);
                for (int t = 0; t < ms; t += 100) now += 100, calls::update();
                calls::wrapUp(), now += 100, calls::update(), now += 5000, calls::update(), calls::stop();
                assert(!calls::on() && game::phones.empty() && !game::ringing);
            }
        }
        call(2), said({"whats_up", party + "_initiate_part1"});  // nearly there: that was the last line
        game::storyShy = true;
        call(0), assert(game::storyLines.size() == 6 && game::storyLines[0].insisted);
        game::storyShy = false;
        game::phonesWork = false;  // no phone comes out: the call goes on, on speaker
            for (int i = 0; i < 10; i++) {
                call(0), assert(game::storyLines.size() == 6 && calls::now().find("over") == 0 && game::phones.empty());
                assert(game::phonesLoaded == 0 && !game::ringing);
            }
        game::phonesWork = true;
        game::phonesRefused = 1, call(0), assert(game::storyLines.size() == 6 && game::phonesRefused == 0);  // asked for again
        game::phoneLoadMs = 1000000, call(0), assert(game::storyLines.size() == 6), game::phoneLoadMs = 300;  // never loaded: tried all the same
        assert(game::phonesLoaded == 0);
        game::storyVoice = [&](std::uint64_t) { return std::vector<std::string>{"whats_up", "listening_setup_relaxed", "listening_impressed"}; };
        for (int i = 0; i < 20; i++) {  // no story: a generic one all the same; two lines take turns
            call(0);
            assert(game::storyLines.size() >= 4 && game::storyLines.size() <= 9 && calls::now().find("lines") != std::string::npos);
            for (std::size_t k = 2; k < game::storyLines.size(); k++) assert(game::storyLines[k].line != game::storyLines[k - 1].line);
        }
        {  // chatter: several in a call, never one recording twice, however many the voice has
            const auto before = game::storyVoice;
            const auto random = rnd::engine();  // the tests below count on their random numbers
            for (const bool others : {true, false})
                for (const int takes : {1, 3, 6, 30}) {
                    if (others) game::storyVoice = before;
                    else game::storyVoice = [](std::uint64_t) { return std::vector<std::string>{"whats_up", "goodbye_response"}; };
                    game::chatterTakes = takes;
                    std::set<int> all;
                    int most = 0;
                    for (int i = 0; i < 150; i++) {
                        call(0);
                        std::set<int> heardTakes;
                        int n = 0;
                        for (const auto& l : game::storyLines)
                            if (l.line == game::kChatter) assert(l.take >= 1 && l.take <= takes), heardTakes.insert(l.take), all.insert(l.take), n++;
                        assert(static_cast<int>(heardTakes.size()) == n);
                        most = std::max(most, n);
                        assert(others || (n >= std::min(3, takes) && game::storyLines.size() == static_cast<std::size_t>(n) + 2));
                        assert(game::storyLines.back().line != stories::lineId("whats_up"));
                    }
                    assert(most >= std::min(3, takes) && static_cast<int>(all.size()) >= std::min(takes, 6));
                }
            game::chatterTakes = 0;
            game::storyVoice = before;
            rnd::engine() = random;
        }
        game::storyVoice = [&](std::uint64_t) { return std::vector<std::string>{"whats_up"}; };  // nothing to go on with
        call(0), said({});
        {  // the voice loses its stories while the call begins: the one it still has, else small talk; a story cut short ends there
            const std::vector<std::string> small = {"whats_up", "goodbye_response", "listening_setup_relaxed", "listening_impressed"};
            std::size_t after = 1;
            bool girlsStay = true;
            game::storyVoice = [&](std::uint64_t) {
                if (game::storyLines.size() < after) return game::both(small, game::both(tells(party), girlsStay ? tells(girls) : tells(party)));
                return girlsStay ? game::both(small, tells(girls)) : small;
            };
            for (int i = 0; i < 6; i++) call(0), said(game::both(game::both({"whats_up"}, tells(girls)), {"goodbye_response"}));
            girlsStay = false;
            call(0);
            assert(game::storyLines.size() >= 5 && game::storyLines.size() <= 10 && game::storyLines.back().line == stories::lineId("goodbye_response"));
            after = 3;
            call(0);  // (no pause twice over)
            assert(game::storyLines.size() == 4 && game::storyLines[3].line == stories::lineId("goodbye_response"));
        }
        {  // generic calls: as often as stories, none of the lines twice, either goodbye
            talkplan::tuning.generic = 50;
            const std::vector<std::string> small = {"chat_segue", "phone_mutter_amused", "phone_mutter_bored", "listening_setup_relaxed", "listening_setup_mean",
                                                    "listening_mean", "listening_impressed", "listening_couple_no", "listening_cool"};
            game::storyVoice = [&](std::uint64_t) { return game::both(game::both(small, {"whats_up", "goodbye_response", "goodbye_start", "listening_setup_hurried_loco"}), tells(party)); };
            int generic = 0;
            std::set<std::size_t> lengths;
            std::set<std::uint32_t> byes, used;
            for (int i = 0; i < 400; i++) {
                call(0);
                const auto& l = game::storyLines;
                assert(l.front().line == stories::lineId("whats_up"));
                if (l[1].line == stories::lineId((party + "_initiate_part1").c_str())) continue;
                generic++, lengths.insert(l.size() - 2), byes.insert(l.back().line);
                std::set<std::uint32_t> here;
                for (std::size_t k = 1; k + 1 < l.size(); k++) assert(here.insert(l[k].line).second), used.insert(l[k].line);
                for (std::size_t k = 1; k < l.size(); k++) assert(l[k].at >= l[k - 1].at + 4000 && l[k].at <= l[k - 1].at + 18500);
            }
            {  // the other end: one voice a call, no phrase twice before all are said, only while the Ryder is silent, most of the pause
                std::set<int> voices, phrases;
                std::uint64_t spoken = 0, silent = 0, answered = 0, longest = 0, answers = 0, pauses = 0;
                int last = -1;
                for (int i = 0; i < 60; i++) {
                    call(0);
                    const auto& w = game::wallas;
                    assert(!w.empty());
                    const int voice = walla::kPhrase[w[0].first].voice;
                    assert(voice != last);
                    last = voice, voices.insert(voice);
                    std::map<int, int> times;
                    for (std::size_t k = 0; k < w.size(); k++) {
                        const auto& p = walla::kPhrase[w[k].first];
                        const std::uint64_t from = w[k].second, to = from + static_cast<std::uint64_t>(p.ms);
                        assert(p.voice == voice && ++times[w[k].first] <= 2);
                        assert(k + 1 == w.size() || to + 250 <= w[k + 1].second);
                        for (const auto& l : game::storyLines) assert(to <= l.at || from >= l.at + 3000);
                        phrases.insert(w[k].first), spoken += to - from;
                    }
                    for (const auto& l : game::storyLines) {  // how long the Ryder takes to answer the last phrase
                        std::uint64_t end = 0;
                        for (const auto& [phrase, from] : w) if (from < l.at) end = from + static_cast<std::uint64_t>(walla::kPhrase[phrase].ms);
                        if (end) answered += l.at - end, answers++, longest = std::max(longest, l.at - end);
                    }
                    pauses += game::storyLines.size() - 1;
                    for (std::size_t k = 1; k < game::storyLines.size(); k++) silent += game::storyLines[k].at - game::storyLines[k - 1].at - 3000;
                }
                std::printf("the other end speaks %d%% of the pauses\n", static_cast<int>(spoken * 100 / silent));
                std::printf("the pauses last %d ms\n", static_cast<int>(silent / std::max<std::uint64_t>(1, pauses)));
                std::printf("answered after %d ms, %d at most\n", static_cast<int>(answered / answers), static_cast<int>(longest));
                assert(longest <= 900);
                assert(voices.size() == static_cast<std::size_t>(walla::kVoices) && phrases.size() == static_cast<std::size_t>(walla::kPhrases));
                assert(spoken * 100 > silent * 55);
            }
            assert(generic > 160 && generic < 240 && lengths == (std::set<std::size_t>{3, 4, 5, 6, 7, 8}) && used.size() == small.size());
            assert(!used.count(stories::lineId("listening_setup_hurried_loco")));
            assert(byes == (std::set<std::uint32_t>{stories::lineId("goodbye_response"), stories::lineId("goodbye_start")}));
            game::storyVoice = [&](std::uint64_t) { return game::both({"whats_up", "goodbye_start"}, tells(party)); };  // stories only
            for (int i = 0; i < 20; i++) call(0), assert(game::storyLines.size() == 6 && game::storyLines.back().line == stories::lineId("goodbye_start"));
            talkplan::tuning.generic = 0;
        }
        game::storyVoice = everyone;
        // Never the one told last while there is another, in a call or between two.
        peds[two.a].seated = true;
        game::storyVoice = [&](std::uint64_t) { return game::both(game::both(tells(party), answers(party)), game::both(tells(girls), answers(girls))); };
        std::uint32_t before = 0;
        for (int i = 0; i < 20; i++) {
            if (i % 3) call(0); else run({one, two});
            const std::uint32_t first = game::storyLines.at(0).line;
            assert(first != before);
            before = first;
        }
        talkplan::tuning = usual;
        game::storyVoice = everyone;
        for (const auto& h : {one, two, three}) peds.erase(h.a);
        game::storyOnRide = true;
    }
    {  // key messages kept from the game while typing (key_guard.h)
        KeyGuard g;
        assert(!g.active(1000) && !g.down('W', false, 1000));  // W goes down before the box opens: the game's
        g.keepAll(1100);
        assert(g.active(1100) && g.character(1100));
        assert(!g.down('W', true, 1110) && !g.up('W'));  // so are its repeats and its release
        assert(g.down('M', false, 1200) && g.down('M', true, 1210) && g.up('M', false) && g.up('M') && !g.up('M'));
        // Esc closes the box: its message may come after we saw the key, and it may be held for long.
        assert(g.down(27, false, 1300));
        g.keep(27, 5000);
        assert(g.active(5000) && !g.character(5000) && g.down(27, true, 5000) && g.up(27));
        assert(!g.down('M', false, 5000));                             // the other keys are the game's again
        assert(g.down(27, false, 5499) && !g.down(27, false, 5500));  // and that one soon after
        assert(!g.active(5500) && !g.down(0, false, 0) && !g.down(300, false, 0));
        g.keepAll(6000);
        assert(g.down('M', false, 6000));
        g.lostFocus();
        assert(!g.up('M'));
    }
    {  // the game's phone moving under the open app (phone_focus.h)
        PhoneFocusHold h;
        assert(h.holds(1000, 1100) && !h.holds(1000, 1150));  // no press of ours: closes, after a moment's wait for one
        h.pressed(2000);
        assert(h.holds(2050, 2060) && h.holds(2050, 60000));  // our Left moved it: stays open from then on
        assert(!h.holds(9000, 9200));                          // a later change of its own (a call) closes
        h.pressed(10000);
        assert(h.holds(9990, 10000));  // the game saw the press a frame before us
        h.pressed(20000);
        assert(h.holds(9990, 20000));  // still off our tile, further presses: open
        assert(!h.holds(20601, 20800) && h.holds(20600, 20800));
        h.reset();
        assert(!h.holds(20600, 20800));
    }
    std::printf("charge lists with the surge after another add-on: %d\n", surgeLast);
    assert(surgeLast > 1);
    {  // remarks: what jolts and goodbyes sound like
        using remarks::Jolt;
        assert(remarks::goodbyes(5) == remarks::goodbyes(4) && remarks::goodbyes(3) != remarks::goodbyes(4) && remarks::goodbyes(2) == remarks::goodbyes(1));
        game::storyOnRide = false;
        mod::start();
        const game::PedHandle one{900001, 0}, two{900002, 0};
        peds[one.a] = {}, peds[two.a] = {};
        peds[one.a].seated = peds[two.a].seated = true;
        const auto run = [&](int ms) { for (int i = 0; i < ms; i += 50) now += 50, remarks::update(); };
        const auto names = [&](Jolt j) { return remarks::toJolt(j); };
        const auto in = [&](std::uint32_t line, Jolt j) { const auto n = names(j); return std::count(n.begin(), n.end(), game::remarkName(line)) == 1; };
        auto& said = game::remarksSaid;
        run(20000);  // a goodbye left over from the last ryde
        std::set<std::uint32_t> variety[2];
        for (int i = 0; i < 60; i++)
            for (const Jolt j : {Jolt::Bump, Jolt::Crash}) {
                said.clear();
                remarks::react({one, two}, j);
                run(7000);
                assert(said.size() == 2 && said[0].ped != said[1].ped && in(said[0].line, j) && in(said[1].line, j) && !remarks::reacting() && !remarks::any());
                for (const auto& r : said) variety[j == Jolt::Crash].insert(r.line);
            }
        assert(variety[0].size() == 4 && variety[1].size() == 3);
        said.clear(), game::hushes.clear();  // a bump that turns out a crash: only the crash
        remarks::react({one}, Jolt::Bump), run(100), remarks::react({one}, Jolt::Crash), run(100), remarks::react({one}, Jolt::Bump), run(1000);
        assert(said.size() == 1 && in(said[0].line, Jolt::Crash) && game::hushes.empty());
        remarks::react({one}, Jolt::Bump), run(900);  // the next one breaks off the line being said
        assert(said.size() == 2 && in(said[1].line, Jolt::Bump) && game::hushes.size() == 1);
        run(5000), said.clear();
        game::remarksShy = true, remarks::react({one}, Jolt::Bump), run(3000), game::remarksShy = false;
        assert(said.size() == 1 && said[0].insisted);
        run(3000), said.clear();
        game::remarkVoice = [](std::uint64_t) { return std::vector<std::string>{"generic_shocked"}; };  // only one of them in the voice
        for (int i = 0; i < 10; i++) remarks::react({one}, Jolt::Bump), run(4000);
        assert(said.size() == 10 && !remarks::any());
        remarks::react({one}, Jolt::Crash), remarks::say(two, remarks::hellos("Lucia"), 0, "hello"), run(8000);  // none of them
        assert(said.size() == 10 && !remarks::any());
        game::remarkVoice = [](std::uint64_t) { return game::kRemarks; };
        remarks::react({one}, Jolt::Crash), remarks::say(one, remarks::goodbyes(1), 0, "goodbye"), run(9000);  // the goodbye after it
        assert(said.size() == 12 && in(said[10].line, Jolt::Crash) && said[11].at >= said[10].at + 1500);
        remarks::react({one}, Jolt::Crash), remarks::forget(), run(3000);
        assert(said.size() == 12 && !remarks::reacting());
        {  // the driver: a line not in their voice gives way to the other, and none is no trouble
            assert(remarks::lineOf("#1EDC3A76") == 0x1EDC3A76u && remarks::lineOf("generic_greet") == 0x9C023ECAu);
            const auto before = game::driverSaid.size();
            game::driverMute = {remarks::lineOf("greet_response"), remarks::lineOf("#030686CD")};
            for (int i = 0; i < 10; i++) remarks::driverSays(one, remarks::driverHellos(), 0, "hello"), run(5000);
            assert(game::driverSaid.size() == before + 10 && game::driverSaid.back().line == remarks::lineOf("greet_friendly"));
            game::driverMute.insert(remarks::lineOf("greet_friendly"));
            remarks::driverSays(one, remarks::driverHellos(), 0, "hello"), run(9000)  /* three lines, each asked twice */;
            assert(game::driverSaid.size() == before + 10 && !remarks::any());
            game::driverChecks = true, game::driverMute.erase(remarks::lineOf("greet_friendly"));  // from here on only those they have
            for (int i = 0; i < 10; i++) remarks::driverSays(one, remarks::driverHellos(), 0, "hello"), run(2000);
            assert(game::driverSaid.size() == before + 20);
            game::driverMute.clear();
            std::set<std::uint32_t> words;
            for (int i = 0; i < 80; i++) {  // after a crash and a second one at once: one word, after everyone's own
                said.clear();
                const auto from = game::driverSaid.size();
                remarks::react({one, two}, Jolt::Crash), run(600), remarks::react({one, two}, Jolt::Crash), run(1700);
                assert(remarks::reacting());
                run(6000);
                assert(game::driverSaid.size() == from + 1 && !remarks::reacting() && !remarks::any() && !game::driverOver);
                for (const auto& r : said) assert(game::driverSaid.back().at >= r.at + (r.at > said[1].at ? 1500 : 0));
                words.insert(game::driverSaid.back().line);
            }
            assert(words.size() == 6 && remarks::driverGoodbyes(3, true).empty() && remarks::driverGoodbyes(1, false).size() == 1);
            const auto from = game::driverSaid.size();
            remarks::react({one}, Jolt::Bump), run(5000);
            assert(game::driverSaid.size() == from);  // not after a bump
            said.resize(12);
        }
        {
        }
        const auto oldVoice = game::storyVoice;  // a story: broken off, then on with the next line
        game::storyVoice = [](std::uint64_t) { return game::both(game::storyParts("group_vc_party_scene", "initiate", 4), game::storyParts("group_vc_party_scene", "respond", 4)); };
        game::storyLines.clear(), game::phones.clear();
        stories::begin({one, two});
        bool jolted = false;
        std::uint64_t joltAt = 0;
        for (int i = 0; i < 1200 && stories::telling(); i++) {
            now += 50;
            stories::update(remarks::reacting());
            if (!jolted && game::storyLines.size() == 3 && now - game::storyLines[2].at > 1000)
                jolted = true, joltAt = now, stories::interrupt(), remarks::react({one, two}, Jolt::Crash);
            remarks::update();
        }
        assert(jolted && !stories::telling() && game::storyLines.size() == 8 && said.size() == 14);
        assert(game::storyLines[3].at > std::max(said[12].at, said[13].at) + 1500 && game::storyLines[3].at < joltAt + 6500);
        for (std::size_t i = 0; i < 8; i++)
            assert(game::storyLines[i].line == stories::lineId(((i % 2 ? "group_vc_party_scene_respond_part" : "group_vc_party_scene_initiate_part") + std::to_string(i / 2 + 1)).c_str()));
        // A phone call: the same, and the phone stays at the ear.
        game::storyVoice = [](std::uint64_t) { return game::both(game::storyParts("group_vc_party_scene", "initiate", 4), {"whats_up", "goodbye_response"}); };
        game::storyLines.clear(), said.clear();
        calls::begin(one, 200000, calls::Way::Out);
        joltAt = 0;
        for (int i = 0; i < 4000 && calls::on(); i++) {
            now += 50;
            calls::update(remarks::reacting());
            if (!joltAt && game::storyLines.size() == 2 && now - game::storyLines[1].at > 1000)
                joltAt = now, calls::interrupt(), remarks::react({one}, Jolt::Bump);
            if (joltAt && said.empty()) assert(game::phones.count(one.a));
            remarks::update();
        }
        assert(joltAt && !calls::on() && said.size() == 1 && game::storyLines.size() == 6 && game::phones.empty());
        assert(game::storyLines[2].at >= said[0].at + 1500 && game::storyLines[2].line == stories::lineId("group_vc_party_scene_initiate_part2"));
        game::storyVoice = oldVoice, game::storyLines.clear();

        ridescore::start();  // what counts as a new one
        const auto felt = [] { return std::make_pair(ridescore::score().felt[0], ridescore::score().felt[1]); };
        std::uint64_t t = 1000000;
        const auto smooth = [&](int ms) { for (int i = 0; i < ms; i += 50) ridescore::sample(t += 50, 0, 0, 1, 15), ridescore::collision(t, 0); };
        smooth(2000);
        ridescore::collision(t, 100), smooth(2000);
        assert(felt() == std::make_pair(0, 0));  // a scrape is nothing
        ridescore::collision(t, 1000), ridescore::collision(t + 50, 2000), smooth(2000);
        assert(felt() == std::make_pair(1, 0));
        ridescore::collision(t, 1000), ridescore::collision(t + 50, 30000), smooth(3000);
        assert(felt() == std::make_pair(2, 1));
        for (int i = 0; i < 6; i++) ridescore::sample(t += 50, 0, 0, 1.8f + 0.15f * static_cast<float>(i), 15);  // a landing, harder and harder
        smooth(3000);
        assert(felt() == std::make_pair(3, 1));
        for (int i = 0; i < 20; i++) ridescore::sample(t += 50, 0.8f, 0, 1, 15);  // hard cornering is no bump
        smooth(3000);
        assert(felt() == std::make_pair(3, 1));
        for (int i = 0; i < 40; i++) ridescore::sample(t += 50, 0, 0, 1, 0);
        ridescore::collision(t, 30000), smooth(2000);
        assert(felt() == std::make_pair(3, 1));  // hit while stopped: the score lets it go
        ridescore::stop();
        peds.erase(one.a), peds.erase(two.a);
        game::storyOnRide = true;
    }
    {  // the Force settings: how many Ryders, and what they do, with chances of 0
        talkplan::tuning = talkplan::Tuning{};
        talkplan::tuning.storyChance = talkplan::tuning.callChance = 0;
        enterWorks = true, spawnFails = false;
        enum class Talk { None, Story, In, Out };
        const auto trip = [&](const std::string& force, int ryders, std::initializer_list<Talk> expected) {
            std::set<int> seen;
            for (int turn = 0; turn < 12; turn++) {
                game::storyLines.clear(), game::callSounds.clear(), game::phones.clear(), game::ringing = false;
                ini = "[Debug]\r\nDebug=1\r\n" + force;
                mod::start();
                press(I::MissionKey);
                here = {300, 300, 20};
                const std::uint64_t first = nextPed;
                until(S::DrivingToPickup);
                frame(100);
                here = stopOf(named(false));
                until(S::Driving);
                for (int i = 0; i < 38; i++) frame(100);
                assert(game::callSounds.empty() && game::phones.empty());  // a forced call waits 4 s
                for (int i = 0; i < 90; i++) frame(100);
                int aboard = 0;
                for (const auto& p : peds) aboard += p.first >= first && p.second.seated && !p.second.released;
                assert(ryders ? aboard == ryders : aboard >= 1 && aboard <= 3);
                const auto& c = game::callSounds;
                const Talk talk = !c.empty() ? (c[0] >= game::Sound::Ringtone ? Talk::In : Talk::Out) : !game::storyLines.empty() ? Talk::Story : Talk::None;
                assert(std::count(expected.begin(), expected.end(), talk) && (talk == Talk::None || talk == Talk::Story ? true : aboard == 1));
                assert(talk == Talk::None || shows("forced"));
                seen.insert(static_cast<int>(talk));
            }
            assert(seen.size() == expected.size());
        };
        trip("ForceRyders=1\r\n", 1, {Talk::None});
        trip("ForceRyders=3\r\n", 3, {Talk::None});
        trip("ForceRyders=2\r\nForceConversation=1\r\n", 2, {Talk::Story});
        trip("ForceConversation=1\r\n", 0, {Talk::Story, Talk::In, Talk::Out});
        trip("ForceIncomingCall=1\r\n", 1, {Talk::In});
        trip("ForceOutgoingCall=1\r\n", 1, {Talk::Out});
        trip("ForceIncomingCall=1\r\nForceOutgoingCall=1\r\n", 1, {Talk::In, Talk::Out});
        trip("ForceRyders=2\r\nForceIncomingCall=1\r\n", 2, {Talk::None});  // the number of Ryders goes first
    }
    {  // luggage: who has some, and how a suitcase hangs from the hand
        using K = bags::Kind;
        const auto rolled = [](std::vector<std::string> from, std::vector<std::string> to, int wealthFrom = 1, int wealthTo = 1) {
            locations::Location a, b;
            a.types = from, a.wealth = wealthFrom, b.types = to, b.wealth = wealthTo;
            std::set<K> seen;
            for (int i = 0; i < 200; i++) seen.insert(bags::roll(a, b));
            return seen;
        };
        assert(rolled({"airportarrival"}, {"bar"}) == std::set<K>{K::None});  // (chances 0 up to here)
        bags::chances.luggage = bags::chances.briefcase = 100, bags::chances.goingHome = 25;
        const std::set<K> luggage{K::Suitcase, K::Duffle};
        for (const char* t : {"airportarrival", "airportdeparture", "airportprivate", "cruise", "hotel", "resort"})
            assert(rolled({"hotel"}, {t}) == luggage && rolled({"resort", "retail"}, {t}) == luggage && rolled({"house"}, {t}) == luggage);
        for (const char* t : {"airportarrival", "airportdeparture", "airportprivate", "cruise"}) assert(rolled({t}, {"bar"}) == luggage);
        for (const char* t : {"bar", "restaurant", "attraction", "beach", "retail"})  // hotel guests out for the day
            assert(rolled({"hotel"}, {t}) == std::set<K>{K::None} && rolled({"resort"}, {t}) == std::set<K>{K::None});
        assert(rolled({"hotel"}, {"marina"}) == std::set<K>{K::Duffle} && rolled({"house"}, {"marina"}) == std::set<K>{K::None});
        for (const char* home : {"house", "apartment"}) {
            assert(rolled({"hotel"}, {home}) == (std::set<K>{K::None, K::Duffle, K::Suitcase}));
            int some = 0;
            locations::Location a, b;
            a.types = {"resort"}, b.types = {home};
            for (int i = 0; i < 4000; i++) some += bags::roll(a, b) != K::None;
            assert(some > 880 && some < 1120);  // a quarter
        }
        assert(rolled({"hotel", "retail"}, {"bar"}) == (std::set<K>{K::None, K::Shopping}));
        for (const char* t : {"airportarrival", "hotel", "cruise"})  // on business
            assert(rolled({t}, {"office"}) == std::set<K>{K::Briefcase} && rolled({"office"}, {t}) == std::set<K>{K::Briefcase});
        const std::set<K> briefcase{K::Briefcase}, nothing{K::None};
        for (const char* home : {"house", "apartment", "home"}) {
            for (const int wealth : {1, 2, 3}) assert(rolled({home}, {"office"}, 0, wealth) == briefcase && rolled({"office"}, {home}, wealth, 0) == briefcase);
            assert(rolled({home}, {"office"}, 3, 0) == nothing && rolled({"office"}, {home}, 0, 3) == nothing);  // the office's wealth counts
        }
        assert(rolled({"hotel"}, {"office"}, 0, 0) == briefcase && rolled({"office"}, {"bar"}, 0, 0) == nothing);
        assert(rolled({"office"}, {"bar"}) == std::set<K>{K::Briefcase} && rolled({"bar"}, {"office"}) == std::set<K>{K::None});
        assert(rolled({"retail"}, {"hotel"}) == (std::set<K>{K::None, K::Shopping}) && rolled({"house"}, {"bar"}) == std::set<K>{K::None});
        bags::chances.luggage = 60;
        assert(rolled({"hotel"}, {"cruise"}) == (std::set<K>{K::None, K::Suitcase, K::Duffle}));
        bags::chances.luggage = bags::chances.briefcase = bags::chances.goingHome = 0;

        const auto near = [](hang::V a, hang::V b) { return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) + std::fabs(a.z - b.z) < 1e-3f; };
        for (int i = 0; i < 200; i++) {
            const auto r = [] { return static_cast<float>(rnd::between(-1500, 1500)) / 1000; };
            const hang::Turn hand = hang::turned({r(), 2 * r(), 2 * r()});
            assert(near(hang::cross(hand.x, hand.y), hand.z));
            hang::Turn turn;
            hang::V away;
            const hang::V ahead = hang::unit({r(), r() + 2, 0}), low{-0.30f, -0.11f, 0}, high{0.29f, 0.12f, 0.49f};
            hang::inLeftHand(low, high, ahead, 0.11f, 0.07f, turn, away);
            const hang::Turn local = hang::turned(hang::angles(hang::seenFrom(hand, turn)));  // as given to the game
            const hang::Turn world{hang::apply(hand, local.x), hang::apply(hand, local.y), hang::apply(hand, local.z)};
            assert(near(world.x, turn.x) && near(world.y, turn.y) && near(world.z, {0, 0, 1}) && near(hang::cross(turn.x, turn.y), turn.z));
            const hang::V top = away + hang::apply(turn, {-0.005f, 0.005f, 0.49f}), left = hang::cross({0, 0, 1}, ahead);
            assert(near(top, left * 0.07f - hang::V{0, 0, 0.11f}));  // left of the hand, away from the body, and below it
            assert(near(turn.x, ahead * -1));  // its long side along the way they look
            assert(near(hang::straightened({turn.x * 7, turn.y * 7, turn.z * 7}).y, turn.y));
        }
    }
    {  // suitcases into the trunk and out again
        talkplan::tuning = talkplan::Tuning{};
        talkplan::tuning.storyChance = talkplan::tuning.callChance = 0;
        enterWorks = true, spawnFails = false;
        std::vector<std::string> logBefore;
        const auto begin = [&](int ryders, int luggage, bool ownTrunk = true) {
            game::trunkUsable = ownTrunk;
            ini = "[Debug]\r\nDebug=1\r\nForceRyders=" + std::to_string(ryders) + "\r\nForceLuggage=" + std::to_string(luggage) + "\r\n";
            mod::start();
            press(I::MissionKey);
            here = {300, 300, 20};
            until(S::DrivingToPickup);
            frame(100);
            const std::string to = named(true);
            here = stopOf(named(false));
            until(S::Boarding);
            return to;
        };
        const auto inHands = [] { return static_cast<int>(game::worldBags.size()); };
        // To the drop-off, until they are all out and on their way to the trunk (or away from the door with what they have).
        const auto arrive = [&](const std::string& to) {
            for (int i = 0; i < 40; i++) frame(100);
            here = stopOf(to);
            until(S::Leaving);
        };
        const auto rated = [&] { return shows("Ryde rating"); };
        for (const int ryders : {1, 2, 3}) {
            for (int again = 0; again < 3; again++) {
                const int opened = game::lidsOpened, shut = game::lidsShut, made = game::bagsMade;
                const std::string to = begin(ryders, 1);
                assert(inHands() == ryders);
                int most = inHands();
                std::uint64_t up = 0;  // since the lid was asked to open
                while (mission::stage() == S::Boarding) {
                    frame(100);
                    assert(inHands() <= most);
                    if (game::lidWanted && !up) up = now;
                    if (inHands() < most && most == ryders) assert(now - up >= 1000);  // not at once: they reach in first
                    if (game::lidsShut > shut && up) assert(now - up >= 1700 && now - up < 6000), up = 0;
                    if (inHands() < most) assert(game::lidsOpened == opened + 1);  // gone only once the lid is up
                    most = inHands();
                    if (most) assert(game::lidsShut == shut);  // open until the last one is in
                }
                assert(!inHands() && game::lidsOpened == opened + 1 && game::lidsShut == shut + 1 && game::bagsMade == made + ryders);
                const long long paid = paidBuck + paidCash;
                arrive(to);
                bool all = false;
                for (int i = 0; i < 400 && mission::stage() == S::Leaving; i++) {
                    frame(50);
                    all = all || inHands() == ryders;
                    if (mission::stage() == S::Leaving) assert(paidBuck + paidCash == paid);  // not before they have them all
                    if (game::lidsShut > shut + 1) assert(all);
                }
                assert(mission::stage() == S::Standby && all && inHands() == ryders);
                assert(game::lidsOpened == opened + 2 && game::lidsShut == shut + 2 && !game::lidWanted);
                for (int i = 0; i < 30; i++) frame(100);
                assert(rated() && paidBuck + paidCash > paid && !shows("Kept luggage"));
                const auto first = game::bagModels.end() - 2 * ryders;  // the same ones back
                assert(std::multiset<std::string>(first, first + ryders) == std::multiset<std::string>(first + ryders, game::bagModels.end()));
                for (auto m = first; m != game::bagModels.end(); ++m) assert(m->find("luggage") != std::string::npos);
            }
        }
        for (const int moves : {0, 1}) {  // the driver leaves with them (or first rolls on a little: then they follow)
            const std::string to = begin(2, 1);
            until(S::Driving);
            const long long paid = paidBuck + paidCash;
            const int shut = game::lidsShut;
            arrive(to);
            game::noTrunkWalk = true;
            for (int i = 0; i < 40; i++) frame(100);
            const std::size_t before = game::remarksSaid.size();
            assert(mission::stage() == S::Leaving && !inHands() && shows("Ryders are unloading"));
            if (moves) {
                here.x += 8;
                for (int i = 0; i < 40; i++) frame(100);
                assert(mission::stage() == S::Leaving && !inHands());
            }
            // They shout as it starts to leave, each once (also when it only rolled on, above), a line of theirs; not at the 20 m again.
            const std::size_t spoken = game::remarksSaid.size();
            const auto shouts = [&](std::size_t from) {
                std::multiset<std::uint64_t> who;
                for (std::size_t i = from; i < game::remarksSaid.size(); i++)
                    if (game::fits(remarks::toTheft(), game::remarksSaid[i].line)) who.insert(game::remarksSaid[i].ped);
                return who;
            };
            for (int i = 0; i < 9; i++) here.x += 1, frame(100);
            assert(mission::stage() == S::Leaving && shouts(moves ? before : spoken).size() == 2);
            here.x += 21;
            for (int i = 0; i < 30 && mission::stage() == S::Leaving; i++) frame(100);
            assert(mission::stage() == S::Standby && !inHands() && game::lidsShut == shut);  // (it wasn't open yet)
            for (int i = 0; i < 30; i++) frame(100);
            assert(shouts(before).size() == 2);
            assert(rated() && shows("Kept luggage") && shows("None") && paidBuck + paidCash > paid);  // the fare, no tip
            bool review = false;
            for (const char* line : reviews_data::kLuggageReviews) review = review || shows(line);
            assert(review && std::strlen(reviews_data::kLuggageReviews[0]) <= 42);
            assert(records::current().recent.back().stars == 1 && records::current().recent.back().tip == 0);
            game::noTrunkWalk = false;
        }
        {  // they can't get to it at the drop-off: they have the suitcase all the same, and nobody is blamed
            const std::string to = begin(1, 1);
            until(S::Driving);
            arrive(to);
            game::noTrunkWalk = true;
            int waited = 0;
            for (; waited < 600 && mission::stage() == S::Leaving; waited++) frame(100);
            assert(mission::stage() == S::Standby && waited > 150 && waited < 300 && inHands() == 1);
            for (int i = 0; i < 30; i++) frame(100);
            assert(rated() && !shows("Kept luggage"));
        }
        const auto noTrunk = [&](int luggage, bool usable, bool sticks) {  // in and out by the car door, as shopping bags
            const int opened = game::lidsOpened;
            const std::string to = begin(2, luggage, usable);
            assert(inHands() == 2);
            until(S::Driving);
            assert(!inHands() && (sticks || game::lidsOpened == opened));
            arrive(to);
            until(S::Standby);
            assert(inHands() == 2 && (sticks || game::lidsOpened == opened));
        };
        noTrunk(1, true, false);  // (can't be reached at the pickup)
        game::noTrunkWalk = false;
        noTrunk(1, false, false);  // the engine is in the back
        noTrunk(2, true, false), noTrunk(3, true, false);  // a briefcase and a duffle bag come into the cabin
        assert(game::bagModels.back() == "prop_am_con_bag_player_duffle_01a");
        game::trunkSticks = true, noTrunk(1, true, true), game::trunkSticks = false;  // the lid never opens: it goes on without
        begin(2, 1);  // called off with the lid up
        for (int i = 0; i < 100 && !game::lidWanted; i++) frame(50);
        assert(game::lidWanted);
        press(I::MissionKey);
        assert(!mission::active() && !game::lidWanted && !inHands());
        bags::chances.luggage = 100;
    }
    std::puts("PASS");
}
