// Plugin entry point: registers the script and runs its loop.
#include "main.h"

#include "game_vicehook.h"
#include "mod.h"

static void scriptMain() {
    mod::start();
    for (;;) {
        mod::tick();
        game_vicehook::endFrame();
        WAIT(0);  // hand the frame back to the game; resume next frame
    }
}

// Separate, so the screen keeps drawing while a ped is being created.
static void spawnMain() {
    for (;;) {
        mod::spawnTick();
        WAIT(0);
    }
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        game_vicehook::start(module);
        scriptRegister(module, scriptMain);
        scriptRegister(module, spawnMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        game_vicehook::stop();
        scriptUnregister(module);
    }
    return TRUE;
}
