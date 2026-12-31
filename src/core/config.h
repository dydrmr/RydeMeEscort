// RydeMeEscort.ini, read once at start. Press Insert in game to read it again.
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "fare.h"

namespace config {

struct Settings {
    bool debug = false;  // hidden: not in the ini written for players, read when added by hand
    // Hidden the same way, and off without Debug=1 (load() sees to that): every ryde has this many Ryders (1 to 3, 0: as
    // usual); every ryde has its conversation; a Ryder alone, on a call that comes in, that they dial.
    int forceRyders = 0;
    int forceLuggage = 0;  // every Ryder, anywhere: 1 a suitcase, 2 a briefcase, 3 a duffle bag
    bool forceConversation = false, forceIncomingCall = false, forceOutgoingCall = false;
    std::string missionKey = "M";
    std::string declineKey = "P";  // turns a ryde request down
    std::string honkKey = "E";
    bool miles = true;
    bool ratingSuspension = true;  // a rating below 4.30 suspends the account for a game day (else warnings only)
    bool rideLog = false;          // each ride added to RydeMeRides.csv
    bool targetMarker = false;      // the 3D chevron over the pickup / drop-off (the game draws its own)
    float markerScale = 1.5f;
    bool passengerMarkers = false;  // 3D chevrons over passengers walking to the car
    float passengerMarkerScale = 0.2f;
    float markerOpacity = 0.5f;
    bool faresToCash = false;  // fares to pocket cash instead of BuckMe
    int soundVolume = 50;      // RydeMe notification sounds, 0..100
    float minDistance = 0, maxDistance = 0;  // fare length limits in metres, 0 = none
    int airportDepartures = 15;  // % of the rides that could go to the airport's departures that do; -1 = as any place
    int hotelAttractions = 40;   // % of the hotel guests not flying out who go to an attraction; -1 = as any place
    bool surge = true;
    float surgeMax = 3.5f;     // highest surge multiplier
    float surgeNoise = 0.2f;
    int premiumCarPrice = 50000;  // cars the game sells for this much or more earn the premium service charge; 0 = off
    // All tips x TipScale.
    float tipScale = 1.0f;   // how much an area's demand wobbles over time: 0 (steady) .. 0.5
    bool clock12h = false;     // the panel's clock in 12-hour time
    bool stopImmunity = true;
    bool hazardsAtStops = true;  // the hazard lights come on at pickup and drop-off spots
    float drivingSensitivity = 1, collisionSensitivity = 1;  // the ride score: x the points off for rough driving, crashes
    bool showDirection = true;  // the panel's direction and distance line
    bool showComfort = true;    // the ride score's chart in the panel during a ride
    int hudSize = 100;          // the panels' size, % of the design's (kLeastHud .. kMostHud)
    bool frostedPanels = false;  // the game blurred behind the panels (ViceHook.ini [overlay] in_frame=1)
    bool inboxPreview = false;  // the Inbox shows one of every email (nothing is saved)
    int onboarding = 1;         // Onboarding=Off 0, Auto 1 (once for a new escort), Always 2
    fare::Rates rates;
};

constexpr int kLeastHud = 50, kMostHud = 125;

// Writes the file with the defaults if there is none, and moves an old ungrouped file (no [sections]) to the grouped
// layout, keeping its values (the old one is RydeMeEscort.ini.bak until that is done).
Settings load();
// The grouped file for an old one: each setting the template has takes the old file's value; settings no longer used
// are dropped. A Debug that is on is kept, though the template leaves it out, with the Force settings. CRLF line ends, as Notepad writes.
std::string upgraded(const std::string& old);
// Settings changed in the phone app, "MinDistance" "805" each: written into the file, everything else in it kept (comments
// too). False when it can't be read or written.
bool save(const std::vector<std::pair<std::string, std::string>>& values);
std::string withValue(const std::string& text, const std::string& key, const std::string& value);
// The template's settings the file doesn't have, " Key1 Key2" (empty: none).
std::string missingKeys(const std::string& text);
// The settings it has that the mod no longer uses (kRetired in config.cpp), the same way.
std::string retiredKeys(const std::string& text);

}  // namespace config
