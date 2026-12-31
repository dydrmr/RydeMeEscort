// The mission's on-screen display: the panel, the direction to the target and markers in the world.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "game.h"

namespace hud {

struct View {
    std::string title;
    std::string status;        // the headline when no distance is shown
    bool warning = false;      // status is a warning (back to the car)
    bool stopHere = false;     // "Stop at the marker": drawn with the chevrons
    bool searching = false;    // waiting for a ride: a spinner
    bool miles = false, showDirection = true;
    std::string pickup, destination;  // empty: no ride yet
    std::string pickupArea, destinationArea;  // "Shore Dr, Ocean Beach, Vice Beach": under each name; empty: none
    bool pickupActive = false, destinationActive = false, pickedUp = false;
    int fare = -1;              // estimated fare in dollars; < 0: none
    int surge = 0;              // surge surcharge in dollars
    int premium = 0;            // premium service charge in dollars
    std::vector<std::pair<std::string, int>> fees;  // flat fees: "Airport fee", 5
    std::string clock;          // the time of day, formatted
    float tripMetres = 0;       // straight line from pickup to drop-off
    std::optional<float> progress;  // 0..1 of the trip; none: no bar
    std::optional<game::Position> target;
    bool targetMarker = false, passengerMarkers = false;  // 3D chevrons wanted
    float targetScale = 1.5f, passengerScale = 0.5f;
    std::vector<game::Position> walkers;  // passengers on their way to the car
    std::vector<float> score;             // the ryde score, last 30 s (ShowComfort); empty: not shown
    std::string scoreNote;                // what it just lost points for
    std::uint64_t scoreNoteMs = 1000;     // and how long ago
};

// "$1,234,567": dollars with thousands separators.
std::string money(long long dollars);
// "1 h 05 min", "12 min", "under 1 min".
std::string duration(std::uint64_t ms);
// "0.3 mi", "450 ft", "1.2 km", "80 m".
std::string distanceText(float metres, bool miles);
float draw(const View& view);  // returns the panel's height (design px)

}  // namespace hud
