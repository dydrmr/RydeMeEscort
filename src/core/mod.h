// The mod itself. No ViceHook or Windows code in here.
#pragma once

namespace mod {

void start();  // once, before the first tick
void tick();
void spawnTick();  // once per frame, in its own script: spawning takes several frames  // runs once per frame

}
