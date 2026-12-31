#include "config.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

#include "game.h"

namespace config {
namespace {

const char* const kFile = "RydeMeEscort.ini";
const char* const kBackup = "RydeMeEscort.ini.bak";  // only while the ini is being rewritten
// The defaults, in groups. Section lines are for people reading the file: keys are found anywhere in it.
const char* const kDefaults =
    "; RydeMe Escort settings. Press Insert in game after changing them. The phone app's Me > Settings changes some of\r\n"
    "; them too: the distances, units, clock, volume, HUD size, hazard lights and how strict the Ryders are.\r\n"
    "\r\n"
    "[Controls]\r\n"
    "; Keys: A-Z, 0-9, F1-F24, Numpad0-Numpad9, Home, End, Delete, PageUp, PageDown.\r\n"
    "; Logs on and off (the phone's RydeMe tile does too), and accepts a ryde request while one is up.\r\n"
    "MissionKey=M\r\n"
    "; Declines a ryde request while one is up.\r\n"
    "DeclineKey=P\r\n"
    "; Your horn key: honking hurries a passenger along. A pad's left stick click works too.\r\n"
    "HonkKey=E\r\n"
    "\r\n"
    "[Fares]\r\n"
    "; Distances on the panel and in the fare: MI or KM.\r\n"
    "Units=MI\r\n"
    "; The price per mile, whichever units are shown.\r\n"
    "FarePerMile=20\r\n"
    "; Speed, in the units above, used to decide how fast you should arrive to earn a tip.\r\n"
    "AverageSpeed=30\r\n"
    "; Road distance compared with a straight line, for when the game can't give the road distance.\r\n"
    "RouteFactor=1.5\r\n"
    "; Where fares are paid: BuckMe (a bank deposit) or Cash. A tip is never split: it\r\n"
    "; comes with the fare (tipped in the app) or all in cash (handed over during the ryde).\r\n"
    "FarePaidTo=BuckMe\r\n"
    "; The shortest and longest fare, in metres (straight line from pickup to drop-off). Empty = no limit.\r\n"
    "; When no saved locations fit, fares are chosen as usual. The phone app's Me > Settings changes these two.\r\n"
    "MinDistance=\r\n"
    "MaxDistance=\r\n"
    "; How many of the Ryders who could be flying out go to the airport's departures, in percent: those picked up at a\r\n"
    "; home, hotel, motel or office from 4 AM to 11 PM, with a departures stop within the distances above.\r\n"
    "; 0 = none, 100 = all of them. Empty = departures are picked like any other place (rarely).\r\n"
    "AirportDepartures=15\r\n"
    "; How many of the hotel, resort and motel guests who aren't flying out go to an attraction (a location with the type\r\n"
    "; attraction), in percent, from 6 AM to midnight and within the distances above.\r\n"
    "; 0 = none, 100 = all of them. Empty = attractions are picked like any other place.\r\n"
    "HotelAttractions=40\r\n"
    "\r\n"
    "[Surge]\r\n"
    "; Surge pricing at busy times (weekday rush hours, weekend evenings and nights, nightlife, airport arrivals, rain):\r\n"
    "; a surcharge on the fare. 0 = off.\r\n"
    "Surge=1\r\n"
    "; The highest multiplier (3.5 = fare x 3.5).\r\n"
    "SurgeMax=3.5\r\n"
    "; How much each area's demand drifts up and down over the minutes, as real surge zones do: 0 = steady,\r\n"
    "; 0.2 = within 20% either way, 0.5 at most.\r\n"
    "SurgeNoise=0.2\r\n"
    "\r\n"
    "[Premium]\r\n"
    "; Premium Escort: in a car that the game sells for at least this much (in dollars), clean and undamaged, Ryders who\r\n"
    "; can afford it pay a premium service charge on top of the fare, and are harder to please. Buses, trucks,\r\n"
    "; ambulances and the like never count. 0 = off.\r\n"
    "PremiumCarPrice=50000\r\n"
    "\r\n"
    "[Tips]\r\n"
    "; All tips x this: 1 = as designed, 0 = no tips.\r\n"
    "TipScale=1.0\r\n"
    "\r\n"
    "[Screen]\r\n"
    "; The size of the panels at the top left, in percent: 50 to 125, 100 = as designed.\r\n"
    "HudSize=100\r\n"
    "; The time of day on the panel and in the phone app: 0 = 24-hour (14:05), 1 = 12-hour (2:05 pm).\r\n"
    "Clock12h=0\r\n"
    "; The direction and distance line under the status in the panel. 0 = hidden.\r\n"
    "ShowDirection=1\r\n"
    "; The ryde score and a chart of its last 30 seconds in the panel, during a ride. 0 = hidden.\r\n"
    "ShowComfort=1\r\n"
    "; The game blurred behind the panels, like frosted glass. 1 = on. Needs ViceHook.ini [overlay] in_frame=1, and\r\n"
    "; does not work with HDR on for now: ViceHook can't draw into an HDR (10-bit) picture and falls back to its own\r\n"
    "; window, where nothing can be blurred. 0 = a darker see-through background instead, easy to read on anything.\r\n"
    "FrostedPanels=0\r\n"
    "\r\n"
    "[Phone]\r\n"
    "; Volume of the RydeMe notification sounds, 0 (off) to 100.\r\n"
    "SoundVolume=50\r\n"
    "; The welcome pages the first time a new escort (no rydes yet) opens the app. Auto: once for each character.\r\n"
    "; Always: every time the app opens (to see them again). Off: never.\r\n"
    "Onboarding=Auto\r\n"
    "; InboxPreview=1: the Inbox shows one of every email from HQ, with made-up details, to read them all. Your own\r\n"
    "; emails keep coming meanwhile, and are back with 0.\r\n"
    "InboxPreview=0\r\n"

    "\r\n"
    "[Markers]\r\n"
    "; 3D chevrons drawn by the game's own marker system.\r\n"
    "; TargetMarker: one over the pickup / drop-off. The game already marks it for the minimap route.\r\n"
    "TargetMarker=0\r\n"
    "MarkerScale=1.5\r\n"
    "; PassengerMarkers: ones over the heads of passengers walking to your car.\r\n"
    "PassengerMarkers=0\r\n"
    "PassengerMarkerScale=0.2\r\n"
    "; 0 (clear) to 1 (solid).\r\n"
    "MarkerOpacity=0.5\r\n"
    "\r\n"
    "[Gameplay]\r\n"
    "; While stopped on a mission (in the car, slower than 5 mph) nobody in the world reacts to you:\r\n"
    "; no valets telling you to leave. 0 = off.\r\n"
    "StopImmunity=1\r\n"
    "; 1: your hazard lights come on by themselves as you slow down at a pickup or drop-off spot (10 mph), and go\r\n"
    "; off again when everyone is in, or 4 seconds after everyone is out. Your own switch in the game's vehicle menu still works. 0 = never.\r\n"
    "HazardsAtStops=1\r\n"
    "; Every ryde starts at 100 points and loses some for each thing that goes wrong: rough driving, crashes, being late,\r\n"
    "; a long wait at the pickup, stopping far from the door, a dirty or damaged car. What is left sets the stars and\r\n"
    "; the tip. The points off for rough driving and for crashes are multiplied by these: 1 = as designed, 0.5 = half,\r\n"
    "; 0 = none, 3 at most. The phone app's Ryder strictness sets both: Relaxed 0.5, Normal 1, Strict 2.\r\n"
    "DrivingSensitivity=1.0\r\n"
    "CollisionSensitivity=1.0\r\n"
    "; Your rating (the last 100 rated rydes) counts: well rated, more well-off Ryders and shorter waits. Below 4.60\r\n"
    "; the app warns you; below 4.30 your account is suspended for a game day, then you start again with a fresh\r\n"
    "; rating. The third suspension ends your partnership: HQ takes you back after 3 game days, with none counted.\r\n"
    "; RatingSuspension=0: warnings only, never suspended.\r\n"
    "RatingSuspension=1\r\n"
    "; RideLog=1: every ride also added as a line to RydeMeRides.csv (for a spreadsheet). The mod never reads it.\r\n"
    "RideLog=0\r\n";
// Debug isn't in the template on purpose: off, and hidden from players. "[Debug]" "Debug=1" added by
// hand still works, and upgraded() carries it over when it rewrites the file. So do these, under it.
constexpr const char* kForce[] = {"ForceRyders", "ForceLuggage", "ForceConversation", "ForceIncomingCall", "ForceOutgoingCall"};

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    return s;
}

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}

bool truth(const std::string& s) { return lower(s) == "true" || s == "1"; }

// Positive numbers only; anything else keeps the default.
void number(const std::string& s, float& out) {
    const float v = std::strtof(s.c_str(), nullptr);
    if (v > 0) out = v;
}

}  // namespace

std::string missingKeys(const std::string& text) {
    std::vector<std::string> have;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const auto equals = line.find('=');
        if (equals != std::string::npos && !trim(line).empty() && trim(line)[0] != ';') have.push_back(lower(trim(line.substr(0, equals))));
    }
    std::string missing;
    std::istringstream defaults(kDefaults);
    while (std::getline(defaults, line)) {
        const auto equals = line.find('=');
        if (equals == std::string::npos || trim(line)[0] == ';') continue;
        const std::string key = trim(line.substr(0, equals));
        if (std::find(have.begin(), have.end(), lower(key)) == have.end()) missing += " " + key;
    }
    return missing;
}

// Settings that are gone: a file that still has one is rewritten without it.
constexpr const char* kRetired[] = {"GForceSensitivity", "TipWeightComfort", "TipWeightPunctuality", "TipWeightCondition",
                                    "TipWeightWait", "TipWeightDropOff", "GroupPeds", "PassengerPeds", "CheckSeats",
                                    "CheckDamage", "MarkerColor", "RouteColor", "RideRoute", "PhoneIcon", "RyderPhoneVolume"};

std::string retiredKeys(const std::string& text) {
    std::string out, line;
    std::istringstream lines(text);
    while (std::getline(lines, line)) {
        const auto equals = line.find('=');
        if (equals == std::string::npos || trim(line).empty() || trim(line)[0] == ';') continue;
        const std::string key = lower(trim(line.substr(0, equals)));
        for (const char* gone : kRetired)
            if (key == lower(gone)) out += std::string(" ") + gone;
    }
    return out;
}

std::string upgraded(const std::string& old) {
    std::vector<std::pair<std::string, std::string>> values;  // the old file's settings, lower-case keys
    std::istringstream oldLines(old);
    std::string line;
    while (std::getline(oldLines, line)) {
        const auto equals = line.find('=');
        if (equals == std::string::npos || trim(line).empty() || trim(line)[0] == ';') continue;
        values.push_back({lower(trim(line.substr(0, equals))), trim(line.substr(equals + 1))});
    }
    std::string out;
    std::istringstream lines(kDefaults);
    while (std::getline(lines, line)) {
        const auto equals = line.find('=');
        if (equals != std::string::npos && trim(line)[0] != ';') {
            const std::string key = trim(line.substr(0, equals));
            for (const auto& [k, v] : values)
                if (k == lower(key)) line = key + "=" + v + "\r";  // the last one wins, as when reading
        }
        out += line + "\n";
    }
    std::string debug;  // not in the template (hidden): kept while it is on
    for (const auto& [k, v] : values)
        if (k == "debug") debug = v;
    if (truth(debug)) {
        out += "\r\n[Debug]\r\nDebug=" + debug + "\r\n";
        for (const char* key : kForce)
            for (auto it = values.rbegin(); it != values.rend(); ++it)
                if (it->first == lower(key)) {  // the last one, as when reading
                    out += std::string(key) + "=" + it->second + "\r\n";
                    break;
                }
    }
    return out;
}

std::string withValue(const std::string& text, const std::string& key, const std::string& value) {
    std::string out;
    bool found = false;
    for (std::size_t at = 0; at < text.size();) {
        std::size_t end = text.find('\n', at);
        end = end == std::string::npos ? text.size() : end + 1;
        const std::string line = text.substr(at, end - at);
        at = end;
        const auto equals = line.find('=');
        if (equals == std::string::npos || trim(line)[0] == ';' || lower(trim(line.substr(0, equals))) != lower(key)) {
            out += line;
            continue;
        }
        found = true;  // (every line with the key: the last one counts when reading)
        const auto ending = line.find_last_not_of("\r\n") + 1;
        out += line.substr(0, equals + 1) + value + line.substr(ending);
    }
    if (!found) out += (out.empty() || out.back() == '\n' ? "" : "\r\n") + key + "=" + value + "\r\n";
    return out;
}

bool save(const std::vector<std::pair<std::string, std::string>>& values) {
    std::string text;  // as it is now: it may have been edited since it was loaded
    const game::Read result = game::readFile(kFile, text);
    if (result == game::Read::Missing) text = kDefaults;
    else if (result != game::Read::Ok) return false;
    for (const auto& [key, value] : values) text = withValue(text, key, value);
    return game::writeFile(kFile, text);
}

// A percentage, 0..100; without a value -1: no share of its own (dispatch::kAsAnyPlace).
static int percentOrAny(const std::string& value) {
    return value.empty() ? -1 : std::max(0, std::min(100, std::atoi(value.c_str())));
}

Settings load() {
    Settings out;
    float averageSpeed = 30;  // in the units chosen, which may come later in the file
    std::string text;
    const game::Read result = game::readFile(kFile, text);
    if (result == game::Read::Missing) game::writeFile(kFile, kDefaults);
    if (result != game::Read::Ok) {
        out.rates.averageKmh = out.miles ? averageSpeed * 1.609344f : averageSpeed;
        return out;
    }
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);  // Notepad's byte order mark
    // The old layout without groups, or a grouped file missing settings added since or with ones that are gone: rewritten from the template with
    // the file's own values (new settings at their defaults); the file as it was is kept
    // as RydeMeEscort.ini.bak until the new one is known to be on the disk.
    const bool ungrouped = text.find("\n[") == std::string::npos && text.rfind("[", 0) != 0;
    const std::string missing = missingKeys(text), retired = retiredKeys(text);
    if (ungrouped || !missing.empty() || !retired.empty()) {
        const bool kept = game::writeFile(kBackup, text);
        text = upgraded(text);
        std::string back;
        if (game::writeFile(kFile, text) && game::readFile(kFile, back) == game::Read::Ok && back == text) {
            game::deleteFile(kBackup);
            game::log(ungrouped ? std::string("RydeMeEscort.ini moved to the grouped layout")
                                : "RydeMeEscort.ini:" + (missing.empty() ? "" : " added" + missing) +
                                      (retired.empty() ? "" : std::string(missing.empty() ? "" : ",") + " removed" + retired));
        } else {
            game::log(std::string("RydeMeEscort.ini could not be updated") + (kept ? " (as it was: RydeMeEscort.ini.bak)" : ""));
        }
    } else {
        game::deleteFile(kBackup);  // one left by an earlier version: the file itself is fine
    }

    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const auto equals = line.find('=');
        if (equals == std::string::npos || trim(line)[0] == ';') continue;
        const std::string key = lower(trim(line.substr(0, equals))), value = trim(line.substr(equals + 1));
        if (key == "missionkey") out.missionKey = value;
        else if (key == "declinekey") out.declineKey = value;
        else if (key == "honkkey") out.honkKey = value;
        else if (key == "debug") out.debug = truth(value);
        else if (key == "forceluggage") out.forceLuggage = std::max(0, std::min(3, std::atoi(value.c_str())));
        else if (key == "forceryders") out.forceRyders = std::max(0, std::min(3, std::atoi(value.c_str())));
        else if (key == "forceconversation") out.forceConversation = truth(value);
        else if (key == "forceincomingcall") out.forceIncomingCall = truth(value);
        else if (key == "forceoutgoingcall") out.forceOutgoingCall = truth(value);
        else if (key == "units") out.miles = lower(value) != "km";
        else if (key == "targetmarker") out.targetMarker = truth(value);
        else if (key == "passengermarkers") out.passengerMarkers = truth(value);
        else if (key == "passengermarkerscale") out.passengerMarkerScale = std::max(0.1f, std::min(10.0f, static_cast<float>(std::atof(value.c_str()))));
        else if (key == "markeropacity") out.markerOpacity = std::max(0.0f, std::min(1.0f, static_cast<float>(std::atof(value.c_str()))));
        else if (key == "farepaidto") out.faresToCash = lower(value) != "buckme";
        else if (key == "soundvolume") out.soundVolume = std::max(0, std::min(100, std::atoi(value.c_str())));
        else if (key == "mindistance") out.minDistance = std::max(0.0f, static_cast<float>(std::atof(value.c_str())));
        else if (key == "maxdistance") out.maxDistance = std::max(0.0f, static_cast<float>(std::atof(value.c_str())));
        else if (key == "airportdepartures") out.airportDepartures = percentOrAny(value);
        else if (key == "hotelattractions") out.hotelAttractions = percentOrAny(value);
        else if (key == "premiumcarprice") { if (!value.empty()) out.premiumCarPrice = std::max(0, std::atoi(value.c_str())); }
        else if (key == "surge") out.surge = truth(value);
        else if (key == "tipscale") { if (!value.empty()) out.tipScale = std::max(0.0f, std::min(5.0f, static_cast<float>(std::atof(value.c_str())))); }
        else if (key == "surgenoise") { if (!value.empty()) out.surgeNoise = std::max(0.0f, std::min(0.5f, static_cast<float>(std::atof(value.c_str())))); }
        else if (key == "surgemax") out.surgeMax = std::max(1.0f, std::min(10.0f, static_cast<float>(std::atof(value.c_str()))));
        else if (key == "clock12h") out.clock12h = truth(value);
        else if (key == "stopimmunity") out.stopImmunity = truth(value);
        else if (key == "hazardsatstops") out.hazardsAtStops = truth(value);
        else if (key == "drivingsensitivity") { if (!value.empty()) out.drivingSensitivity = std::max(0.0f, std::min(3.0f, static_cast<float>(std::atof(value.c_str())))); }
        else if (key == "collisionsensitivity") { if (!value.empty()) out.collisionSensitivity = std::max(0.0f, std::min(3.0f, static_cast<float>(std::atof(value.c_str())))); }
        else if (key == "markerscale") out.markerScale = std::max(0.1f, std::min(10.0f, static_cast<float>(std::atof(value.c_str()))));
        else if (key == "showdirection") out.showDirection = truth(value);
        else if (key == "showcomfort") out.showComfort = truth(value);
        else if (key == "hudsize") { if (const int v = std::atoi(value.c_str()); v > 0) out.hudSize = std::clamp(v, kLeastHud, kMostHud); }
        else if (key == "frostedpanels") out.frostedPanels = truth(value);
        else if (key == "inboxpreview") out.inboxPreview = truth(value);
        else if (key == "onboarding") {
            std::string v;
            for (char ch : value) v += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            out.onboarding = v == "always" ? 2 : v == "off" ? 0 : 1;
        }
        else if (key == "ratingsuspension") out.ratingSuspension = truth(value);
        else if (key == "ridelog") out.rideLog = truth(value);
        else if (key == "farepermile") number(value, out.rates.perMile);
        else if (key == "averagespeed") number(value, averageSpeed);
        else if (key == "routefactor") number(value, out.rates.routeFactor);
    }
    if (!out.debug) out.forceRyders = out.forceLuggage = 0, out.forceConversation = out.forceIncomingCall = out.forceOutgoingCall = false;
    out.rates.averageKmh = out.miles ? averageSpeed * 1.609344f : averageSpeed;
    return out;
}

}  // namespace config
