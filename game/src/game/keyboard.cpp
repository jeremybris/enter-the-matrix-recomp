// LOCAL (ETM) 2026-12-18: keyboard and mouse. The user's agreed keys:
//   on foot  WASD move, Ctrl walk, mouse look, left click fire, right click hold target, Shift Focus, Space jump,
//            Q punch, E kick, middle click throw, F action, G secondary weapon, wheel weapon, Tab weapons menu,
//            V first person, Esc pause
//   driving  see Vehicle()
//   menus    arrows or WASD, Enter or Space accept, Esc or Backspace back, Tab = Start (finishes a save name);
//            paused: Esc continues ("Press ESC to continue"), Backspace goes back a page
// Settings keyboard_mouse, mouse_sensitivity. Keys are read while the game window has the focus; the mouse is raw input.
// The keys press what the pad layout in force has for that action, after every pad shortcut (quicksave.cpp calls Merge
// last). On foot the mouse turns the camera itself (camera.cpp, EtmMouseLook): through the stick it would have a top speed.
// Self-test: ETM_KB_SCRIPT="97:shift:2,101:w+mr:1.5" = at:name[+name]:seconds, seconds after the first pad read.
//   names: the keys below by name, lmb rmb mmb, wu wd (wheel), mr ml mu md (mouse at 600 counts a second)
#include "keyboard.h"

#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#include "app/app.h"
#include "app/launcher_api.h"
#include "core/input.h"
#include "core/log.h"
#include "kernel/kernel.h"
#include "ps2_controls.h"

bool etm_keyboard = true;
uint32_t etm_mouse_sensitivity = 100;
uint32_t etm_mouse_smoothing = 2;  // LOCAL (ETM): hotfix mouse: 0 Off, 1 Low, 2 Original (the game's own camera ease)
bool etm_game_loaded = false;

bool EtmPaused();  // quicksave.cpp
bool EtmTitleScreen();  // button_prompts.cpp
extern uint32_t etm_key_bind[16];  // LOCAL (ETM): input.cpp

namespace {

enum Key { W, A, S, D, kUp, kDown, kLeft, kRight, kShift, kCtrl, kSpace, kEnter, kEsc, kTab, kBksp, Q, E, F, G, V, kLmb, kRmb, kMmb, kKeys };
constexpr struct { int vk; const char* name; } kVk[kKeys] = {
    {'W', "w"}, {'A', "a"}, {'S', "s"}, {'D', "d"}, {VK_UP, "up"}, {VK_DOWN, "down"}, {VK_LEFT, "left"}, {VK_RIGHT, "right"},
    {VK_LSHIFT, "shift"}, {VK_LCONTROL, "ctrl"}, {VK_SPACE, "space"}, {VK_RETURN, "enter"}, {VK_ESCAPE, "esc"}, {VK_TAB, "tab"}, {VK_BACK, "bksp"},
    {'Q', "q"}, {'E', "e"}, {'F', "f"}, {'G', "g"}, {'V', "v"}, {VK_LBUTTON, "lmb"}, {VK_RBUTTON, "rmb"}, {VK_MBUTTON, "mmb"}};

constexpr uint16_t bUp = 1, bDown = 2, bLeft = 4, bRight = 8, bStart = 16, bBack = 32, bL3 = 64, bR3 = 128;
enum { aA, aB, aX, aY, aBlack, aWhite, aLT, aRT };
constexpr float kDegPerCount = 0.04f;     // at sensitivity 100: a full turn in 9000 counts
constexpr float kStickCounts = 1400.0f;   // counts a second that push the stick all the way (vehicles, menus of the game)
constexpr double kWheelPress = 0.08, kWheelGap = 0.06;  // a wheel notch is a short press

std::mutex g_mu;
double g_dx = 0, g_dy = 0;           // counts for the camera
double g_total_x = 0, g_total_y = 0; // counts ever, for the speed
double g_look_at = 0;                // the camera last took the mouse
int g_wheel = 0;
std::atomic<bool> g_last{false};
std::atomic<bool> g_grab{false};     // playing with the mouse: pointer hidden and kept in the window

double Now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

bool Focused() { return app::Window() && GetForegroundWindow() == static_cast<HWND>(app::Window()); }

struct Held {
    bool k[kKeys] = {};
    bool any = false;
};

// test script: fills the keys and adds mouse counts; false when there is none
bool Script(Held& h) {
    static const char* script = std::getenv("ETM_KB_SCRIPT");
    if (!script) return false;
    static const double start = Now();
    static double last = start;
    const double now = Now() - start, dt = std::min(Now() - last, 0.1);
    last = Now();
    static double wheel_done = -1;
    for (const char* s = script; s && *s; s = std::strchr(s, ',') ? std::strchr(s, ',') + 1 : nullptr) {
        double at = 0, held = 0.12;
        char names[64] = {};
        if (std::sscanf(s, "%lf:%63[a-z0-9+]:%lf", &at, names, &held) < 2 || now < at || now >= at + held) continue;
        for (char* n = names; n && *n;) {
            char* plus = std::strchr(n, '+');
            if (plus) *plus = 0;
            for (int i = 0; i < kKeys; i++)
                if (!std::strcmp(n, kVk[i].name)) h.k[i] = h.any = true;
            const double step = 600.0 * dt;
            double x = !std::strcmp(n, "mr") ? step : !std::strcmp(n, "ml") ? -step : 0;
            double y = !std::strcmp(n, "md") ? step : !std::strcmp(n, "mu") ? -step : 0;
            if (x || y) { g_dx += x; g_dy += y; g_total_x += x; g_total_y += y; h.any = true; }
            if ((!std::strcmp(n, "wu") || !std::strcmp(n, "wd")) && wheel_done != at) {
                wheel_done = at;
                g_wheel += n[1] == 'u' ? 1 : -1;
                h.any = true;
            }
            n = plus ? plus + 1 : nullptr;
        }
    }
    return true;
}

// LOCAL (ETM): the player's own keys (Recomp, Keyboard): the slots that can change, in the order of etm_key_bind
int VkOf(int slot) {
    static constexpr int kSlots[16] = {W, A, S, D, kShift, kCtrl, kSpace, Q, E, F, G, V, kLmb, kRmb, kMmb, kTab};
    for (int i = 0; i < 16; i++)
        if (kSlots[i] == slot && etm_key_bind[i]) return int(etm_key_bind[i]);
    return kVk[slot].vk;
}

Held ReadKeys() {
    Held h;
    if (Script(h) || !Focused()) return h;
    for (int i = 0; i < kKeys; i++)
        if (GetAsyncKeyState(VkOf(i)) & 0x8000) h.k[i] = h.any = true;
    if ((GetAsyncKeyState(VK_MENU) & 0x8000) != 0) return Held{};  // Alt+Tab, Alt+Enter
    return h;
}

// mouse speed as a stick, both axes, smoothed over a couple of frames. g_mu held
void MouseStick(float& x, float& y) {
    static double at = 0, px = 0, py = 0;
    static float vx = 0, vy = 0;
    const double now = Now(), dt = now - at;
    if (dt > 0.012) {
        const float gain = float(std::clamp(etm_mouse_sensitivity, 10u, 400u) / 100.0 / kStickCounts);
        const float nx = dt > 0.2 ? 0.0f : float((g_total_x - px) / dt) * gain, ny = dt > 0.2 ? 0.0f : float((g_total_y - py) / dt) * gain;
        vx += (nx - vx) * 0.6f;
        vy += (ny - vy) * 0.6f;
        if (std::fabs(vx) < 0.01f) vx = 0;
        if (std::fabs(vy) < 0.01f) vy = 0;
        at = now; px = g_total_x; py = g_total_y;
    }
    x = std::clamp(vx, -1.0f, 1.0f);
    y = std::clamp(vy, -1.0f, 1.0f);
}

// +1, -1 while a wheel notch is being pressed, 0 otherwise. g_mu held
int WheelPress() {
    static double until = 0, next = 0;
    static int dir = 0;
    const double now = Now();
    if (now < until) return dir;
    if (g_wheel && now >= next) {
        dir = g_wheel > 0 ? 1 : -1;
        g_wheel = std::clamp(g_wheel - dir, -3, 3);
        until = now + kWheelPress;
        next = until + kWheelGap;
        return dir;
    }
    return 0;
}

struct Place {
    bool playing = false;  // the player has control
    bool cutscene = false, paused = false;
    uint32_t level_type = 0, camera = 0;
};
Place Where() {
    Place p;
    if (!etm_game_loaded) return p;
    const uint32_t level = kernel::R32(0x376FD0), game = kernel::R32(0x376EF0), hud = kernel::R32(0x3746E0), cam = kernel::R32(0x376D30);
    if (!level || !game || !hud) return p;
    p.level_type = kernel::R32(level + 0xF8);
    p.cutscene = kernel::R32(game + 0x170) != 0;
    p.camera = cam ? kernel::R32(cam + 0x2D4) : 0;
    p.paused = EtmPaused();
    p.playing = kernel::R32(game + 0x3C) && !p.cutscene && !p.paused;
    return p;
}

void Move(const Held& h, input::Pad& p) {
    float x = float(h.k[D]) - float(h.k[A]), y = float(h.k[W]) - float(h.k[S]);
    const float len = std::sqrt(x * x + y * y);
    if (len == 0) return;
    const float size = (h.k[kCtrl] ? 0.45f : 1.0f) / len;
    p.lx = int16_t(x * size * 32767.0f);
    p.ly = int16_t(y * size * 32767.0f);
}

void OnFoot(const Held& h, int wheel, const Place& at, input::Pad& p) {
    Move(h, p);
    auto press = [&](bool on, int a) { if (on) p.analog[a] = 0xFF; };
    auto click = [&](bool on, uint16_t b) { if (on) p.buttons |= b; };
    press(h.k[kSpace], aA);
    press(h.k[F], aX);
    press(h.k[Q] || h.k[kMmb], aY);
    press(h.k[E] || h.k[kMmb], aB);
    click(h.k[V], bR3);
    click(h.k[kTab], bBack);
    const bool focus = h.k[kShift], fire = h.k[kLmb], second = h.k[G], lock = h.k[kRmb];
    const uint32_t config = kernel::R32(0x377008);
    if (EtmPs2On()) {
        press(focus, aWhite); press(fire, aBlack); press(lock, aLT); press(lock, aRT);
        click(second, bL3);  // ps2_controls.cpp: the stick click carries the secondary weapon
    } else if (config == 1) {
        click(focus, bL3); press(fire, aRT); press(second, aBlack); press(lock, aWhite);
    } else if (config == 2) {
        click(focus, bL3); press(fire, aBlack); press(second, aWhite);
    } else {
        press(focus, aLT); press(fire, aBlack); press(second, aWhite); press(lock, aRT);
    }
    if (at.camera == 3 || at.camera == 4) {  // first person: the wheel zooms
        press(wheel > 0, aX); press(wheel < 0, aA);
    } else {
        click(wheel > 0, bRight); click(wheel < 0, bLeft);
    }
}

#include "keyboard_vehicle.inc"

enum class Esc { None, Start, Back };

void Menu(const Held& h, int wheel, input::Pad& p) {
    auto click = [&](bool on, uint16_t b) { if (on) p.buttons |= b; };
    click(h.k[kUp] || h.k[W] || wheel > 0, bUp);
    click(h.k[kDown] || h.k[S] || wheel < 0, bDown);
    click(h.k[kLeft] || h.k[A], bLeft);
    click(h.k[kRight] || h.k[D], bRight);
    if (h.k[kEnter] || h.k[kSpace]) p.analog[aA] = 0xFF;
    if (h.k[F]) p.analog[aX] = 0xFF;
    if (h.k[kBksp]) p.analog[aB] = 0xFF;
    click(h.k[kTab], bStart);
}

bool PadUsed(const input::Pad& p) {
    if (p.buttons) return true;
    for (uint8_t a : p.analog) if (a > 60) return true;
    return std::abs(int(p.lx)) > 12000 || std::abs(int(p.ly)) > 12000 || std::abs(int(p.rx)) > 12000 || std::abs(int(p.ry)) > 12000;
}

void RegisterMouse(HWND window) {
    RAWINPUTDEVICE d{0x01, 0x02, 0, window};  // generic desktop, mouse
    if (!RegisterRawInputDevices(&d, 1, sizeof d)) LOGW("etm: mouse: raw input refused (%lu)", GetLastError());
    else LOGI("etm: keyboard and mouse ready");
}

void Grab(HWND window, bool on) {
    static bool have = false;
    if (on) {
        RECT r;
        GetClientRect(window, &r);
        MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&r), 2);
        ClipCursor(&r);
        SetCursor(nullptr);  // LOCAL (ETM): issue #10: in Fullscreen no WM_SETCURSOR comes while the mouse only moves raw, so hide it here too
    } else if (have) {
        ClipCursor(nullptr);
    }
    have = on;
}

}  // namespace

bool EtmPlaying() { return Where().playing; }  // the player has control
bool EtmKeyboardLast() { return etm_keyboard && g_last.load(std::memory_order_relaxed); }

void EtmMouseLook(float& right, float& up) {
    std::lock_guard lock(g_mu);
    const double now = Now();
    const bool stale = now - g_look_at > 0.25;  // moved in a menu or a cutscene: not a turn
    g_look_at = now;
    const float scale = kDegPerCount * std::clamp(etm_mouse_sensitivity, 10u, 400u) / 100.0f;
    right = stale ? 0.0f : float(g_dx) * scale;
    up = stale ? 0.0f : float(-g_dy) * scale;
    g_dx = g_dy = 0;
}

float EtmMouseStick() {
    std::lock_guard lock(g_mu);
    float x, y;
    MouseStick(x, y);
    return etm_keyboard ? x : 0.0f;
}

// port 1, after the pad and its shortcuts
bool EtmShortcutsOpen();  // shortcuts.cpp: its menu uses the pointer and the keys

void EtmKeyboardMerge(int port, input::Pad& p) {
    if (port != 0 || !etm_keyboard || !etm_game_loaded) return;
    std::lock_guard lock(g_mu);
    const bool menu_open = EtmShortcutsOpen();
    const Held h = menu_open ? Held{} : ReadKeys();
    static double px = 0, py = 0;
    const bool moved = std::fabs(g_total_x - px) + std::fabs(g_total_y - py) > 4 || g_wheel;
    px = g_total_x; py = g_total_y;
    static bool had_pad = false;
    had_pad |= p.connected;
    const bool last_before = g_last;  // LOCAL (ETM): item13
    if (PadUsed(p)) g_last = false;
    if (h.any || moved) g_last = true;
    if (g_last != last_before) {  // LOCAL (ETM): item13: who is in charge, logged when it changes (at most 60 lines)
        static int logged = 0;
        if (logged++ < 60) LOGR("etm: item13 input: %s is in charge now", g_last ? "keyboard and mouse" : "the controller");
    }
    // no controller at all, or the keyboard is in use: the game sees one plugged in. A controller that drops out while it
    // is being used still gets the game's own "reconnect" message
    if (!had_pad || g_last) p.connected = true;
    const Place at = Where();
    {  // LOCAL (ETM): issue #10: when the mouse takes over with the pointer still, no WM_SETCURSOR comes by itself: ask for one
        const bool was = g_grab;
        g_grab = g_last && at.playing && !menu_open;
        if (g_grab && !was)
            if (HWND w = static_cast<HWND>(app::Window())) PostMessageW(w, WM_SETCURSOR, reinterpret_cast<WPARAM>(w), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
    }
    const int wheel = WheelPress();
    if (!g_last) return;
    // what Esc does is settled when it goes down: held on, it must not close the menu it just opened
    static Esc esc = Esc::None;
    if (!h.k[kEsc]) esc = Esc::None;
    // LOCAL (ETM): issue #19: on the title screen ("Press ESC to begin") Esc is the Start button, not Back
    else if (esc == Esc::None) esc = EtmTitleScreen() || at.playing || at.cutscene || at.paused ? Esc::Start : Esc::Back;
    if (esc == Esc::Start) p.buttons |= bStart;
    if (esc == Esc::Back) p.analog[aB] = 0xFF;
    if (!at.playing) return Menu(h, wheel, p);
    // the arrows are the direction pad everywhere (weapon select)
    if (h.k[kUp]) p.buttons |= bUp;
    if (h.k[kDown]) p.buttons |= bDown;
    if (h.k[kLeft]) p.buttons |= bLeft;
    if (h.k[kRight]) p.buttons |= bRight;
    if (at.level_type == 0) return OnFoot(h, wheel, at, p);
    float mx, my;
    MouseStick(mx, my);
    Vehicle(h, wheel, at, mx, my, p);
}

bool EtmKeyboardMessage(uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    const HWND window = static_cast<HWND>(app::Window());
    if (!window || !etm_keyboard) return false;
    static bool registered = false;
    if (!registered) {
        registered = true;
        RegisterMouse(window);
    }
    switch (msg) {
        case WM_INPUT: {
            RAWINPUT raw;
            UINT size = sizeof raw;
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == UINT(-1)) break;
            if (raw.header.dwType != RIM_TYPEMOUSE || !Focused()) break;
            {
                std::lock_guard lock(g_mu);
                if (!(raw.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE)) {
                    g_dx += raw.data.mouse.lLastX; g_dy += raw.data.mouse.lLastY;
                    g_total_x += raw.data.mouse.lLastX; g_total_y += raw.data.mouse.lLastY;
                }
                if (raw.data.mouse.usButtonFlags & RI_MOUSE_WHEEL)
                    g_wheel = std::clamp(g_wheel + (short(raw.data.mouse.usButtonData) > 0 ? 1 : -1), -3, 3);
            }
            Grab(window, g_grab);
            break;  // DefWindowProc cleans up
        }
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && g_grab && Focused()) {
                SetCursor(nullptr);
                *result = 1;
                return true;
            }
            break;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) { g_grab = false; Grab(window, false); }
            break;
    }
    return false;
}

namespace {
using namespace app::launcher;
RegisterRow r_kb("Game", Toggle("Keyboard and mouse", &etm_keyboard,
                                "Play with keyboard and mouse as well as the controller; whichever you touched last is in charge."));
// LOCAL (ETM): item15: the slider stopped at 300 while the code takes up to 400 (low-DPI mice and laptops are slow at 100): the same
// scale as before, so every saved value means the same
RegisterRow r_ms("Game", Steps("Mouse sensitivity", &etm_mouse_sensitivity, Range(20, 400, 10),
                               [](uint32_t v) { return std::to_string(v) + " %"; }, "How far the mouse turns the view."));
// LOCAL (ETM): hotfix mouse: issue #12
RegisterRow r_msm("Game", Choice("Mouse smoothing", &etm_mouse_smoothing, {"Off", "Low", "Original"},
                                 "Off: the view turns exactly with the mouse and stops the moment it stops. Low: a very short ease. "
                                 "Original: the game's own camera ease. For the free camera of Modern 2; controller sticks are not affected."));
struct MouseDefaults {  // LOCAL (ETM): hotfix mouse: covered by "reset to defaults"
    MouseDefaults() { AddResetter([] { etm_mouse_smoothing = 2; }); }
} g_mouse_defaults;
}  // namespace
