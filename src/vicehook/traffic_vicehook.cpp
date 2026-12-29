// The cars around the player and the light ahead, for the late timer. From the Wait Your Turn mod
// (github.com/dydrmr/WaitYourTurn, src/vicehook/game.cpp), where both work in the game.
#include "natives.h"  // includes main.h, types.h and nativecaller.h

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "game.h"

namespace {

// What these do is from github.com/ragetools/vi-natives (natives/PATH and natives/VEHICLE).
constexpr uint64_t kJunctionIdAt = 0x59B3347D71B7FBF2ull;          // (coords, int* id) -> bool
constexpr uint64_t kJunctionEntranceAt = 0x9504A68AF6E55DABull;    // (id, coords) -> the entrance within 30 m, or -1
constexpr uint64_t kJunctionEntranceInfo = 0xC20997AF2658F6ADull;  // (id, entrance, 0x40-byte struct*) -> bool
constexpr uint64_t kStoppedAtLights = 0xA6F8F9EADD35F464ull;       // (vehicle) -> bool
constexpr int kInfoHeading = 0x10 / 4;  // in that struct: degrees, the way cars drive in
constexpr int kInfoLight = 0x30 / 4;    // 0 green, 1 amber, 2 red, 3 none
constexpr float kLookAhead = 8.0f;      // from the middle of the car towards the stop line
constexpr float kSameDirection = 0.6f;
constexpr ULONGLONG kLightMs = 200, kRoundMs = 333;
constexpr size_t kAtOnce = 8;           // cars looked at in one frame: all in one could make the game stutter
constexpr int kMost = 512;

bool playersCar(Ped& me, Vehicle& car) {
    me = PLAYER::PLAYER_PED_ID();
    if (!me.valid()) return false;
    car = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    return car.valid();
}

// Whether [address, address + size) can be read without a crash.
bool readable(uint64_t address, uint64_t size) {
    const uint64_t end = address + size;
    while (address < end) {
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<const void*>(address), &info, sizeof(info))) return false;
        if (info.State != MEM_COMMIT || (info.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
        address = reinterpret_cast<uint64_t>(info.BaseAddress) + info.RegionSize;
    }
    return true;
}

// The game's own list of the vehicles around a ped. The native puts a pointer to the game's array in the buffer. The
// array has its count in cell 2 and 16-byte references from cell 5 on (the layout the Kerosene mods read in game).
// Nothing is added when it doesn't look like that.
void nearbyVehicles(Ped ped, std::vector<Entity>& out) {
    alignas(16) uint64_t buffer[8] = {};
    PED::GET_PED_NEARBY_VEHICLES(ped, reinterpret_cast<Any>(buffer));
    const uint64_t array = buffer[0];
    if (array < 0x10000 || (array & 7) || !readable(array, 5 * 8)) return;
    const uint64_t* cells = reinterpret_cast<const uint64_t*>(array);
    const uint64_t count = cells[2];
    if (count > static_cast<uint64_t>(kMost) || !readable(array + 5 * 8, count * 16)) return;
    for (uint64_t i = 0; i < count; ++i) {
        Entity e;
        e.a = cells[5 + i * 2];
        e.b = cells[6 + i * 2];
        out.push_back(e);
    }
}

// ViceHook's list lacks some traffic, the game's own reaches less far back: both. By radius from ViceHook 0.32.0 on,
// every vehicle in the game (from 0.14.0) before that.
void hookVehicles(const Vector3& middle, float radius, std::vector<Entity>& out) {
    using GetNear = int (*)(int kind, const Vector3* pos, float radius, Entity* out, int cap);
    using GetAll = int (*)(int kind, Entity* out, int cap);
    static const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    static const auto getNear = hook ? reinterpret_cast<GetNear>(GetProcAddress(hook, "worldGetNear")) : nullptr;
    static const auto getAll = hook ? reinterpret_cast<GetAll>(GetProcAddress(hook, "worldGetAll")) : nullptr;
    constexpr int kVehicles = 1;
    static Entity list[kMost];
    int count = getNear ? getNear(kVehicles, &middle, radius, list, kMost) : -1;
    if (count < 0 && getAll) count = getAll(kVehicles, list, kMost);
    for (int i = 0; i < std::min(count, kMost); ++i) out.push_back(list[i]);
}

// An ordinary driver the game holds at a red light. Police with the siren on, mission cars and anyone fleeing or after
// the player go where they like.
bool heldAtRed(Vehicle vehicle, Ped me) {
    if (!VEHICLE::IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS(vehicle)) return false;
    const Ped driver = VEHICLE::GET_DRIVER_OF_VEHICLE(vehicle);
    return driver.valid() && driver != me && !PED::IS_PED_DEAD_OR_DYING(driver, TRUE) &&
           !ENTITY::IS_ENTITY_A_MISSION_ENTITY(vehicle) && !VEHICLE::IS_VEHICLE_SIREN_ON(vehicle) &&
           !PED::IS_PED_FLEEING(driver) && !PED::IS_PED_IN_COMBAT(driver, me);
}

// The light at the entrance nearest a point that far ahead. FALSE when that one doesn't lead the way the car faces.
bool lightAt(const Vector3& car, float forwardX, float forwardY, float ahead, game::Light& out) {
    Vector3 at = car;
    at.x += forwardX * ahead;
    at.y += forwardY * ahead;
    alignas(16) int id[8] = {};
    if (!vh::invoke<bool>(kJunctionIdAt, at, reinterpret_cast<Any>(id))) return false;
    const int entrance = vh::invoke<int>(kJunctionEntranceAt, id[0], at);
    alignas(16) uint32_t info[64] = {};  // more room than the 0x40 bytes it needs
    if (entrance < 0 || !vh::invoke<bool>(kJunctionEntranceInfo, id[0], entrance, reinterpret_cast<Any>(info))) return false;
    float heading;
    std::memcpy(&heading, &info[kInfoHeading], sizeof(heading));
    heading *= 3.14159265f / 180;
    if (-std::sin(heading) * forwardX + std::cos(heading) * forwardY <= kSameDirection) return false;
    const uint32_t state = info[kInfoLight];
    out = state == 0 ? game::Light::Green : state == 1 ? game::Light::Amber : state == 2 ? game::Light::Red : game::Light::Unknown;
    return true;
}

std::vector<game::NearCar> g_cars, g_round;  // the last finished round's, and those of the round going on
std::vector<Entity> g_waiting;               // the round's vehicles; those from g_next on are still to be looked at
size_t g_next = 0;
ULONGLONG g_roundAt = 0, g_lightAt = 0;      // 0: none yet
game::Light g_light = game::Light::Unknown;

}  // namespace

namespace game {

void forgetTraffic() {
    g_cars.clear();
    g_round.clear();
    g_waiting.clear();
    g_next = 0;
    g_roundAt = g_lightAt = 0;
    g_light = Light::Unknown;
}

Light lightAhead() {
    static const bool can = [] {
        for (const uint64_t id : {kJunctionIdAt, kJunctionEntranceAt, kJunctionEntranceInfo})
            if (!nativeExists(id)) {
                log("late timer: this game build can't say what the light ahead shows, only the cars around count");
                return false;
            }
        return true;
    }();
    Ped me;
    Vehicle car;
    if (!can || !playersCar(me, car)) return Light::Unknown;
    const ULONGLONG t = GetTickCount64();
    if (g_lightAt && t - g_lightAt < kLightMs) return g_light;
    g_lightAt = t;
    g_light = Light::Unknown;
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(car, FALSE), forward = ENTITY::GET_ENTITY_FORWARD_VECTOR(car);
    const float length = std::hypot(forward.x, forward.y);
    if (length < 0.01f) return g_light;
    const float x = forward.x / length, y = forward.y / length;
    // On the far side of a narrow junction the nearest entrance can be the oncoming one: look again, nearer.
    if (!lightAt(at, x, y, kLookAhead, g_light)) lightAt(at, x, y, 0, g_light);
    return g_light;
}

const std::vector<NearCar>& carsNear(float range) {
    static const bool can = nativeExists(kStoppedAtLights);
    Ped me;
    Vehicle mine;
    if (!playersCar(me, mine)) {
        forgetTraffic();
        return g_cars;
    }
    const Vector3 middle = ENTITY::GET_ENTITY_COORDS(mine, FALSE);
    const ULONGLONG t = GetTickCount64();
    if (g_next >= g_waiting.size() && (!g_roundAt || t - g_roundAt >= kRoundMs)) {
        g_roundAt = t;
        g_next = 0;
        g_waiting.clear();
        g_round.clear();
        std::vector<Entity> found;
        hookVehicles(middle, range, found);
        nearbyVehicles(me, found);
        for (const Entity& e : found)
            if (e.valid() && e != mine && std::find(g_waiting.begin(), g_waiting.end(), e) == g_waiting.end()) g_waiting.push_back(e);
        if (g_waiting.empty()) g_cars.clear();
    }
    if (g_next >= g_waiting.size()) return g_cars;
    for (const size_t end = std::min(g_waiting.size(), g_next + kAtOnce); g_next < end; ++g_next) {
        const Entity e = g_waiting[g_next];
        if (!ENTITY::DOES_ENTITY_EXIST(e)) continue;
        const Vector3 at = ENTITY::GET_ENTITY_COORDS(e, FALSE);
        if (std::hypot(at.x - middle.x, at.y - middle.y) > range) continue;
        const Vector3 forward = ENTITY::GET_ENTITY_FORWARD_VECTOR(e);
        g_round.push_back({{at.x, at.y, at.z}, {forward.x, forward.y, forward.z}, ENTITY::GET_ENTITY_SPEED(e), can && heldAtRed(e, me)});
    }
    if (g_next >= g_waiting.size()) g_cars.swap(g_round);
    return g_cars;
}

}  // namespace game
