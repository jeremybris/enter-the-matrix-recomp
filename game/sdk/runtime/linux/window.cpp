// LOCAL (ETM): the game window on Linux, through SDL. Its events reach the shared code as the window messages that code
// knows (kGame.message), and what it asks of the window and the keyboard (linux/compat/windows.h) is answered from what
// the events left here, on any thread.
#include <windows.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <imgui.h>
#include <backends/imgui_impl_win32.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <mutex>
#include <string>
#include <vector>

#include "app/app.h"
#include "core/diag.h"
#include "core/input.h"
#include "core/log.h"
#include "gpu/backend.h"
#include "kernel/kernel.h"
#include "linux/host.h"
#include "linux/vulkan_surface.h"

namespace {

SDL_Window* g_window = nullptr;
std::atomic<bool> g_focused{false}, g_minimized{false};
std::atomic<int> g_width{0}, g_height{0};       // the picture's, in pixels
std::atomic<float> g_density{1.0f};             // pixels a window unit, which mouse positions are in
std::atomic<bool> g_mode_changed{false};        // the monitor runs in the game's own mode

struct Monitor {
    SDL_DisplayID id = 0;
    uint32_t width = 0, height = 0, refresh = 0;
    std::vector<std::pair<uint32_t, uint32_t>> modes;  // the sizes fullscreen can take, the desktop's own among them
};
std::mutex g_monitor_lock;
Monitor g_monitor;

std::atomic<bool> g_down[256];
std::atomic<bool> g_pressed[256];  // since the last GetAsyncKeyState
RAWINPUT g_raw{};

constexpr UINT kApplyDisplay = 0x8001;
uint32_t g_message_event = 0;

void ReadMonitor() {
    SDL_DisplayID id = g_window ? SDL_GetDisplayForWindow(g_window) : 0;
    if (!id) id = SDL_GetPrimaryDisplay();
    Monitor m;
    m.id = id;
    if (const SDL_DisplayMode* desk = SDL_GetDesktopDisplayMode(id)) {
        m.width = uint32_t(std::lround(double(desk->w) * desk->pixel_density));
        m.height = uint32_t(std::lround(double(desk->h) * desk->pixel_density));
    }
    if (const SDL_DisplayMode* now = SDL_GetCurrentDisplayMode(id)) m.refresh = uint32_t(std::lround(now->refresh_rate));
    m.modes.emplace_back(m.width, m.height);
    int count = 0;
    if (SDL_DisplayMode** list = SDL_GetFullscreenDisplayModes(id, &count)) {
        for (int i = 0; i < count; i++) {
            const double density = list[i]->pixel_density;
            m.modes.emplace_back(uint32_t(std::lround(list[i]->w * density)), uint32_t(std::lround(list[i]->h * density)));
        }
        SDL_free(list);
    }
    std::lock_guard lock(g_monitor_lock);
    g_monitor = std::move(m);
}

Monitor CurrentMonitor() {
    std::lock_guard lock(g_monitor_lock);
    return g_monitor;
}

void ReadSize() {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(g_window, &w, &h);
    g_width = w;
    g_height = h;
    g_density = std::max(SDL_GetWindowPixelDensity(g_window), 0.1f);
}

// ---- keys

struct KeyPair {
    SDL_Scancode scan;
    int vk;
};
constexpr KeyPair kKeys[] = {
    {SDL_SCANCODE_RETURN, VK_RETURN}, {SDL_SCANCODE_KP_ENTER, VK_RETURN}, {SDL_SCANCODE_ESCAPE, VK_ESCAPE},
    {SDL_SCANCODE_BACKSPACE, VK_BACK}, {SDL_SCANCODE_TAB, VK_TAB}, {SDL_SCANCODE_SPACE, VK_SPACE},
    {SDL_SCANCODE_CAPSLOCK, VK_CAPITAL}, {SDL_SCANCODE_PRINTSCREEN, VK_SNAPSHOT}, {SDL_SCANCODE_SCROLLLOCK, VK_SCROLL},
    {SDL_SCANCODE_PAUSE, VK_PAUSE}, {SDL_SCANCODE_INSERT, VK_INSERT}, {SDL_SCANCODE_HOME, VK_HOME},
    {SDL_SCANCODE_PAGEUP, VK_PRIOR}, {SDL_SCANCODE_DELETE, VK_DELETE}, {SDL_SCANCODE_END, VK_END},
    {SDL_SCANCODE_PAGEDOWN, VK_NEXT}, {SDL_SCANCODE_RIGHT, VK_RIGHT}, {SDL_SCANCODE_LEFT, VK_LEFT},
    {SDL_SCANCODE_DOWN, VK_DOWN}, {SDL_SCANCODE_UP, VK_UP}, {SDL_SCANCODE_NUMLOCKCLEAR, VK_NUMLOCK},
    {SDL_SCANCODE_KP_DIVIDE, VK_DIVIDE}, {SDL_SCANCODE_KP_MULTIPLY, VK_MULTIPLY}, {SDL_SCANCODE_KP_MINUS, VK_SUBTRACT},
    {SDL_SCANCODE_KP_PLUS, VK_ADD}, {SDL_SCANCODE_KP_PERIOD, VK_DECIMAL}, {SDL_SCANCODE_KP_0, VK_NUMPAD0},
    {SDL_SCANCODE_APPLICATION, VK_APPS}, {SDL_SCANCODE_LCTRL, VK_LCONTROL}, {SDL_SCANCODE_RCTRL, VK_RCONTROL},
    {SDL_SCANCODE_LSHIFT, VK_LSHIFT}, {SDL_SCANCODE_RSHIFT, VK_RSHIFT}, {SDL_SCANCODE_LALT, VK_LMENU},
    {SDL_SCANCODE_RALT, VK_RMENU}, {SDL_SCANCODE_LGUI, VK_LWIN}, {SDL_SCANCODE_RGUI, VK_RWIN},
    {SDL_SCANCODE_NONUSBACKSLASH, VK_OEM_102},
};
// the keys whose place depends on the keyboard's layout, by what they type
struct CharPair {
    char c;
    int vk;
};
constexpr CharPair kSigns[] = {{';', VK_OEM_1}, {'=', VK_OEM_PLUS}, {',', VK_OEM_COMMA}, {'-', VK_OEM_MINUS},
                               {'.', VK_OEM_PERIOD}, {'/', VK_OEM_2}, {'`', VK_OEM_3}, {'[', VK_OEM_4},
                               {'\\', VK_OEM_5}, {']', VK_OEM_6}, {'\'', VK_OEM_7}};
constexpr KeyPair kSignPlaces[] = {
    {SDL_SCANCODE_SEMICOLON, VK_OEM_1}, {SDL_SCANCODE_EQUALS, VK_OEM_PLUS}, {SDL_SCANCODE_COMMA, VK_OEM_COMMA},
    {SDL_SCANCODE_MINUS, VK_OEM_MINUS}, {SDL_SCANCODE_PERIOD, VK_OEM_PERIOD}, {SDL_SCANCODE_SLASH, VK_OEM_2},
    {SDL_SCANCODE_GRAVE, VK_OEM_3}, {SDL_SCANCODE_LEFTBRACKET, VK_OEM_4}, {SDL_SCANCODE_BACKSLASH, VK_OEM_5},
    {SDL_SCANCODE_RIGHTBRACKET, VK_OEM_6}, {SDL_SCANCODE_APOSTROPHE, VK_OEM_7}};

int VkOf(SDL_Scancode s) {
    for (const KeyPair& k : kKeys)
        if (k.scan == s) return k.vk;
    if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F12) return VK_F1 + (s - SDL_SCANCODE_F1);
    if (s >= SDL_SCANCODE_KP_1 && s <= SDL_SCANCODE_KP_9) return VK_NUMPAD0 + 1 + (s - SDL_SCANCODE_KP_1);
    if (s == SDL_SCANCODE_0) return '0';
    if (s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_9) return '1' + (s - SDL_SCANCODE_1);
    const SDL_Keycode c = SDL_GetKeyFromScancode(s, SDL_KMOD_NONE, false);
    if (c >= 'a' && c <= 'z') return 'A' + int(c - 'a');
    for (const CharPair& p : kSigns)
        if (c == SDL_Keycode(p.c)) return p.vk;
    // a layout without Latin letters
    if (s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_Z) return 'A' + (s - SDL_SCANCODE_A);
    for (const KeyPair& k : kSignPlaces)
        if (k.scan == s) return k.vk;
    return 0;
}

ImGuiKey ImGuiKeyOf(int vk) {
    if (vk >= 'A' && vk <= 'Z') return ImGuiKey(ImGuiKey_A + (vk - 'A'));
    if (vk >= '0' && vk <= '9') return ImGuiKey(ImGuiKey_0 + (vk - '0'));
    if (vk >= VK_F1 && vk <= VK_F12) return ImGuiKey(ImGuiKey_F1 + (vk - VK_F1));
    switch (vk) {
        case VK_TAB: return ImGuiKey_Tab;
        case VK_LEFT: return ImGuiKey_LeftArrow;
        case VK_RIGHT: return ImGuiKey_RightArrow;
        case VK_UP: return ImGuiKey_UpArrow;
        case VK_DOWN: return ImGuiKey_DownArrow;
        case VK_PRIOR: return ImGuiKey_PageUp;
        case VK_NEXT: return ImGuiKey_PageDown;
        case VK_HOME: return ImGuiKey_Home;
        case VK_END: return ImGuiKey_End;
        case VK_INSERT: return ImGuiKey_Insert;
        case VK_DELETE: return ImGuiKey_Delete;
        case VK_BACK: return ImGuiKey_Backspace;
        case VK_SPACE: return ImGuiKey_Space;
        case VK_RETURN: return ImGuiKey_Enter;
        case VK_ESCAPE: return ImGuiKey_Escape;
        case VK_LCONTROL: return ImGuiKey_LeftCtrl;
        case VK_LSHIFT: return ImGuiKey_LeftShift;
        case VK_LMENU: return ImGuiKey_LeftAlt;
        case VK_RCONTROL: return ImGuiKey_RightCtrl;
        case VK_RSHIFT: return ImGuiKey_RightShift;
        case VK_RMENU: return ImGuiKey_RightAlt;
        default: return ImGuiKey_None;
    }
}

void Hold(int vk, bool down) {
    if (vk <= 0 || vk > 255) return;
    if (down && !g_down[vk]) g_pressed[vk] = true;
    g_down[vk] = down;
}

bool Down(int vk) {
    switch (vk) {
        case VK_SHIFT: return g_down[VK_LSHIFT] || g_down[VK_RSHIFT];
        case VK_CONTROL: return g_down[VK_LCONTROL] || g_down[VK_RCONTROL];
        case VK_MENU: return g_down[VK_LMENU] || g_down[VK_RMENU];
        default: return vk > 0 && vk < 256 && g_down[vk];
    }
}

void DumpThreads() {
    gpu::g_capture = true;
    for (auto& t : kernel::Threads())
        if (t->ctx) {
            LOGI("thread %X", t->id);
            kernel::LogGuestStack(*t->ctx, 32);
        }
}

// the host's own keys, as app/main.cpp has them
void HostKey(int vk, bool repeat) {
    if (vk == VK_F3 && Down(VK_CONTROL)) DumpThreads();
    if (repeat) return;
    app::Settings& s = app::Get();
    switch (vk) {
        case VK_F1:
            LOGR("Keys: F1 settings, Ctrl+F3 thread dump, F5 quick save, F9 quick load, F11 fullscreen");
            break;
        case VK_F5:
            if (input::g_quick_save) input::g_quick_save();
            else LOGR("Quick save: not available yet");
            break;
        case VK_F9:
            if (input::g_quick_load) input::g_quick_load();
            else LOGR("Quick load: not available yet");
            break;
        case VK_F11:
            s.display_mode = s.display_mode == app::DisplayMode::Fullscreen ? app::DisplayMode::Windowed : app::DisplayMode::Fullscreen;
            app::Save();
            app::ApplyDisplay();
            break;
    }
}

// a message for the game's hooks first, then the host; true when the hooks took it
bool Message(UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == kApplyDisplay) {
        if (g_minimized) SDL_RestoreWindow(g_window);
        app::host::ApplyDisplayNow();
        return true;
    }
    intptr_t result = 0;
    if (app::kGame.message && app::kGame.message(g_window, msg, wp, lp, &result)) return true;
    if (msg == WM_KEYDOWN) HostKey(int(wp), lp & (1 << 30));
    if (msg == WM_SETCURSOR) SDL_ShowCursor();
    return false;
}

void Key(const SDL_KeyboardEvent& e) {
    const int vk = VkOf(e.scancode);
    if (!vk) return;
    Hold(vk, e.down);
    bool typed = false;
    if (ImGui::GetCurrentContext()) {
        std::lock_guard lock(app::UiLock());
        ImGuiIO& io = ImGui::GetIO();
        io.AddKeyEvent(ImGuiMod_Ctrl, Down(VK_CONTROL));
        io.AddKeyEvent(ImGuiMod_Shift, Down(VK_SHIFT));
        io.AddKeyEvent(ImGuiMod_Alt, Down(VK_MENU));
        if (ImGuiKey k = ImGuiKeyOf(vk); k != ImGuiKey_None) io.AddKeyEvent(k, e.down);
        typed = io.WantTextInput;
    }
    // Windows names a modifier's message by both sides at once
    int name = vk;
    if (vk == VK_LSHIFT || vk == VK_RSHIFT) name = VK_SHIFT;
    if (vk == VK_LCONTROL || vk == VK_RCONTROL) name = VK_CONTROL;
    if (vk == VK_LMENU || vk == VK_RMENU) name = VK_MENU;
    const bool system = Down(VK_MENU) && !Down(VK_CONTROL);
    LPARAM lp = 1 | LPARAM(vk) << 16;
    if (!e.down || e.repeat) lp |= LPARAM(1) << 30;
    if (!e.down) {
        Message(system ? WM_SYSKEYUP : WM_KEYUP, WPARAM(name), lp | LPARAM(1) << 31);
        return;
    }
    Message(system ? WM_SYSKEYDOWN : WM_KEYDOWN, WPARAM(name), lp);
    SDL_Keycode c = SDL_GetKeyFromScancode(e.scancode, SDL_Keymod(e.mod & ~(SDL_KMOD_CTRL | SDL_KMOD_ALT)), false);
    if (vk == VK_RETURN) c = '\r';
    if (!c || c > 0xFFFF) return;
    if (typed && c >= 32 && !Down(VK_CONTROL)) {
        std::lock_guard lock(app::UiLock());
        ImGui::GetIO().AddInputCharacter(c);
    }
    Message(system ? WM_SYSCHAR : WM_CHAR, c, lp);
}

void Button(const SDL_MouseButtonEvent& e) {
    constexpr int kVk[] = {0, VK_LBUTTON, VK_MBUTTON, VK_RBUTTON, VK_XBUTTON1, VK_XBUTTON2};
    constexpr int kImGui[] = {0, 0, 2, 1, 3, 4};
    if (e.button < 1 || e.button > 5) return;
    Hold(kVk[e.button], e.down);
    if (!ImGui::GetCurrentContext()) return;
    std::lock_guard lock(app::UiLock());
    ImGui::GetIO().AddMouseButtonEvent(kImGui[e.button], e.down);
}

void RawMouse(LONG dx, LONG dy, int wheel) {
    g_raw = {};
    g_raw.header.dwType = RIM_TYPEMOUSE;
    g_raw.data.mouse.lLastX = dx;
    g_raw.data.mouse.lLastY = dy;
    if (wheel) {
        g_raw.data.mouse.usButtonFlags = RI_MOUSE_WHEEL;
        g_raw.data.mouse.usButtonData = WORD(short(wheel * 120));
    }
    Message(WM_INPUT, 0, reinterpret_cast<LPARAM>(&g_raw));
}

void Motion(const SDL_MouseMotionEvent& e) {
    // a mouse with a fine sensor moves by parts of a count
    static float part_x = 0, part_y = 0;
    part_x += e.xrel;
    part_y += e.yrel;
    const LONG dx = LONG(part_x), dy = LONG(part_y);
    part_x -= float(dx);
    part_y -= float(dy);
    if (dx || dy) RawMouse(dx, dy, 0);
    if (ImGui::GetCurrentContext()) {
        std::lock_guard lock(app::UiLock());
        ImGui::GetIO().AddMousePosEvent(e.x * g_density, e.y * g_density);
    }
    Message(WM_SETCURSOR, reinterpret_cast<WPARAM>(g_window), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
}

void Wheel(const SDL_MouseWheelEvent& e) {
    if (ImGui::GetCurrentContext()) {
        std::lock_guard lock(app::UiLock());
        ImGui::GetIO().AddMouseWheelEvent(e.x, e.y);
    }
    if (e.integer_y) RawMouse(0, 0, e.integer_y > 0 ? 1 : -1);
}

void Focus(bool focused) {
    if (g_focused.exchange(focused) == focused) return;
    if (!focused)
        for (int vk = 0; vk < 256; vk++) Hold(vk, false);
    if (ImGui::GetCurrentContext()) {
        std::lock_guard lock(app::UiLock());
        ImGui::GetIO().AddFocusEvent(focused);
    }
    Message(WM_ACTIVATE, focused ? 1 : WA_INACTIVE, 0);
}

}  // namespace

// ---- linux/compat/windows.h

HWND GetForegroundWindow() { return g_focused ? g_window : nullptr; }
BOOL GetClientRect(HWND, RECT* r) {
    *r = {0, 0, g_minimized ? 0 : g_width.load(), g_minimized ? 0 : g_height.load()};
    return g_window != nullptr;
}
BOOL IsIconic(HWND) { return g_minimized; }
HMONITOR MonitorFromWindow(HWND, DWORD) { return reinterpret_cast<HMONITOR>(uintptr_t(CurrentMonitor().id)); }
BOOL GetMonitorInfoW(HMONITOR, MONITORINFOEXW* mi) {
    mi->szDevice[0] = 0;
    return CurrentMonitor().id != 0;
}
BOOL EnumDisplaySettingsW(const wchar_t*, DWORD index, DEVMODEW* mode) {
    const Monitor m = CurrentMonitor();
    if (index != ENUM_CURRENT_SETTINGS) {  // the modes one by one, until there are no more
        if (index >= m.modes.size()) return FALSE;
        mode->dmPelsWidth = m.modes[index].first;
        mode->dmPelsHeight = m.modes[index].second;
        mode->dmDisplayFrequency = m.refresh;
        return TRUE;
    }
    mode->dmPelsWidth = m.width;
    mode->dmPelsHeight = m.height;
    mode->dmDisplayFrequency = m.refresh;
    return m.width && m.height;
}
// asked for when there is no monitor
int GetSystemMetrics(int what) { return what == SM_CXSCREEN ? 1280 : 720; }

BOOL PostMessageW(HWND, UINT msg, WPARAM wp, LPARAM lp) {
    if (!g_message_event) return FALSE;
    SDL_Event e{};
    e.type = g_message_event;
    e.user.code = Sint32(msg);
    e.user.data1 = reinterpret_cast<void*>(wp);
    e.user.data2 = reinterpret_cast<void*>(lp);
    return SDL_PushEvent(&e);
}
LRESULT SendMessageTimeoutW(HWND, UINT msg, WPARAM, LPARAM lp, UINT, UINT, void*) {
    if (msg != WM_SETTEXT) return 0;
    auto* title = new std::string(app::host::Utf8(reinterpret_cast<const wchar_t*>(lp)));
    auto set = [](void* p) {
        std::unique_ptr<std::string> text(static_cast<std::string*>(p));
        if (g_window) SDL_SetWindowTitle(g_window, text->c_str());
    };
    if (!SDL_RunOnMainThread(set, title, false)) delete title;
    return 1;
}

short GetAsyncKeyState(int vk) {
    const bool pressed = vk > 0 && vk < 256 && g_pressed[vk].exchange(false);
    return short((Down(vk) ? 0x8000 : 0) | (pressed ? 1 : 0));
}
int GetKeyNameTextW(LONG key, wchar_t* out, int size) {
    const int vk = int(key >> 16 & 0xFF);
    std::string name;
    if (vk == VK_SHIFT) name = "Shift";
    else if (vk == VK_CONTROL) name = "Ctrl";
    else if (vk == VK_MENU) name = "Alt";
    for (int s = 1; name.empty() && s < SDL_SCANCODE_COUNT; s++)
        if (VkOf(SDL_Scancode(s)) == vk) name = SDL_GetKeyName(SDL_GetKeyFromScancode(SDL_Scancode(s), SDL_KMOD_NONE, false));
    const std::wstring w = app::host::Wide(name).substr(0, size_t(std::max(size - 1, 0)));
    std::wmemcpy(out, w.c_str(), w.size() + 1);
    return int(w.size());
}
UINT GetRawInputData(HRAWINPUT h, UINT, void* out, UINT* size, UINT) {
    std::memcpy(out, h, std::min<size_t>(*size, sizeof(RAWINPUT)));
    return UINT(sizeof(RAWINPUT));
}
BOOL ClipCursor(const RECT* r) {
    static std::atomic<bool> held{false};
    if (held.exchange(r != nullptr) == (r != nullptr)) return TRUE;
    return SDL_RunOnMainThread([](void* p) {
        if (g_window) SDL_SetWindowRelativeMouseMode(g_window, p != nullptr);
    }, r ? &held : nullptr, false);
}
HCURSOR SetCursor(HCURSOR c) {
    SDL_RunOnMainThread([](void* p) { p ? SDL_ShowCursor() : SDL_HideCursor(); }, c, false);
    return nullptr;
}

// ---- ImGui's platform side, on the renderer's thread

void ImGui_ImplWin32_NewFrame() {
    using clock = std::chrono::steady_clock;
    static clock::time_point last = clock::now();
    const auto now = clock::now();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(float(g_width), float(g_height));
    io.DeltaTime = std::max(std::chrono::duration<float>(now - last).count(), 1e-5f);
    last = now;
}

// ---- Vulkan

namespace gpu {

std::vector<const char*> WindowSurfaceExtensions() {
    Uint32 n = 0;
    const char* const* names = SDL_Vulkan_GetInstanceExtensions(&n);
    return names ? std::vector<const char*>(names, names + n) : std::vector<const char*>{};
}

VkSurfaceKHR CreateWindowSurface(VkInstance instance) {
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (!SDL_Vulkan_CreateSurface(g_window, instance, nullptr, &surface)) {
        LOGE("vulkan: %s", SDL_GetError());
        return VK_NULL_HANDLE;
    }
    return surface;
}

}  // namespace gpu

namespace app {

void* Window() { return g_window; }

std::recursive_mutex& UiLock() {
    static std::recursive_mutex m;
    return m;
}

void ApplyDisplay() { PostMessageW(g_window, kApplyDisplay, 0, 0); }

void OpenGameWindow(bool apply) {
    SDL_RunOnMainThread([](void* p) { host::ShowGameWindow(p != nullptr); }, apply ? &apply : nullptr, true);
}

namespace host {

SDL_Window* GameWindow() { return g_window; }

bool StartVideo() {
    SDL_SetHint(SDL_HINT_MOUSE_RELATIVE_SYSTEM_SCALE, "0");  // the sensor's own counts, as raw input has them
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "auto");
    if (Background()) SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    SDL_SetAppMetadata(Utf8(kGame.title).c_str(), kVersion, "enter-the-matrix-recomp");
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        LOGE("window: %s", SDL_GetError());
        return false;
    }
    g_message_event = SDL_RegisterEvents(1);
    ReadMonitor();
    return true;
}

bool CreateGameWindow() {
    SDL_WindowFlags flags = SDL_WINDOW_VULKAN | SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    const std::string title = Utf8(kGame.title) + (Instance() ? " [" + std::to_string(Instance()) + "]" : "");
    g_window = SDL_CreateWindow(title.c_str(), 1280, 720, flags);
    if (!g_window) {
        LOGE("window: %s", SDL_GetError());
        return false;
    }
    ReadMonitor();
    ReadSize();
    LOGR("Window: %s", SDL_GetCurrentVideoDriver());
    return true;
}

void ApplyDisplayNow() {
    const Settings& s = Get();
    ReadMonitor();
    const Monitor m = CurrentMonitor();
    const Mode out = Output();
    g_mode_changed = false;
    if (s.display_mode == DisplayMode::Windowed) {
        SDL_SetWindowFullscreen(g_window, false);
        SDL_SyncWindow(g_window);
        SDL_SetWindowBordered(g_window, true);
        uint32_t w = out.width, h = out.height;
        // no size chosen: 3/4 of the desktop, in its shape
        if (!s.width || !s.height) w = w * 3 / 4, h = h * 3 / 4;
        const float density = std::max(SDL_GetWindowPixelDensity(g_window), 0.1f);
        SDL_SetWindowSize(g_window, int(std::lround(float(w) / density)), int(std::lround(float(h) / density)));
        SDL_SetWindowPosition(g_window, SDL_WINDOWPOS_CENTERED_DISPLAY(m.id), SDL_WINDOWPOS_CENTERED_DISPLAY(m.id));
    } else {
        // the desktop's own size is no mode change: the window covers the screen
        SDL_DisplayMode mode{};
        const bool own = s.display_mode == DisplayMode::Fullscreen && s.width && s.height &&
                         (s.width != m.width || s.height != m.height) &&
                         SDL_GetClosestFullscreenDisplayMode(m.id, int(s.width), int(s.height), 0.0f, true, &mode);
        SDL_SetWindowFullscreenMode(g_window, own ? &mode : nullptr);
        SDL_SetWindowFullscreen(g_window, true);
        g_mode_changed = own;
    }
    SDL_SyncWindow(g_window);
    ReadMonitor();
    ReadSize();
}

void ShowGameWindow(bool apply) {
    CloseSplash();
    if (apply) ApplyDisplayNow();
    SDL_ShowWindow(g_window);
    if (!Background()) SDL_RaiseWindow(g_window);
    SDL_SyncWindow(g_window);
    ReadMonitor();
    ReadSize();
}

void RestoreDisplay() {
    if (!g_mode_changed.exchange(false)) return;
    auto restore = [](void*) {
        SDL_SetWindowFullscreen(g_window, false);
        SDL_SyncWindow(g_window);
    };
    SDL_RunOnMainThread(restore, nullptr, true);
}

void CreateOverlay() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.BackendPlatformName = "etm_sdl";
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
}

bool Handle(const SDL_Event& e) {
    if (e.type == g_message_event) {
        Message(UINT(e.user.code), reinterpret_cast<WPARAM>(e.user.data1), reinterpret_cast<LPARAM>(e.user.data2));
        return true;
    }
    switch (e.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED: return false;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: Key(e.key); break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: Button(e.button); break;
        case SDL_EVENT_MOUSE_MOTION: Motion(e.motion); break;
        case SDL_EVENT_MOUSE_WHEEL: Wheel(e.wheel); break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED: Focus(true); break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: Focus(false); break;
        case SDL_EVENT_WINDOW_MINIMIZED: g_minimized = true; break;
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_MAXIMIZED:
        case SDL_EVENT_WINDOW_SHOWN: g_minimized = false; [[fallthrough]];
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: ReadSize(); break;
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
        case SDL_EVENT_DISPLAY_ADDED:
        case SDL_EVENT_DISPLAY_REMOVED:
        case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
            ReadMonitor();
            ReadSize();
            break;
        case SDL_EVENT_GAMEPAD_ADDED: input::Plug(e.gdevice.which, true); break;
        case SDL_EVENT_GAMEPAD_REMOVED: input::Plug(e.gdevice.which, false); break;
    }
    return true;
}

}  // namespace host

}  // namespace app
