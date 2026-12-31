// Which of the game window's key messages are kept from the game while a text box of ours is open.
// ViceHook's blockGameInput hides keys from GetAsyncKeyState. Native builds of the game (larp.exe with the game in it)
// also count the presses their window hears of (WM_KEYDOWN), so every typed key was still a tap in the game.
// The script thread says what to keep, the window's thread asks. A keep lapses by itself when it isn't renewed.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

class KeyGuard {
public:
    // ms. The window can hear of a press a little after we saw it (the Esc that closed the box), hence longer than a frame.
    static constexpr std::uint64_t kLasts = 500;

    // Script thread, every frame.
    void keepAll(std::uint64_t now) { allUntil_ = now + kLasts; }
    void keep(int vk, std::uint64_t now) {
        if (vk > 0 && vk < 256) until_[vk] = now + kLasts;
    }
    // Whether a message may still have to be kept: a keep is running.
    bool active(std::uint64_t now) const {
        if (now < allUntil_) return true;
        for (const auto& u : until_)
            if (now < u) return true;
        return false;
    }

    // Window's thread: true to keep the message from the game. A repeat and the release go where the press went, so a key
    // held since before the typing isn't left stuck in the game.
    bool down(int vk, bool repeat, std::uint64_t now) {
        if (vk <= 0 || vk > 255) return false;
        if (!repeat) kept_[vk] = now < allUntil_ || now < until_[vk];
        return kept_[vk];
    }
    // TAKEN: the message is handed out now, not only looked at (PeekMessage without removing it).
    bool up(int vk, bool taken = true) {
        if (vk <= 0 || vk > 255) return false;
        return taken ? kept_[vk].exchange(false) : kept_[vk].load();
    }
    bool character(std::uint64_t now) const { return now < allUntil_; }
    void lostFocus() {  // the releases go to another window
        for (auto& k : kept_) k = false;
    }

private:
    std::atomic<std::uint64_t> allUntil_{0};
    std::array<std::atomic<std::uint64_t>, 256> until_{};
    std::array<std::atomic<bool>, 256> kept_{};  // the press was kept
};
