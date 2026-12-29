// Offline test of the districts builder's logic. Runs on any OS:
//   g++ -std=c++17 -Isrc/core -Isrc/builder -Ithird_party src/builder/districts.cpp src/builder/marking.cpp
//       src/core/surge.cpp src/core/categories.cpp tests/districts_test.cpp -o districts_test && ./districts_test
#undef NDEBUG
#include <cassert>
#include <cmath>
#include <cstdio>

#include "marking.h"

using namespace districts;
using Key = Editor::Key;

static std::string file;
static bool there = false, canWrite = true;

static District shape(std::vector<Point> p) { return {"Shape", "", std::move(p)}; }

int main() {
    // ---- shapes
    const District square = shape({{0, 0, 0}, {100, 0, 0}, {100, 50, 0}, {0, 50, 0}});
    assert(!crossesItself(square) && area(square) == 5000 && inside(square, 50, 25) && !inside(square, 50, 60));
    float w, h;
    size(square, w, h);
    assert(w == 100 && h == 50 && middle(square).x == 50);
    assert(crossesItself(shape({{0, 0, 0}, {100, 50, 0}, {100, 0, 0}, {0, 50, 0}})));                 // a bow tie
    assert(crossesItself(shape({{0, 0, 0}, {100, 0, 0}, {100, 50, 0}, {50, 0, 0}, {0, 50, 0}})));     // a corner on a side
    assert(!crossesItself(shape({{0, 0, 0}, {100, 0, 0}, {50, 10, 0}, {100, 50, 0}, {0, 50, 0}})));   // a notch
    assert(area(shape({})) == 0 && !inside(shape({}), 0, 0));

    // ---- lines in view: the view is x 0..1
    const Project view = [](const Point& p, float& x, float& y) { x = p.x, y = p.y; return p.x >= 0 && p.x <= 1; };
    auto parts = inView({0.1f, 0.5f, 0}, {0.9f, 0.5f, 0}, 4, false, view);
    assert(parts.size() == 4);
    assert(inView({0.1f, 0.5f, 0}, {0.9f, 0.5f, 0}, 4, true, view).size() == 2);
    parts = inView({0.5f, 0.5f, 0}, {2.5f, 0.5f, 0}, 2, false, view);  // leaves it at 1
    assert(parts.size() == 1 && std::fabs(parts[0].x2 - 1) < 0.02f && parts[0].x1 == 0.5f);
    parts = inView({2.5f, 0.5f, 0}, {0.5f, 0.5f, 0}, 2, false, view);  // comes in at 1
    assert(parts.size() == 1 && std::fabs(parts[0].x1 - 1) < 0.02f && parts[0].x2 == 0.5f);
    assert(inView({2, 0, 0}, {3, 0, 0}, 5, false, view).empty());

    // ---- marking a district
    Editor e({[](std::string& t) { t = file; return there ? 1 : 0; },
              [](const std::string& t) { if (canWrite) file = t, there = true; return canWrite; }});
    e.press(Key::Corner, {1, 1, 1});  // closed: nothing
    assert(e.takeMessage().empty() && !e.on());
    e.press(Key::Toggle, {});
    e.press(Key::Corner, {});
    assert(e.on() && e.takeMessage().find("Press N") == 0 && !there);
    e.press(Key::New, {});
    assert(e.box() == Editor::Box::Name);
    e.press(Key::Enter, {});  // needs a name
    assert(e.box() == Editor::Box::Name);
    for (const char* c : {"L", "a", "k", "e", " ", "B", "o", "x"}) e.press(Key::Text, {}, c);
    e.press(Key::Backspace, {});
    for (const char* c : {"n", "n", "e", "r"}) e.press(Key::Text, {}, c);
    e.press(Key::Enter, {});
    assert(e.box() == Editor::Box::Type);
    e.press(Key::Text, {}, "nonsense");
    e.press(Key::Enter, {});
    assert(e.box() == Editor::Box::Type && e.takeMessage().find("No such type") == 0);
    for (int i = 0; i < 8; i++) e.press(Key::Backspace, {});
    e.press(Key::Text, {}, "suburban");
    e.press(Key::Enter, {});
    assert(e.box() == Editor::Box::None && e.selected() == 0 && e.all()[0].name == "Lake Bonner" && e.all()[0].type == "Suburban");
    const int before = e.version();
    e.press(Key::Corner, {10, 20, 3});
    assert(e.version() > before);
    e.takeMessage();
    e.press(Key::Corner, {10.5f, 20, 3});  // the same place again
    assert(e.all()[0].corners.size() == 1 && !e.takeMessage().empty());
    e.press(Key::Corner, {110.126f, 20, 3});
    e.press(Key::Corner, {110, 90, 3});
    e.press(Key::Corner, {500, 500, 3});
    e.press(Key::Undo, {});
    assert(e.all()[0].corners.size() == 3);

    // ---- the file: read back the same, a hand edit kept, a broken one never written over
    std::vector<District> back;
    std::string why;
    assert(parse(file, back, why) && back.size() == 1 && back[0].corners.size() == 3 && back[0].type == "Suburban");
    assert(std::fabs(back[0].corners[1].x - 110.13f) < 0.001f);
    back.insert(back.begin(), District{"By hand", "", {}});
    file = dump(back);
    e.press(Key::Corner, {10, 90, 3});
    assert(e.selected() == 1 && e.all()[1].corners.size() == 4 && e.all()[0].name == "By hand");
    e.press(Key::Next, {});
    assert(e.selected() == 0);
    e.press(Key::New, {});
    e.press(Key::Text, {}, "Lake Bonner");
    e.press(Key::Enter, {});
    assert(e.box() == Editor::Box::Name && e.takeMessage().find("already") != std::string::npos);
    e.press(Key::Cancel, {});
    assert(e.box() == Editor::Box::None && e.all().size() == 2);
    const std::string good = file;
    canWrite = false;
    e.takeMessage();
    e.press(Key::Corner, {1, 2, 3});
    assert(file == good && e.all()[0].corners.empty() && e.takeMessage().find("can't be written") != std::string::npos);
    canWrite = true;
    file = "{ broken";
    e.press(Key::Corner, {1, 2, 3});
    assert(file == "{ broken" && e.takeMessage().find("could not be used") != std::string::npos);
    std::puts("PASS");
}
