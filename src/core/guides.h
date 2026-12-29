// The debug drawings in the world: thin lines and names over the stops around the player (Debug=1).
#pragma once
#include <string>
#include <vector>

#include "game.h"

namespace guides {

// Points of a flat circle around MIDDLE; the last one is the first again.
std::vector<game::Position> ring(const game::Position& middle, float radius, int pieces);
// The parts of the line through POINTS that are in view. A piece that leaves the view is cut at its edge.
void path(const std::vector<game::Position>& points, float width, std::uint32_t rgba);
// A post: a circle on the ground at FOOT, a bar up from its middle and TEXT over the bar, with NOTE (if any) under TEXT. Nothing when the bar is out
// of view, as every point costs a call to the game.
struct Post {
    float radius, height;  // metres
    int pieces;            // of the circle
    float width, text;     // the lines' and the text's size, fractions of the screen
};
void post(const game::Position& foot, const Post& shape, const std::string& text, std::uint32_t rgba, const std::string& note = "");
// TEXT centred over AT, with NOTE (if any) under it. Nothing when AT is out of view.
void label(const game::Position& at, float size, const std::string& text, std::uint32_t rgba, const std::string& note = "");
// An arrow lying flat, from FROM the way HEADING (radians, as the game gives it) faces.
void arrow(const game::Position& from, float heading, float length, float width, std::uint32_t rgba);

}  // namespace guides
