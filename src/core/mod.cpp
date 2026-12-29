#include "mod.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "config.h"
#include "doorlines.h"
#include "editor.h"
#include "game.h"
#include "markers.h"
#include "ridescore.h"
#include "gforce.h"
#include "locations.h"
#include "mission.h"
#include "surge.h"
#include "tips.h"
#include "random.h"
#include "spawner.h"
#include "bags.h"
#include "waits.h"
#include "ui.h"

namespace mod {
namespace {

config::Settings settings;

// Add new debug readouts here: a row in a section, or a section of their own.
// ---- Collision natives, for the debug window and the ride score: sampled every frame while either needs them ---
struct CollisionLog {
    bool inCar = false;
    game::Collision now;
    std::uint64_t collidedAt = 0, damagedAt = 0;
    int collisions = 0, hits = 0;       // frames the collided flag was set (rising edges), damage hits
    std::string lastSource = "-";       // "vehicle", "object", "ped" (several: "vehicle+object")
    float peak = 0;                     // the highest intensity in the last 5 s
    std::vector<float> intensity;       // the last 5 s, 20 a second (the highest of each 50 ms)
    std::uint64_t sampledAt = 0;
    float bucket = 0;
    bool wasCollided = false;
};
CollisionLog collisions;

void sampleCollisions() {
    game::Collision c;
    collisions.inCar = game::carCollision(c);
    if (!collisions.inCar) return;
    if (!game::paused()) ridescore::collision(game::milliseconds(), c.intensity);
    const std::uint64_t t = game::milliseconds();
    collisions.now = c;
    if (c.collided) {
        collisions.collidedAt = t;
        if (!collisions.wasCollided) collisions.collisions++;
    }
    collisions.wasCollided = c.collided;
    if (c.byVehicle || c.byObject || c.byPed) {
        collisions.hits++;
        collisions.damagedAt = t;
        std::string s;
        for (const auto& [on, name] : {std::pair{c.byVehicle, "vehicle"}, {c.byObject, "object"}, {c.byPed, "ped"}})
            if (on) s += (s.empty() ? "" : "+") + std::string(name);
        collisions.lastSource = s;
    }
    collisions.bucket = std::max(collisions.bucket, c.intensity);
    if (t - collisions.sampledAt >= 50) {
        collisions.sampledAt = t;
        collisions.intensity.push_back(collisions.bucket);
        if (collisions.intensity.size() > 100) collisions.intensity.erase(collisions.intensity.begin());
        collisions.bucket = 0;
        collisions.peak = 0;
        for (float v : collisions.intensity) collisions.peak = std::max(collisions.peak, v);
    }
}

// "0.4 s ago", or "-" for never.
std::string ago(std::uint64_t at) {
    if (!at) return "-";
    char t[32];
    const double s = static_cast<double>(game::milliseconds() - at) / 1000;
    std::snprintf(t, sizeof t, s < 60 ? "%.1f s ago" : "%.0f s ago", s);
    return t;
}

void drawDebugWindow() {
    game::Position p;
    float heading;
    if (!game::playerPosition(p) || !game::playerHeading(heading)) return;
    char where[96], facing[32];
    std::snprintf(where, sizeof(where), "%.2f  %.2f  %.2f", p.x, p.y, p.z);
    std::snprintf(facing, sizeof(facing), "%.4f rad", heading);
    std::vector<ui::DebugSection> sections;
    // Game clock: weekday (0 = Sunday, as GTA V; confirmed in game: Friday reads 5), date with the month read as 0-based (as GTA V), time.
    const game::ClockDate d = game::clockDate();
    static const char* const kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    char date[64];
    std::snprintf(date, sizeof(date), "%s %04d-%02d-%02d %02d:%02d:%02d", d.weekday >= 0 && d.weekday <= 6 ? kDays[d.weekday] : "?",
                  d.year, d.month + 1, d.day, d.hours, d.minutes, d.seconds);
    const game::WeatherText weather = game::weather();
    sections.push_back({"Player", {{"Position", where}, {"Heading", facing}, {"Character", game::playerCharacter()}}});
    sections.push_back({"World",
                        {{"Game time", date},
                         {"Day of week", std::to_string(d.weekday), true},  // GET_CLOCK_DAY_OF_WEEK as returned
                         {"Weather", weather.state},
                         {"Rain", weather.rain},
                         {"Wind", weather.wind}}});
    ui::DebugSection stops;
    editor::addDebugLines(stops);
    sections.push_back(stops);
    mission::addDebugLines(sections);
    if (!gforce::history(gforce::X).empty()) {  // the last 5 s in a car (frozen once out of it)
        ui::DebugSection g{gforce::recording() ? "G-force" : "G-force (last car)", {}, {}};
        static const char* const kLabels[] = {"X lateral", "Y long.", "Z vertical"};
        for (int a = 0; a < 3; a++) {
            const auto axis = static_cast<gforce::Axis>(a);
            ui::DebugChart chart;
            chart.label = kLabels[a];
            chart.points = gforce::history(axis);
            for (float v : chart.points) chart.colours.push_back(gforce::colour(gforce::severity(axis, v)));
            const float latest = chart.points.back();
            char value[16];
            std::snprintf(value, sizeof(value), axis == gforce::Z ? "%.2f g" : "%+.2f g", latest);  // Z: 1.00 at rest
            chart.value = value;
            chart.valueColour = chart.colours.back();
            chart.low = axis == gforce::Z ? 0.0f : -1.0f;  // +-1 g; vertical 0 to 2 g around 1 g at rest
            chart.high = axis == gforce::Z ? 2.0f : 1.0f;
            chart.guide = axis == gforce::Z ? 1.0f : 0.0f;
            chart.slots = gforce::kSamples;
            g.charts.push_back(chart);
        }
        sections.push_back(g);
    }
    if (collisions.inCar || collisions.collisions || collisions.hits) {  // what the collision natives report
        ui::DebugSection cs{collisions.inCar ? "Collision" : "Collision (last car)", {}, {}};
        const game::Collision& c = collisions.now;
        cs.rows.push_back({"Collided now", c.collided ? "yes" : "no", false, c.collided ? ui::kDebugAlert : 0u});
        cs.rows.push_back({"Last collided", ago(collisions.collidedAt), true});
        cs.rows.push_back({"Collisions", std::to_string(collisions.collisions), true});
        char text[48];
        std::snprintf(text, sizeof text, "%.3f (peak %.3f)", c.intensity, collisions.peak);
        cs.rows.push_back({"Intensity", text, true});
        cs.rows.push_back({"Damaged by", collisions.lastSource, true});
        cs.rows.push_back({"Last damage", ago(collisions.damagedAt), true});
        cs.rows.push_back({"Damage hits", std::to_string(collisions.hits), true});
        if (!collisions.intensity.empty()) {
            ui::DebugChart chart;
            chart.label = "Intensity, last 5 s";
            std::snprintf(text, sizeof text, "%.3f", collisions.intensity.back());
            chart.value = text;
            chart.points = collisions.intensity;
            chart.low = 0;
            chart.high = std::max(1.0f, collisions.peak);  // grows with what it sees: its scale is unknown yet
            chart.guide = 0;
            chart.slots = 100;
            for (float v : chart.points) chart.colours.push_back(v > 0 ? ui::kDebugAlert : 0xF4F5FAFFu);
            cs.charts.push_back(chart);
        }
        sections.push_back(cs);
    }
    ui::debugWindow(sections);
}

void bind(game::Input::Kind action, std::string& name, const char* fallback, const char* setting) {
    if (game::bindKey(action, name)) return;
    if (name != fallback && game::bindKey(action, fallback)) {
        game::notify("RydeMeEscort.ini: can't use key " + name + ", using " + fallback);
        name = fallback;
        return;
    }
    game::notify(std::string("RydeMeEscort.ini: key ") + fallback + " is already taken. Choose another " + setting);
    name.clear();  // no key: nothing on screen names one
}

}  // namespace

void start() {
    settings = config::load();
    bind(game::Input::MissionKey, settings.missionKey, "M", "MissionKey");
    bind(game::Input::HonkKey, settings.honkKey, "E", "HonkKey");
    bind(game::Input::DeclineKey, settings.declineKey, "P", "DeclineKey");  // last: a key an older ini already uses stays with it
    rnd::seed(game::milliseconds());
    game::clearOldMarkers();
    markers::enable(settings.targetMarker || settings.passengerMarkers);
    game::Tuning tuning;
    tuning.markerOpacity = settings.markerOpacity;
    game::tune(tuning);
    game::setSoundVolume(settings.soundVolume);
    ui::setFrosted(settings.frostedPanels);
    ui::setHudScale(static_cast<float>(settings.hudSize) / 100);
    ridescore::setSensitivity(settings.drivingSensitivity, settings.collisionSensitivity);
    surge::setNoise(settings.surgeNoise);
    tips::configure(settings.tipScale);
    // The locations, read again at every (re)load. Once, when the mod first loads, the ones passengers can't be
    // picked up at are listed. (The list used to skip the read itself after the first load: a reload kept the old
    // locations.)
    static bool listed = false;
    const bool loaded = locations::load();
    const std::string count = std::to_string(locations::all().size());
    game::log(!loaded                    ? locations::loadProblem() + " Nothing is written to the file."
              : locations::usingBuiltIn() ? "locations: the " + count + " built into the mod (no RydeMeEscortLocations.json beside it)"
                                          : "locations: " + count + " from RydeMeEscortLocations.json, instead of the " +
                                                std::to_string(locations::builtInCount()) +
                                                " built into the mod (delete the file to use those)");
    if (loaded && !listed) {
        listed = true;
        const std::string missing = locations::withoutSpots();
        game::log("locations: " + (missing.empty() ? std::string("all with passenger spots") : missing));
    }
    mission::start(settings);
    editor::start();
}

void tick() {
    gforce::update();  // the ride score and the debug window's g-force charts
    editor::update();
    game::Input in;
    while (game::nextInput(in)) {
        if (in.kind == game::Input::MissionKey) mission::toggle();
        else if (in.kind == game::Input::DeclineKey) mission::decline();
        else if (in.kind == game::Input::PhoneToggle || (in.kind >= game::Input::AppUp && in.kind <= game::Input::AppBack))
            mission::appInput(in.kind);  // the app on the phone: selecting the tile opens it, then its own navigation
        else if (in.kind == game::Input::HonkKey) mission::honk();
        else if (!settings.debug) continue;  // everything below is a debug tool
        else editor::handle(in);
    }
    if (editor::typing()) game::captureKeyboard();
    if (settings.debug || ridescore::score().riding) sampleCollisions();  // every frame: a collision can be a single frame
    mission::update();
    game::publishDriverApp(mission::driverApp());
    if (game::paused()) return;  // nothing drawn over the pause menu
    if (settings.debug) editor::drawWorld(), doorlines::draw(), bags::drawNames(), waits::drawNames();  // first: under the panels
    markers::begin();
    mission::draw();
    markers::end();
    if (settings.debug) drawDebugWindow();
    editor::draw();
}

void spawnTick() {
    spawner::update();
    bags::spawnTick();
    game::paymentsTick();
}

}  // namespace mod
