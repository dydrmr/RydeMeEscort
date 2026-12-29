// The taxi missions: the fare from dispatch to payment.
#pragma once
#include <string>
#include <vector>

#include "config.h"
#include "game.h"
#include "ui.h"

namespace mission {

enum class Stage {
    Standby,                // waiting for dispatch
    DrivingToPickup,
    StoppingAtPickup,
    Approaching,            // passengers walking to the car
    Boarding,
    Driving,
    StoppingAtDestination,
    Leaving                 // passengers getting out
};
const char* name(Stage s);

void start(const config::Settings& settings);  // forgets any mission in progress
void toggle(bool quiet = false);  // QUIET: no notice when it can't log on (the phone app already says why)
void decline();  // turns down the request that is up; nothing without one
void honk();
// The phone app's own input: Input::PhoneToggle (the tile selected: opens the app) and Input::AppUp ... AppBack.
void appInput(game::Input::Kind kind);
void update();  // every frame
void draw();    // every frame
bool active();
Stage stage();
bool requestUp();  // a fare offered, waiting for the mission key (the request panel up)
void addDebugLines(std::vector<ui::DebugSection>& sections);
game::DriverApp driverApp();  // what the phone app shows

}  // namespace mission
