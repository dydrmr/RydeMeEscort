// ViceHook-only setup, called by plugin.cpp.
#pragma once
#include <windows.h>

namespace game {
void checkWaypoint();   // each frame: did the waypoint native work?
void updateRoute();     // each frame: the ride's GPS route, when it waits for a slot or the game dropped it
void unloadCleanup();   // before a reload: take down what the mod put in the world
}

namespace game_vicehook {

void start(HMODULE module);  // from DllMain
void stop();
void endFrame();  // after the mod's tick, every frame

}
