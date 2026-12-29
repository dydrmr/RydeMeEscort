// RydeMeEscortDistrictsBuilder.asi: marks the corners of districts in game, for RydeMe Escort to build in. A plugin of
// its own, for whoever makes districts; players don't need it.
#include "main.h"
#include "natives.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "marking.h"

namespace {

using districts::District;
using districts::Editor;
using districts::Point;
using Key = Editor::Key;

constexpr int kToggleKey = VK_END;
constexpr std::pair<int, Key> kKeys[] = {{'K', Key::Corner}, {'J', Key::Undo}, {'N', Key::New}, {'U', Key::Next}};
constexpr uint32_t kPink = 0xFF478EFF, kCyan = 0x35E0E0FF, kWhite = 0xFFFFFFFF, kMuted = 0xB8BCD0FF, kRed = 0xFF5050FF,
                   kBack = 0x0B1030D8;
constexpr float kPillar = 50;       // metres
constexpr float kOthersNear = 2000;  // metres: finished districts further than this are not drawn
constexpr const char* kOwner = "RydeMe districts builder";  // RydeMe Escort looks for this name (builderTyping)

HMODULE g_module = nullptr;

// Newer ViceHook calls, looked up by name so that an older ViceHook still loads the plugin.
struct Hook {
    void (*line)(float, float, float, float, float, uint32_t) = nullptr;  // 0.11.0
    int (*keyText)(DWORD, char*, int) = nullptr;                          // 0.10.0
    int (*markerAdd)(Vector3, uint32_t) = nullptr;                        // 0.10.0
    BOOL (*markerRemove)(int) = nullptr;
    int (*ownerPush)(HMODULE, const char*, uint32_t) = nullptr;  // 0.21.0
    BOOL (*ownerPop)(int) = nullptr;
} g_hook;

template <class F>
void find(F& f, const char* name) {
    f = reinterpret_cast<F>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), name));
}

void say(const std::string& text) { logLine(("RydeMeEscortDistrictsBuilder: " + text).c_str()); }

// ---- The file, beside the .asi -------------------------------------------------------------------------------------
std::wstring filePath() {
    wchar_t path[MAX_PATH * 4] = {};
    GetModuleFileNameW(g_module, path, MAX_PATH * 4);
    std::wstring out = path;
    out.erase(out.find_last_of(L"\\/") + 1);
    return out + L"RydeMeEscortDistricts.json";
}

int readFile(std::string& text) {
    text.clear();
    const std::wstring path = filePath();
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES ? 0 : -1;
    char chunk[4096];
    size_t n;
    while ((n = std::fread(chunk, 1, sizeof chunk, f)) > 0) text.append(chunk, n);
    const bool ok = !std::ferror(f);
    std::fclose(f);
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);  // Notepad's byte order mark
    return ok ? 1 : -1;
}

// Written beside the file and renamed over it, so a crash never leaves half a file.
bool writeFile(const std::string& text) {
    const std::wstring path = filePath(), temp = path + L".tmp";
    FILE* f = _wfopen(temp.c_str(), L"wb");
    if (!f) return false;
    const bool written = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    if (std::fclose(f) != 0 || !written) return false;
    return MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

Editor g_editor({readFile, writeFile});

// ---- Keys ----------------------------------------------------------------------------------------------------------
struct Press {
    int vk;
    bool repeat;
    std::string text;
};
std::deque<Press> g_presses;

void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (isUp || key > 255) return;
    char text[16] = {};
    const int n = g_hook.keyText ? g_hook.keyText(key, text, sizeof text) : 0;
    const bool types = n > 0 && n < static_cast<int>(sizeof text) && static_cast<unsigned char>(text[0]) >= 32;
    g_presses.push_back({static_cast<int>(key), wasDown != FALSE, types ? text : ""});
}

void handle(const Press& p, const Point& here) {
    if (g_editor.box() != Editor::Box::None) {
        if (p.vk == VK_RETURN && !p.repeat) g_editor.press(Key::Enter, here);
        else if (p.vk == VK_ESCAPE) g_editor.press(Key::Cancel, here);
        else if (p.vk == VK_BACK) g_editor.press(Key::Backspace, here);
        else if (!p.text.empty()) g_editor.press(Key::Text, here, p.text);
        return;
    }
    if (p.repeat) return;
    if (p.vk == kToggleKey) g_editor.press(Key::Toggle, here);
    for (const auto& [vk, key] : kKeys)
        if (p.vk == vk) g_editor.press(key, here);
}

// While a text box is open the keyboard is the builder's: kept from the game, and RydeMe Escort leaves its keys alone.
void holdInput() {
    static int owner = 0;
    const bool typing = g_editor.box() != Editor::Box::None;
    if (typing) blockGameInput(VH_BLOCK_KEYBOARD);
    if (typing && !owner && g_hook.ownerPush) owner = g_hook.ownerPush(g_module, kOwner, VH_BLOCK_KEYBOARD);
    if (!typing && owner) {
        g_hook.ownerPop(owner);
        owner = 0;
    }
    if (typing || !g_editor.on()) return;
    for (const auto& k : kKeys) blockGameKey(k.first);
}

// ---- Drawing -------------------------------------------------------------------------------------------------------
bool project(const Point& at, float& x, float& y) {
    Vector3 v{};
    v.x = at.x, v.y = at.y, v.z = at.z;
    uint64_t sx = 0, sy = 0;  // the native writes a float into each cell
    if (!GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(v, reinterpret_cast<Any>(&sx), reinterpret_cast<Any>(&sy))) return false;
    std::memcpy(&x, &sx, sizeof x);
    std::memcpy(&y, &sy, sizeof y);
    return std::isfinite(x) && std::isfinite(y) && x > -1 && x < 2 && y > -1 && y < 2;
}

uint32_t faded(uint32_t rgba, float opacity) {
    return (rgba & 0xFFFFFF00u) | static_cast<uint32_t>(static_cast<float>(rgba & 0xFF) * opacity);
}

float flat(const Point& a, const Point& b) { return std::hypot(a.x - b.x, a.y - b.y); }

void worldLine(const Point& a, const Point& b, float width, uint32_t rgba, bool dashed, int most) {
    const int steps = std::clamp(static_cast<int>(flat(a, b) / 5), 6, most);
    for (const districts::Line& l : districts::inView(a, b, steps, dashed, project)) g_hook.line(l.x1, l.y1, l.x2, l.y2, width, rgba);
}

// Text over anything: a dark copy under it.
void label(const std::string& text, float x, float y, float size, uint32_t rgba) {
    drawText(text.c_str(), x + 0.0008f, y + 0.0014f, size, 0x000000C0, 1);
    drawText(text.c_str(), x, y, size, rgba, 1);
}

void drawDistrict(const District& d, bool selected, const Point& here) {
    const std::size_t n = d.corners.size();
    if (!n) return;
    const uint32_t colour = selected ? kPink : faded(kCyan, 0.55f);
    const float thick = selected ? 0.0035f : 0.002f;
    const int most = selected ? 48 : 16;
    for (std::size_t i = 0; i + 1 < n; i++) worldLine(d.corners[i], d.corners[i + 1], thick, colour, false, most);
    if (n >= 3) worldLine(d.corners[n - 1], d.corners[0], thick, colour, selected, most);
    for (std::size_t i = 0; i < n; i++) {
        const Point& foot = d.corners[i];
        const Point top{foot.x, foot.y, foot.z + kPillar};
        const auto parts = districts::inView(foot, top, selected ? 20 : 8, false, project);
        for (const districts::Line& l : parts) g_hook.line(l.x1, l.y1, l.x2, l.y2, thick * 1.3f, colour);
        // The corner's number at the pillar's top, or as high up as it is in view.
        if (selected && !parts.empty()) label(std::to_string(i + 1), parts.back().x2, std::max(0.0f, parts.back().y2 - 0.034f), 0.032f, kWhite);
    }
    if (selected && !(flat(d.corners[n - 1], here) < 1)) worldLine(d.corners[n - 1], here, 0.002f, faded(kPink, 0.45f), false, most);
    Point middle = districts::middle(d);
    middle.z += kPillar / 2;
    float x, y;
    if (n >= 3 && project(middle, x, y)) label(d.name, x, y, 0.03f, selected ? kPink : kCyan);
}

struct Row {
    std::string text;
    uint32_t colour;
};

void drawCard(const Point& here) {
    std::vector<Row> rows;
    const auto& all = g_editor.all();
    if (g_editor.selected() >= 0) {
        const District& d = all[static_cast<std::size_t>(g_editor.selected())];
        const std::size_t n = d.corners.size();
        rows.push_back({d.name + "  (" + std::to_string(g_editor.selected() + 1) + " of " + std::to_string(all.size()) + ")", kPink});
        float width, height;
        districts::size(d, width, height);
        char text[160];
        std::snprintf(text, sizeof text, "%d corner%s   %.0f x %.0f m   type: %s", static_cast<int>(n), n == 1 ? "" : "s", width, height,
                      d.type.empty() ? "as the area around it" : d.type.c_str());
        rows.push_back({text, kWhite});
        if (n < 3) rows.push_back({"Needs at least 3 corners, in order around the edge", kMuted});
        else if (districts::crossesItself(d)) rows.push_back({"Its edges cross each other: undo the last corner", kRed});
        else rows.push_back({districts::inside(d, here.x, here.y) ? "You are inside it" : "You are outside it", kMuted});
    } else {
        rows.push_back({all.empty() ? "No districts yet" : std::to_string(all.size()) + " districts, none picked", kPink});
    }
    rows.push_back({"K corner here   J undo corner   N new   U next   End close", kMuted});
    const float line = 0.026f, w = 0.36f, h = line * static_cast<float>(rows.size()) + 0.016f, y = 0.02f;
    drawRect(0.5f - w / 2, y, w, h, kBack);
    for (std::size_t i = 0; i < rows.size(); i++)
        drawText(rows[i].text.c_str(), 0.5f, y + 0.008f + line * static_cast<float>(i), 0.02f, rows[i].colour, 1);
}

void drawBox() {
    const bool name = g_editor.box() == Editor::Box::Name;
    drawRect(0.3f, 0.38f, 0.4f, 0.15f, 0x0B1030F2);
    drawText(name ? "District name" : "Demand type (empty: as the area around it)", 0.31f, 0.392f, 0.024f, kWhite, 0);
    drawRect(0.31f, 0.427f, 0.38f, 0.036f, 0xFFFFFF22);
    drawText((g_editor.typed() + "_").c_str(), 0.315f, 0.432f, 0.024f, kWhite, 0);
    if (!name) drawText("Suburban, Residential, Business, Nightlife beach, Village, Rural ...", 0.31f, 0.47f, 0.018f, kMuted, 0);
    drawText(name ? "Enter: next    Esc: cancel" : "Enter: save    Esc: cancel", 0.31f, 0.498f, 0.018f, kMuted, 0);
}

// ---- Map: a dot at each corner, pink for the picked district and blue for the others --------------------------------
void updateMap() {
    static std::vector<int> markers;
    static int shown = -1;  // the list the dots stand for, -1: none
    if (!g_hook.markerAdd || !g_hook.markerRemove) return;
    const int want = g_editor.on() ? g_editor.version() : -1;
    if (want == shown) return;
    shown = want;
    for (const int id : markers) g_hook.markerRemove(id);
    markers.clear();
    if (!g_editor.on()) return;
    const auto add = [&](const District& d, uint32_t style) {
        for (const Point& p : d.corners) {
            if (markers.size() >= 100) return;
            Vector3 at{};
            at.x = p.x, at.y = p.y, at.z = p.z;
            if (const int id = g_hook.markerAdd(at, style)) markers.push_back(id);
        }
    };
    const auto& all = g_editor.all();
    for (std::size_t i = 0; i < all.size(); i++)
        if (static_cast<int>(i) == g_editor.selected()) add(all[i], 0x1857A152u);  // BLIP_STYLE_OBJECTIVE
    for (std::size_t i = 0; i < all.size(); i++)
        if (static_cast<int>(i) != g_editor.selected()) add(all[i], 0xFAAB68A9u);  // BLIP_STYLE_FRIENDLY
}

// The game's clock stands still: the pause menu, where the map shows the dots and nothing should cover it.
bool paused() {
    static int last;
    static ULONGLONG changed;
    const int timer = MISC::GET_GAME_TIMER();
    if (timer != last || !changed) last = timer, changed = GetTickCount64();
    return GetTickCount64() - changed > 300;
}

// The ground at the player's feet.
bool playerPlace(Point& out) {
    const Ped me = PLAYER::PLAYER_PED_ID();
    if (!me.valid() || !ENTITY::DOES_ENTITY_EXIST(me)) return false;
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    out = {at.x, at.y, at.z - 1};
    return true;
}

void scriptMain() {
    find(g_hook.line, "drawLine");
    find(g_hook.keyText, "keyToText");
    find(g_hook.markerAdd, "mapMarkerAdd");
    find(g_hook.markerRemove, "mapMarkerRemove");
    find(g_hook.ownerPush, "inputOwnerPush");
    find(g_hook.ownerPop, "inputOwnerPop");
    if (!g_hook.line || !g_hook.keyText) {
        say("needs ViceHook 0.11.0 or newer");
        showNotification("The districts builder needs a newer ViceHook (0.11.0 or later)");
        return;
    }
    if (!g_hook.ownerPop) g_hook.ownerPush = nullptr;
    say("started, End opens it");
    showNotification("Districts builder ready: press End to open it");
    for (;;) {
        Point here;
        const bool located = playerPlace(here);
        while (!g_presses.empty()) {
            const Press p = g_presses.front();
            g_presses.pop_front();
            if (located) handle(p, here);
        }
        const std::string message = g_editor.takeMessage();
        if (!message.empty()) {
            say(message);
            showNotification(message.c_str());
        }
        holdInput();
        updateMap();
        if (g_editor.on() && located && !paused()) {
            const auto& all = g_editor.all();
            for (std::size_t i = 0; i < all.size(); i++) {
                const bool selected = static_cast<int>(i) == g_editor.selected();
                if (selected || flat(districts::middle(all[i]), here) < kOthersNear) drawDistrict(all[i], selected, here);
            }
            drawCard(here);
            if (g_editor.box() != Editor::Box::None) drawBox();
        }
        WAIT(0);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        keyboardHandlerRegister(onKey);
        scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH) {
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
    }
    return TRUE;
}
