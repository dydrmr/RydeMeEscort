#include "hud.h"

#include <cmath>
#include <cstdio>

#include "geometry.h"
#include "markers.h"
#include "ui.h"

namespace hud {
namespace {

constexpr float kRange3d = 400;  // the game draws its markers a long way off

// The turn to the target as one of 8 directions: 0 ahead, 1 ahead right, 2 right ... 7 ahead left.
int eighth(float turn) {  // turn: radians, positive to the left
    const int left = static_cast<int>(std::lround(turn / (geometry::kPi / 4)));
    return ((8 - left) % 8 + 8) % 8;
}

const char* const kWords[8] = {"ahead", "ahead right", "right", "behind right", "behind", "behind left", "left", "ahead left"};

}  // namespace

std::string money(long long dollars) {
    std::string digits = std::to_string(dollars < 0 ? -dollars : dollars);
    for (int i = static_cast<int>(digits.size()) - 3; i > 0; i -= 3) digits.insert(static_cast<std::size_t>(i), ",");
    return (dollars < 0 ? "-$" : "$") + digits;
}

std::string duration(std::uint64_t ms) {
    const std::uint64_t minutes = ms / 60000;
    if (minutes == 0) return "under 1 min";
    if (minutes < 60) return std::to_string(minutes) + " min";
    char text[32];
    std::snprintf(text, sizeof(text), "%llu h %02llu min", static_cast<unsigned long long>(minutes / 60),
                  static_cast<unsigned long long>(minutes % 60));
    return text;
}

std::string distanceText(float metres, bool miles) {
    char text[32];
    if (miles) {
        const float mi = metres / 1609.344f;
        if (mi < 0.1f) std::snprintf(text, sizeof(text), "%.0f ft", std::round(metres * 3.28084f / 10) * 10);
        else std::snprintf(text, sizeof(text), "%.1f mi", mi);
    } else {
        if (metres < 1000) std::snprintf(text, sizeof(text), "%.0f m", std::round(metres / 10) * 10);
        else std::snprintf(text, sizeof(text), "%.1f km", metres / 1000);
    }
    return text;
}

float draw(const View& view) {
    game::Position here{};
    float heading = 0;
    const bool located = game::playerPosition(here) && game::playerHeading(heading);
    game::Position carPosition;
    float carHeading;
    if (game::vehiclePose(carPosition, carHeading)) heading = carHeading;

    ui::Panel panel;
    panel.title = view.title;
    panel.clock = view.clock;
    if (view.fare >= 0) {  // the estimated fare: its parts (fare, premium, fees, surge: this order everywhere) and the total
        panel.charges.push_back({"Fare", money(view.fare)});
        if (view.premium > 0) panel.charges.push_back({"Premium service charge", money(view.premium)});
        int total = view.fare + view.surge + view.premium;
        for (const auto& [label, amount] : view.fees) {
            panel.charges.push_back({label, money(amount)});
            total += amount;
        }
        if (view.surge > 0) panel.charges.push_back({"Surge", money(view.surge), true});
        panel.total = money(total);
    }
    panel.progressBar = view.progress.has_value();
    panel.progress = view.progress.value_or(0);
    panel.headline = view.status;
    panel.warning = view.warning;
    if (view.stopHere && !view.warning) panel.glyph = ui::Glyph::Stop;
    if (view.searching) {
        panel.spinner = true;
        panel.spinnerTurn = static_cast<float>(game::milliseconds() % 1000) / 1000.0f;  // one turn a second
    }
    if (view.tripMetres > 0) panel.trip = distanceText(view.tripMetres, view.miles) + " trip";
    if (!view.pickup.empty())
        panel.stops.push_back({view.pickup, view.pickedUp ? game::Icon::BadgePickedUp : game::Icon::BadgePickup, view.pickupArea,
                               view.pickupActive});
    if (!view.destination.empty())
        panel.stops.push_back({view.destination, view.destinationActive ? game::Icon::BadgeDropoff : game::Icon::BadgeDropoffNext,
                               view.destinationArea, view.destinationActive});

    panel.score = view.score;
    panel.scoreNote = view.scoreNote;
    if (view.target && located) {
        const float d = geometry::distance(here, *view.target);
        if (view.showDirection && !view.stopHere && !view.warning) {
            const int dir = eighth(geometry::bearing(here, heading, *view.target));
            panel.glyph = ui::Glyph::Arrow;
            panel.arrow = dir;
            panel.headline = distanceText(d, view.miles);
            panel.headlineNote = kWords[dir];
        }
        if (view.targetMarker && d < kRange3d)
            markers::show(0, {view.target->x, view.target->y, view.target->z + 1.3f * view.targetScale}, view.targetScale);
    }
    if (view.passengerMarkers)
        for (std::size_t i = 0; i < view.walkers.size() && i < 3; i++)
            markers::show(1 + static_cast<int>(i), {view.walkers[i].x, view.walkers[i].y, view.walkers[i].z + 0.9f}, view.passengerScale);
    return ui::missionPanel(panel);
}

}  // namespace hud
