// Collecting locations in game: the keys, the input boxes and which location is active.
#pragma once
#include <string>
#include <vector>

#include "game.h"
#include "ui.h"

namespace editor {

void start();   // reads the saved file
void update();  // picks the active location
void handle(const game::Input& in);
bool typing();  // true while an input box is open
void addDebugLines(ui::DebugSection& section);
void draw();    // the input box, if open
void drawWorld();  // the active stop with its ped spawns and their range, and the nearest other stops, as lines in the world

}  // namespace editor
