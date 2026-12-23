// LOCAL (ETM): the frame rate limit, from app/main.cpp: the Linux build has a main.cpp of its own
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "app/app.h"

namespace app {

namespace {

// the game window's monitor's refresh rate, read again each second (a mode change, a move to another monitor); 0
// when unreadable
uint32_t RefreshRate() {
    static std::atomic<uint32_t> rate = 0;  // LOCAL (ETM): frame generation's thread asks too
    static std::atomic<int64_t> next = 0;
    using namespace std::chrono;
    if (int64_t now = duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(); now >= next) {
        next = now + 1000;
        MONITORINFOEXW mi{};
        mi.cbSize = sizeof(mi);
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        rate = GetMonitorInfoW(MonitorFromWindow(static_cast<HWND>(Window()), MONITOR_DEFAULTTOPRIMARY), &mi) &&
                       EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1
                   ? mode.dmDisplayFrequency
                   : 0;
    }
    return rate;
}

}  // namespace

uint32_t ScreenRefreshRate() { return RefreshRate(); }  // LOCAL (ETM)

// LOCAL (ETM): the frame rate setting as a number, 0 for no limit. With VSync no more than the screen's rate can be
// shown, so the game is not run faster than that.
uint32_t FrameRateLimit() {
    uint32_t cap = Get().fps_cap;
    if (cap == kFpsCapRefresh) return RefreshRate();
    if (Get().vsync && (cap == 0 || cap > 61))
        if (const uint32_t hz = RefreshRate(); hz && (cap == 0 || cap > hz)) return hz;
    return cap;
}

void Pace() {
    using clock = std::chrono::steady_clock;
    static clock::time_point next = clock::now();
    const uint32_t cap = FrameRateLimit();  // LOCAL (ETM)
    auto now = clock::now();
    if (!cap) {
        next = now;
        return;
    }
    auto period = std::chrono::nanoseconds(1000000000ull / cap);
    next += period;
    if (next < now - period) next = now;
    while (clock::now() + std::chrono::milliseconds(2) < next) Sleep(1);
    while (clock::now() < next) std::this_thread::yield();
}

}  // namespace app
