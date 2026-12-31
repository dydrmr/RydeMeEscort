// game.h implemented with ViceHook. All natives and Windows calls live here.
#include "natives.h"  // includes main.h, types.h and nativecaller.h

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <cstring>
#include <vector>
#include <cstdio>
#include <cwchar>
#include <deque>
#include <map>
#include <sstream>
#include <set>
#include <vector>

#include "game.h"
#include "door_models.h"
#include "geometry.h"
#include "hang.h"
#include "payments.h"
#include "key_guard.h"
#include "phone_focus.h"
#include "game_vicehook.h"

namespace {

std::map<int, game::Input::Kind> g_keys = {{VK_PRIOR, game::Input::NewStopKey},
                                          {VK_NEXT, game::Input::AddSpawnKey},
                                          {VK_HOME, game::Input::UndoKey}};

// Adults from the game's ped list by wealth level (model keys from ViceHook's spawn list).
const std::vector<uint64_t> kModels[4] = {
    {0x0FFFDD3E009C810Bull,   // a_f_y_aa_skatewear_casual
     0xF1B508C8730603AFull,   // a_m_y_aa_skatewear_casual
     0xB46A7A512AEC747Bull,   // a_m_y_aa_basketball_casual
     0x630E88BC4361AEE4ull},  // a_f_y_aa_basketball_casual
    {0x9A3A5AAAEE35D3E4ull,   // a_f_y_aa_genpop_casual
     0x13BB5F7616899F6Dull,   // a_m_y_aa_genpop_casual
     0x8C3E134C5C6799EEull,   // a_f_y_aa_hipsterarty_casual
     0x68C7E4E2F56CE1FCull,   // a_m_y_aa_hipsterarty_casual
     0x307FDBB5E2D7B09Bull,   // a_f_y_aa_localnightlife_casual
     0xB2E0D4CE7C575834ull},  // a_m_y_aa_localnightlife_casual
    {0x3E2B31C15C7BD04Dull,   // a_f_y_aa_hypebeast_casual (high)
     0xE3A0F6A3A5986648ull,   // a_m_y_aa_hypebeast_casual (high)
     0x7CA631FEDD1F9B70ull,   // a_f_m_aa_touristhigh
     0xFD8BE3600D59CC8Bull},  // a_m_m_aa_touristhigh
    {0x05FE32FB3876D61Dull,   // a_f_m_aa_corporate_formal
     0x37E46824DE0001A9ull,   // a_m_m_aa_corporate_formal
     0x32EDCFD0174003E8ull,   // a_m_m_aa_bigshot
     0x41E316B4BA5C867Bull}}; // a_f_y_aa_sugarbaby (high)

constexpr uint64_t kGetEntityModel = 0x6DEF2C9A2589560Cull;  // natives.h keeps only 32 bits of the key
// The game's own blip for a person you meet up with (a cyan circle), seen on its call: 64-bit values.
constexpr uint64_t kPassengerBlipStyle = 0xE13F1C85811F9939ull, kPassengerBlipParam = 0xE13F1C85EA2BE367ull;
// Colours by name (joaat) in the game's colour table.
constexpr uint32_t kMarkerColour = 0x5C0394D0u;  // COLOR_PERSONAL, the teal-cyan of the player's own waypoint route
constexpr uint32_t kRouteColour = 0x0490DEB3u;   // COLOR_OBJECTIVE, a mission's pink
float g_markerOpacity = 0.5f;
bool g_immune = false;
constexpr uint64_t kWaypointNative = 0x43D5F41AED047FF0ull;  // sets the map waypoint (confirmed in game)

HMODULE g_module;

// ---- Keeping the pause menu clear ----
// Scripts stop while the game is paused, and ViceHook's overlay window keeps showing its last frame
// on top of the menu. A thread of our own notices the silence and hides that window until ticks resume.
constexpr ULONGLONG kStalledAfter = 400;  // ms
std::atomic<ULONGLONG> g_lastTick{0};
HANDLE g_stop, g_stopped, g_watcher;

HWND overlayWindow() {
    for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"ViceHookOverlay", nullptr)) != nullptr;) {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid == GetCurrentProcessId()) return h;
    }
    return nullptr;
}

DWORD WINAPI watchForStalls(LPVOID) {
    bool hidden = false;
    while (WaitForSingleObject(g_stop, 100) == WAIT_TIMEOUT) {
        const ULONGLONG last = g_lastTick.load();
        const bool stalled = last && GetTickCount64() - last > kStalledAfter;
        if (!stalled && !hidden) continue;
        const HWND overlay = overlayWindow();
        if (!overlay) continue;
        if (stalled) {
            if (IsWindowVisible(overlay)) {
                ShowWindowAsync(overlay, SW_HIDE);
                hidden = true;
            }
        } else {
            DWORD front = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &front);
            if (front != GetCurrentProcessId()) continue;  // never put it over another program
            ShowWindowAsync(overlay, SW_SHOWNOACTIVATE);
            hidden = false;
        }
    }
    // Unloading (a plugin reload): leave the overlay as we found it.
    if (hidden)
        if (const HWND overlay = overlayWindow()) ShowWindowAsync(overlay, SW_SHOWNOACTIVATE);
    SetEvent(g_stopped);
    return 0;
}
std::deque<game::Input> g_inputs;  // filled by onKey, drained by the mod: both on the script thread
std::set<int> g_held;              // keys pressed while typing, kept from the game until let go
bool g_capture, g_captureNext, g_shift;  // capture: was the last frame typing?

// The game window's key messages while typing (see key_guard.h). A message hook on the window's own thread, there only
// while something is kept: unlike a window procedure of ours it comes off cleanly, whatever other mods put in between.
KeyGuard g_guard;
HHOOK g_messageHook = nullptr;
DWORD g_messageThread = 0;

LRESULT CALLBACK onMessage(int code, WPARAM removed, LPARAM l) {
    if (code == HC_ACTION && l) {
        MSG& m = *reinterpret_cast<MSG*>(l);
        const int vk = static_cast<int>(m.wParam & 0xFF);
        const ULONGLONG now = GetTickCount64();
        bool keep = false;
        switch (m.message) {
            case WM_SYSKEYDOWN:
                if (vk == VK_F4) break;  // Alt+F4 still closes the game
                [[fallthrough]];
            case WM_KEYDOWN: keep = g_guard.down(vk, (m.lParam & (1 << 30)) != 0, now); break;
            case WM_KEYUP:
            case WM_SYSKEYUP: keep = g_guard.up(vk, removed == PM_REMOVE); break;
            case WM_CHAR:
            case WM_SYSCHAR:
            case WM_DEADCHAR:
            case WM_SYSDEADCHAR: keep = g_guard.character(now); break;
            default: break;
        }
        if (keep) m.message = WM_NULL, m.wParam = 0, m.lParam = 0;
    }
    return CallNextHookEx(nullptr, code, removed, l);
}

void unhookMessages() {
    if (!g_messageHook) return;
    UnhookWindowsHookEx(g_messageHook);
    g_messageHook = nullptr;
    g_messageThread = 0;
}

// Every frame, script thread.
void guardMessages() {
    if (!g_guard.active(GetTickCount64())) return unhookMessages();
    const HWND front = GetForegroundWindow();
    DWORD pid = 0;
    const DWORD thread = front ? GetWindowThreadProcessId(front, &pid) : 0;
    if (!thread || pid != GetCurrentProcessId()) return g_guard.lostFocus();
    if (g_messageHook && thread == g_messageThread) return;
    unhookMessages();
    g_messageHook = SetWindowsHookExW(WH_GETMESSAGE, onMessage, nullptr, thread);
    const DWORD error = g_messageHook ? 0 : GetLastError();
    if (g_messageHook) g_messageThread = thread;
    static bool said[2];
    if (std::exchange(said[error != 0], true)) return;
    game::log(error ? "typing: the game window's key messages can't be kept from it (error " + std::to_string(error) + ")"
                    : std::string("typing: the game window's key messages are kept from it too"));
}

std::string utf8(const wchar_t* w, int n) {
    char out[16];
    const int len = WideCharToMultiByte(CP_UTF8, 0, w, n, out, sizeof(out), nullptr, nullptr);
    return std::string(out, len > 0 ? len : 0);
}

// Selecting the RydeMe Escort tile: the game sends no select event for a tile it doesn't know, so A on the pad (or
// Enter) is read here while the tile has focus.
ULONGLONG g_tilePressedAt = 0;
// The last press that moves the phone's focus or closes it (d-pad, stick, arrows, B, Esc, Backspace). Until a newer
// focus event, or 400 ms without one (the press moved nothing), the tile doesn't count as focused: moving onto another
// app, or closing the phone, hides the card at once.
std::atomic<ULONGLONG> g_phoneNavAt{0};
std::atomic<bool> g_cardShown{false};  // what phoneAppFocused last said (onKey runs no natives)
// The app is open on the phone (phoneAppCapture(true) this frame): its navigation presses are ours.
bool g_appOpen = false;
PhoneFocusHold g_focusHold;  // keeps the app open when the game takes a press of ours too (script thread)


// ---- The keyboard keys for the phone, as the runner binds them -------------------------------------------------------
// VODKA (larp's fork) turns keys into pad buttons from its bindings.ini (F10 > Key bindings; re-read live when saved):
// the phone follows the pad's A (select), B (back) and d-pad, so the keys for those are whatever that file says (by
// default A = Shift, Enter; B = R, Backspace; the d-pad on the arrows, and E for right; Handbrake = Space is the A
// button too for the driver of a land vehicle while KeyboardDriving=1, which is why the phone said "Space" in the car).
// The game's menu actions can't be read from a plugin (tried: nothing counted), so we read the file.
// Without one (another runner, or keyboard-as-pad off): Enter, Esc / Backspace and the arrows.
namespace runner_keys {
struct Keys {
    std::vector<int> a, b, up, down, left, right;
    int handbrake = 0x20;
    bool keyboardDriving = true;
};
Keys g_keys;
bool g_found = false;
std::wstring g_path;
FILETIME g_stamp{};
ULONGLONG g_checkedAt = 0;
bool g_driver = false;  // the player drives a vehicle now (VODKA's Seat::Driver: its handbrake key is A then)

int vkOf(std::string name) {  // VODKA's key names (mnk.rs), case-insensitive; 0 if unknown or a mouse button
    for (char& c : name) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (name.size() == 1 && ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= '0' && name[0] <= '9'))) return name[0];
    if (name.rfind("0X", 0) == 0) return static_cast<int>(std::strtol(name.c_str() + 2, nullptr, 16));
    static const std::pair<const char*, int> kNames[] = {
        {"BACKSPACE", 8}, {"BACK", 8}, {"TAB", 9}, {"ENTER", 13}, {"RETURN", 13}, {"SHIFT", 16}, {"LSHIFT", 0xA0},
        {"RSHIFT", 0xA1}, {"CTRL", 17}, {"CONTROL", 17}, {"LCTRL", 0xA2}, {"RCTRL", 0xA3}, {"ALT", 18}, {"LALT", 0xA4},
        {"RALT", 0xA5}, {"CAPSLOCK", 0x14}, {"CAPS", 0x14}, {"ESC", 27}, {"ESCAPE", 27}, {"SPACE", 32}, {"SPACEBAR", 32},
        {"PAGEUP", 0x21}, {"PGUP", 0x21}, {"PAGEDOWN", 0x22}, {"PGDN", 0x22}, {"END", 0x23}, {"HOME", 0x24},
        {"LEFT", 37}, {"ARROW_LEFT", 37}, {"UP", 38}, {"ARROW_UP", 38}, {"RIGHT", 39}, {"ARROW_RIGHT", 39}, {"DOWN", 40},
        {"ARROW_DOWN", 40}, {"INSERT", 0x2D}, {"INS", 0x2D}, {"DELETE", 0x2E}, {"DEL", 0x2E}, {"SEMICOLON", 0xBA},
        {"EQUALS", 0xBB}, {"PLUS", 0xBB}, {"COMMA", 0xBC}, {"MINUS", 0xBD}, {"PERIOD", 0xBE}, {"DOT", 0xBE},
        {"SLASH", 0xBF}, {"GRAVE", 0xC0}, {"TILDE", 0xC0}, {"LBRACKET", 0xDB}, {"BACKSLASH", 0xDC}, {"RBRACKET", 0xDD},
        {"QUOTE", 0xDE}, {"APOSTROPHE", 0xDE}};
    for (const auto& [n, vk] : kNames)
        if (name == n) return vk;
    if (name.rfind("NUMPAD", 0) == 0 && name.size() == 7 && std::isdigit(static_cast<unsigned char>(name[6]))) return 0x60 + (name[6] - '0');
    if (name.rfind("NUM", 0) == 0 && name.size() == 4 && std::isdigit(static_cast<unsigned char>(name[3]))) return 0x60 + (name[3] - '0');
    if (name.size() >= 2 && name[0] == 'F') {
        const int f = std::atoi(name.c_str() + 1);
        if (f >= 1 && f <= 12) return 0x6F + f;
    }
    return 0;  // mouse buttons, the wheel, or a name we don't know: not ours to read
}

std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// Where VODKA looks (mnk.rs resolve_bindings_path): LARP_MNK_BINDINGS; else bindings.ini beside the exe's "bin" folder,
// beside the exe, or in LARP_DATA_DIR (else LOCALAPPDATA)\larp. The first that exists.
std::wstring findFile() {
    wchar_t buf[MAX_PATH * 2];
    if (const DWORD n = GetEnvironmentVariableW(L"LARP_MNK_BINDINGS", buf, MAX_PATH * 2); n > 0 && n < MAX_PATH * 2)
        return buf;
    std::vector<std::wstring> candidates;
    if (GetModuleFileNameW(nullptr, buf, MAX_PATH * 2)) {
        std::wstring dir(buf);
        dir = dir.substr(0, dir.find_last_of(L"\\/"));
        const std::wstring leaf = dir.substr(dir.find_last_of(L"\\/") + 1);
        if (_wcsicmp(leaf.c_str(), L"bin") == 0) candidates.push_back(dir.substr(0, dir.find_last_of(L"\\/")) + L"\\bindings.ini");
        candidates.push_back(dir + L"\\bindings.ini");
    }
    if (const DWORD n = GetEnvironmentVariableW(L"LARP_DATA_DIR", buf, MAX_PATH * 2); n > 0 && n < MAX_PATH * 2)
        candidates.push_back(std::wstring(buf) + L"\\larp\\bindings.ini");
    else if (const DWORD m = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, MAX_PATH * 2); m > 0 && m < MAX_PATH * 2)
        candidates.push_back(std::wstring(buf) + L"\\larp\\bindings.ini");
    for (const auto& c : candidates)
        if (GetFileAttributesW(c.c_str()) != INVALID_FILE_ATTRIBUTES) return c;
    return L"";
}

void load() {
    Keys k;
    FILE* f = _wfopen(g_path.c_str(), L"rb");
    if (!f) return;
    std::string text;
    char chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) text.append(chunk, n);
    fclose(f);
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);
    bool haveA = false, haveB = false, haveUp = false, haveDown = false, haveLeft = false, haveRight = false;
    std::size_t at = 0;
    while (at < text.size()) {
        std::size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        line = line.substr(0, line.find('#'));
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = trim(line.substr(0, eq));
        for (char& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        const std::string value = trim(line.substr(eq + 1));
        std::vector<int> vks;
        for (std::size_t p = 0; p <= value.size();) {
            std::size_t comma = value.find(',', p);
            if (comma == std::string::npos) comma = value.size();
            if (const int vk = vkOf(trim(value.substr(p, comma - p)))) vks.push_back(vk);
            p = comma + 1;
        }
        if (key == "a") k.a = vks, haveA = true;
        else if (key == "b") k.b = vks, haveB = true;
        else if (key == "dpadup") k.up = vks, haveUp = true;
        else if (key == "dpaddown") k.down = vks, haveDown = true;
        else if (key == "dpadleft") k.left = vks, haveLeft = true;
        else if (key == "dpadright") k.right = vks, haveRight = true;
        else if (key == "handbrake") k.handbrake = vks.empty() ? 0 : vks[0];
        else if (key == "keyboarddriving") k.keyboardDriving = value != "0" && _stricmp(value.c_str(), "false") != 0 && _stricmp(value.c_str(), "off") != 0;
    }
    // A line it leaves out keeps VODKA's default.
    if (!haveA) k.a = {16, 13};
    if (!haveB) k.b = {'R', 8};
    if (!haveUp) k.up = {38};
    if (!haveDown) k.down = {40};
    if (!haveLeft) k.left = {37};
    if (!haveRight) k.right = {'E', 39};
    g_keys = k;
    g_found = true;
    const auto names = [](const std::vector<int>& v) {
        std::string s;
        for (const int vk : v) {
            char h[8];
            std::snprintf(h, sizeof h, "%s0x%02X", s.empty() ? "" : " ", vk);
            s += h;
        }
        return s.empty() ? std::string("none") : s;
    };
    char hb[8];
    std::snprintf(hb, sizeof hb, "0x%02X", k.handbrake);
    game::log("phone app: keys from the runner's bindings.ini: select " + names(k.a) + " (and " + hb +
        " when driving), back " + names(k.b) + ", up " + names(k.up) + ", down " + names(k.down) + ", left " +
        names(k.left) + ", right " + names(k.right));
}

// Re-read when the file changes (VODKA reloads it live), looked at once a second.
void refresh() {
    if (GetTickCount64() - g_checkedAt < 1000 && g_checkedAt) return;
    g_checkedAt = GetTickCount64();
    if (g_path.empty()) {
        g_path = findFile();
        if (g_path.empty()) {
            static bool told;
            if (!told) told = true, game::log("phone app: no runner bindings.ini found: Enter, Esc / Backspace and the arrows");
            return;
        }
    }
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(g_path.c_str(), GetFileExInfoStandard, &d)) return;
    if (CompareFileTime(&d.ftLastWriteTime, &g_stamp) == 0 && g_found) return;
    g_stamp = d.ftLastWriteTime;
    load();
}

bool in(const std::vector<int>& v, int vk) { return std::find(v.begin(), v.end(), vk) != v.end(); }

// The app's input for key VK, or -1. Pad buttons always count.
int kindOf(int vk) {
    using I = game::Input;
    if (vk == VK_GAMEPAD_DPAD_UP || vk == VK_GAMEPAD_LEFT_THUMBSTICK_UP) return I::AppUp;
    if (vk == VK_GAMEPAD_DPAD_DOWN || vk == VK_GAMEPAD_LEFT_THUMBSTICK_DOWN) return I::AppDown;
    if (vk == VK_GAMEPAD_DPAD_LEFT || vk == VK_GAMEPAD_LEFT_THUMBSTICK_LEFT) return I::AppLeft;
    if (vk == VK_GAMEPAD_DPAD_RIGHT || vk == VK_GAMEPAD_LEFT_THUMBSTICK_RIGHT) return I::AppRight;
    if (vk == VK_GAMEPAD_A) return I::AppSelect;
    if (vk == VK_GAMEPAD_B) return I::AppBack;
    if (!g_found) {
        if (vk == VK_UP) return I::AppUp;
        if (vk == VK_DOWN) return I::AppDown;
        if (vk == VK_LEFT) return I::AppLeft;
        if (vk == VK_RIGHT) return I::AppRight;
        if (vk == VK_RETURN) return I::AppSelect;
        if (vk == VK_ESCAPE || vk == VK_BACK) return I::AppBack;
        return -1;
    }
    const Keys& k = g_keys;
    if (in(k.a, vk) || (g_driver && k.keyboardDriving && k.handbrake && vk == k.handbrake)) return I::AppSelect;
    if (in(k.b, vk)) return I::AppBack;
    if (in(k.up, vk)) return I::AppUp;
    if (in(k.down, vk)) return I::AppDown;
    if (in(k.left, vk)) return I::AppLeft;
    if (in(k.right, vk)) return I::AppRight;
    return -1;
}

// Every key that is one of the app's now: kept from the game while it is open.
std::vector<int> all() {
    if (!g_found) return {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_ESCAPE, VK_BACK};
    std::vector<int> v;
    for (const auto* list : {&g_keys.a, &g_keys.b, &g_keys.up, &g_keys.down, &g_keys.left, &g_keys.right})
        v.insert(v.end(), list->begin(), list->end());
    if (g_driver && g_keys.keyboardDriving && g_keys.handbrake) v.push_back(g_keys.handbrake);
    return v;
}
}  // namespace runner_keys

const char* appPressName(game::Input::Kind k) {
    using I = game::Input;
    switch (k) {
        case I::AppUp: return "Up";
        case I::AppDown: return "Down";
        case I::AppLeft: return "Left";
        case I::AppRight: return "Right";
        case I::AppSelect: return "Select";
        default: return "Back";
    }
}

// A navigation press while the app is open, as the app's own input: true if it was one.
bool appPress(int vk, bool repeat) {
    using I = game::Input;
    const int k = runner_keys::kindOf(vk);
    if (k < 0) return false;
    const I::Kind kind = static_cast<I::Kind>(k);
    if (repeat && (kind == I::AppSelect || kind == I::AppBack)) return true;  // held: once
    if (kind != I::AppSelect && kind != I::AppBack) g_focusHold.pressed(GetTickCount64());
    g_inputs.push_back({kind, ""});
    if (!repeat) game::log(std::string("phone app: press ") + appPressName(kind) + " (key 0x" + [&] {
        char h[8];
        std::snprintf(h, sizeof h, "%02X", vk);
        return std::string(h);
    }() + ")");
    return true;
}

// The districts builder (its own .asi, src/builder) has a text box open: it says so on ViceHook's input stack (0.21.0).
bool builderTyping() {
    static const auto top = reinterpret_cast<int (*)(char*, int)>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "inputOwnerTop"));
    char name[64] = {};
    return top && top(name, sizeof name) && std::strcmp(name, "RydeMe districts builder") == 0;
}

void onKey(DWORD key, WORD, BYTE scan, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    const int vk = static_cast<int>(key);
    if (g_appOpen && !g_capture && !isUp && appPress(vk, wasDown != FALSE)) return;  // not as the phone's own
    // The phone's own keys, as the runner binds them (runner_keys): moving or backing out leaves our tile; select on it
    // opens the app.
    const int phoneKind = g_capture ? (vk >= VK_GAMEPAD_A && vk <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT ? runner_keys::kindOf(vk) : -1)
                                    : runner_keys::kindOf(vk);
    if (!isUp && phoneKind >= 0 && phoneKind != game::Input::AppSelect) g_phoneNavAt = GetTickCount64();
    if (!isUp && !wasDown && phoneKind == game::Input::AppSelect && g_cardShown.load() &&
        GetTickCount64() - g_tilePressedAt > 500) {
        g_tilePressedAt = GetTickCount64();
        game::log("phone app: tile pressed");
        g_inputs.push_back({game::Input::PhoneToggle, ""});
        return;
    }
    if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) g_shift = !isUp;
    if (isUp) {
        g_held.erase(vk);
        return;
    }
    if (vk >= VK_GAMEPAD_A && vk <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT) {
        if (vk == VK_GAMEPAD_LEFT_THUMBSTICK_BUTTON) g_inputs.push_back({game::Input::HonkKey, ""});
        return;  // otherwise keyboard only
    }
    if (g_capture) g_held.insert(vk);
    if (!g_capture && builderTyping()) return;  // an "M" in a district's name is not the mission key

    using Input = game::Input;
    if (!g_capture) {  // not typing: only the bound keys matter
        const auto bound = g_keys.find(vk);
        if (bound != g_keys.end()) g_inputs.push_back({bound->second, ""});
        return;
    }
    if (key == VK_BACK) g_inputs.push_back({Input::Backspace, ""});
    else if (key == VK_RETURN) g_inputs.push_back({Input::Enter, ""});
    else if (key == VK_ESCAPE) g_inputs.push_back({Input::Cancel, ""});
    else {
        // The character this key types on the current keyboard layout.
        BYTE state[256] = {};
        if (g_shift) state[VK_SHIFT] = 0x80;
        if (GetKeyState(VK_CAPITAL) & 1) state[VK_CAPITAL] = 1;
        wchar_t w[4];
        const int n = ToUnicode(key, scan, state, w, 4, 4);  // 4: leave the keyboard state alone
        if (n > 0 && w[0] >= 32 && w[0] != 127) g_inputs.push_back({Input::Text, utf8(w, n)});
    }
}

// "L", "7", "F6", "End" ... to a virtual-key code; 0 if unknown.
int keyCode(std::string name) {
    for (char& c : name)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32);
    if (name.size() == 1 && ((name[0] >= 'A' && name[0] <= 'Z') || (name[0] >= '0' && name[0] <= '9'))) return name[0];
    for (int i = 1; i <= 24; i++)
        if (name == "F" + std::to_string(i)) return VK_F1 + i - 1;
    for (int i = 0; i <= 9; i++)
        if (name == "NUMPAD" + std::to_string(i)) return VK_NUMPAD0 + i;
    const std::pair<const char*, int> named[] = {{"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT}, {"HOME", VK_HOME},
                                                 {"END", VK_END},      {"DELETE", VK_DELETE}};
    for (const auto& k : named)
        if (name == k.first) return k.second;
    return 0;
}

// A file beside the .asi (the mods folder).
std::wstring modPath(const char* file) {
    wchar_t path[MAX_PATH] = {};
    GetModuleFileNameW(g_module, path, MAX_PATH);
    std::wstring p = path;
    p.erase(p.find_last_of(L"\\/") + 1);
    while (*file) p += static_cast<wchar_t>(*file++);
    return p;
}

BOOL CALLBACK largestWindow(HWND h, LPARAM out) {
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    wchar_t cls[64] = {};
    GetClassNameW(h, cls, 64);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h) || !wcscmp(cls, L"ViceHookOverlay") ||
        !wcscmp(cls, L"ConsoleWindowClass"))
        return TRUE;
    RECT r, *best = reinterpret_cast<RECT*>(out);
    if (GetClientRect(h, &r) && r.right * r.bottom > best->right * best->bottom) *best = r;
    return TRUE;
}

bool player(Ped& me) {
    me = PLAYER::PLAYER_PED_ID();
    return me.valid() && ENTITY::DOES_ENTITY_EXIST(me);
}

bool playerCar(Ped& me, Vehicle& car) {
    if (!player(me) || !PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return false;
    car = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    return car.valid();
}

Ped pedOf(const game::PedHandle& h) { return Ped{h.a, h.b}; }

bool existing(const game::PedHandle& h, Ped& out) {
    out = pedOf(h);
    return out.valid() && ENTITY::DOES_ENTITY_EXIST(out);
}

Vector3 vec(const game::Position& p) {
    Vector3 v;
    v.x = p.x, v.y = p.y, v.z = p.z;
    return v;
}

}  // namespace

namespace game_vicehook {

void start(HMODULE module) {
    g_module = module;
    keyboardHandlerRegister(onKey);
    // ViceHook newer than 0.9.1 runs this just before a reload, on the script thread.
    if (const HMODULE hook = GetModuleHandleW(L"ViceHook.dll"))
        if (const auto reg = reinterpret_cast<void (*)(HMODULE, void (*)())>(GetProcAddress(hook, "unloadHandlerRegister")))
            reg(module, game::unloadCleanup);
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_stopped = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g_stop && g_stopped) g_watcher = CreateThread(nullptr, 0, watchForStalls, nullptr, 0, nullptr);
}

// Before a reload (unloadCleanup), and again from DllMain, which does nothing then. A reload can keep this copy in memory
// without telling its DllMain (ViceHook 0.32.0): a watcher left running would see a mod that never ticks again and keep
// hiding the overlay, everyone's. In DllMain the thread can't be joined: wait for it to say it has left its loop.
void stop() {
    keyboardHandlerUnregister(onKey);
    if (g_messageHook) unhookMessages(), Sleep(20);  // a message may be in onMessage right now
    if (g_watcher) {
        SetEvent(g_stop);
        if (WaitForSingleObject(g_stopped, 500) == WAIT_OBJECT_0) Sleep(20);
        CloseHandle(g_watcher);
        g_watcher = nullptr;
    }
    if (g_stop) CloseHandle(g_stop);
    if (g_stopped) CloseHandle(g_stopped);
    g_stop = g_stopped = nullptr;
}

// ---- Text ----------------------------------------------------------------------------------
namespace {
float textWidth(const std::string& text, float size) {  // fraction of the window's width
    using Width = float (*)(const char*, float);
    static const Width measure = [] {
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        return hook ? reinterpret_cast<Width>(GetProcAddress(hook, "getTextWidth")) : nullptr;
    }();
    const float w = measure ? measure(text.c_str(), size) : 0;
    return w > 0 ? w : static_cast<float>(text.size()) * size * 0.55f * 0.5625f;  // a guess: 16:9
}

}  // namespace

void endFrame() {
    g_lastTick.store(GetTickCount64());
    game::checkWaypoint();
    game::updateRoute();
    for (int vk : g_held) blockGameKey(vk), g_guard.keep(vk, GetTickCount64());
    guardMessages();
    g_capture = g_captureNext;  // read by onKey, which runs before the next tick
    g_captureNext = false;
}

}  // namespace game_vicehook

namespace game {

float textWidth(const std::string& text, float size) { return game_vicehook::textWidth(text, size); }

bool vehiclePose(Position& position, float& radians) {
    Ped me;
    if (!player(me) || !PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return false;
    const Vehicle car = PED::GET_VEHICLE_PED_IS_USING(me, FALSE);
    if (!car.valid()) return false;
    const Vector3 v = ENTITY::GET_ENTITY_COORDS(car, FALSE);
    position = {v.x, v.y, v.z};
    radians = ENTITY::GET_ENTITY_HEADING(car);
    return true;
}

bool playerPosition(Position& out) {
    Ped me;
    if (!player(me)) return false;
    const Vector3 v = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    out = {v.x, v.y, v.z};
    return true;
}

bool playerHeading(float& radians) {
    Ped me;
    if (!player(me)) return false;
    radians = ENTITY::GET_ENTITY_HEADING(me);
    return true;
}

// The overlay is sized to the game's window, so measure that.
void screenSize(int& width, int& height) {
    RECT r = {};
    EnumWindows(largestWindow, reinterpret_cast<LPARAM>(&r));
    width = r.right > 0 ? r.right : 1920;
    height = r.bottom > 0 ? r.bottom : 1080;
}

void drawBox(float x, float y, float w, float h, uint32_t rgba) { drawRect(x, y, w, h, rgba); }

// ::drawText is ViceHook's.
void drawText(const char* text, float x, float y, float size, uint32_t rgba, bool rightAligned) {
    ::drawText(text, x, y, size, rgba, rightAligned ? 2 : 0);
}

bool toScreen(const Position& at, float& x, float& y) {
    alignas(16) float sx[4] = {}, sy[4] = {};
    if (!GRAPHICS::GET_SCREEN_COORD_FROM_WORLD_COORD(vec(at), reinterpret_cast<Any>(sx), reinterpret_cast<Any>(sy))) return false;
    x = sx[0];
    y = sy[0];
    return std::isfinite(x) && std::isfinite(y) && x > -1 && x < 2 && y > -1 && y < 2;
}

void drawLine(float x1, float y1, float x2, float y2, float width, std::uint32_t rgba) {
    using Line = void (*)(float, float, float, float, float, std::uint32_t);
    static const Line line = [] {
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        return hook ? reinterpret_cast<Line>(GetProcAddress(hook, "drawLine")) : nullptr;
    }();
    if (line) line(x1, y1, x2, y2, width, rgba);
}

bool bindKey(Input::Kind action, const std::string& name) {
    const int vk = keyCode(name);
    if (!vk || g_keys.count(vk)) return false;  // unknown, or already another action's key
    g_keys[vk] = action;
    return true;
}

ClockDate clockDate() {
    return {CLOCK::GET_CLOCK_YEAR(),  CLOCK::GET_CLOCK_MONTH(), CLOCK::GET_CLOCK_DAY_OF_MONTH(), CLOCK::GET_CLOCK_DAY_OF_WEEK(),
            CLOCK::GET_CLOCK_HOURS(), CLOCK::GET_CLOCK_MINUTES(), CLOCK::GET_CLOCK_SECONDS()};
}

int dayOfWeek() {
    const int d = CLOCK::GET_CLOCK_DAY_OF_WEEK();
    return d >= 0 && d <= 6 ? d : 3;  // out of range: a plain weekday
}

void clockTime(int& hours, int& minutes) {
    hours = CLOCK::GET_CLOCK_HOURS();
    minutes = CLOCK::GET_CLOCK_MINUTES();
}

// The mod's clock leaves out time the game spent paused: scripts are not called then, so any gap
// between two calls longer than this is a pause (or a loading screen) and is not counted.
std::uint64_t milliseconds() {
    constexpr ULONGLONG kPauseGap = 400;
    static ULONGLONG last = GetTickCount64(), skipped = 0;
    const ULONGLONG t = GetTickCount64();
    if (t - last > kPauseGap) skipped += t - last;
    last = t;
    return t - skipped;
}


bool paused() {
    static int last;
    static ULONGLONG changed;
    const int timer = MISC::GET_GAME_TIMER();
    if (timer != last || !changed) {
        last = timer;
        changed = GetTickCount64();
    }
    return GetTickCount64() - changed > 300;
}

// ---- The game's own marker system (the chevrons its races use) ----------------------
// A marker is made from a script struct: its first qword points at a type descriptor whose +0x10 is the struct
// type's id. Fields: +0x08 marker type, +0x18 position, +0x28 colour name hash, +0x38 rotation (radians),
// +0x48 scale (per axis, then overall), +0x58 opacity. The engine reads 16-byte fields aligned, so the struct sits at
// 8 mod 16. Marker type 0x0C5B4035 draws prop_am_ic_cr_arrow_1: tip toward +Z, face toward -Y.
// How this works was worked out for the GPS arrows plugin (https://github.com/garuspl/gta6-gps-hud).
constexpr uint64_t kCreateMarker = 0x3EE3A8EDB00C611Aull, kRemoveMarker = 0xAD5DE3C4D6CD6A2Cull;

std::string markerFile() {
    char dir[MAX_PATH];
    GetTempPathA(MAX_PATH, dir);
    return std::string(dir) + "RydeMeEscort.markers";
}

std::vector<int> g_liveMarkers;

void saveMarkers() {
    FILE* f = std::fopen(markerFile().c_str(), "w");
    if (!f) return;
    for (const int h : g_liveMarkers) std::fprintf(f, "%d\n", h);
    std::fclose(f);
}

int markerCall(const Position& at, float yaw, float scale) {
    alignas(16) static uint64_t descriptor[4] = {0, 0, 0x5BEAAD65474B79D6ull, 0};
    alignas(16) static unsigned char buffer[0x80];
    std::memset(buffer, 0, sizeof buffer);
    unsigned char* s = buffer + 8;
    const auto put = [&](int offset, float x, float y, float z, float w) {
        const float v[4] = {x, y, z, w};
        std::memcpy(s + offset, v, sizeof v);
    };
    const uint64_t d = reinterpret_cast<uint64_t>(descriptor);
    std::memcpy(s, &d, 8);
    const uint32_t type = 0x0C5B4035u;
    std::memcpy(s + 0x08, &type, 4);
    put(0x18, at.x, at.y, at.z, 0);
    std::memcpy(s + 0x28, &kMarkerColour, 4);
    put(0x38, 3.14159265f, 0, yaw, 0);  // upside down: the tip points at the ground
    put(0x48, scale, scale, scale, scale);
    std::memcpy(s + 0x58, &g_markerOpacity, 4);
    const uint64_t pointer = reinterpret_cast<uint64_t>(s);
    return vh::invoke<int>(kCreateMarker, pointer);
}

bool createMarker(const Position& at, float yawRadians, float scale, MarkerHandle& out) {
    const int handle = markerCall(at, yawRadians, scale);
    if (!handle) return false;
    g_liveMarkers.push_back(handle);
    saveMarkers();
    out = {static_cast<std::uint64_t>(handle), 0};
    return true;
}

void removeMarker(const MarkerHandle& marker) {
    vh::invoke<int>(kRemoveMarker, static_cast<int>(marker.a));
    g_liveMarkers.erase(std::remove(g_liveMarkers.begin(), g_liveMarkers.end(), static_cast<int>(marker.a)), g_liveMarkers.end());
    saveMarkers();
}

// Makes a new marker and removes the old: what shows the new position and turn (confirmed in game).
bool moveMarker(MarkerHandle& marker, const Position& at, float yawRadians, float scale) {
    const int fresh = markerCall(at, yawRadians, scale);
    if (!fresh) return true;  // keep the old one this frame
    vh::invoke<int>(kRemoveMarker, static_cast<int>(marker.a));
    std::replace(g_liveMarkers.begin(), g_liveMarkers.end(), static_cast<int>(marker.a), fresh);
    marker.a = static_cast<std::uint64_t>(fresh);
    static ULONGLONG saved;
    if (GetTickCount64() - saved > 1000) {  // the file is for cleaning up after a crash: once a second is enough
        saved = GetTickCount64();
        saveMarkers();
    }
    return true;
}

void clearOldMarkers() {
    FILE* f = std::fopen(markerFile().c_str(), "r");
    if (!f) return;
    int handle = 0, count = 0;
    while (std::fscanf(f, "%d", &handle) == 1) {
        vh::invoke<int>(kRemoveMarker, handle);
        count++;
    }
    std::fclose(f);
    std::remove(markerFile().c_str());
    g_liveMarkers.clear();
    if (count) log("removed " + std::to_string(count) + " marker(s) left by an earlier load");
}

// ---- Waypoint ----------------------------------------------------------------------
// The native is a guess, so the call is checked: the waypoint must show up, near where it was sent.
enum class WaypointState { Untried, Working, Failed };
WaypointState g_waypoint = WaypointState::Untried;
bool g_waypointOurs, g_waypointPending;
bool g_waypointForRide;  // rides use the waypoint; else one is only set for the player, who keeps it
Position g_waypointAt{};
ULONGLONG g_waypointAsked;

void checkWaypoint() {
    if (!g_waypointPending) return;
    if (HUD::IS_WAYPOINT_ACTIVE()) {
        const ::Vector3 w = MAP::_GET_WAYPOINT_COORDS();
        if (std::fabs(w.x - g_waypointAt.x) < 150 && std::fabs(w.y - g_waypointAt.y) < 150) {
            g_waypointPending = false;
            g_waypointOurs = g_waypointForRide;
            g_waypoint = WaypointState::Working;
            log("the waypoint native works");
            return;
        }
    }
    if (GetTickCount64() - g_waypointAsked > 2000) {
        g_waypointPending = false;
        g_waypoint = WaypointState::Failed;
        log("the waypoint native did not set a waypoint: not used again until the mod is reloaded");
    }
}

// ---- GPS route of the ride ----
// A route in one of the game's GPS slots to a map marker of the mod's own, as the game's missions draw theirs, leaving
// the player's waypoint (slot 0) alone. Checked in game, in slots 1 and 2. The method is VISE's
// _START_GPS_ROUTE_TO_BLIP (docs/gps-route.md, core/src/gps_route.cpp, MIT; build 1.0.2.1):
// PATH::_INIT_SCRIPTED_GPS_ROUTE_PARAMS fills a params struct, then the slot (+0x08), colour (+0x1C), settings (+0x28,
// none) and target (+0x30) are written and PATH::_START_SCRIPTED_GPS_ROUTE starts it. Both natives take a reference to
// a cell holding the struct's address. The target is a typed script object: a pointer to a type descriptor (the type's
// hash at +0x10), the marker's id and a flag word.
// Slot 2 first: the game's missions route in slot 1, and stopping ours there could take theirs away. (Slot 1 is the one
// slot the game shows a distance for at the marker.) The first attempt used slot 7 with a bare point as the target: no
// route showed and stopping it crashed the game. The game doesn't check the slot's number, so keep to these.
constexpr uint64_t kInitGpsParams = 0x899A7A8AEDA43CE7ull, kStartGpsRoute = 0x4099BB3CF947ADCEull;
constexpr uint64_t kStopGpsSlot = 0xFD65655FBAC675BEull;
constexpr uint64_t kGpsSlotHasRoute = 0xA62271C0366ECBA9ull, kGpsSlotPending = 0x985F76BAEAD4B959ull;
constexpr uint32_t kObjectiveStyle = 0x1857A152u;  // BLIP_STYLE_OBJECTIVE: a mission's pink dot
constexpr uint32_t kKeepDistance = 0x11FE3AE6u;    // blip modifier: keeps the distance (slot 1) under the mark close by
constexpr int kRouteSlots[] = {2, 1};

bool g_routeWanted = false;  // the ride has a target; the route may still have to wait for a free slot
Position g_routeAt{};
int g_routeSlot = 0;    // 0: no route of ours running
int g_routeMarker = 0;  // its marker on the map
ULONGLONG g_routeTried = 0, g_routeSeen = 0;

struct MapMarkers {  // ViceHook 0.10.0 or newer
    int (*add)(::Vector3, uint32_t) = nullptr;
    BOOL (*remove)(int) = nullptr;
};
const MapMarkers& mapMarkers() {
    static const MapMarkers found = [] {
        MapMarkers m;
        if (const HMODULE hook = GetModuleHandleW(L"ViceHook.dll")) {
            m.add = reinterpret_cast<decltype(m.add)>(GetProcAddress(hook, "mapMarkerAdd"));
            m.remove = reinterpret_cast<decltype(m.remove)>(GetProcAddress(hook, "mapMarkerRemove"));
        }
        return m;
    }();
    return found;
}

// Whether rides get a route of their own; else the map waypoint shows the way.
bool ownRoute() {
    static const bool possible = [] {
        bool ok = mapMarkers().add && mapMarkers().remove;
        for (const uint64_t id : {kInitGpsParams, kStartGpsRoute, kStopGpsSlot, kGpsSlotHasRoute, kGpsSlotPending}) ok = ok && nativeExists(id);
        if (!ok) log("gps route: this ViceHook or game build lacks something it needs; rides use the map waypoint instead");
        return ok;
    }();
    return possible;
}

bool slotBusy(int slot) { return vh::invoke<bool>(kGpsSlotHasRoute, slot) || vh::invoke<bool>(kGpsSlotPending, slot); }

// The route first, then the marker it leads to.
void stopRoute() {
    g_routeWanted = false;
    if (g_routeSlot) vh::invoke<void>(kStopGpsSlot, g_routeSlot);
    if (g_routeMarker) mapMarkers().remove(g_routeMarker);
    if (g_routeSlot || g_routeMarker) log("gps route: off");
    g_routeSlot = g_routeMarker = 0;
}

void startRouteIn(int slot) {
    struct BlipTarget {
        const uint64_t* type;
        int32_t blip;
        uint32_t flags;
    };
    static const uint64_t kBlipType[4] = {0, 0, 0x9AC0DF4C4726D556ull, 0};
    // Static: whether the game copies these is only VISE's reading.
    alignas(16) static unsigned char params[0x80];
    alignas(16) static BlipTarget target;
    alignas(16) static uint64_t cell;
    std::memset(params, 0, sizeof params);
    target = {kBlipType, g_routeMarker, 5};  // 1: the route's end follows the marker; 4: say when the marker is gone
    cell = reinterpret_cast<uint64_t>(params);
    const uint64_t ref = reinterpret_cast<uint64_t>(&cell);
    vh::invoke<void>(kInitGpsParams, ref);
    const uint32_t slotValue = static_cast<uint32_t>(slot);
    const uint64_t none = 0, targetAt = reinterpret_cast<uint64_t>(&target);
    std::memcpy(params + 0x08, &slotValue, 4);
    std::memcpy(params + 0x1C, &kRouteColour, 4);
    std::memcpy(params + 0x28, &none, 8);
    std::memcpy(params + 0x30, &targetAt, 8);
    vh::invoke<void>(kStartGpsRoute, ref);
    g_routeSlot = slot;
    g_routeSeen = GetTickCount64();
    char line[96];
    std::snprintf(line, sizeof line, "gps route: started in slot %d to (%.0f, %.0f)", slot, g_routeAt.x, g_routeAt.y);
    log(line);
}

void tryRoute() {
    g_routeTried = GetTickCount64();
    if (!g_routeMarker) {
        ::Vector3 at;
        at.x = g_routeAt.x, at.y = g_routeAt.y, at.z = g_routeAt.z;
        g_routeMarker = mapMarkers().add(at, kObjectiveStyle);
        if (!g_routeMarker) return;
        MAP::BLIP_ADD_MODIFIER(g_routeMarker, static_cast<int>(kKeepDistance));
    }
    for (const int slot : kRouteSlots)
        if (!slotBusy(slot)) return startRouteIn(slot);
}

// Each frame. Starts a route that had to wait (a slot stopped this frame can still read as busy), and starts it again
// when the game dropped it: in a car, still a way off, and the slot empty for 3 s.
void updateRoute() {
    const ULONGLONG now = GetTickCount64();
    if (!g_routeWanted || now - g_routeTried < 500) return;
    if (!g_routeSlot) return tryRoute();
    g_routeTried = now;
    ::Ped me;
    Vehicle car;
    if (!playerCar(me, car) || slotBusy(g_routeSlot)) {
        g_routeSeen = now;
        return;
    }
    const ::Vector3 at = ENTITY::GET_ENTITY_COORDS(me, FALSE);
    if (now - g_routeSeen < 3000 || std::hypot(at.x - g_routeAt.x, at.y - g_routeAt.y) < 100) return;
    log("gps route: gone from slot " + std::to_string(g_routeSlot) + ", started again");
    g_routeSlot = 0;
    tryRoute();
}

bool setWaypoint(const Position& at) {
    if (g_waypoint == WaypointState::Failed) return false;
    vh::invoke<void>(kWaypointNative, at.x, at.y, at.z, 0);
    g_waypointAt = at;
    g_waypointForRide = !ownRoute();
    if (g_waypoint == WaypointState::Untried) {
        g_waypointPending = true;
        g_waypointAsked = GetTickCount64();
    } else {
        g_waypointOurs = g_waypointForRide;
    }
    return true;
}

void clearWaypoint() {
    g_waypointPending = false;
    if (!g_waypointOurs) return;
    HUD::SET_WAYPOINT_OFF();
    g_waypointOurs = false;
}

void setRoute(const Position& at) {
    if (!ownRoute()) {
        setWaypoint(at);
        return;
    }
    stopRoute();
    g_routeAt = at;
    g_routeWanted = true;
    tryRoute();
}

void clearRoute() {
    stopRoute();
    if (!ownRoute()) clearWaypoint();
}

void setImmunity(bool on) {
    ::Ped me;
    if (!player(me)) return;
    if (on != g_immune) log(std::string("stop immunity ") + (on ? "on" : "off"));
    g_immune = on;
    PLAYER::SET_EVERYONE_IGNORE_PLAYER(me, on ? TRUE : FALSE);
    PLAYER::SET_POLICE_IGNORE_PLAYER(me, on ? TRUE : FALSE);
}

// ---- Hazard lights ----------------------------------------------------------------------
// Left, right and hazards are three lights of their own to the game (switching one on puts the others out), so left plus
// right never makes hazards. Checked in game (ViceHook 0.29.2). The natives have no names yet:
//   0x322DBCF7D628E999 (vehicle, light, on, 0, 0)  sets a light and holds it, as the game's vehicle menu does
//   0xE4DD7ADCA161102B (vehicle, light, on, 0, 0)  lets go of it; the light stays as it was, whatever ON says
//   0x67AB7A0838693A63 (vehicle, light)            is it on (with the hazards on, both indicators say yes too)
//   0x4D649D5A69C1BD17 (vehicle, light)            is it held
namespace {
constexpr uint64_t kSetLight = 0x322DBCF7D628E999ull, kLetGoOfLight = 0xE4DD7ADCA161102Bull,
                   kLightOn = 0x67AB7A0838693A63ull, kLightHeld = 0x4D649D5A69C1BD17ull;
constexpr uint32_t kHazardLight = 0x45497C0D, kLeftLight = 0xE91D4563, kRightLight = 0xF9C8D7FC;
::Vehicle g_hazardCar;

bool hazardCar(::Vehicle& car) {
    static const bool known =
        nativeExists(kSetLight) && nativeExists(kLetGoOfLight) && nativeExists(kLightOn) && nativeExists(kLightHeld);
    if (!known) return false;
    if (g_hazardCar.valid()) {
        car = g_hazardCar;
        return ENTITY::DOES_ENTITY_EXIST(car) != FALSE;
    }
    ::Ped me;
    return playerCar(me, car);
}
}  // namespace

bool hazardState(HazardState& out) {
    ::Vehicle car;
    if (!hazardCar(car)) return false;
    out.on = vh::invoke<bool>(kLightOn, car, kHazardLight);
    out.held = vh::invoke<bool>(kLightHeld, car, kHazardLight);
    out.indicator = !out.on && (vh::invoke<bool>(kLightOn, car, kLeftLight) || vh::invoke<bool>(kLightOn, car, kRightLight));
    return true;
}

bool switchHazards(bool on) {
    ::Vehicle car;
    if (!hazardCar(car)) return false;
    vh::invoke<void>(kSetLight, car, kHazardLight, static_cast<BOOL>(on), 0, 0);
    if (!on) vh::invoke<void>(kLetGoOfLight, car, kHazardLight, FALSE, 0, 0);
    g_hazardCar = on ? car : ::Vehicle{};
    log(std::string("hazards ") + (on ? "on" : "off"));
    return true;
}

void forgetHazards() { g_hazardCar = ::Vehicle{}; }

// ---- The phone app ----------------------------------------------------------------------
// A tile on the phone's home screen (ViceHook 0.10.0). The game reports focus and selection of its items on the
// CELLPHONE script event channel; ViceHook lets us read the phone script's own peeks with nativeWatch. Selecting
// the tile asks the mod to log on or off. A UI mod can show a screen for the app; the values it would show are
// published under ScriptDatastoreRoot.rydemeescort.* (online, buckme, cash, trips, ratingtenths).
constexpr uint32_t joaat(const char* t) {
    uint32_t h = 0;
    for (; *t; t++) h += static_cast<unsigned char>(*t), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
constexpr uint32_t kPhoneApp = joaat("rydemeescort");
constexpr uint64_t kDefaultIcon = 0x7F76BAFA77B67264ull;  // APP_ICON_DEFAULT, the game's grey placeholder
constexpr uint64_t kPeekNative = 0x0D8086C86FDC8EFCull;  // EVENTS_UI_PEEK_MESSAGE(channel, out)
constexpr uint32_t kItemChosen = 0xB841988C;  // ITEM_SELECTED as ViceHook's own phone_select event knows it
constexpr uint32_t kItemFocused = 0x984750E7, kItemSelected = 0xE15DE0A1, kTempExitScreen = joaat("temp_exit_screen");
std::atomic<uint32_t> g_phoneFocus{0};
std::atomic<int> g_phoneSelects{0};
std::atomic<ULONGLONG> g_phoneSeen{0};  // the phone script's last peek: the phone is up
std::atomic<ULONGLONG> g_phoneFocusAt{0};

// Game thread, inside the phone script's peek: copy what is needed and return.
void onPhonePeek(uint64_t, const uint64_t* args, int argc, const uint64_t* ret) {
    if (argc < 2 || static_cast<uint32_t>(args[0]) != joaat("cellphone")) return;
    g_phoneSeen = GetTickCount64();
    if (!ret || !(ret[0] & 0xFF)) return;
    uint64_t cell[2] = {0, 0};
    SIZE_T got = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(args[1]), cell, sizeof cell, &got) || got != sizeof cell) return;
    const uint32_t event = static_cast<uint32_t>(cell[0]), parameter = static_cast<uint32_t>(cell[1]);
    if (event == kItemFocused) {
        g_phoneFocus = parameter;
        g_phoneFocusAt = GetTickCount64();
    }
    // Closing the phone (and going back from an app) is ITEM_SELECTED with TEMP_EXIT_SCREEN: not a select of ours.
    else if (event == kItemSelected && parameter == kTempExitScreen) g_phoneFocus = 0;
    // Chosen while the game's focus is off our tile (it took the app's presses too): one of its own apps opens, so ours
    // must not stay in front of it, hiding what the next presses do.
    else if ((event == kItemSelected || event == kItemChosen) && parameter != kPhoneApp && g_phoneFocus != kPhoneApp) g_phoneFocus = 0;
    else if (event == kItemSelected && (parameter == kPhoneApp || g_phoneFocus == kPhoneApp)) g_phoneSelects++;
}

// ---- The game's own tiles, to borrow RydeMe's icon ----
// The cellphone script builds the home screen's tiles each time the phone opens and announces each field it sets
// with 0x635B9DBEC306DF1D(address). ViceHook documents the list (src/flow.cpp, measured on Xbox Series 1.0.2.1):
//   list {type, data, u32 count}   data {.., u32 capacity at +8, .., elements from +0x28}
//   box  {type, tile}              tile {type, u32 app id, u32 label, u64 icon (name64 of a texture's name)}
// While the phone is up, the cells near an announced field are read until a list holding the Settings app turns up;
// its tiles are copied once. Reads go through ReadProcessMemory, so a wrong guess can't fault.
constexpr uint64_t kFieldChanged = 0x635B9DBEC306DF1Dull;
constexpr uint32_t kSettingsApp = 0xA4FEB6F7;  // joaat("settings")
struct Tile { uint32_t id, label; uint64_t icon; };
constexpr int kMaxTiles = 32;
Tile g_tiles[kMaxTiles];
std::atomic<int> g_tileCount{0};          // > 0 once copied
std::atomic<bool> g_tilesWanted{true};
std::atomic<int> g_tileScans{0};

bool readMem(uint64_t at, void* out, std::size_t n) {
    SIZE_T got = 0;
    return at > 0x10000 && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), out, n, &got) && got == n;
}
bool heapPointer(uint64_t v) { return v > 0x10000 && !(v & 7) && !(v >> 47); }

// The tiles of the list at LIST, or 0 when it isn't the app list.
int readTiles(uint64_t list, Tile* out) {
    uint64_t l[3], d[2];
    if (!readMem(list, l, sizeof l) || !heapPointer(l[1])) return 0;
    const uint32_t count = static_cast<uint32_t>(l[2]);
    if (count < 4 || count > kMaxTiles || !readMem(l[1], d, sizeof d)) return 0;
    const uint32_t cap = static_cast<uint32_t>(d[1]);
    if (cap < count || cap > 64) return 0;
    bool settings = false;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t box = 0, b[2], t[3];
        if (!readMem(l[1] + 0x28 + 8ull * i, &box, 8) || !heapPointer(box) || !readMem(box, b, sizeof b) ||
            !heapPointer(b[1]) || !readMem(b[1], t, sizeof t))
            return 0;
        out[i] = {static_cast<uint32_t>(t[1]), static_cast<uint32_t>(t[1] >> 32), t[2]};
        if (!out[i].id || !out[i].icon) return 0;
        settings = settings || out[i].id == kSettingsApp;
    }
    return settings ? static_cast<int>(count) : 0;
}

// ---- Keeping our tile off a phone without RydeMe ----
// ViceHook puts our tile in the list on the notice that shows the list whole (Settings last), so a phone without the
// game's RydeMe can only be told apart at that very notice: asking phoneHomeApps afterwards is one phone open too late,
// and what an earlier session or another save had doesn't count. While our tile is registered, each notice is looked at
// before ViceHook's own watcher sees it (watchHomeList registers ours first; watchers run in that order), and a whole
// list without RydeMe takes our tile off there and then. showPhoneTile puts it back once that phone is away.
constexpr uint32_t kGameRydeMeApp = 0xC703DB5F;  // the game's RydeMe app id on build 1.0.2.1
std::atomic<bool> g_tileUp{false};         // our tile is registered with ViceHook
int g_tileDot = -1;                        // the red dot ViceHook was last given for it; -1: none since it was added
std::atomic<ULONGLONG> g_tileVetoAt{0};    // when a phone without RydeMe last had it taken off; 0: put back since
std::atomic<bool> g_watchLate{false};      // ViceHook's watcher runs before ours (another plugin started it): no veto
std::atomic<BOOL (*)(uint32_t)> g_removeTile{nullptr};

// The app ids of the home screen's list at LIST, read as ViceHook reads it; 0 when it isn't one.
int readHomeIds(uint64_t list, uint32_t* ids, int cap) {
    uint64_t l[3], d[2];
    if (!readMem(list, l, sizeof l) || !heapPointer(l[1])) return 0;
    const uint32_t count = static_cast<uint32_t>(l[2]);
    if (count < 4 || count > static_cast<uint32_t>(cap) || !readMem(l[1], d, sizeof d)) return 0;
    const uint32_t room = static_cast<uint32_t>(d[1]);
    if (room < count || room > 64) return 0;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t box = 0, b[2], t[2];
        if (!readMem(l[1] + 0x28 + 8ull * i, &box, 8) || !heapPointer(box) || !readMem(box, b, sizeof b) ||
            !heapPointer(b[1]) || !readMem(b[1], t, sizeof t))
            return 0;
        ids[i] = static_cast<uint32_t>(t[1]);
    }
    return static_cast<int>(count);
}

// Game thread, in the phone script's notice.
void vetoTile(uint64_t field) {
    uint64_t around[65];
    if (!readMem(field - 0x100, around, sizeof around)) return;
    uint32_t ids[64];
    for (const uint64_t cell : around) {
        if (!heapPointer(cell)) continue;
        const int n = readHomeIds(cell, ids, 64);
        bool rydeMe = false, ours = false, settings = false;
        for (int i = 0; i < n; i++) {
            rydeMe = rydeMe || ids[i] == kGameRydeMeApp;
            ours = ours || ids[i] == kPhoneApp;
            settings = settings || ids[i] == kSettingsApp;
        }
        if (!settings || rydeMe) continue;
        if (ours) {  // already in: ViceHook's watcher came first
            g_watchLate = true;
        } else if (ids[n - 1] != kSettingsApp) {
            continue;
        }
        const auto remove = g_removeTile.load();
        if (remove && g_tileUp.exchange(false)) {
            g_tileVetoAt = GetTickCount64();
            remove(kPhoneApp);
        }
        return;
    }
}

void onFieldChanged(uint64_t, const uint64_t* args, int argc, const uint64_t*) {
    if (argc >= 1 && g_tileUp.load(std::memory_order_relaxed)) vetoTile(args[0]);
    if (argc < 1 || !g_tilesWanted.load(std::memory_order_relaxed) || GetTickCount64() - g_phoneSeen.load() > 3000) return;
    if (g_tileScans.fetch_add(1) > 200000) {  // never found: stop looking
        g_tilesWanted = false;
        return;
    }
    uint64_t around[65];
    if (!readMem(args[0] - 0x100, around, sizeof around)) return;
    Tile found[kMaxTiles];
    for (const uint64_t cell : around) {
        if (!heapPointer(cell)) continue;
        const int n = readTiles(cell, found);
        if (!n || !g_tilesWanted.exchange(false)) continue;
        std::memcpy(g_tiles, found, sizeof(Tile) * static_cast<std::size_t>(n));
        g_tileCount = n;
        return;
    }
}

// Our look at the list as the phone builds it. Before anything of ours starts ViceHook's (phoneHomeApps, phoneAppAdd).
// FALSE when it can't be watched.
bool watchHomeList() {
    static const bool watching = [] {
        using Watch = BOOL (*)(uint64_t, void (*)(uint64_t, const uint64_t*, int, const uint64_t*));
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        const auto watch = hook ? reinterpret_cast<Watch>(GetProcAddress(hook, "nativeWatch")) : nullptr;
        g_removeTile = hook ? reinterpret_cast<BOOL (*)(uint32_t)>(GetProcAddress(hook, "phoneAppRemove")) : nullptr;
        const bool ok = watch && watch(kFieldChanged, onFieldChanged);
        if (!ok) g_tilesWanted = false;
        return ok;
    }();
    return watching;
}

// name64: the low 64 bits of MurmurHash3 x64_128 (seed 0) of the lower-case name, as ViceHook and vicerpf.
uint64_t rotl(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }
uint64_t fmix(uint64_t k) {
    k ^= k >> 33, k *= 0xFF51AFD7ED558CCDull, k ^= k >> 33, k *= 0xC4CEB9FE1A85EC53ull;
    return k ^ (k >> 33);
}
uint64_t name64(const std::string& name) {
    std::string d;
    for (char c : name) d += static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    const uint64_t c1 = 0x87C37B91114253D5ull, c2 = 0x4CF5AD432745937Full;
    uint64_t h1 = 0, h2 = 0;
    const std::size_t n = d.size() / 16;
    auto word = [&](std::size_t at, std::size_t len) {
        uint64_t k = 0;
        for (std::size_t i = 0; i < len; i++) k |= static_cast<uint64_t>(static_cast<unsigned char>(d[at + i])) << (8 * i);
        return k;
    };
    for (std::size_t i = 0; i < n; i++) {
        uint64_t k1 = word(i * 16, 8), k2 = word(i * 16 + 8, 8);
        h1 ^= rotl(k1 * c1, 31) * c2;
        h1 = (rotl(h1, 27) + h2) * 5 + 0x52DCE729;
        h2 ^= rotl(k2 * c2, 33) * c1;
        h2 = (rotl(h2, 31) + h1) * 5 + 0x38495AB5;
    }
    const std::size_t tail = d.size() - n * 16;
    if (tail > 8) h2 ^= rotl(word(n * 16 + 8, tail - 8) * c2, 33) * c1;
    if (tail > 0) h1 ^= rotl(word(n * 16, tail > 8 ? 8 : tail) * c1, 31) * c2;
    h1 ^= d.size(), h2 ^= d.size();
    h1 += h2, h2 += h1;
    h1 = fmix(h1), h2 = fmix(h2);
    h1 += h2;
    return h1;
}

// The game's RydeMe tile icon on build 1.0.2.1: the tile wears it from the first phone open.
constexpr uint64_t kRydeMeIcon = 0xDA894B11C537CEA3ull;

// Which of the game's tiles is RydeMe: its app id or its icon by the names it most likely has.
bool isRydeMe(const Tile& t) {
    for (const char* n : {"rydeme", "ryde_me", "app_rydeme", "rydemeapp", "rideshare", "ride_share", "taxi"})
        if (t.id == joaat(n)) return true;
    for (const char* n : {"APP_ICON_RYDEME", "APP_ICON_RYDE_ME", "APP_ICON_RIDESHARE", "APP_ICON_TAXI"})
        if (t.icon == name64(n)) return true;
    return false;
}

std::string hex64(uint64_t v) {
    char t[24];
    std::snprintf(t, sizeof t, "0x%016llX", static_cast<unsigned long long>(v));
    return t;
}

// Our tile's icon (publishDriverApp).
uint64_t g_tileIcon = kRydeMeIcon;

void publishDriverApp(const DriverApp& app) {
    using AddApp = BOOL (*)(uint32_t, uint64_t);
    using Watch = BOOL (*)(uint64_t, void (*)(uint64_t, const uint64_t*, int, const uint64_t*));
    static bool tried, ready;
    static int hOnline, hBuck, hCash, hTrips, hRating;
    static DriverApp last;
    static bool wrote;
    if (!tried) {
        tried = true;
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        const auto add = hook ? reinterpret_cast<AddApp>(GetProcAddress(hook, "phoneAppAdd")) : nullptr;
        const auto watch = hook ? reinterpret_cast<Watch>(GetProcAddress(hook, "nativeWatch")) : nullptr;
        if (!add || !watch) {
            log("phone app: this ViceHook is older than 0.10.0, no tile added");
        } else if (!watch(kPeekNative, onPhonePeek)) {  // (the tile itself is added by showPhoneTile)
            log("phone app: this game build can't take a phone tile");
        } else {
            const int box = static_cast<int>(DATABINDING::_DATABINDING_ADD_DATA_CONTAINER_FROM_PATH_BY_HASH(0, joaat("rydemeescort")));
            hOnline = static_cast<int>(DATABINDING::_DATABINDING_ADD_DATA_BOOL_BY_HASH(box, joaat("online"), FALSE));
            hBuck = static_cast<int>(DATABINDING::_DATABINDING_ADD_DATA_INT_BY_HASH(box, joaat("buckme"), 0));
            hCash = static_cast<int>(DATABINDING::_DATABINDING_ADD_DATA_INT_BY_HASH(box, joaat("cash"), 0));
            hTrips = static_cast<int>(DATABINDING::_DATABINDING_ADD_DATA_INT_BY_HASH(box, joaat("trips"), 0));
            hRating = static_cast<int>(DATABINDING::_DATABINDING_ADD_DATA_INT_BY_HASH(box, joaat("ratingtenths"), 50));
            ready = true;
            watchHomeList();
        }
    }
    if (!ready) return;
    // The tile's icon: the game's RydeMe icon: the one known for build 1.0.2.1, or the one
    // seen in the game's own tile list when the phone opens, if a game update changed it (from the next phone open).
    static uint64_t icon = kDefaultIcon, learned = kRydeMeIcon;
    static bool listed;
    if (!listed && g_tileCount.load() > 0) {
        listed = true;
        const int n = g_tileCount.load();
        log("phone app: the game's tiles (" + std::to_string(n) + "): app id, label, icon");
        for (int i = 0; i < n; i++) {
            const Tile& t = g_tiles[i];
            char line[96];
            std::snprintf(line, sizeof line, "  0x%08X 0x%08X %s%s", t.id, t.label, hex64(t.icon).c_str(), isRydeMe(t) ? "  RydeMe" : "");
            log(line);
            if (isRydeMe(t) && t.icon != learned) {  // not the icon we know: this game build has another
                learned = t.icon;
                log("phone app: the game's RydeMe icon is " + hex64(t.icon) + " here (not the known " + hex64(kRydeMeIcon) +
                    "): used from the next time the phone opens");
            }
        }
        bool seen = false;
        for (int i = 0; i < n; i++) seen = seen || isRydeMe(g_tiles[i]);
        if (!seen) log("phone app: no tile looked like RydeMe's. Focus the game's RydeMe tile: its app id is logged");
    }
    const uint64_t want = learned;
    g_tileIcon = want;
    if (want && want != icon && g_tileUp) {
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        const auto add = hook ? reinterpret_cast<AddApp>(GetProcAddress(hook, "phoneAppAdd")) : nullptr;
        if (add && add(kPhoneApp, want)) {  // adding again changes the icon, from the next time the phone opens
            icon = want;
            log("phone app: icon " + hex64(want) + " (shown from the next time the phone opens)");
        }
    }
    static uint32_t lastFocus;
    if (const uint32_t f = g_phoneFocus.load(); f != lastFocus) {
        lastFocus = f;
        for (int i = 0; i < g_tileCount.load(); i++)
            if (g_tiles[i].id == f) {
                char line[96];
                std::snprintf(line, sizeof line, "phone app: focus on app 0x%08X, icon %s", f, hex64(g_tiles[i].icon).c_str());
                log(line);
            }
    }
    static ULONGLONG lastSelect;
    // A select event (if the game sends one) right after the press read in onKey is the same press.
    if (g_phoneSelects.exchange(0) > 0 && GetTickCount64() - lastSelect > 500 && GetTickCount64() - g_tilePressedAt > 1000) {
        lastSelect = GetTickCount64();
        log("phone app: tile selected");
        g_inputs.push_back({Input::PhoneToggle, ""});
    }
    if (wrote && last.online == app.online && last.buckMe == app.buckMe && last.cash == app.cash &&
        last.trips == app.trips && last.ratingTenths == app.ratingTenths)
        return;
    wrote = true;
    last = app;
    DATABINDING::_DATABINDING_WRITE_DATA_BOOL(hOnline, app.online ? TRUE : FALSE);
    DATABINDING::_DATABINDING_WRITE_DATA_INT(hBuck, static_cast<int>(app.buckMe));
    DATABINDING::_DATABINDING_WRITE_DATA_INT(hCash, static_cast<int>(app.cash));
    DATABINDING::_DATABINDING_WRITE_DATA_INT(hTrips, app.trips);
    DATABINDING::_DATABINDING_WRITE_DATA_INT(hRating, app.ratingTenths);
}

// PLAYER::VI_GET_PLAYER_CHARACTER_HASH(player index): joaat("player_jason") or joaat("player_lucia"), confirmed in
// game. The debug window shows it; a change is logged.
std::string playerCharacter() {
    const uint32_t h = static_cast<uint32_t>(PLAYER::VI_GET_PLAYER_CHARACTER_HASH(PLAYER::GET_PLAYER_INDEX()));
    static uint32_t logged;
    char text[48];
    std::snprintf(text, sizeof text, "0x%08X", h);
    if (h != logged) {
        logged = h;
        log(std::string("player character hash ") + text);
    }
    if (h == joaat("player_jason")) return "Jason";  // 0x072B3FF4
    if (h == joaat("player_lucia")) return "Lucia";  // 0xD058819F
    return text;
}

// Weather: GET_PREV/NEXT_WEATHER_TYPE_HASH_NAME give the two types being blended, GET_CURR_WEATHER_STATE (prev*, next*,
// fraction*) how far the change has got. Names: GTA V's weather types plus the ones the GTA VI weather app has labels
// for (WEATHER_APP_*); a hash that is none of them shows in hex and is logged once.
std::string weatherName(uint32_t h) {
    static const char* const kNames[] = {
        "CLEAR", "EXTRASUNNY", "CLOUDS", "OVERCAST", "RAIN", "CLEARING", "THUNDER", "SMOG", "FOGGY", "XMAS", "SNOW",
        "SNOWLIGHT", "BLIZZARD", "HALLOWEEN", "NEUTRAL", "SUNNY", "DRIZZLE", "FOG", "HAZE", "MIST", "MISTY", "MIXED",
        "HEAVYRAIN", "LIGHTRAIN", "SHOWER", "SHOWERS", "STORM", "THUNDERSTORM", "THUNDERLIGHTNING", "TROPICALSTORM",
        "HURRICANE", "HIGHPRESSURE", "SCATTEREDCLOUDS", "WINDY", "HOT", "HUMID"};
    for (const char* n : kNames)
        if (h == joaat(n)) {
            std::string pretty(n);  // "CLOUDS" -> "Clouds"
            for (size_t i = 1; i < pretty.size(); ++i) pretty[i] = static_cast<char>(std::tolower(pretty[i]));
            return pretty;
        }
    char text[16];
    std::snprintf(text, sizeof text, "0x%08X", h);
    static std::set<uint32_t> logged;
    if (logged.insert(h).second) log(std::string("unknown weather type ") + text);
    return text;
}

bool streetAt(const Position& at, std::uint32_t& street, std::uint32_t& crossing) {
    uint64_t s = 0, c = 0;  // 8-byte slots: the native writes a 4-byte hash into each
    PATHFIND::GET_STREET_NAME_AT_COORD(vec(at), reinterpret_cast<Any>(&s), reinterpret_cast<Any>(&c));
    street = static_cast<std::uint32_t>(s);
    crossing = static_cast<std::uint32_t>(c);
    return true;
}

// GET_ENTITY_SPEED_VECTOR (relative = false): the world velocity. ViceHook's wrapper types the entity as a Vector3,
// so the raw call is used.
bool vehicleMotion(Motion& out) {
    ::Ped me;
    ::Vehicle car;
    if (!playerCar(me, car)) return false;
    const Vector3 v = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, car, FALSE);
    const Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(car);
    out.velocity = {v.x, v.y, v.z};
    out.forward = {f.x, f.y, f.z};
    return true;
}

float rainLevel() { return MISC::GET_RAIN_LEVEL(); }

WeatherText weather() {
    const uint32_t from = static_cast<uint32_t>(MISC::GET_PREV_WEATHER_TYPE_HASH_NAME());
    const uint32_t to = static_cast<uint32_t>(MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME());
    uint64_t a = 0, b = 0;  // 8-byte slots: the native writes a 4-byte hash into each
    union { float f; uint64_t pad; } blend{};
    vh::invoke<void>(0xCBD0EB0DF539864Dull, reinterpret_cast<Any>(&a), reinterpret_cast<Any>(&b), reinterpret_cast<Any>(&blend));
    WeatherText w;
    w.state = weatherName(from);
    const float t = blend.f;
    if (to != from && t > 0.005f && t < 0.995f) {
        char pct[16];
        std::snprintf(pct, sizeof pct, " %d%%", static_cast<int>(t * 100.0f + 0.5f));
        w.state += " > " + weatherName(to) + pct;
    } else if (to != from && t >= 0.995f) {
        w.state = weatherName(to);
    }
    char text[32];
    std::snprintf(text, sizeof text, "%.2f", MISC::GET_RAIN_LEVEL());
    w.rain = text;
    std::snprintf(text, sizeof text, "%.1f m/s", MISC::GET_WIND_SPEED());
    w.wind = text;
    return w;
}

// Our tile has focus on an open phone: the latest focus event named it, no navigation or close press came after it,
// and the player still holds the phone (IS_PED_RUNNING_MOBILE_PHONE_TASK, used once it has been seen to work).
bool tileFocused() {
    const uint32_t focus = g_phoneFocus.load();
    const ULONGLONG focusAt = g_phoneFocusAt.load();
    if (focus != kPhoneApp) {  // the open app stays when it was our own press that moved the game's focus (phone_focus.h)
        if (!g_appOpen || !focus || !g_focusHold.holds(focusAt, GetTickCount64())) return false;
        static ULONGLONG saidAt;
        if (focusAt != saidAt) {
            saidAt = focusAt;
            char line[128];
            std::snprintf(line, sizeof line, "phone app: the game's phone moved too, to 0x%08X: that press was not kept from it (app stays open)", focus);
            log(line);
        }
    } else if (const ULONGLONG navAt = g_phoneNavAt.load(); focusAt < navAt && GetTickCount64() - navAt < 400) {
        return false;  // later than that with no focus event: the press moved nothing (our tile is the last one)
    }
    static bool taskWorks;
    const bool holding = PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(PLAYER::PLAYER_PED_ID(), FALSE) != FALSE;
    if (holding && !taskWorks) {
        taskWorks = true;
        log("phone app: the phone-in-hand check works");
    }
    if (taskWorks && !holding) {
        g_phoneFocus = 0;  // the phone was put away
        return false;
    }
    return GetTickCount64() - g_phoneSeen.load() < 5000;
}

int gameRydeMeOnPhone() {
    watchHomeList();  // before phoneHomeApps below starts ViceHook's own watcher
    // ViceHook 0.26+: phoneHomeApps lists the game's own tiles (not ones plugins added), afresh each time the phone
    // opens; 0 until it has been opened, -1 when this build's phone isn't known. Looked at once a second.
    using HomeApps = int (*)(uint32_t*, int);
    static const HomeApps homeApps = [] {
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        return hook ? reinterpret_cast<HomeApps>(GetProcAddress(hook, "phoneHomeApps")) : nullptr;
    }();
    static int state = -1;
    static ULONGLONG at = 0;
    if (at && GetTickCount64() - at < 1000) return state;
    at = GetTickCount64();
    int was = state;
    if (homeApps) {
        // Only a whole list counts: ViceHook reads it while the game builds it, and a list caught halfway could be
        // missing RydeMe. The game puts Settings (0xA4FEB6F7) last, so a list ending in it is whole; and "not there" is
        // believed only when two whole lists a second apart say so.
        static int absentSeen = 0;
        uint32_t ids[64];
        const int n = homeApps(ids, 64);
        if (n > 0 && n <= 64 && ids[n - 1] == 0xA4FEB6F7) {
            bool there = false;
            for (int i = 0; i < n; i++) there = there || ids[i] == kGameRydeMeApp;
            if (there) state = 1, absentSeen = 0;
            else if (++absentSeen >= 2) state = 0;
        }
    } else if (const int n = g_tileCount.load(); n > 0) {  // an older ViceHook: our own reading of the list (once)
        state = 0;
        for (int i = 0; i < n; i++)
            if (g_tiles[i].id != kPhoneApp && (g_tiles[i].id == kGameRydeMeApp || isRydeMe(g_tiles[i]))) state = 1;
    }
    if (state != was) log(state == 1 ? "phone app: the game's RydeMe app is on the phone" : "phone app: the game's RydeMe app isn't on the phone yet");
    return state;
}

void showPhoneTile(bool shown) {
    static bool vetoSaid, readySaid;  // each logged once: the tile goes off and back at every open until the story's RydeMe
    const ULONGLONG vetoAt = g_tileVetoAt.load(), t = GetTickCount64();
    if (vetoAt && !vetoSaid) {
        vetoSaid = true;
        log(g_watchLate ? "phone app: no RydeMe on this phone; the RydeMe Escort tile was already in (another plugin reads the phone first)"
                        : "phone app: no RydeMe on this phone: RydeMe Escort tile kept off");
    }
    // With our watcher ahead of ViceHook's, the tile stays registered whatever the record says: the phone's own list
    // decides each time it opens (vetoTile). Otherwise SHOWN, the last known answer, decides.
    if (watchHomeList() && !g_watchLate && g_removeTile.load()) {
        // Taken off this phone: back once it is away, or when the game's RydeMe has turned up.
        shown = !vetoAt || (t - vetoAt > 1500 && (shown || t - g_phoneSeen.load() > 1500));
    }
    if (shown == g_tileUp) return;
    const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    if (!hook) return;
    if (shown) {
        const auto add = reinterpret_cast<BOOL (*)(uint32_t, uint64_t)>(GetProcAddress(hook, "phoneAppAdd"));
        g_tileVetoAt = 0;
        g_tileUp = true;  // before it is added: from then on our watcher must look
        if (!add || !add(kPhoneApp, g_tileIcon ? g_tileIcon : kDefaultIcon)) {
            g_tileUp = false;
            return;
        }
        g_tileDot = -1;  // a tile added anew starts without its dot
        if (!readySaid) log("phone app: RydeMe Escort tile ready (it joins the phone's list when the phone opens with RydeMe on it)");
        readySaid = true;
    } else {
        const auto remove = g_removeTile.load();
        if (!remove) return;
        g_tileUp = false;
        remove(kPhoneApp);
        log("phone app: RydeMe Escort tile taken off (the game's RydeMe app isn't on the phone)");
    }
}

void phoneTileDot(bool on) {
    using Badge = BOOL (*)(uint32_t, BOOL);
    static const Badge badge = [] {
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        const auto f = hook ? reinterpret_cast<Badge>(GetProcAddress(hook, "phoneAppBadge")) : nullptr;
        if (!f) log("phone app: this ViceHook is older than 0.33.0, no red dot for unread emails");
        return f;
    }();
    if (!badge || !g_tileUp || g_tileDot == static_cast<int>(on)) return;
    if (!badge(kPhoneApp, on ? TRUE : FALSE)) return;  // the tile was just taken off (vetoTile): again once it is back
    if (on || g_tileDot == 1) log(on ? "phone app: red dot on (unread email)" : "phone app: red dot off");
    g_tileDot = on;
}

bool phoneAppFocused() {
    const bool shown = tileFocused();
    g_cardShown = shown;
    return shown;
}

// ---- The app's screen on the phone (ViceHook 0.24.0) ----------------------------------------------------------
namespace phone_screen {
using Begin = int (*)(int);
using End = void (*)();
using Free = void (*)(int);
using Show = BOOL (*)(int);
template <typename F>
F hookExport(const char* name) {
    const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    return hook ? reinterpret_cast<F>(GetProcAddress(hook, name)) : nullptr;
}
const Begin begin = hookExport<Begin>("layerBegin");
const End end = hookExport<End>("layerEnd");
const Free release = hookExport<Free>("layerFree");
const Show show = hookExport<Show>("phoneScreenShow");
int layer = 0;          // ours, made once
bool recording = false;
bool showing = false;   // ours is on the phone's screen
bool refused = false;   // phoneScreenShow said no (ViceHook.log says why): stop asking
}  // namespace phone_screen

bool phoneScreenBegin() {
    namespace ps = phone_screen;
    if (!ps::begin || !ps::end || !ps::show || ps::refused || ps::recording) return false;
    const int got = ps::begin(ps::layer);  // 0 the first time: makes the layer
    if (got <= 0) return false;
    ps::layer = got;
    ps::recording = true;
    return true;
}

void phoneScreenEnd() {
    namespace ps = phone_screen;
    if (!ps::recording) return;
    ps::end();
    ps::recording = false;
    if (ps::showing) return;  // already on: the new recording shows a few ms later
    if (ps::show(ps::layer)) {
        ps::showing = true;
        static bool said;  // once: this comes each time the tile gets focus
        if (!said) log("phone screen: drawing on the phone works");
        said = true;
    } else {
        ps::refused = true;
        log("phone screen: ViceHook can't draw on the phone here (see its lines above): the app isn't shown");
    }
}

void phoneScreenHide() {
    namespace ps = phone_screen;
    if (!ps::showing) return;
    ps::show(0);
    ps::showing = false;
}

void phoneScreenRelease() {
    namespace ps = phone_screen;
    phoneScreenHide();
    if (ps::layer > 0 && ps::release) ps::release(ps::layer);
    ps::layer = 0;
}

// ---- Road distance: the game's simulated routes ------------------------------------------
// As OberDriver (github.com/armaku-mods/OberDriver, MIT, scripts/lib/ober_pick.luau) found on build 1.0.2.1:
// _SIMULATED_ROUTE_CREATE(from, to) plans a route without showing it; SIMULATED_ROUTE_IS_LOADED says when it is ready;
// SIMULATED_ROUTE_GET_ETA gives its LENGTH IN METRES (not a time); _SIMULATED_ROUTE_DELETE frees it. A route must start
// on the road: from the road node closest to the stop, then from nodes on rings 40 and 120 m around it, because a node
// on a car park or private lane plans only empty routes. A loaded route can read 0 for a moment: 1.5 s more. Then the
// goal moves to its own closest road node and the starts are tried again. Untested by us in game.
constexpr uint64_t kRoutePoint = 0xC192853F65E4A3DCull;  // (route, fraction 0..1, Vector3* point, Vector3* direction)
constexpr ULONGLONG kRouteTimeout = 4000, kRouteEmptyWait = 1500, kRouteGiveUp = 15000;
constexpr int kRouteStarts = 8;
struct RoadJob {
    Position from, to, goal;
    std::vector<Position> starts;
    size_t next = 0;
    int id = -1;
    ULONGLONG began = 0, createdAt = 0, loadedAt = 0;
    bool goalOnNode = false;
    int empties = 0, timeouts = 0;
};
std::map<int, RoadJob> g_roads;
int g_roadTicket = 0;
int g_routesLoaded = 0, g_routesMissed = 0;  // this session: the planner counts as off after 6 misses and no load

bool closestRoadNode(const Position& at, Position& out) {
    alignas(16) float node[4] = {};
    alignas(16) float heading[4] = {};
    if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(vec(at), reinterpret_cast<Any>(node), reinterpret_cast<Any>(heading), 1, 0.0f, FALSE))
        return false;
    if (node[0] == 0 && node[1] == 0) return false;
    out = {node[0], node[1], node[2]};
    return true;
}

std::vector<Position> routeStarts(const Position& from) {
    std::vector<Position> out;
    auto add = [&](const Position& q) {
        for (const auto& o : out)
            if (geometry::distance(o, q) < 10) return;
        out.push_back(q);
    };
    Position q;
    if (closestRoadNode(from, q)) add(q);
    for (const float radius : {40.0f, 120.0f}) {
        std::vector<Position> ring;
        for (int i = 0; i < 8; i++) {
            const float a = static_cast<float>(i) / 8 * 6.2831853f;
            if (closestRoadNode({from.x + radius * std::cos(a), from.y + radius * std::sin(a), from.z}, q)) ring.push_back(q);
        }
        std::sort(ring.begin(), ring.end(),
                  [&](const Position& a, const Position& b) { return geometry::distance(a, from) < geometry::distance(b, from); });
        for (const auto& r : ring) add(r);
    }
    if (out.size() > static_cast<size_t>(kRouteStarts)) out.resize(kRouteStarts);
    return out;
}

void deleteRoute(RoadJob& j) {
    if (j.id >= 0) PATHFIND::_SIMULATED_ROUTE_DELETE(j.id);
    j.id = -1;
}

int roadDistanceStart(const Position& from, const Position& to) {
    RoadJob j;
    j.from = from;
    j.to = j.goal = to;
    j.began = GetTickCount64();
    j.starts = routeStarts(from);
    const int ticket = ++g_roadTicket;
    g_roads[ticket] = j;
    return ticket;
}

void roadDistanceCancel(int ticket) {
    const auto it = g_roads.find(ticket);
    if (it == g_roads.end()) return;
    deleteRoute(it->second);
    g_roads.erase(it);
}

RouteState roadDistance(int ticket, float& metres, std::string& why) {
    const auto it = g_roads.find(ticket);
    if (it == g_roads.end()) {
        why = "unknown ticket";
        return RouteState::Failed;
    }
    RoadJob& j = it->second;
    const ULONGLONG t = GetTickCount64();
    const auto fail = [&](const std::string& reason) {
        deleteRoute(j);
        why = reason;
        g_roads.erase(it);
        return RouteState::Failed;
    };
    if (g_routesLoaded == 0 && g_routesMissed >= 6) return fail("the route planner gave nothing this session");
    if (t - j.began > kRouteGiveUp) return fail("no route within 15 s");
    if (j.id < 0) {  // the next start, or the goal moved to the road once every start is used
        if (j.next >= j.starts.size()) {
            Position node;
            if (j.goalOnNode || !closestRoadNode(j.to, node))
                return fail(j.starts.empty() ? "no road node near the pickup" :
                            std::to_string(j.starts.size()) + " starts, " + std::to_string(j.empties) + " empty routes, " +
                                std::to_string(j.timeouts) + " timed out");
            j.goalOnNode = true;
            j.goal = node;
            j.next = 0;
            if (j.starts.empty()) return fail("no road node near the pickup");
        }
        j.id = PATHFIND::_SIMULATED_ROUTE_CREATE(vec(j.starts[j.next]), vec(j.goal));
        j.createdAt = t;
        j.loadedAt = 0;
        if (j.id < 0) {
            j.id = -1;
            j.next++;
            g_routesMissed++;
        }
        return RouteState::Pending;
    }
    if (!PATHFIND::SIMULATED_ROUTE_IS_LOADED(j.id)) {
        if (t - j.createdAt > kRouteTimeout) {
            deleteRoute(j);
            j.next++;
            j.timeouts++;
            g_routesMissed++;
        }
        return RouteState::Pending;
    }
    g_routesLoaded++;
    const float eta = PATHFIND::SIMULATED_ROUTE_GET_ETA(j.id);  // metres
    if (!(eta > 0)) {
        if (!j.loadedAt) j.loadedAt = t;
        if (t - j.loadedAt <= kRouteEmptyWait) return RouteState::Pending;
        deleteRoute(j);  // empty: from this start nothing goes there
        j.next++;
        j.empties++;
        return RouteState::Pending;
    }
    // The bits the route doesn't cover, in straight lines: stop to its first node, its last point to the stop.
    alignas(16) float end[4] = {}, dir[4] = {};
    vh::invoke<void>(kRoutePoint, j.id, 1.0f, reinterpret_cast<Any>(end), reinterpret_cast<Any>(dir));
    const Position last{end[0], end[1], end[2]};
    const float endGap = (end[0] == 0 && end[1] == 0) ? 0 : geometry::distance(last, j.to);
    const float startGap = geometry::distance(j.starts[j.next], j.from);
    deleteRoute(j);
    const float straight = geometry::distance(j.from, j.to);
    const float total = eta + startGap + endGap;
    if (total + 50 < straight) return fail("route shorter than the straight line (" + std::to_string(static_cast<int>(total)) + " m)");
    // Bridges make long ways round common (water between two close stops): only a route over 10x is taken as wrong.
    if (straight > 200 && total > straight * 10) return fail("route over 10x the straight line (" + std::to_string(static_cast<int>(total)) + " m)");
    metres = total;
    char text[160];
    std::snprintf(text, sizeof text, "%.0f m (route %.0f, start %.0f m off, end %.0f m off; start %zu of %zu%s; %.1f s)", total,
                  eta, startGap, endGap, j.next + 1, j.starts.size(), j.goalOnNode ? ", goal moved to the road" : "",
                  static_cast<float>(t - j.began) / 1000);
    why = text;
    g_roads.erase(it);
    return RouteState::Done;
}

void putDoorsBack();
void trunkBack();  // shuts the lid if we opened it

bool modelBox(std::uint64_t model, Position& low, Position& high);

// ---- Bags and suitcases. Which functions, in what order and with which values the game's own people get a store bag in hand was
// learned from reading EatMe (github.com/Vausito/eatme); no code was taken from it (its licence keeps that for itself).
namespace {
constexpr uint64_t kBestCarry = 0x1B73B694CB0FF758ull;  // _GET_OPTIMAL_CARRY_CONFIG(object, slot 0 to 2), for the log
constexpr uint32_t kLeftHand = 0xC9843C43u;            // human_left_hand
constexpr int64_t kBagFlags = 0x200020000;             // as passers-by have it: nobody takes it from them, they don't put it down
constexpr uint64_t kSetCarryingFlag = 0x30B8EEA2E700CEEFull;  // the SDK's wrapper takes an int, too small for the flags
std::vector<::Object> g_bags;  // the ones in the world, for unloadCleanup

bool bagAndPed(const BagHandle& bag, const PedHandle& ped, ::Object& thing, ::Ped& them) {
    thing = ::Object{bag.a, bag.b};
    return thing.valid() && ENTITY::DOES_ENTITY_EXIST(thing) && existing(ped, them);
}

// The suitcases the game has no way of carrying (BagModel::ours): fixed to the hand by us, the arm posed by an unseen
// briefcase carried in the same hand. How the hand's bone is turned isn't known beforehand: the case is first fixed to it
// as it is, unseen, and what is missing is measured from that for a moment (they sway a little, so an average).
constexpr uint64_t kBriefcaseModel = 0x273074FB26418A13ull;  // prop_am_bag_briefcase_01a
constexpr int kLeftHandBone = 0x872E;                        // SKEL_L_HAND
constexpr uint64_t kSettleMs = 700, kSkipMs = 100, kMeasureMs = 500;
struct Hung {
    enum class Step { Arm, Settle, Measure, Done } step = Step::Arm;
    ::Object thing, helper;
    BagModel model{};
    uint64_t since = 0;
    int samples = 0;
    hang::Turn sum{{}, {}, {}};
    hang::V at;
};
std::vector<Hung> g_hung;
struct Fixed { PedHandle ped; uint64_t model; hang::V at, angles; };
std::deque<Fixed> g_fixed;  // measured lately, by Ryder and suitcase: used again as they get it back

std::vector<Hung>::iterator hungOf(uint64_t a, uint64_t b) {
    return std::find_if(g_hung.begin(), g_hung.end(), [&](const Hung& h) { return h.thing.a == a && h.thing.b == b; });
}
hang::V hangVec(const Vector3& v) { return {v.x, v.y, v.z}; }
hang::V pointOf(const ::Entity& e, float x, float y, float z) {
    return hangVec(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(e, vec({x, y, z})));
}
hang::Turn turnOf(const ::Entity& e) {
    const hang::V at = pointOf(e, 0, 0, 0);
    return {hang::unit(pointOf(e, 1, 0, 0) - at), hang::unit(pointOf(e, 0, 1, 0) - at), hang::unit(pointOf(e, 0, 0, 1) - at)};
}
void fixToHand(const ::Object& thing, const ::Ped& them, hang::V at, hang::V angles) {
    if (ENTITY::IS_ENTITY_ATTACHED(thing)) ENTITY::DETACH_ENTITY(thing, FALSE, FALSE);
    ENTITY::ATTACH_ENTITY_TO_ENTITY(thing, them, PED::GET_PED_BONE_INDEX(them, kLeftHandBone), vec({at.x, at.y, at.z}),
                                    vec({angles.x, angles.y, angles.z}), FALSE, FALSE, FALSE, TRUE, 2);
}
// One tick of it. True once it hangs as it should.
bool hangUp(Hung& h, const PedHandle& ped, const ::Ped& them) {
    const uint64_t t = milliseconds();
    const auto next = [&](Hung::Step step) { h.step = step, h.since = t; };
    const auto done = [&](hang::V at, hang::V angles) {
        fixToHand(h.thing, them, at, angles);
        ENTITY::SET_ENTITY_VISIBLE(h.thing, TRUE);
        next(Hung::Step::Done);
    };
    if (h.step == Hung::Step::Done) return true;
    if (h.step == Hung::Step::Arm) {
        if (!ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(h.helper, them)) return false;
        const auto known = std::find_if(g_fixed.begin(), g_fixed.end(), [&](const Fixed& f) {
            return f.ped.a == ped.a && f.ped.b == ped.b && f.model == h.model.key;
        });
        if (known != g_fixed.end()) done(known->at, known->angles);
        else next(Hung::Step::Settle);
    } else if (h.step == Hung::Step::Settle) {
        if (t - h.since < kSettleMs) return false;
        fixToHand(h.thing, them, {}, {});
        next(Hung::Step::Measure);
    } else if (t - h.since >= kSkipMs) {
        Position low, high;
        if (!modelBox(h.model.key, low, high)) return false;  // (bags.cpp gives up on it)
        hang::Turn turn;
        hang::V away;
        hang::inLeftHand({low.x, low.y, low.z}, {high.x, high.y, high.z}, turnOf(them).y, h.model.drop, h.model.out, turn, away);
        const hang::Turn hand = turnOf(h.thing), seen = hang::seenFrom(hand, turn);
        h.sum = {h.sum.x + seen.x, h.sum.y + seen.y, h.sum.z + seen.z};
        h.at = h.at + hang::seenFrom(hand, away);
        h.samples++;
        if (t - h.since < kMeasureMs) return false;
        const hang::V at = h.at * (1.0f / static_cast<float>(h.samples)), angles = hang::angles(hang::straightened(h.sum));
        g_fixed.push_back({ped, h.model.key, at, angles});
        if (g_fixed.size() > 12) g_fixed.pop_front();
        char text[200];
        std::snprintf(text, sizeof text, "bag: %s fixed to the hand at %.3f %.3f %.3f, turned %.3f %.3f %.3f (%d looks)", h.model.name, at.x,
                      at.y, at.z, angles.x, angles.y, angles.z, h.samples);
        log(text);
        done(at, angles);
    }
    return false;
}
}  // namespace

void prepareBag(const BagModel& model, const PedHandle& ped) {
    ::Ped them;
    if (existing(ped, them)) TASK::_REQUEST_CARRIABLE_CONFIG(model.carry, them);
}

bool bagReady(const BagModel& model, const PedHandle& ped) {
    ::Ped them;
    return existing(ped, them) && TASK::_HAS_REQUESTED_CARRIABLE_CONFIG_LOADED(model.carry, them) != FALSE;
}

bool makeBag(const BagModel& model, const PedHandle& ped, BagHandle& out) {
    ::Ped them;
    if (!existing(ped, them)) return false;
    for (const uint64_t id : {0xB91E61D3008BA4FCull, 0x7B5833A6470AD5C0ull, 0x0CA3380A0F4B08A6ull, 0x7E308D8712FF28D0ull, kSetCarryingFlag})
        if (!nativeExists(id)) {
            log("bag: a game function is missing in this build");
            return false;
        }
    ::Object bag{};
    // At their left hand, a little ahead.
    if (!::spawnObject(model.key, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(them, vec({-0.3f, 0.45f, 0})), &bag)) return false;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(bag, TRUE, TRUE);
    g_bags.push_back(bag);
    if (model.ours) {
        ENTITY::SET_ENTITY_VISIBLE(bag, FALSE);  // until it hangs in the hand
        ENTITY::SET_ENTITY_COLLISION(bag, FALSE, FALSE, FALSE);
        ::Object helper{};
        const bool made = existing(ped, them) &&
                          ::spawnObject(kBriefcaseModel, ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(them, vec({-0.3f, 0.45f, 0})), &helper);
        if (made) {
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(helper, TRUE, TRUE);
            ENTITY::SET_ENTITY_VISIBLE(helper, FALSE);
            g_bags.push_back(helper);
        }
        Hung h;
        h.thing = bag, h.helper = helper, h.model = model;
        g_hung.push_back(h);
        if (!made) {
            removeBag({bag.a, bag.b});
            return false;
        }
    }
    out = {bag.a, bag.b};
    // What the game itself would carry it with, once for each model: what to try next for one that sits wrong in the hand.
    static std::set<uint64_t> asked;
    if (nativeExists(kBestCarry) && asked.insert(model.key).second) {
        uint32_t best[3];
        for (int slot = 0; slot < 3; slot++) best[slot] = vh::invoke<uint32_t>(kBestCarry, bag, slot);
        char text[160];
        std::snprintf(text, sizeof text, "bag: %s, the game's own ways of carrying: 0x%08X 0x%08X 0x%08X; used: 0x%08X", model.name,
                      best[0], best[1], best[2], model.carry);
        log(text);
    }
    return true;
}

void handOverBag(const BagModel& model, const BagHandle& bag, const PedHandle& ped) {
    ::Object thing;
    ::Ped them;
    if (!bagAndPed(bag, ped, thing, them)) return;
    if (const auto h = hungOf(bag.a, bag.b); h != g_hung.end()) thing = h->helper;  // that one is carried, the suitcase follows
    vh::invoke<void>(kSetCarryingFlag, thing, kBagFlags, TRUE);
    TASK::TASK_CARRIABLE(thing, model.carry, them, kLeftHand, 0);
}

bool holdsBag(const BagHandle& bag, const PedHandle& ped) {
    ::Object thing;
    ::Ped them;
    if (!bagAndPed(bag, ped, thing, them)) return false;
    if (const auto h = hungOf(bag.a, bag.b); h != g_hung.end()) {
        if (!hangUp(*h, ped, them)) return false;
        if (!ENTITY::DOES_ENTITY_EXIST(h->helper) || !ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(h->helper, them)) return false;
    }
    return ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(thing, them) != FALSE;
}

void removeBag(const BagHandle& bag) {
    bool carried = true;  // by the game, not fixed by us
    if (const auto h = hungOf(bag.a, bag.b); h != g_hung.end()) {
        const ::Object helper = h->helper;
        g_hung.erase(h);
        carried = false;
        if (helper.valid()) removeBag({helper.a, helper.b});
    }
    g_bags.erase(std::remove_if(g_bags.begin(), g_bags.end(), [&](const ::Object& o) { return o.a == bag.a && o.b == bag.b; }),
                 g_bags.end());
    alignas(16) ::Object thing{bag.a, bag.b};
    if (!thing.valid() || !ENTITY::DOES_ENTITY_EXIST(thing)) return;
    if (ENTITY::IS_ENTITY_ATTACHED(thing)) {
        if (carried) PED::DETACH_CARRIABLE_ENTITY(thing, FALSE, FALSE);
        else ENTITY::DETACH_ENTITY(thing, FALSE, FALSE);
    }
    OBJECT::DELETE_OBJECT(reinterpret_cast<Any>(&thing));  // a pointer, as DELETE_ENTITY takes
}

void unloadCleanup() {
    game_vicehook::stop();
    game::phoneScreenRelease();
    for (auto& r : g_roads) deleteRoute(r.second);
    g_roads.clear();
    game::stopSounds();
    if (const HMODULE hook = GetModuleHandleW(L"ViceHook.dll"))
        if (const auto remove = reinterpret_cast<BOOL (*)(uint32_t)>(GetProcAddress(hook, "phoneAppRemove"))) remove(kPhoneApp);
    putDoorsBack();
    trunkBack();
    while (!g_bags.empty()) removeBag({g_bags.back().a, g_bags.back().b});
    if (g_immune) setImmunity(false);
    if (HazardState lights; g_hazardCar.valid() && hazardState(lights) && lights.on) switchHazards(false);
    for (const int h : g_liveMarkers) vh::invoke<int>(kRemoveMarker, h);
    g_liveMarkers.clear();
    std::remove(markerFile().c_str());
    clearRoute();
}

void tune(const Tuning& t) {
    g_markerOpacity = t.markerOpacity;
    if (g_waypoint == WaypointState::Failed) g_waypoint = WaypointState::Untried;  // tried again after Insert
}

// ---- World doors. The functions: VISE docs/re-deep/world-doors-1.0.2.1.md (MIT) and ragetools/vi-natives; seen working
// on a locked fence gate. Only door functions that take an id already known
// good, never the lookup by name in a loop: that stopped every script in VISE's tests.
constexpr uint64_t kIsPropADoor = 0xB462B7D1CCF5FD3Eull;      // (object): asked first, kDoorOfEntity crashes on others
constexpr uint64_t kDoorOfEntity = 0x00D31BCE46639701ull;     // (object) -> id
constexpr uint64_t kDoorExists = 0xFE4F0AC3A113154Bull, kDoorLocked = 0x3ADEA79DDF95AD81ull;
constexpr uint64_t kDoorOpen = 0x568293CB26F4DBBCull, kSetDoorOpen = 0xD86113579EC79365ull;  // set: (id, ratio, false, 2)
constexpr uint64_t kRequestDoorFlags = 0x395269F19E3F424Eull;  // (id, true, mask, values, 0)
constexpr uint64_t kClearDoorFlags = 0xADC134C21B0AB75Dull;    // (id, true): takes the request back
constexpr uint64_t kDoorIsBarred = 0x6412EED4713A26E5ull, kDoorIsStuck = 0xB6A97E8EE814A32Aull;
constexpr uint64_t kDoorIsBroken = 0xDD4AA653EA2F8271ull;      // for the debug drawings only, like the next one
constexpr uint64_t kModelDimensions = 0x2FAB58182347222Aull;   // (model, low*, high*); natives.h keeps only 32 bits of the key
constexpr uint64_t kClosestObject = 0xB6C9BC961EBC05DDull;     // (place, radius, model, 0, false, false) -> object; the same
constexpr int kDoorLock = 1, kDoorBarred = 0x400;              // a locked fence gate had both
std::vector<std::uint64_t> g_unlockedDoors;                    // for a reload while one is unlocked

bool canUseDoors() {
    static const bool can = [] {
        for (const uint64_t id : {kIsPropADoor, kDoorOfEntity, kDoorExists, kDoorLocked, kDoorOpen, kSetDoorOpen, kDoorIsBarred, kDoorIsStuck,
                                  kRequestDoorFlags, kClearDoorFlags})
            if (!nativeExists(id)) {
                log("gates: a game function is missing in this build, locked gates stay locked");
                return false;
            }
        return true;
    }();
    return can;
}

// A round through all the objects in the world, a part of it at a time.
struct ObjectRound {
    std::vector<::Entity> objects;
    size_t next = 0;
};

// Calls EACH(object, where it is) for the next COUNT of them that still exist.
template <class Each>
void lookThrough(ObjectRound& round, size_t count, Each each) {
    using GetAll = int (*)(int, ::Entity*, int);  // ViceHook 0.14.0
    static const GetAll getAll = [] {
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        const auto f = hook ? reinterpret_cast<GetAll>(GetProcAddress(hook, "worldGetAll")) : nullptr;
        if (!f) log("gates: this ViceHook can't list the world's objects, locked gates stay locked");
        return f;
    }();
    constexpr int kObjects = 2, kRoom = 28000;  // the game holds 27,500 objects
    if (!getAll || !canUseDoors()) return;
    if (round.next >= round.objects.size()) {
        round.objects.resize(kRoom);
        const int n = getAll(kObjects, round.objects.data(), kRoom);
        round.objects.resize(static_cast<size_t>(std::max(0, std::min(n, kRoom))));
        round.next = 0;
        static bool said;
        if (!said) log("gates: " + std::to_string(n) + " objects in the world to look through");
        said = true;
    }
    for (const size_t end = std::min(round.objects.size(), round.next + count); round.next < end; round.next++) {
        const ::Entity object = round.objects[round.next];
        if (!object.valid() || !ENTITY::DOES_ENTITY_EXIST(object)) continue;
        const ::Vector3 v = ENTITY::GET_ENTITY_COORDS(object, FALSE);
        each(object, Position{v.x, v.y, v.z});
    }
}

// Models of doors come across that the list misses: asked for as well from then on.
std::vector<std::uint64_t> g_moreDoorModels;

void learnDoorModel(std::uint64_t model) {
    const bool listed = std::any_of(std::begin(kDoorModels), std::end(kDoorModels), [&](const DoorModel& m) { return m.key == model; });
    if (listed || std::find(g_moreDoorModels.begin(), g_moreDoorModels.end(), model) != g_moreDoorModels.end()) return;
    g_moreDoorModels.push_back(model);
    char text[80];
    std::snprintf(text, sizeof text, "doors: model %016llX is not in the list", static_cast<unsigned long long>(model));
    log(text);
}

constexpr size_t kAtOnce = 80;  // looked at in one frame (with 600, and with 200, ViceHook said 5 ms a frame)
bool g_lookedForPassengers;     // this frame, by doorsNear

// ViceHook lists only the objects that have a script handle, and nearly all of the map's own don't until something near
// them asks for one: a gate then only turns up when somebody stands at it. Asking the game for the closest object of a
// model gives that object its handle, so this asks for each door model in turn, within a time limit a frame. A model
// that is there is asked for again around the first answer's circle, as there is only ever one answer: the closest.
class DoorSearch {
public:
    template <class Each>
    void run(const Position& around, float range, double milliseconds, Each each) {
        static const bool can = nativeExists(kClosestObject);
        if (!can || !canUseDoors()) return;
        LARGE_INTEGER rate, began, now;
        QueryPerformanceFrequency(&rate);
        QueryPerformanceCounter(&began);
        if (began_ && GetTickCount64() - last_ > 1000) next_ = 0, more_.clear();  // elsewhere by now: from the start
        last_ = GetTickCount64();
        do {
            ask(around, range, each);
            QueryPerformanceCounter(&now);
        } while (static_cast<double>(now.QuadPart - began.QuadPart) * 1000 / static_cast<double>(rate.QuadPart) < milliseconds);
    }

private:
    struct Question {
        Position at;
        float radius;
        std::uint64_t model;
    };
    std::vector<Question> more_;
    size_t next_ = 0;
    int found_ = 0, rounds_ = 0;
    std::uint64_t began_ = 0, last_ = 0;

    template <class Each>
    void ask(const Position& around, float range, Each each) {
        Question q{around, range, 0};
        const bool first = more_.empty();
        if (first) {
            if (next_ == 0) began_ = GetTickCount64(), found_ = 0;
            const size_t listed = std::size(kDoorModels);
            q.model = next_ < listed ? kDoorModels[next_].key : g_moreDoorModels[next_ - listed];
            if (++next_ >= listed + g_moreDoorModels.size()) {
                next_ = 0;
                if (rounds_++ < 3)
                    log("doors: asked for " + std::to_string(std::size(kDoorModels)) + " door models in " +
                        std::to_string(GetTickCount64() - began_) + " ms, " + std::to_string(found_) + " of them near");
            }
        } else {
            q = more_.back();
            more_.pop_back();
        }
        const ::Entity object = vh::invoke<::Entity>(kClosestObject, vec(q.at), q.radius, q.model, FALSE, FALSE, FALSE);
        if (!object.valid() || !ENTITY::DOES_ENTITY_EXIST(object)) return;
        const ::Vector3 v = ENTITY::GET_ENTITY_COORDS(object, FALSE);
        const Position at{v.x, v.y, v.z};
        if (geometry::distance(at, around) >= range) return;
        each(object, at);
        if (!first) return;
        found_++;
        for (int i = 0; i < 8; i++) {
            const float angle = static_cast<float>(i) * 0.7853982f;
            more_.push_back({{around.x + std::cos(angle) * range * 0.6f, around.y + std::sin(angle) * range * 0.6f, around.z}, range * 0.45f, q.model});
        }
    }
};

// The doors the game keeps track of, or -1 when that can't be read. By VISE's notes for this one build: the door list at
// +0x7C22880 starts with its number of groups (of 16 places, a power of two) and then how many doors are in it.
int doorsKept() {
    if (getGameVersion() != 1794606036) return -1;  // 1.0.2.1
    std::uint32_t head[2];
    SIZE_T got = 0;
    if (!ReadProcessMemory(GetCurrentProcess(), static_cast<const char*>(getGameBase()) + 0x7C22880, head, sizeof head, &got) || got != sizeof head)
        return -1;
    if (!head[0] || (head[0] & (head[0] - 1)) || head[0] > 65536 || head[1] > head[0] * 16) return -1;
    return static_cast<int>(head[1]);
}

// How that number moves goes to the log: with it a crash tells whether the list was full.
void noteDoorsKept() {
    static std::uint64_t last;
    static int said = -1000;
    const std::uint64_t now = GetTickCount64();
    if (last && now - last < 2000) return;
    last = now;
    const int n = doorsKept();
    if (std::abs(n - said) < 50) return;
    said = n;
    log(n < 0 ? "doors: how many the game keeps track of can't be read" : "doors: the game keeps track of " + std::to_string(n));
}

// The id of the door OBJECT is, 0 for none. Asking makes the game register the door, and it seems to have room for 1,250:
// a crash with this mod and one in another project's door scan were at the same place in that list's code, ours
// with the numbers 1,249 and 1,250 at hand. So there is a limit, lower for the drawings than for the passengers.
std::uint64_t doorIdOf(const ::Entity& object, bool forDrawing) {
    static std::map<std::pair<std::uint64_t, std::uint64_t>, std::uint64_t> known;
    static int drawn;
    static bool said[2];
    const auto it = known.find({object.a, object.b});
    if (it != known.end() && vh::invoke<bool>(kDoorExists, it->second)) return it->second;
    const int kept = doorsKept(), limit = forDrawing ? 1000 : 1200;
    if (kept >= limit || (kept < 0 && forDrawing && drawn >= 150)) {
        if (!said[forDrawing])
            log("doors: the game keeps track of " + std::to_string(kept) + " already, no more are asked for " +
                (forDrawing ? "the drawings" : "the passengers"));
        said[forDrawing] = true;
        return 0;
    }
    said[forDrawing] = false;
    const auto id = vh::invoke<uint64_t>(kDoorOfEntity, object);
    if (id) known[{object.a, object.b}] = id;
    if (forDrawing) drawn++;
    noteDoorsKept();
    return id;
}

// What OBJECT is; a door the game has a state for is added to DOORS.
Thing inspect(const ::Entity& object, const Position& at, std::vector<Door>& doors) {
    const Thing thing{object.a, object.b, vh::invoke<uint64_t>(kGetEntityModel, object), at, vh::invoke<bool>(kIsPropADoor, object)};
    if (!thing.door) return thing;
    learnDoorModel(thing.model);
    Door door;
    door.id = doorIdOf(object, false);
    door.at = at;
    const bool have = std::any_of(doors.begin(), doors.end(), [&](const Door& d) { return d.id == door.id; });
    if (door.id && !have && doorState(door.id, door.state)) doors.push_back(door);
    return thing;
}

std::vector<Door> doorsNear(const std::vector<Position>& around, float range, std::vector<Thing>& things) {
    static ObjectRound round;
    static DoorSearch search;
    std::vector<Door> found;
    if (around.empty()) return found;
    g_lookedForPassengers = true;
    const auto take = [&](const ::Entity& object, const Position& at) {
        float nearest = 1e18f;
        for (const Position& p : around) {
            const float x = p.x - at.x, y = p.y - at.y, z = p.z - at.z;
            nearest = std::min(nearest, x * x + y * y + z * z);
        }
        if (nearest >= range * range || !ENTITY::IS_ENTITY_AN_OBJECT(object)) return;
        const Thing thing = inspect(object, at, found);
        if (nearest < kTouch * kTouch) things.push_back(thing);
    };
    lookThrough(round, kAtOnce, take);
    Position middle{};  // one circle around them all
    for (const Position& p : around) middle.x += p.x, middle.y += p.y, middle.z += p.z;
    const float n = static_cast<float>(around.size());
    middle = {middle.x / n, middle.y / n, middle.z / n};
    float reach = 0;
    for (const Position& p : around) reach = std::max(reach, geometry::distance(p, middle));
    search.run(middle, reach + range, 0.5, take);
    return found;
}

// Null for a model that isn't in the list.
const char* doorModelName(std::uint64_t model) {
    static const std::map<std::uint64_t, const char*> names = [] {
        std::map<std::uint64_t, const char*> all;
        for (const DoorModel& m : kDoorModels) all[m.key] = m.name;
        return all;
    }();
    const auto it = names.find(model);
    return it == names.end() ? nullptr : it->second;
}

bool modelBox(std::uint64_t model, Position& low, Position& high);

// A gate the list misses: a wide, upright, thin object right by the player goes to the log, once for each model.
void sayIfGateShaped(std::uint64_t model, const Position& at) {
    static std::vector<std::uint64_t> seen;
    if (std::find(seen.begin(), seen.end(), model) != seen.end()) return;
    seen.push_back(model);
    Position low, high;
    if (!modelBox(model, low, high)) return;
    const float x = high.x - low.x, y = high.y - low.y, z = high.z - low.z;
    if (std::max(x, y) < 1.5f || std::min(x, y) > 0.8f || z < 0.8f || z > 5) return;
    char text[140];
    std::snprintf(text, sizeof text, "gate-shaped object, not in the list: model %016llX at (%.1f, %.1f, %.1f), %.1f m wide, %.1f m high",
                  static_cast<unsigned long long>(model), at.x, at.y, at.z, std::max(x, y), z);
    log(text);
}

enum class Ray { Failed, Clear, Map, Struck };

// The first thing on the straight line from FROM to TO, but for IGNORE. Struck: STRUCK is that ped, car or object, whose
// handle the game makes if it had none.
Ray castRay(const Position& from, const Position& to, const ::Entity& ignore, ::Entity& struck) {
    struct Hit {  // VhRayHit
        ::Vector3 at, normal;
        ::Entity entity;
    };
    static_assert(sizeof(Hit) == 48);
    using Raycast = int (*)(const ::Vector3*, const ::Vector3*, int, ::Entity, int, Hit*);  // ViceHook 0.32.0
    static const Raycast raycast = [] {
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        const auto f = hook ? reinterpret_cast<Raycast>(GetProcAddress(hook, "raycast")) : nullptr;
        if (!f) log("this ViceHook can't cast rays (0.32.0 or newer can): doors of unlisted models aren't found, nor cover from the rain");
        return f;
    }();
    if (!raycast) return Ray::Failed;
    constexpr int kEverything = -1, kGlassStops = 4;
    const ::Vector3 a = vec(from), b = vec(to);
    Hit hit{};
    const int got = raycast(&a, &b, kEverything, ignore, kGlassStops, &hit);
    if (got <= 0) return got < 0 ? Ray::Failed : Ray::Clear;
    struck = hit.entity;
    return struck.valid() && ENTITY::DOES_ENTITY_EXIST(struck) ? Ray::Struck : Ray::Map;
}

// The direction of ray number TURN: by the golden angle, each goes into the widest gap the ones before it left.
float rayAngle(unsigned turn) { return static_cast<float>(std::fmod(turn * 2.399963229728653, 6.283185307179586)); }

Felt feelAround(const PedHandle& ped, const Position& at, int rays, std::vector<Door>& doors, std::vector<Thing>& things) {
    static unsigned turn;
    Felt felt;
    ::Ped them;
    if (!canUseDoors() || !existing(ped, them)) return felt;
    for (int i = 0; i < rays; i++) {
        const float angle = rayAngle(++turn);
        const float z = at.z - (turn % 2 ? 0.5f : 0);  // at the waist and the knees
        ::Entity struck{};
        const Ray ray = castRay({at.x, at.y, z}, {at.x + std::cos(angle) * kFeel, at.y + std::sin(angle) * kFeel, z}, them, struck);
        if (ray == Ray::Clear) felt.clear++;
        if (ray == Ray::Map) felt.walls++;
        if (ray != Ray::Struck) continue;
        if (!ENTITY::IS_ENTITY_AN_OBJECT(struck)) {
            felt.others++;
            continue;
        }
        felt.objects++;
        if (std::any_of(things.begin(), things.end(), [&](const Thing& t) { return t.felt && t.a == struck.a && t.b == struck.b; })) continue;
        const ::Vector3 v = ENTITY::GET_ENTITY_COORDS(struck, FALSE);
        things.push_back(inspect(struck, {v.x, v.y, v.z}, doors));
        things.back().felt = true;
    }
    return felt;
}

Sky skyAbove(const PedHandle& ped) {
    constexpr float kHead = 0.6f, kUp = 60;  // from the middle of a ped, where the game says they are
    ::Ped them;
    if (!existing(ped, them)) return Sky::Unknown;
    const ::Vector3 at = ENTITY::GET_ENTITY_COORDS(them, FALSE);
    ::Entity struck{};
    const Ray ray = castRay({at.x, at.y, at.z + kHead}, {at.x, at.y, at.z + kUp}, them, struck);
    if (ray == Ray::Failed) return Sky::Unknown;
    return ray == Ray::Clear || (ray == Ray::Struck && ENTITY::IS_ENTITY_A_PED(struck)) ? Sky::Open : Sky::Covered;
}

// Models learned with the debug drawings on are kept in a file, for the next start.
constexpr const char* kDoorModelFile = "RydeMeEscortDoorModels.txt";

void keepDoorModels() {
    static size_t kept = [] {
        std::string text;
        readFile(kDoorModelFile, text);
        std::istringstream in(text);
        for (std::string line; std::getline(in, line);)
            if (const std::uint64_t model = std::strtoull(line.c_str(), nullptr, 16)) learnDoorModel(model);
        return g_moreDoorModels.size();
    }();
    if (g_moreDoorModels.size() == kept) return;
    kept = g_moreDoorModels.size();
    std::string text;
    for (const std::uint64_t model : g_moreDoorModels) {
        char line[24];
        std::snprintf(line, sizeof line, "%016llX\n", static_cast<unsigned long long>(model));
        text += line;
    }
    writeFile(kDoorModelFile, text);
}

std::vector<DoorObject> doorObjectsNear(const Position& around, float range) {
    static ObjectRound round;
    static DoorSearch search;
    std::vector<DoorObject> found;
    const bool busy = g_lookedForPassengers;  // both in one frame: not twice the work
    g_lookedForPassengers = false;
    const auto take = [&](const ::Entity& object, const Position& at) {
        const float distance = geometry::distance(at, around);
        if (distance >= range || !ENTITY::IS_ENTITY_AN_OBJECT(object)) return;
        const auto model = vh::invoke<uint64_t>(kGetEntityModel, object);
        const char* name = doorModelName(model);
        const bool isDoor = vh::invoke<bool>(kIsPropADoor, object);
        if (isDoor) learnDoorModel(model);
        if (isDoor || name)
            found.push_back({object.a, object.b, 0, model, at, isDoor, name ? name : ""});
        else if (distance < 6) sayIfGateShaped(model, at);
    };
    keepDoorModels();
    noteDoorsKept();
    ::Ped me;
    ::Vehicle car;
    if (!player(me)) return found;
    const bool driving = playerCar(me, car);
    // Not while driving on: every object found gets a handle from the game, all along the way.
    if (driving && ENTITY::GET_ENTITY_SPEED(car) > 10) return found;
    lookThrough(round, busy ? kAtOnce / 4 : kAtOnce, take);
    search.run(around, range, busy ? 0.3 : 0.8, take);
    // Doors in sight whose model isn't in the list yet: rays from about eye height, each to another height at its end.
    const ::Entity ignore = driving ? car : me;
    const Position eyes{around.x, around.y, around.z + (driving ? 1.0f : 0.5f)};
    static unsigned turn;
    LARGE_INTEGER rate, began, now;
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&began);
    for (int i = 0; i < 4; i++) {
        const float angle = rayAngle(++turn), rise = static_cast<float>(turn % 7) - 3.5f;  // 3.5 m down to 2.5 m up
        ::Entity struck{};
        if (castRay(eyes, {eyes.x + std::cos(angle) * range, eyes.y + std::sin(angle) * range, eyes.z + rise}, ignore, struck) == Ray::Struck) {
            const ::Vector3 v = ENTITY::GET_ENTITY_COORDS(struck, FALSE);
            take(struck, {v.x, v.y, v.z});
        }
        QueryPerformanceCounter(&now);
        if (static_cast<double>(now.QuadPart - began.QuadPart) * 1000 > 0.6 * static_cast<double>(rate.QuadPart)) break;
    }
    return found;
}

std::uint64_t doorId(const DoorObject& door) {
    const ::Entity object{door.a, door.b};
    if (!door.isDoor || !canUseDoors() || !ENTITY::DOES_ENTITY_EXIST(object)) return 0;
    return doorIdOf(object, true);
}

// The box a model fits in, in its own axes; asked once for each model. False: the game doesn't say (it is asked again).
bool modelBox(std::uint64_t model, Position& low, Position& high) {
    struct Box { Position low, high; };
    static std::map<std::uint64_t, Box> known;
    static const bool can = nativeExists(kModelDimensions);
    if (!can) return false;
    auto it = known.find(model);
    if (it == known.end()) {
        alignas(16) float a[4] = {}, b[4] = {};  // the game writes them with aligned stores
        vh::invoke<void>(kModelDimensions, model, reinterpret_cast<Any>(a), reinterpret_cast<Any>(b));
        for (int i = 0; i < 3; i++)
            if (!std::isfinite(a[i]) || !std::isfinite(b[i]) || b[i] < a[i] || b[i] - a[i] > 40) return false;
        if (b[2] - a[2] < 0.1f || std::max(b[0] - a[0], b[1] - a[1]) < 0.1f) return false;
        it = known.insert({model, {{a[0], a[1], a[2]}, {b[0], b[1], b[2]}}}).first;
        char text[160];
        std::snprintf(text, sizeof text, "model %016llX: x %.2f to %.2f, y %.2f to %.2f, z %.2f to %.2f",
                      static_cast<unsigned long long>(model), a[0], b[0], a[1], b[1], a[2], b[2]);
        log(text);
    }
    low = it->second.low, high = it->second.high;
    return true;
}

bool doorLook(const DoorObject& door, DoorLook& out) {
    const ::Entity object{door.a, door.b};
    if (!ENTITY::DOES_ENTITY_EXIST(object)) return false;
    out = {};
    out.hasState = door.id && doorState(door.id, out.state);
    static const bool canBreak = nativeExists(kDoorIsBroken);
    if (out.hasState && canBreak) out.state.broken = vh::invoke<bool>(kDoorIsBroken, door.id);
    Position low{0, 0, 0}, high{0, 0, 1};
    out.measured = modelBox(door.model, low, high);
    // Its face: through the middle of the box, across the thinner of its two level sides.
    Position from = low, to = high;
    if (high.x - low.x >= high.y - low.y) from.y = to.y = (low.y + high.y) / 2;
    else from.x = to.x = (low.x + high.x) / 2;
    const Position corners[4] = {from, {to.x, to.y, low.z}, to, {from.x, from.y, high.z}};
    for (int i = 0; i < 4; i++) {
        const ::Vector3 v = ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(object, vec(corners[i]));
        out.corners[i] = {v.x, v.y, v.z};
    }
    return true;
}

bool doorState(std::uint64_t id, DoorState& out) {
    if (!canUseDoors() || !vh::invoke<bool>(kDoorExists, id)) return false;
    out.locked = vh::invoke<bool>(kDoorLocked, id);
    out.open = vh::invoke<float>(kDoorOpen, id);
    out.barred = vh::invoke<bool>(kDoorIsBarred, id);
    out.stuck = vh::invoke<bool>(kDoorIsStuck, id);
    out.ours = std::find(g_unlockedDoors.begin(), g_unlockedDoors.end(), id) != g_unlockedDoors.end();
    return true;
}

void unlockDoor(std::uint64_t id) {
    vh::invoke<void>(kRequestDoorFlags, id, TRUE, kDoorLock | kDoorBarred, 0, 0);
    if (std::find(g_unlockedDoors.begin(), g_unlockedDoors.end(), id) == g_unlockedDoors.end()) g_unlockedDoors.push_back(id);
}

void passThrough(const PedHandle& ped, const Thing& thing) {
    ::Ped them;
    const ::Entity object{thing.a, thing.b};
    if (existing(ped, them) && ENTITY::DOES_ENTITY_EXIST(object)) ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(them, object, TRUE);
}

void openDoor(std::uint64_t id) { vh::invoke<void>(kSetDoorOpen, id, 1.0f, FALSE, 2); }
void shutDoor(std::uint64_t id) { vh::invoke<void>(kSetDoorOpen, id, 0.0f, FALSE, 2); }

void giveBackLock(std::uint64_t id) {
    vh::invoke<void>(kClearDoorFlags, id, TRUE);
    g_unlockedDoors.erase(std::remove(g_unlockedDoors.begin(), g_unlockedDoors.end(), id), g_unlockedDoors.end());
}

void lockDoor(std::uint64_t id) { vh::invoke<void>(kRequestDoorFlags, id, TRUE, kDoorLock, kDoorLock, 0); }

// Before a reload: shut and locked at once, there is no time to wait for the swing.
void putDoorsBack() {
    DoorState s;
    for (const std::uint64_t id : std::vector<std::uint64_t>(g_unlockedDoors))
        if (doorState(id, s)) {
            shutDoor(id);
            giveBackLock(id);
        }
}

// The ground under AT, searched from 2 m above it (so a roof or bridge high above doesn't count). As ViceMenu
// does it: 16-byte aligned outputs (the game writes them with aligned stores); a fault leaves the height NaN, and after
// two faults the probe is not used again this session (ViceHook stops calling a native after three).
bool groundUnder(const Position& at, float& z) {
    static int faults;
    if (faults >= 2) return false;
    alignas(16) float normal[4] = {};
    alignas(16) float found = std::numeric_limits<float>::quiet_NaN();
    const ::Vector3 from = vec({at.x, at.y, at.z + 2.0f});
    const bool ok = MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(from, reinterpret_cast<Any>(&found), reinterpret_cast<Any>(normal)) != FALSE;
    if (!ok && std::isnan(found)) faults++;
    if (!ok || std::isnan(found)) return false;
    z = found;
    return true;
}

bool spawnPed(const Position& at, float radians, int wealth, PedHandle& out) {
    const auto& pool = kModels[wealth < 0 ? 0 : wealth > 3 ? 3 : wealth];
    static size_t turn;
    ::Ped ped{};
    if (!::spawnPed(pool[(GetTickCount64() + turn++) % pool.size()], vec(at), radians, &ped)) return false;
    // Ours until released, and shown at once.
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(ped, TRUE, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(ped, TRUE);
    ENTITY::RESET_ENTITY_ALPHA(ped);
    // Stand it on the ground: a saved point can sit a little above it, and a ped spawned there hangs in the air until
    // it first moves. A ped's position is about 1 m above its feet.
    float ground = 0;
    if (groundUnder(at, ground) && std::fabs(ground + 1.0f - at.z) < 3.0f) {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(ped, vec({at.x, at.y, ground + 1.0f}), FALSE, FALSE, FALSE, 0.f);
        static int said;
        if (said < 5 && std::fabs(ground + 1.0f - at.z) > 0.15f) {
            said++;
            char text[96];
            std::snprintf(text, sizeof text, "spawn: ped moved %+.2f m onto the ground", ground + 1.0f - at.z);
            log(text);
        }
    }
    ENTITY::PLACE_ENTITY_ON_GROUND_PROPERLY(ped, FALSE);
    out = {ped.a, ped.b, 0};
    out.originalGroup = PED::GET_PED_RELATIONSHIP_GROUP_HASH(ped);
    return true;
}

PedStatus pedStatus(const PedHandle& ped) {
    PedStatus s;
    ::Ped them;
    if (!existing(ped, them)) return s;
    s.exists = true;
    s.dead = ENTITY::IS_ENTITY_DEAD(them) != 0;
    s.fleeing = PED::IS_PED_FLEEING(them) != 0;
    s.seated = PED::IS_PED_SITTING_IN_ANY_VEHICLE(them) != 0;
    s.visible = ENTITY::IS_ENTITY_VISIBLE(them) != 0;
    const ::Vector3 v = ENTITY::GET_ENTITY_COORDS(them, FALSE);
    s.position = {v.x, v.y, v.z};
    return s;
}

// PLAY_PED_AMBIENT_SPEECH_NATIVE (0xD72BDB9D71FB0122) speaks only with its request filled as the game's scripts fill it
// (a request with just the context returns true and says nothing). Layout from OberDriver 0.4.1 (MIT,
// scripts/lib/ober_voice.luau, heard in game there) and VISE docs/re-deep/ambient-speech-1.0.2.1.md; byte offsets.
bool sayLine(const PedHandle& ped, std::uint32_t context, bool insist) {
    return sayTo(ped, playerPed(), context, insist);  // (the game picks the line by who it's said to)
}

PedHandle playerPed() {
    ::Ped me;
    return player(me) ? PedHandle{me.a, me.b} : PedHandle{};
}

void hush(const PedHandle& ped) {
    static const bool can = nativeExists(0x90F124F047413F35ull);
    ::Ped them;
    if (can && existing(ped, them)) AUDIO::STOP_CURRENT_PLAYING_AMBIENT_SPEECH(them, 0);
}

namespace {
constexpr std::uint64_t kPlayingLine = 0x56C92433B5671DD7ull;  // (ped) -> the line being said, 0 when silent
}

bool sayTo(const PedHandle& ped, const PedHandle& to, std::uint32_t context, bool insist, int take) {
    ::Ped who, whom;
    if (!existing(ped, who)) return false;
    const bool toSomeone = existing(to, whom);
    alignas(16) static unsigned char requests[4][0x90];  // the game may look at a request after the call
    static int at = 0;
    unsigned char* request = requests[at = (at + 1) % 4];
    std::memset(request, 0, sizeof requests[0]);
    const auto u32 = [&](int where, std::uint32_t v) { std::memcpy(request + where, &v, 4); };
    u32(0x10, context);
    u32(0x18, static_cast<std::uint32_t>(take));  // variation, -1: the game picks
    u32(0x1C, insist ? 0xF85DD899u : 0xA7D938A5u);  // params: both as the game's scripts pass them
    u32(0x24, 4);
    u32(0x28, insist ? 1 : 2);
    if (toSomeone) {
        std::memcpy(request + 0x2C, &whom.a, 8);
        std::memcpy(request + 0x34, &whom.b, 8);
    }
    u32(0x3C, 2);
    u32(0x40, 2);
    request[0x44] = request[0x45] = request[0x46] = 1;
    if (insist) u32(0x48, 1);
    return AUDIO::PLAY_PED_AMBIENT_SPEECH_NATIVE(who, reinterpret_cast<Any>(request)) != FALSE;
}

// (ped, 0, state, how long: -1 for good, 0, the phone's model: 0 theirs, 0); (ped, 0, 0); (ped) -> state
constexpr std::uint64_t kPhoneOut = 0x2EFDEBB5CEDC5AA1ull, kPhoneAway = 0x90BBF18029130F9Dull, kPhoneState = 0xA0567FFC02A30D36ull;

void phoneOut(const PedHandle& ped, int state) {
    static const bool can = nativeExists(kPhoneOut) && nativeExists(kPhoneAway) && nativeExists(kPhoneState);
    ::Ped them;
    if (can && existing(ped, them)) vh::invoke<void>(kPhoneOut, them, FALSE, state, -1.0f, FALSE, static_cast<Any>(0), FALSE);
}

// (ped, state): one they have out already, as the game's phone goes from the hand to the ear (VISE does the same).
constexpr std::uint64_t kPhoneTo = 0xC0E4642E65478112ull;

void phoneTo(const PedHandle& ped, int state) {
    static const bool can = nativeExists(kPhoneTo);
    ::Ped them;
    if (can && existing(ped, them)) vh::invoke<void>(kPhoneTo, them, state);
}

void phoneAway(const PedHandle& ped) {
    static const bool can = nativeExists(kPhoneAway);
    ::Ped them;
    if (can && existing(ped, them)) vh::invoke<void>(kPhoneAway, them, FALSE, FALSE);
}

int phoneState(const PedHandle& ped) {
    static const bool can = nativeExists(kPhoneState);
    ::Ped them;
    return can && existing(ped, them) ? vh::invoke<int>(kPhoneState, them) : -1;
}

// What the game's scripts do before they hand a ped a phone: the "item interaction" for a phone state is looked up, loaded, and
// waited for (names from ViceHook's data/native-names.json).
constexpr std::uint64_t kPhoneInteraction = 0x1DC671CA5DD91A31ull, kLoadInteraction = 0x5D521227FB0FD2B6ull,
                        kInteractionLoaded = 0xB9F2DF547214DCD0ull, kUnloadInteraction = 0x93245F0797E99747ull;
struct PhoneLoad {
    PedHandle ped;
    int state = 0, request = 0;
    bool asked = false;
};
PhoneLoad g_phoneLoads[] = {{{}, 4}, {{}, 7}};  // looked at, at the ear

bool loadPhone(const PedHandle& ped) {
    static const bool can = nativeExists(kPhoneInteraction) && nativeExists(kLoadInteraction) && nativeExists(kInteractionLoaded) &&
                            nativeExists(kUnloadInteraction);
    ::Ped them;
    if (!can || !existing(ped, them)) return true;
    bool all = true;
    for (PhoneLoad& l : g_phoneLoads) {
        if (!l.asked) {
            const auto interaction = vh::invoke<std::uint32_t>(kPhoneInteraction, them, l.state);
            if (!interaction) continue;  // none fits them: nothing to wait for
            l.ped = ped;
            l.request = vh::invoke<int>(kLoadInteraction, them, 0, interaction, 0);
            l.asked = true;
        }
        all = vh::invoke<BOOL>(kInteractionLoaded, them, l.request) != FALSE && all;
    }
    return all;
}

void unloadPhone() {
    for (PhoneLoad& l : g_phoneLoads) {
        ::Ped them;
        if (l.asked && existing(l.ped, them)) vh::invoke<void>(kUnloadInteraction, them, l.request);
        l.asked = false;
    }
}

std::string phoneFacts(const PedHandle& ped) {
    constexpr std::uint64_t kInInteraction = 0x7030AF245D52AA90ull;
    static const bool canSee = nativeExists(kInInteraction), canName = nativeExists(kPhoneInteraction);
    ::Ped them;
    if (!existing(ped, them)) return "they are gone";
    char text[160];
    std::snprintf(text, sizeof text, "model %016llX, phone state %d", static_cast<unsigned long long>(vh::invoke<std::uint64_t>(0x6DEF2C9A2589560Cull, them)), phoneState(ped));
    std::string out = text;
    ::Ped me;
    ::Vehicle car;
    if (player(me) && playerCar(me, car))
        for (int seat = 0; seat < 8; seat++)
            if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, seat) == them) out += ", seat " + std::to_string(seat);
    for (const PhoneLoad& l : g_phoneLoads) {
        out += l.state == 4 ? "; to look at:" : "; at the ear:";
        if (canName) {
            std::snprintf(text, sizeof text, " interaction %08X", vh::invoke<std::uint32_t>(kPhoneInteraction, them, l.state));
            out += text;
        }
        if (l.asked) out += vh::invoke<BOOL>(kInteractionLoaded, them, l.request) ? ", loaded" : ", not loaded";
    }
    if (canSee && vh::invoke<BOOL>(kInInteraction, them)) out += "; busy with an item";
    return out + "; things in hand: " + std::to_string(inHands(ped).size());
}

bool speaking(const PedHandle& ped) {
    ::Ped them;
    return existing(ped, them) && AUDIO::IS_ANY_SPEECH_PLAYING(them) != FALSE;
}

bool saying(const PedHandle& ped, std::uint32_t context) {
    static const bool can = nativeExists(kPlayingLine);
    ::Ped them;
    if (!can || !existing(ped, them) || AUDIO::IS_ANY_SPEECH_PLAYING(them) == FALSE) return false;
    std::uint32_t whole = context;  // the game answers with the finished hash
    whole += whole << 3;
    whole ^= whole >> 11;
    whole += whole << 15;
    const auto now = vh::invoke<std::uint32_t>(kPlayingLine, them);
    return now == whole || now == context;
}

bool hasLine(const PedHandle& ped, std::uint32_t context) {
    ::Ped them;
    return existing(ped, them) && AUDIO::DOES_CONTEXT_EXIST_FOR_THIS_PED(them, context, FALSE) != FALSE;
}

void makePassenger(const PedHandle& ped) {
    ::Ped me, them;
    if (!player(me) || !existing(ped, them)) return;
    PED::SET_PED_RELATIONSHIP_GROUP_HASH(them, PED::GET_PED_RELATIONSHIP_GROUP_HASH(me));
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(them, TRUE);
}

void standStill(const PedHandle& ped, int ms) {
    ::Ped them;
    if (existing(ped, them)) TASK::TASK_STAND_STILL(them, ms);
}

void walkToPlayer(const PedHandle& ped, float speed) {
    ::Ped me, them;
    if (player(me) && existing(ped, them)) TASK::TASK_GO_TO_ENTITY(them, me, -1, 2.0f, speed);
}

void walkTo(const PedHandle& ped, const Position& at, float speed) {
    ::Ped them;
    if (existing(ped, them))
        TASK::TASK_GO_TO_COORD_ANY_MEANS(them, vec(at), speed, ::Vehicle{}, FALSE, 786603, -1.0f);
}

int pedIsMale(const PedHandle& ped) {
    ::Ped them;
    if (!existing(ped, them)) return -1;
    return PED::IS_PED_MALE(them) ? 1 : 0;
}

void setPace(const PedHandle& ped, float speed) {
    ::Ped them;
    if (existing(ped, them)) TASK::SET_PED_DESIRED_MOVE_BLEND_RATIO(them, speed);
}

void movePed(const PedHandle& ped, const Position& at) {
    ::Ped them;
    if (existing(ped, them)) ENTITY::SET_ENTITY_COORDS(them, vec(at), FALSE, FALSE, FALSE, FALSE, -1.0f);
}

void enterVehicle(const PedHandle& ped, Seat seat, int ms, float speed) {
    ::Ped me, them;
    ::Vehicle car;
    if (playerCar(me, car) && existing(ped, them))
        TASK::TASK_ENTER_VEHICLE(them, car, ms, static_cast<int>(seat), speed, 1);
}

bool seatDoorOpen(Seat seat) {
    constexpr uint64_t kDoorAngle = 0x098A5D55219FEBD4ull;  // GET_VEHICLE_DOOR_ANGLE_RATIO, 0 shut to 1 (not in our SDK)
    static const bool can = nativeExists(kDoorAngle);
    ::Ped me;
    ::Vehicle car;
    if (!can || !playerCar(me, car)) return false;
    return vh::invoke<float>(kDoorAngle, car, static_cast<int>(seat) + 1) > 0.03f;  // doors: 1 front right, 2 rear left, 3 rear right
}

// ---- The trunk
namespace {
constexpr int kBootDoor = 5;
constexpr uint64_t kLidAngle = 0x098A5D55219FEBD4ull;    // GET_VEHICLE_DOOR_ANGLE_RATIO
constexpr uint64_t kLidShut = 0xE02F15F695C3DB46ull;     // SET_VEHICLE_DOOR_SHUT
constexpr uint64_t kLidBroken = 0xFD52CBFD168644A9ull;   // _IS_VEHICLE_DOOR_BROKEN
constexpr uint64_t kHasDoor = 0x668E1BDBC2DA5019ull;     // does the vehicle have this door
constexpr uint64_t kBehindCar = 0x81289C2011ED8A5Dull;   // VI_GET_VEHICLE_FRONT_OR_REAR_POSITION(car, TRUE: rear): where the game's scripts stand people to use a trunk
::Vehicle g_trunkCar{};  // the car the player was last in
bool g_lidOpen = false;  // opened by us
}  // namespace

bool trunk(Trunk& out) {
    ::Ped me;
    ::Vehicle car;
    out = {};
    if (playerCar(me, car)) {
        if (g_lidOpen && !(car == g_trunkCar)) moveTrunk(false);  // (another car now)
        g_trunkCar = car;
    }
    car = g_trunkCar;
    if (!car.valid() || !ENTITY::DOES_ENTITY_EXIST(car)) return false;
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(car, FALSE);
    out.car = {at.x, at.y, at.z};
    out.heading = ENTITY::GET_ENTITY_HEADING(car);
    const float s = std::sin(out.heading), c = std::cos(out.heading);
    const auto ahead = [&](const Vector3& p) { return -(p.x - at.x) * s + (p.y - at.y) * c; };
    static const bool canAngle = nativeExists(kLidAngle), canShut = nativeExists(kLidShut), canBroken = nativeExists(kLidBroken),
                      canHas = nativeExists(kHasDoor), canBehind = nativeExists(kBehindCar);
    if (canAngle) out.open = vh::invoke<float>(kLidAngle, car, kBootDoor);
    // The lid's bone says where it is: ahead of the middle on a car with its engine in the back.
    const int bone = ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(car, static_cast<int>(joaat("boot")));
    const float lid = bone > 0 ? ahead(ENTITY::GET_WORLD_POSITION_OF_ENTITY_BONE(car, bone)) : 0;
    const bool door = canHas && vh::invoke<bool>(kHasDoor, car, kBootDoor);
    const bool broken = canBroken && vh::invoke<BOOL>(kLidBroken, car, kBootDoor) != FALSE;
    out.usable = canShut && (door || bone > 0) && lid <= 0.2f && !broken;
    // Where to stand: the game's own answer when it makes sense, else half a metre behind the model.
    const uint64_t model = vh::invoke<uint64_t>(kGetEntityModel, car);
    Position low, high;
    const float tail = modelBox(model, low, high) ? low.y : -2.4f;
    out.behind = {at.x + s * (0.6f - tail), at.y - c * (0.6f - tail), at.z};
    Vector3 theirs = vec(out.behind);
    if (canBehind) theirs = vh::invoke<Vector3>(kBehindCar, car, TRUE);
    const float back = -ahead(theirs), side = (theirs.x - at.x) * c + (theirs.y - at.y) * s;
    const bool sensible = back > -tail + 0.2f && back < -tail + 1.5f && std::fabs(side) < 0.6f;
    if (sensible) out.behind = {theirs.x, theirs.y, at.z};
    static uint64_t logged = 0;
    if (logged != model) {
        logged = model;
        char text[220];
        std::snprintf(text, sizeof text, "trunk: car %016llX: %s (door %d, lid bone %d, %.2f m ahead of the middle, broken %d); tail %.2f m behind, "
                      "the game's place %.2f m behind and %.2f m aside: %s", static_cast<unsigned long long>(model), out.usable ? "usable" : "NOT usable",
                      door, bone, lid, broken, -tail, back, side, !canBehind ? "not in this build" : sensible ? "used" : "not used");
        log(text);
    }
    return true;
}

void moveTrunk(bool open) {
    if (!g_trunkCar.valid() || !ENTITY::DOES_ENTITY_EXIST(g_trunkCar)) return;
    g_lidOpen = open;
    if (open) VEHICLE::SET_VEHICLE_DOOR_OPEN(g_trunkCar, kBootDoor, FALSE, FALSE);
    else VEHICLE::SET_VEHICLE_DOOR_SHUT(g_trunkCar, kBootDoor, FALSE);
}

void trunkBack() {
    if (g_lidOpen) moveTrunk(false);
}

void faceTowards(const PedHandle& ped, const Position& at, int ms) {
    ::Ped them;
    if (existing(ped, them)) TASK::TASK_TURN_PED_TO_FACE_COORD(them, vec(at), ms);
}

void placeInSeat(const PedHandle& ped, Seat seat) {
    ::Ped me, them;
    ::Vehicle car;
    if (playerCar(me, car) && existing(ped, them)) PED::SET_PED_INTO_VEHICLE(them, car, static_cast<int>(seat));
}

void leaveVehicle(const PedHandle& ped, bool immediately) {
    ::Ped them;
    if (!existing(ped, them) || !PED::IS_PED_SITTING_IN_ANY_VEHICLE(them)) return;
    const ::Vehicle car = PED::GET_VEHICLE_PED_IS_USING(them, FALSE);
    TASK::TASK_LEAVE_VEHICLE(them, car, immediately ? 16 : 0, ::Ped{}, 0, 0);
}

void holdPed(const PedHandle& ped, bool hold) {
    ::Ped them;
    if (existing(ped, them)) ENTITY::FREEZE_ENTITY_POSITION(them, hold ? TRUE : FALSE);
}

void useSeat(const PedHandle& ped, const Position& at, float radius, int ms) {
    ::Ped them;
    if (existing(ped, them))
        TASK::TASK_USE_NEAREST_SCENARIO_TO_COORD(them, vec(at), radius, ms, FALSE, FALSE, FALSE, FALSE);
}

bool usingSeat(const PedHandle& ped) {
    ::Ped them;
    return existing(ped, them) && PED::IS_PED_USING_ANY_SCENARIO(them, FALSE);
}

void startScenario(const PedHandle& ped, std::uint32_t scenario) {
    ::Ped them;
    if (!existing(ped, them)) return;
    TASK::CLEAR_PED_TASKS(them, TRUE, FALSE);
    TASK::TASK_START_SCENARIO_IN_PLACE_HASH(them, scenario, -1, TRUE, 0, ENTITY::GET_ENTITY_HEADING(them), FALSE);
}

bool inScenario(const PedHandle& ped) {
    ::Ped them;
    if (!existing(ped, them)) return false;
    return TASK::IS_PED_ACTIVE_IN_SCENARIO(them, FALSE) || TASK::IS_PED_EXITING_SCENARIO(them, FALSE);
}

void cutScenario(const PedHandle& ped) {
    // PCF_ForcePlayImmediateScenarioExitOnNextScriptCommand: number and name from the game's own list of ped flags (VISE's
    // docs/re-deep and the public hash lists). The next order then ends the scenario without its way out.
    constexpr int kLeaveAtOnce = 187;
    ::Ped them;
    if (!existing(ped, them)) return;
    PED::SET_PED_CONFIG_FLAG(them, kLeaveAtOnce, TRUE);
    TASK::CLEAR_PED_TASKS(them, TRUE, FALSE);
}

std::vector<HeldThing> inHands(const PedHandle& ped) {
    // VI_GET_ENTITY_IN_LEFT_HAND and VI_GET_ENTITY_IN_RIGHT_HAND
    constexpr uint64_t kLeft = 0xECDA45FE2912BC38ull, kRight = 0x562E4C2A72A20A2Full;
    static const bool can = nativeExists(kLeft) && nativeExists(kRight);
    std::vector<HeldThing> things;
    ::Ped them;
    if (!can || !existing(ped, them)) return things;
    for (const uint64_t hand : {kLeft, kRight}) {
        const Entity thing = vh::invoke<Entity>(hand, them);
        if (!thing.valid() || !ENTITY::DOES_ENTITY_EXIST(thing) || !ENTITY::IS_ENTITY_AN_OBJECT(thing)) continue;
        if (things.empty() || things[0].a != thing.a || things[0].b != thing.b) things.push_back({thing.a, thing.b});  // (a map: both hands)
    }
    return things;
}

void hideThing(const HeldThing& thing) {
    const ::Object object{thing.a, thing.b};
    if (object.valid() && ENTITY::DOES_ENTITY_EXIST(object)) ENTITY::SET_ENTITY_VISIBLE(object, FALSE);
}

void removeThing(const HeldThing& thing) {
    alignas(16) ::Object object{thing.a, thing.b};
    if (!object.valid() || !ENTITY::DOES_ENTITY_EXIST(object)) return;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(object, TRUE, TRUE);     // the game's own until now: only a script's can be deleted
    if (ENTITY::IS_ENTITY_ATTACHED(object)) PED::DETACH_CARRIABLE_ENTITY(object, FALSE, FALSE);
    OBJECT::DELETE_OBJECT(reinterpret_cast<Any>(&object));  // a pointer, as DELETE_ENTITY takes
}

void stopTasks(const PedHandle& ped) {
    ::Ped them;
    if (existing(ped, them)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(them, FALSE, FALSE);
}

GroupHandle groupPeds(const PedHandle* peds, int count) {
    ::Ped leader, other;
    if (count < 2 || !existing(peds[0], leader)) return {};
    const auto group = PED::CREATE_GROUP(0);
    if (!group.valid()) {
        log("the game would not make a ped group");
        return {};
    }
    PED::SET_PED_AS_GROUP_LEADER(leader, group, TRUE);
    for (int i = 1; i < count; i++)
        if (existing(peds[i], other)) PED::SET_PED_AS_GROUP_MEMBER(other, group);
    return {group.a, group.b};
}

void ungroup(GroupHandle handle) {
    const ::Entity group{handle.a, handle.b};
    if (group.valid()) PED::REMOVE_GROUP(group);
}

void releaseFollower(const PedHandle& ped, const PedHandle& leader) {
    ::Ped them, first;
    releasePed(ped);
    if (existing(ped, them) && existing(leader, first)) TASK::TASK_GO_TO_ENTITY(them, first, -1, 1.2f, 1.0f);
}

// ---- Money -------------------------------------------------------------------------------
// ViceHook's moneyGet and moneyAdd (cash since 0.14.0, BuckMe since 0.19.0): real payments of the game's own, never a
// changed number. What is owed, and when it is paid, is in payments.cpp.
namespace {
using MoneyGet = int64_t (*)(int);
using MoneyAdd = BOOL (*)(int, int64_t);
constexpr int kWallet = 0, kChecking = 2;  // VH_MONEY_WALLET, VH_MONEY_CHECKING

template <class F>
F hookCall(const char* name) {
    const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    return hook ? reinterpret_cast<F>(GetProcAddress(hook, name)) : nullptr;
}
MoneyGet moneyGetter() {
    static const auto f = hookCall<MoneyGet>("moneyGet");
    return f;
}
MoneyAdd moneyAdder() {
    static const auto f = hookCall<MoneyAdd>("moneyAdd");
    return f;
}

bool canPay() {
    static const auto feature = hookCall<int (*)(const char*)>("getHookFeature");
    const char* why = !moneyGetter() || !moneyAdder() ? "this ViceHook has no payments (0.19.0 or newer needed)"
                      : feature && feature("moneyAdd") == 0 ? "ViceHook can't pay in this version of the game"
                                                            : nullptr;
    static const char* said = "";
    if (why != said) log(why ? std::string("money: no payments: ") + why : "money: payments are on, through ViceHook");
    said = why;
    return !why;
}
}  // namespace

long long balance(Account account) {
    return moneyGetter() ? moneyGetter()(account == Account::Cash ? kWallet : kChecking) : -1;
}

bool deposit(Account account, long long dollars) {
    return moneyAdder() && moneyAdder()(account == Account::Cash ? kWallet : kChecking, dollars) != FALSE;
}

bool payPlayer(Account account, long long dollars) {
    if (dollars <= 0) return true;
    if (!canPay()) return false;
    payments::owe(account, dollars);
    return true;
}

void paymentsTick() {
    Ped me;
    if (player(me) && !ENTITY::IS_ENTITY_DEAD(me)) payments::update();
}

void releasePed(const PedHandle& ped) {
    ::Ped them;
    if (!existing(ped, them)) return;
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(them, FALSE);
    PED::SET_PED_RELATIONSHIP_GROUP_HASH(them, ped.originalGroup);
    // Someone still in the car is left to get out; anyone else strolls off.
    // KEEP_TASK: the stroll outlasts being let go, rather than the ambient AI picking something (the car) at once.
    if (!PED::IS_PED_IN_ANY_VEHICLE(them, FALSE, FALSE, FALSE)) {
        TASK::TASK_WANDER_STANDARD(them, 10.0f, 10);
        PED::SET_PED_KEEP_TASK(them, TRUE);
    }
    ENTITY::SET_PED_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&them));  // a pointer, as DELETE_ENTITY takes
}

bool playerDead() {
    ::Ped me;
    return player(me) && ENTITY::IS_ENTITY_DEAD(me);
}

int wantedLevel() {
    ::Ped me;
    return player(me) ? PLAYER::GET_PLAYER_WANTED_LEVEL(me) : 0;
}

// A health value as 0..1: GTA VI gives 0..1, GTA V gave 0..1000 (engine down to -4000).
float unitHealth(float v) { return std::clamp(v > 1.5f ? v / 1000 : v, 0.0f, 1.0f); }

// Does CAR have door DOOR (0 front left, 1 front right, 2 rear left, 3 rear right, 4 bonnet, 5 boot)? Unnamed in the SDK;
// what it does is from VISE's vehicle-physics-controls-1.0.2.1.md. GET_NUMBER_OF_VEHICLE_DOORS won't do: it counts the
// bonnet and the boot too.
constexpr uint64_t kDoesVehicleHaveDoor = 0x668E1BDBC2DA5019ull;
constexpr float kCompanionRange = 15;  // metres: the other lead this close to the car is along with the player

// The side doors CAR's model has bones for: bits as VehicleStatus::doorBones. The names are the ones GTA VI's models use
// (vans' sliding doors are the middle ones). A missing bone is -1; 0 is the root, never a door.
unsigned doorBones(::Vehicle car) {
    static constexpr std::pair<uint32_t, unsigned> kBones[] = {
        {joaat("door_dside_f"), 1},  {joaat("door_pside_f"), 2},  {joaat("door_dside_r"), 4},   {joaat("door_pside_r"), 8},
        {joaat("door_dside_m"), 16}, {joaat("door_pside_m"), 16}, {joaat("door_dside_m1"), 16}, {joaat("door_pside_m1"), 16},
        {joaat("door_dside_m2"), 16}, {joaat("door_pside_m2"), 16}};
    unsigned out = 0;
    for (const auto& [name, bit] : kBones)
        if (ENTITY::GET_ENTITY_BONE_INDEX_BY_NAME(car, static_cast<int>(name)) > 0) out |= bit;
    return out;
}

// The other lead (Lucia while playing Jason, and the other way round), alive and within RANGE of AT.
bool companionNear(const ::Vector3& at, float range) {
    const ::Ped them = PLAYER::VI_GET_SECONDARY_PLAYER_PED();
    ::Ped me;
    if (!them.valid() || !ENTITY::DOES_ENTITY_EXIST(them) || ENTITY::IS_ENTITY_DEAD(them)) return false;
    if (player(me) && them == me) return false;
    const ::Vector3 p = ENTITY::GET_ENTITY_COORDS(them, FALSE);
    const float x = p.x - at.x, y = p.y - at.y, z = p.z - at.z;
    return x * x + y * y + z * z < range * range;
}

bool vehicleStatus(VehicleStatus& out) {
    ::Ped me;
    ::Vehicle car;
    if (!playerCar(me, car)) return false;
    out.model = vh::invoke<uint64_t>(kGetEntityModel, car);
    out.passengerSeats = VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(car);
    const int most = ENTITY::GET_ENTITY_MAX_HEALTH(car, FALSE);
    const int now = ENTITY::GET_ENTITY_HEALTH(car);
    // A car being driven has health left, so 0 means the game didn't say.
    out.health = most > 0 && now > 0 && now < most ? static_cast<float>(now) / static_cast<float>(most) : 1;
    const float body = unitHealth(VEHICLE::GET_VEHICLE_BODY_HEALTH(car));
    if (body > 0 && body < out.health) out.health = body;
    out.sideDoors = 0;
    for (int door = 0; door < 4; door++)
        if (vh::invoke<bool>(kDoesVehicleHaveDoor, car, door)) out.sideDoors |= 1u << door;
    out.doorBones = doorBones(car);
    out.doorCount = VEHICLE::GET_NUMBER_OF_VEHICLE_DOORS(car);
    out.driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1) == me;
    out.companion = companionNear(ENTITY::GET_ENTITY_COORDS(car, FALSE), kCompanionRange);
    out.seatTaken = false;
    for (int seat = 0; seat < std::min(out.passengerSeats, 16) && !out.seatTaken; seat++) {
        const ::Ped there = VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, seat);
        out.seatTaken = there.valid() && there != me && ENTITY::DOES_ENTITY_EXIST(there) && !ENTITY::IS_ENTITY_DEAD(there);
    }
    return true;
}

bool carCollision(Collision& out) {
    ::Ped me;
    ::Vehicle car;
    if (!playerCar(me, car)) return false;
    out.collided = vh::invoke<BOOL>(0x38B06F0020E78AE1ull, car) != FALSE;        // HAS_ENTITY_COLLIDED_WITH_ANYTHING
    out.intensity = vh::invoke<float>(0x9DDC7D7B92A7E980ull, car);                // _GET_COLLISION_INTENSITY
    out.byVehicle = vh::invoke<BOOL>(0x219A3BDC96A283D9ull, car) != FALSE;        // ..._DAMAGED_BY_ANY_VEHICLE
    out.byObject = vh::invoke<BOOL>(0x7F32DC598C4489C7ull, car) != FALSE;         // ..._DAMAGED_BY_ANY_OBJECT
    out.byPed = vh::invoke<BOOL>(0xD2AD278166CB163Bull, car) != FALSE;            // ..._DAMAGED_BY_ANY_PED
    if (out.byVehicle || out.byObject || out.byPed) vh::invoke<void>(0xB23102F044E65382ull, car);  // CLEAR_ENTITY_LAST_DAMAGE_ENTITY
    if (!std::isfinite(out.intensity)) out.intensity = 0;
    return true;
}

bool carCondition(CarCondition& out) {
    ::Ped me;
    ::Vehicle car;
    if (!playerCar(me, car)) return false;
    out.body = unitHealth(VEHICLE::GET_VEHICLE_BODY_HEALTH(car));
    out.engine = unitHealth(VEHICLE::GET_VEHICLE_ENGINE_HEALTH(car));
    const float dirt = vh::invoke<float>(0x08DEC77710F86AAAull, car);  // GET_VEHICLE_DIRT_LEVEL
    out.dirt = std::clamp(dirt > 1.5f ? dirt / 15 : dirt, 0.0f, 1.0f);  // 0..1 in GTA VI, 0..15 in GTA V
    return true;
}

// ---- What a car costs ----
// The game's price list, found by its address in this one build (the tables'
// layout is from github.com/letilav0/VISE, MIT). Every read goes through ReadProcessMemory, so a wrong address reads as
// nothing instead of a crash. For another build: find kPriceList again.
namespace {
constexpr uint32_t kPriceBuild = 1794606036;    // game 1.0.2.1
constexpr uint64_t kPriceList = 0xABB9AA8;      // from the game's base: where the list's address is
constexpr uint32_t kBuying = 0x30, kBuyingMore = 0x48;  // its tables of what things are sold for
constexpr uint32_t kCostBuy = 0xC96FEC6Bu, kCash = 0x7C407083u;  // cost_shop_default, currency_cash
constexpr uint64_t kVehicleVariant = 0xDE8970004F3DF5DEull;  // (vehicle) -> int, 0: none
constexpr uint64_t kVariantItem = 0x3B68CCEB6494CEB8ull;     // (variant) -> its id in the list, -1: none

template <class T>
T memoryAt(uint64_t from) {
    T v{};
    SIZE_T got = 0;
    if (from < 0x10000 || from > 0x7FFFFFFEFFFFull) return v;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(from), &v, sizeof v, &got) && got == sizeof v ? v : T{};
}

// A table: records of 0x28 bytes sorted by id, their count 8 bytes after their address. 0: not in it.
uint64_t priceRecord(uint64_t table, uint32_t item) {
    const uint64_t records = memoryAt<uint64_t>(table);
    const uint32_t count = memoryAt<uint16_t>(table + 8);
    uint32_t lo = 0, hi = count;
    while (lo < hi) {
        const uint32_t mid = (lo + hi) / 2;
        if (memoryAt<uint32_t>(records + mid * 0x28ull) < item) lo = mid + 1;
        else hi = mid;
    }
    const uint64_t record = records + lo * 0x28ull;
    return lo < count && memoryAt<uint32_t>(record) == item ? record : 0;
}

int buyPrice(uint32_t item) {  // -1: none
    const uint64_t list = memoryAt<uint64_t>(reinterpret_cast<uint64_t>(getGameBase()) + kPriceList);
    if (!list) return -1;
    uint64_t record = priceRecord(list + kBuying, item);
    if (!record) record = priceRecord(list + kBuyingMore, item);
    if (!record) return -1;
    const uint64_t costs = memoryAt<uint64_t>(record + 0x18);
    const int count = std::min<int>(memoryAt<uint16_t>(record + 0x20), 32);
    for (int i = 0; i < count; i++) {
        const uint64_t cost = costs + i * 0x30ull, parts = memoryAt<uint64_t>(cost + 0x10);
        if (memoryAt<uint32_t>(cost) != kCostBuy) continue;
        const int n = std::min<int>(memoryAt<uint16_t>(cost + 0x18), 8);
        for (int k = 0; k < n; k++)
            if (memoryAt<uint32_t>(parts + k * 8ull) == kCash) return static_cast<int>(std::min(memoryAt<uint32_t>(parts + k * 8ull + 4), 1000000000u));
    }
    return -1;
}
}  // namespace

bool carPricesKnown() { return getGameVersion() == kPriceBuild; }

bool carPrice(CarPrice& out) {
    ::Ped me;
    ::Vehicle car;
    if (!carPricesKnown() || !playerCar(me, car)) return false;
    static int lastVariant = 0;  // the last car looked up: asked for every frame while the app is open
    static CarPrice last;
    static ULONGLONG lookedAt = 0;
    const int variant = vh::invoke<int>(kVehicleVariant, car);
    if (!variant) return false;
    // A price doesn't change; one that wasn't there is looked for again, as the list may still have been loading.
    if (variant != lastVariant || (last.dollars < 0 && GetTickCount64() - lookedAt > 2000)) {
        lastVariant = variant;
        lookedAt = GetTickCount64();
        last = CarPrice{};
        last.item = vh::invoke<uint32_t>(kVariantItem, variant);
        if (last.item != 0xFFFFFFFFu) last.dollars = buyPrice(last.item);
    }
    out = last;
    return last.dollars >= 0;
}

bool deadBodyAboard() {
    ::Ped me;
    ::Vehicle car;
    if (!playerCar(me, car)) return false;
    for (int seat = 0; seat < 3; seat++) {
        const ::Ped there = VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, seat);
        if (there.valid() && ENTITY::DOES_ENTITY_EXIST(there) && ENTITY::IS_ENTITY_DEAD(there)) return true;
    }
    return false;
}

void closePassengerDoors() {
    ::Ped me;
    ::Vehicle car;
    if (!playerCar(me, car)) return;
    for (int door = 1; door <= 3; door++) VEHICLE::SET_VEHICLE_DOOR_SHUT(car, door, FALSE);
}

int addPedBlip(const PedHandle& ped) {
    ::Ped them;
    if (!existing(ped, them)) return 0;
    // The game's own call passes 64-bit values here, so the raw native is used rather than the 32-bit wrapper.
    return vh::invoke<int>(0x2591839EDC08B3D0ull, static_cast<Any>(kPassengerBlipStyle), them,
                           static_cast<Any>(kPassengerBlipParam), 0, ::Vector3{}, TRUE);
}

void removeBlip(int blip) {
    uint64_t cell = static_cast<uint32_t>(blip);
    HUD::REMOVE_BLIP(reinterpret_cast<Any>(&cell));
}


void log(const std::string& text) { logLine(("RydeMeEscort: " + text).c_str()); }

bool nextInput(Input& out) {
    if (g_inputs.empty()) return false;
    out = g_inputs.front();
    g_inputs.pop_front();
    return true;
}

// The pad buttons and keys the open app takes from the game (see game.h).
constexpr WORD kPadNavButtons = 0x0001 | 0x0002 | 0x0004 | 0x0008 | 0x1000 | 0x2000;  // XINPUT_GAMEPAD_ d-pad, A, B

// ViceHook 0.31.0's holdGamePad: like blockGameInput for the buttons named, and one that was down stays kept from the
// game until it is let go, even over a hitch that ends blockGameInput's block. Null on an older ViceHook.
using HoldGamePad = BOOL (*)(HMODULE, const char*, uint32_t);
HoldGamePad holdPad() {
    static const HoldGamePad hold = [] {
        const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
        return hook ? reinterpret_cast<HoldGamePad>(GetProcAddress(hook, "holdGamePad")) : nullptr;
    }();
    return hold;
}

// Said as the app opens: what a press that still reaches the game depends on.
void logPadSetup() {
    const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    const auto kindOf = hook ? reinterpret_cast<int (*)()>(GetProcAddress(hook, "getPadKind")) : nullptr;
    const int kind = kindOf ? kindOf() : 0;
    log(std::string("phone app: pad: ") + (kind == 1 ? "Xbox (XInput)" : kind == 2 ? "PlayStation" : kind == 3 ? "other (SDL)" : "none seen") +
        ", SDL3.dll " + (GetModuleHandleW(L"SDL3.dll") ? "loaded" : "not loaded") + ", holdGamePad " + (holdPad() ? "there" : "not there"));
}

void phoneAppCapture(bool on) {
    static bool lingering = false;  // closed, but a navigation button may still be held: kept from the game until let go
    runner_keys::refresh();
    {  // VODKA's handbrake key is the pad's A for the driver of a vehicle
        ::Ped me;
        ::Vehicle car;
        runner_keys::g_driver = playerCar(me, car) && VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1) == me;
    }
    if (on != g_appOpen) g_focusHold.reset();
    if (on && !g_appOpen) logPadSetup();
    if (on != g_appOpen) log(on ? "phone app: opened: the phone's keys and buttons are the app's" : "phone app: closed");
    g_appOpen = on;
    const std::vector<int> keys = runner_keys::all();
    if (on) {
        lingering = true;
    } else if (lingering) {
        VhPad pad{};
        bool held = getPadState(&pad) && (pad.buttons & kPadNavButtons) != 0;
        for (const int k : keys) held = held || (GetAsyncKeyState(k) & 0x8000) != 0;
        lingering = held;
    }
    if (!on && !lingering) return;
    blockGameInput(VH_BLOCK_PAD_NAV);
    if (holdPad()) holdPad()(g_module, "RydeMe Escort", kPadNavButtons);
    for (const int k : keys) blockGameKey(k);
}

void captureKeyboard() {
    g_captureNext = true;
    blockGameInput(VH_BLOCK_KEYBOARD);
    g_guard.keepAll(GetTickCount64());
}

Read readFile(const char* file, std::string& content) {
    content.clear();
    const std::wstring path = modPath(file);
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES ? Read::Missing : Read::Failed;
    char chunk[4096];
    size_t n;
    while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0) content.append(chunk, n);
    const bool ok = !std::ferror(f);
    std::fclose(f);
    return ok ? Read::Ok : Read::Failed;
}

// Written beside the file and renamed over it, so a crash never leaves half a file.
bool writeFile(const char* file, const std::string& content) {
    const std::wstring path = modPath(file), temp = path + L".tmp";
    FILE* f = _wfopen(temp.c_str(), L"wb");
    if (!f) return false;
    const bool written = std::fwrite(content.data(), 1, content.size(), f) == content.size();
    if (std::fclose(f) != 0 || !written) return false;
    return MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

void deleteFile(const char* file) {
    if (!DeleteFileW(modPath(file).c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND)
        log(std::string("could not delete ") + file + " (error " + std::to_string(GetLastError()) + ")");
}

bool appendFile(const char* file, const std::string& text, const std::string& header) {
    const std::wstring path = modPath(file);
    const bool fresh = GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
    FILE* f = _wfopen(path.c_str(), L"ab");
    if (!f) return false;
    const std::string all = (fresh ? header : std::string()) + text;
    const bool written = std::fwrite(all.data(), 1, all.size(), f) == all.size();
    return std::fclose(f) == 0 && written;
}

// ViceHook's own notification: a message in the corner for a few seconds, up to five stacked. Any thread.
void notify(const std::string& text) { showNotification(text.c_str()); }

}  // namespace game
