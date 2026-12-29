// Notification sounds: our own WAVs, embedded in the plugin and played through ViceHook's audioPlay (Windows' XAudio2,
// not the game's mixer), like a phone's notification. No game sound is used: no named native plays a general sound
// effect (project notes). audioPlay reads files, so each WAV is written once to %TEMP%\RydeMeEscort. Sounds can
// overlap, and each plays at SoundVolume.
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game.h"
#include "sounds/rydeme_log_off.h"
#include "sounds/rydeme_log_on.h"
#include "sounds/rydeme_pickup.h"
#include "sounds/rydeme_request.h"
#include "sounds/rydeme_ryde_accepted.h"
#include "sounds/rydeme_ride_complete.h"

namespace {

// Each WAV by game::Sound, and where it was written.
struct Clip { const unsigned char* wav; std::size_t size; const wchar_t* name; std::wstring path; };
Clip g_clips[] = {{kRideRequestWav, sizeof kRideRequestWav, L"rydeme_request.wav", {}},
                  {kLogOnWav, sizeof kLogOnWav, L"rydeme_log_on.wav", {}},
                  {kLogOffWav, sizeof kLogOffWav, L"rydeme_log_off.wav", {}},
                  {kPickupWav, sizeof kPickupWav, L"rydeme_pickup.wav", {}},
                  {kRideCompleteWav, sizeof kRideCompleteWav, L"rydeme_ride_complete.wav", {}},
                  {kRydeAcceptedWav, sizeof kRydeAcceptedWav, L"rydeme_ryde_accepted.wav", {}}};
float g_volume = 0.5f;
bool g_written = false;
std::vector<int> g_playing;  // audioPlay ids, to stop them all on unload

using Play = int (*)(const wchar_t*, float, BOOL);
using Stop = BOOL (*)(int);
using Error = int (*)(char*, int);
template <typename F>
F hookExport(const char* name) {
    const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    return hook ? reinterpret_cast<F>(GetProcAddress(hook, name)) : nullptr;
}

// Writes DATA to PATH unless that very sound is already there (a changed one can have the old one's size). False if it
// can't.
bool writeOnce(const std::wstring& path, const unsigned char* data, std::size_t size) {
    if (std::FILE* old = _wfopen(path.c_str(), L"rb")) {
        std::vector<unsigned char> there(size + 1);  // one more, to notice a longer file
        const bool same = std::fread(there.data(), 1, there.size(), old) == size && std::memcmp(there.data(), data, size) == 0;
        std::fclose(old);
        if (same) return true;
    }
    std::FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    const bool ok = std::fwrite(data, 1, size, f) == size;
    std::fclose(f);
    return ok;
}

void writeClips() {
    if (g_written) return;
    g_written = true;
    wchar_t temp[MAX_PATH];
    const DWORD n = GetTempPathW(MAX_PATH, temp);
    if (n == 0 || n >= MAX_PATH) return game::log("sound: no temp folder for the notification sounds");
    const std::wstring folder = std::wstring(temp) + L"RydeMeEscort\\";
    CreateDirectoryW(folder.c_str(), nullptr);
    for (Clip& c : g_clips) {
        const std::wstring path = folder + c.name;
        if (writeOnce(path, c.wav, c.size)) c.path = path;
        else game::log("sound: could not write a notification sound to the temp folder");
    }
}

}  // namespace

namespace game {

void setSoundVolume(int percent) {
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    g_volume = static_cast<float>(percent) / 100;
    writeClips();
}

void playSound(Sound sound) {
    const auto i = static_cast<std::size_t>(sound);
    if (i >= sizeof g_clips / sizeof g_clips[0] || g_volume <= 0) return;
    writeClips();
    if (g_clips[i].path.empty()) return;
    static const Play play = hookExport<Play>("audioPlay");
    if (!play) return log("sound: this ViceHook has no audioPlay (0.14.0 or newer needed)");
    const int id = play(g_clips[i].path.c_str(), g_volume, FALSE);
    if (id > 0) {
        if (g_playing.size() >= 16) g_playing.erase(g_playing.begin());  // long finished by now
        g_playing.push_back(id);
    } else if (static const Error error = hookExport<Error>("audioError"); error) {
        char why[200] = {};
        error(why, sizeof why);
        log(std::string("sound: audioPlay failed: ") + why);
    }
}

void stopSounds() {
    static const Stop stop = hookExport<Stop>("audioStop");
    if (stop)
        for (const int id : g_playing) stop(id);
    g_playing.clear();
}

}  // namespace game
