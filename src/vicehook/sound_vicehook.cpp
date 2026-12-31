// Notification sounds: our own WAVs, embedded in the plugin and played through ViceHook's audioPlay (Windows' XAudio2,
// not the game's mixer), like a phone's notification. No game sound is used: no named native plays a general sound
// effect (project notes). audioPlay reads files, so each WAV is written once to %TEMP%\RydeMeEscort. Sounds can
// overlap, and each plays at SoundVolume, those of a Ryder's own phone at
// kPhoneVolume or kWallaVolume and from where they sit (audioPlayAt: quieter with distance from the camera, no left or right).
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game.h"
#include "types.h"
#include "sounds/rydeme_call_dial.h"
#include "sounds/rydeme_call_end.h"
#include "sounds/rydeme_call_ringback.h"
#include "sounds/rydeme_log_off.h"
#include "sounds/rydeme_log_on.h"
#include "sounds/rydeme_pickup.h"
#include "sounds/rydeme_request.h"
#include "sounds/rydeme_ryde_accepted.h"
#include "sounds/rydeme_ride_complete.h"
#include "sounds/ringtones.h"
#include "sounds/walla.h"
#include "walla.h"

namespace {

// Each WAV by game::Sound, and where it was written.
struct Clip { const unsigned char* wav; std::size_t size; const wchar_t* name; std::wstring path; int repeats = 1; int playing = 0; };  // playing: its last audioPlay id
Clip g_clips[] = {{kRideRequestWav, sizeof kRideRequestWav, L"rydeme_request.wav", {}},
                  {kLogOnWav, sizeof kLogOnWav, L"rydeme_log_on.wav", {}},
                  {kLogOffWav, sizeof kLogOffWav, L"rydeme_log_off.wav", {}},
                  {kPickupWav, sizeof kPickupWav, L"rydeme_pickup.wav", {}},
                  {kRideCompleteWav, sizeof kRideCompleteWav, L"rydeme_ride_complete.wav", {}},
                  {kRydeAcceptedWav, sizeof kRydeAcceptedWav, L"rydeme_ryde_accepted.wav", {}},
                  {kCallDialWav, sizeof kCallDialWav, L"rydeme_call_dial.wav", {}},
                  {kCallRingbackWav, sizeof kCallRingbackWav, L"rydeme_call_ringback.wav", {}},
                  {kCallEndWav, sizeof kCallEndWav, L"rydeme_call_end.wav", {}},
                  // One repeat of each is embedded; the file has five, so that one never answered falls silent by itself.
#define RINGTONE(name) {kRingtone_##name, sizeof kRingtone_##name, L"ringtone_" L###name L".wav", {}, 5}
                  RINGTONE(ring_ee_ding_ding),
                  RINGTONE(knock_knock),
                  RINGTONE(skipping_stone),
                  RINGTONE(doorstep),
                  RINGTONE(ting_a_ling),
                  RINGTONE(three_drops),
                  RINGTONE(front_desk),
                  RINGTONE(snow_globe),
                  RINGTONE(field_guide),
                  RINGTONE(world_atlas),
                  RINGTONE(planetarium),
                  RINGTONE(rainforest_wing)};
#undef RINGTONE
static_assert(sizeof g_clips / sizeof *g_clips == static_cast<std::size_t>(game::Sound::Ringtone) + game::kRingtones);
float g_volume = 0.5f;
constexpr float kPhoneVolume = 0.6f, kWallaVolume = 0.5f;  // a Ryder's phone: ringing, keys, ringback and the beep; the other end's voice
bool g_written = false;
std::wstring g_folder;  // where the clips are
constexpr float kPhoneRange = 25;  // m from the camera: a Ryder's phone is silent there, in a straight line from full at 0
Vector3 g_phoneAt{};
std::vector<int> g_atPhone;  // audioPlay ids of the sounds that move with it
int g_walla = 0;        // the last phrase's audioPlay id
std::vector<int> g_playing;  // audioPlay ids, to stop them all on unload

using Play = int (*)(const wchar_t*, float, BOOL);
using PlayAt = int (*)(const wchar_t*, Vector3, float, float, BOOL);
using Move = BOOL (*)(int, Vector3);  // ViceHook 0.16.0
using Stop = BOOL (*)(int);
using Error = int (*)(char*, int);
template <typename F>
F hookExport(const char* name) {
    const HMODULE hook = GetModuleHandleW(L"ViceHook.dll");
    return hook ? reinterpret_cast<F>(GetProcAddress(hook, name)) : nullptr;
}

// Plays the file, a Ryder's phone's from where that is (an older ViceHook that can't move a sound: as any other). 0: it can't.
int playFile(const std::wstring& path, float volume, bool phone) {
    static const Play play = hookExport<Play>("audioPlay");
    static const PlayAt playAt = hookExport<PlayAt>("audioPlayAt");
    static const Move move = hookExport<Move>("audioMove");
    if (!play) return game::log("sound: this ViceHook has no audioPlay (0.14.0 or newer needed)"), 0;
    const bool placed = phone && playAt && move;
    const int id = placed ? playAt(path.c_str(), g_phoneAt, kPhoneRange, volume, FALSE) : play(path.c_str(), volume, FALSE);
    if (id <= 0) {
        if (static const Error error = hookExport<Error>("audioError"); error) {
            char why[200] = {};
            error(why, sizeof why);
            game::log(std::string("sound: audioPlay failed: ") + why);
        }
        return 0;
    }
    const auto note = [id](std::vector<int>& ids, std::size_t most) {
        if (ids.size() >= most) ids.erase(ids.begin());  // long finished by now
        ids.push_back(id);
    };
    note(g_playing, 16);
    if (placed) note(g_atPhone, 6);
    return id;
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

// WAV with its sound REPEATS times over. Ours all have the plain 44-byte header, the sizes at 4 and 40. Some have a chunk
// of other data after the sound: it is left out, as counted in with the sound it would be heard, as static at the end.
std::vector<unsigned char> repeated(const unsigned char* wav, std::size_t size, int repeats) {
    constexpr std::size_t kHeader = 44;
    std::uint32_t sound = 0;
    std::memcpy(&sound, wav + 40, 4);
    const unsigned char* const end = wav + std::min<std::size_t>(size, kHeader + sound);
    std::vector<unsigned char> out(wav, end);
    for (int i = 1; i < repeats; i++) out.insert(out.end(), wav + kHeader, end);
    const auto put = [&](std::size_t at, std::size_t v) {
        const auto n = static_cast<std::uint32_t>(v);
        std::memcpy(&out[at], &n, 4);
    };
    put(4, out.size() - 8);
    put(40, out.size() - kHeader);
    return out;
}

// A phrase of the other end's voice as a WAV. It is embedded at a low rate, as its highs are soft; here at three times that,
// with the values between worked out (windowed sinc) so that no player has to do it roughly.
std::vector<unsigned char> phraseWav(const short* sound, int samples) {
    constexpr int kTimes = 3, kReach = 12;
    constexpr double kPi = 3.14159265358979323846;
    double weight[kTimes][2 * kReach];
    for (int p = 0; p < kTimes; p++)
        for (int k = 0; k < 2 * kReach; k++) {
            const double x = k - kReach + 1 - static_cast<double>(p) / kTimes;
            weight[p][k] = (x == 0 ? 1 : std::sin(kPi * x) / (kPi * x)) * (0.5 + 0.5 * std::cos(kPi * x / kReach));
        }
    std::vector<short> out(static_cast<std::size_t>(samples) * kTimes);
    for (int i = 0; i < samples * kTimes; i++) {
        double v = 0;
        for (int k = 0; k < 2 * kReach; k++) {
            const int from = i / kTimes + k - kReach + 1;
            if (from >= 0 && from < samples) v += sound[from] * weight[i % kTimes][k];
        }
        out[static_cast<std::size_t>(i)] = static_cast<short>(std::lround(std::max(-32768.0, std::min(32767.0, v))));
    }
    const auto bytes = static_cast<std::uint32_t>(out.size() * 2);
    std::vector<unsigned char> wav(44 + bytes);
    const auto put = [&](std::size_t at, const void* from, std::size_t n) { std::memcpy(&wav[at], from, n); };
    const auto u32 = [&](std::size_t at, std::uint32_t v) { put(at, &v, 4); };
    put(0, "RIFF", 4), u32(4, 36 + bytes), put(8, "WAVEfmt ", 8), u32(16, 16);
    u32(20, 0x00010001);  // PCM, one channel
    u32(24, kWallaRate * kTimes), u32(28, kWallaRate * kTimes * 2);
    u32(32, 0x00100002);  // 2 bytes a frame, 16 bits
    put(36, "data", 4), u32(40, bytes), put(44, out.data(), bytes);
    return wav;
}

void writeClips() {
    if (g_written) return;
    g_written = true;
    wchar_t temp[MAX_PATH];
    const DWORD n = GetTempPathW(MAX_PATH, temp);
    if (n == 0 || n >= MAX_PATH) return game::log("sound: no temp folder for the notification sounds");
    const std::wstring folder = std::wstring(temp) + L"RydeMeEscort\\";
    CreateDirectoryW(folder.c_str(), nullptr);
    g_folder = folder;
    for (Clip& c : g_clips) {
        const std::wstring path = folder + c.name;
        const auto whole = repeated(c.wav, c.size, c.repeats);
        if (writeOnce(path, whole.data(), whole.size())) c.path = path;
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
    const float volume = sound >= Sound::CallDial ? kPhoneVolume : g_volume;
    const auto i = static_cast<std::size_t>(sound);
    if (i >= sizeof g_clips / sizeof g_clips[0] || volume <= 0) return;
    writeClips();
    if (g_clips[i].path.empty()) return;
    if (const int id = playFile(g_clips[i].path, volume, sound >= Sound::CallDial)) g_clips[i].playing = id;
}

void phoneSoundsAt(const Position& at) {
    static const Move move = hookExport<Move>("audioMove");
    g_phoneAt = {at.x, at.y, at.z};
    if (move)
        for (const int id : g_atPhone) move(id, g_phoneAt);  // (nothing happens to one that is over)
}

void stopSound(Sound sound) {
    static const Stop stop = hookExport<Stop>("audioStop");
    const auto i = static_cast<std::size_t>(sound);
    if (i >= sizeof g_clips / sizeof g_clips[0] || !g_clips[i].playing) return;
    if (stop) stop(g_clips[i].playing);  // (nothing happens to one that is over)
    g_clips[i].playing = 0;
}

void playWalla(int phrase) {
    if (phrase < 0 || phrase >= walla::kPhrases) return;
    writeClips();
    if (g_folder.empty()) return;
    const short* sound = kWalla;
    for (int i = 0; i < phrase; i++) sound += walla::kPhrase[i].samples;
    const std::wstring path = g_folder + L"walla_" + std::to_wstring(phrase) + L".wav";
    const auto wav = phraseWav(sound, walla::kPhrase[phrase].samples);
    if (!writeOnce(path, wav.data(), wav.size())) return;
    g_walla = playFile(path, kWallaVolume, true);
}

void stopWalla() {
    static const Stop stop = hookExport<Stop>("audioStop");
    if (stop && g_walla > 0) stop(g_walla);
    g_walla = 0;
}

void stopSounds() {
    static const Stop stop = hookExport<Stop>("audioStop");
    if (stop)
        for (const int id : g_playing) stop(id);
    g_playing.clear();
    g_atPhone.clear();
}

}  // namespace game
