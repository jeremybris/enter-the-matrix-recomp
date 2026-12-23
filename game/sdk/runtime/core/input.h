#pragma once
#include <atomic>
#include <cstdint>

namespace input {

// the console controller's report, analog buttons are 0-255
struct Pad {
    bool connected = false;
    uint16_t buttons = 0;  // dpad up/down/left/right, start, back, left thumb, right thumb
    uint8_t analog[8] = {};  // A B X Y black white left trigger right trigger
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;
};

void Init();  // window thread, before boot; the game code window starts it earlier
#ifndef _WIN32
void Plug(uint32_t id, bool in);  // LOCAL (ETM): a controller came or went (SDL's id), from the window's events
#endif
uint16_t HeldOnAnyController();  // face buttons as XINPUT_GAMEPAD_A/B/X/Y masks, GameInfo::pad left out
// the controller on that port, then GameInfo::pad
Pad Poll(int port);
// whose button names the pad on that port has: 0 none, 1 Xbox or unknown, 2 PS3/PS4, 3 PS5, 4 Switch
int Family(int port);
// LOCAL (ETM): true = Poll gives the buttons as they are on the pad, without the player's own assignments (while a new one is chosen)
void SetRaw(bool on);
void Tap(uint16_t buttons, uint32_t ms);  // LOCAL (ETM): presses these on the first controller for a moment
// LOCAL (ETM): set by the quick-save code (research/quicksave.md); null until then
inline void (*g_quick_save)() = nullptr;
inline void (*g_quick_load)() = nullptr;
void Rumble(int port, uint16_t left, uint16_t right);
// LOCAL (ETM): a short rumble of the host's own on top of what the game asks (the larger of the two runs), then back to
// the game's values; the rumble strength applies. src/game/recomp_extras.cpp: gunshots
void Pulse(int port, uint16_t left, uint16_t right, uint32_t ms);
// LOCAL (ETM): the player's health 0..1, written by src/game/pad_feedback.cpp each time the HUD updates; the light bar
// follows it while it keeps coming (input.cpp), and goes back to Matrix green when it stops (menus, movies)
inline std::atomic<float> g_health{-1.0f};
inline std::atomic<uint32_t> g_health_seq{0};
inline void SetHealth(float fraction) {
    g_health.store(fraction, std::memory_order_relaxed);
    g_health_seq.fetch_add(1, std::memory_order_release);
}

}  // namespace input
