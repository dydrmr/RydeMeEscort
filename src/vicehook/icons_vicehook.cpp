// The panel's icons: PNGs embedded in the plugin (assets/icons, drawn by tools/make-icons.py), written once to a
// folder in %TEMP% and loaded with ViceHook's createTexture / drawImage. Looked up at run time, so an older
// ViceHook without them still loads the plugin (the panel then draws text arrows).
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <string>

#include "game.h"
#include "icons/icons.h"

namespace {

struct File { const char* name; const unsigned char* data; std::size_t size; };
// In the order of game::Icon.
const File kFiles[] = {
    {"arrow_ahead", kIcon_arrow_ahead, sizeof kIcon_arrow_ahead},
    {"arrow_ahead_right", kIcon_arrow_ahead_right, sizeof kIcon_arrow_ahead_right},
    {"arrow_right", kIcon_arrow_right, sizeof kIcon_arrow_right},
    {"arrow_behind_right", kIcon_arrow_behind_right, sizeof kIcon_arrow_behind_right},
    {"arrow_behind", kIcon_arrow_behind, sizeof kIcon_arrow_behind},
    {"arrow_behind_left", kIcon_arrow_behind_left, sizeof kIcon_arrow_behind_left},
    {"arrow_left", kIcon_arrow_left, sizeof kIcon_arrow_left},
    {"arrow_ahead_left", kIcon_arrow_ahead_left, sizeof kIcon_arrow_ahead_left},
    {"chevrons", kIcon_chevrons, sizeof kIcon_chevrons},
    {"star", kIcon_star, sizeof kIcon_star},
    {"dot", kIcon_dot, sizeof kIcon_dot},
    {"phone_background", kIcon_phone_background, sizeof kIcon_phone_background},
    {"phone_jason", kIcon_phone_jason, sizeof kIcon_phone_jason},
    {"phone_lucia", kIcon_phone_lucia, sizeof kIcon_phone_lucia},
    {"phone_other", kIcon_phone_other, sizeof kIcon_phone_other},
    {"phone_logo", kIcon_phone_logo, sizeof kIcon_phone_logo},
    {"star_half", kIcon_star_half, sizeof kIcon_star_half},
    {"tab_home_on", kIcon_tab_home_on, sizeof kIcon_tab_home_on},
    {"tab_home_off", kIcon_tab_home_off, sizeof kIcon_tab_home_off},
    {"tab_hotzones_on", kIcon_tab_hotzones_on, sizeof kIcon_tab_hotzones_on},
    {"tab_hotzones_off", kIcon_tab_hotzones_off, sizeof kIcon_tab_hotzones_off},
    {"tab_promotions_on", kIcon_tab_promotions_on, sizeof kIcon_tab_promotions_on},
    {"tab_promotions_off", kIcon_tab_promotions_off, sizeof kIcon_tab_promotions_off},
    {"tab_inbox_on", kIcon_tab_inbox_on, sizeof kIcon_tab_inbox_on},
    {"tab_inbox_off", kIcon_tab_inbox_off, sizeof kIcon_tab_inbox_off},
    {"tab_me_on", kIcon_tab_me_on, sizeof kIcon_tab_me_on},
    {"tab_me_off", kIcon_tab_me_off, sizeof kIcon_tab_me_off},
    {"alert_rain", kIcon_alert_rain, sizeof kIcon_alert_rain},
    {"alert_evening", kIcon_alert_evening, sizeof kIcon_alert_evening},
    {"alert_beach", kIcon_alert_beach, sizeof kIcon_alert_beach},
    {"alert_cruise", kIcon_alert_cruise, sizeof kIcon_alert_cruise},
    {"alert_airport", kIcon_alert_airport, sizeof kIcon_alert_airport},
    {"alert_rush", kIcon_alert_rush, sizeof kIcon_alert_rush},
    {"bonus_trophy", kIcon_bonus_trophy, sizeof kIcon_bonus_trophy},
    {"badge_pickup", kIcon_badge_pickup, sizeof kIcon_badge_pickup},
    {"badge_picked_up", kIcon_badge_picked_up, sizeof kIcon_badge_picked_up},
    {"badge_dropoff_next", kIcon_badge_dropoff_next, sizeof kIcon_badge_dropoff_next},
    {"badge_dropoff", kIcon_badge_dropoff, sizeof kIcon_badge_dropoff},
    {"name_pill", kIcon_name_pill, sizeof kIcon_name_pill},
};
constexpr int kCount = sizeof kFiles / sizeof kFiles[0];

using CreateTexture = int (*)(const char*);
using DrawImage = void (*)(int, float, float, float, float, float);
CreateTexture g_create;
DrawImage g_draw;
int g_textures[kCount];
int g_state;  // 0 not tried, 1 ready, -1 not available

bool ready() {
    if (g_state) return g_state > 0;
    g_state = -1;
    const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    if (!hook) return false;
    g_create = reinterpret_cast<CreateTexture>(GetProcAddress(hook, "createTexture"));
    g_draw = reinterpret_cast<DrawImage>(GetProcAddress(hook, "drawImage"));
    if (!g_create || !g_draw) return false;
    char temp[MAX_PATH];
    if (!GetTempPathA(MAX_PATH, temp)) return false;
    const std::string dir = std::string(temp) + "RydeMeEscort";
    CreateDirectoryA(dir.c_str(), nullptr);
    for (int i = 0; i < kCount; i++) {
        // The file's size and a checksum in its name: ViceHook keeps a texture by its path for the whole game session,
        // so a changed picture after a reload (Insert) needs a new path, or the old one is drawn (stretched, if its
        // shape changed).
        std::uint32_t sum = 2166136261u;
        for (std::size_t b = 0; b < kFiles[i].size; b++) sum = (sum ^ kFiles[i].data[b]) * 16777619u;
        char tag[32];
        std::snprintf(tag, sizeof tag, "_%zx_%08x", kFiles[i].size, sum);
        const std::string path = dir + "\\" + kFiles[i].name + tag + ".png";
        if (FILE* f = std::fopen(path.c_str(), "wb")) {
            std::fwrite(kFiles[i].data, 1, kFiles[i].size, f);
            std::fclose(f);
        }
        g_textures[i] = g_create(path.c_str());
        if (g_textures[i] < 0) return false;
    }
    g_state = 1;
    return true;
}

}  // namespace

namespace game {

bool drawRounded(float x, float y, float w, float h, std::uint32_t from, std::uint32_t to, bool across, float radius,
                 float line) {
    using Gradient = void (*)(float, float, float, float, std::uint32_t, std::uint32_t, int, float, float);
    static const Gradient draw = [] {
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        return hook ? reinterpret_cast<Gradient>(GetProcAddress(hook, "drawGradient")) : nullptr;
    }();
    if (!draw || w <= 0 || h <= 0) return false;
    draw(x, y, w, h, from, to, across ? 1 : 0, radius, line);
    return true;
}

void drawBlur(float x, float y, float w, float h, float strength) {
    using Blur = void (*)(float, float, float, float, float, std::uint32_t);
    static const Blur draw = [] {
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        const Blur found = hook ? reinterpret_cast<Blur>(GetProcAddress(hook, "drawBlur")) : nullptr;
        // Once, for the log: whether this ViceHook has drawBlur, and the in_frame setting it reads (beside its dll).
        int inFrame = -1;
        wchar_t path[MAX_PATH] = {};
        if (hook && GetModuleFileNameW(hook, path, MAX_PATH)) {
            std::wstring ini(path);
            ini = ini.substr(0, ini.find_last_of(L"\\/") + 1) + L"ViceHook.ini";
            inFrame = static_cast<int>(GetPrivateProfileIntW(L"overlay", L"in_frame", -1, ini.c_str()));
        }
        log(std::string("frosted panels: drawBlur ") + (found ? "found" : "missing (ViceHook 0.21.0 or newer needed)") +
            ", ViceHook.ini [overlay] in_frame=" + (inFrame < 0 ? "not set" : std::to_string(inFrame)) +
            " (the blur needs 1, and a restart of the game after changing it)");
        return found;
    }();
    if (draw && w > 0 && h > 0) draw(x, y, w, h, strength, 0);
}

bool drawIcon(Icon icon, float x, float y, float w, float h, float opacity) {
    const int i = static_cast<int>(icon);
    if (i < 0 || i >= kCount || !ready()) return false;
    g_draw(g_textures[i], x, y, w, h, opacity);
    return true;
}

}  // namespace game
