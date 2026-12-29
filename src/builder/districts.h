// The districts builder's data and shapes: the districts being marked, their file, and the lines to draw for them.
// No game or hook code here (tests/districts_test.cpp runs it).
#pragma once
#include <functional>
#include <string>
#include <vector>

namespace districts {

struct Point {
    float x = 0, y = 0, z = 0;
};
struct District {
    std::string name;
    std::string type;  // a demand type (surge::profileName, "Suburban"); empty: that of the place around it
    std::vector<Point> corners;  // in order around the edge; the last joins the first
};

// ---- The file (RydeMeEscortDistricts.json): the list as text and back. False: why, in ERROR (OUT is left alone).
std::string dump(const std::vector<District>& list);
bool parse(const std::string& text, std::vector<District>& out, std::string& error);

// ---- Shapes, on the map (x, y)
bool crossesItself(const District& d);  // two of its edges cross or overlap, the closing one included
bool inside(const District& d, float x, float y);
Point middle(const District& d);        // the average of its corners
void size(const District& d, float& width, float& height);  // west to east, south to north, metres
double area(const District& d);         // square metres

// ---- Drawing
// Where a world point is on the screen (0..1); false when it is out of view.
using Project = std::function<bool(const Point& at, float& x, float& y)>;
struct Line {
    float x1, y1, x2, y2;
};
// The parts of the straight world line A-B that are in view, in STEPS pieces: a piece that leaves the view is cut at its
// edge. DASHED: every other piece only.
std::vector<Line> inView(const Point& a, const Point& b, int steps, bool dashed, const Project& project);

}  // namespace districts
