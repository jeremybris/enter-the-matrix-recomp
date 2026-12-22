// LOCAL (ETM): the port's settings as tables of rows, by page. The game's own menus show them (src/game/recomp_menu.cpp);
// nothing here draws. Rows come from tables: see launcher_api.h.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <type_traits>
#include <vector>

#include "app/app.h"
#include "app/launcher_api.h"
#include "audio/audio.h"
#include "core/input.h"
#include "core/log.h"

extern uint32_t etm_pad_bind[16], etm_key_bind[16];  // LOCAL (ETM): core/input.cpp

namespace app {

// ---------------------------------------------------------------- the row tables (launcher_api.h)

namespace launcher {

namespace {
struct Registry {
    std::vector<std::pair<std::string, Row>> rows;
    std::vector<std::function<void(bool, std::vector<std::string>&)>> validators;
    std::vector<std::function<void()>> resetters;
};
// One registry per process: the game code can be a separate module with its own copy of this file, so the first copy
// to be asked publishes its address in the environment and the others use it (same source, same layout).
Registry& Reg() {
    static Registry* r = [] {
        // LOCAL (ETM): issue #5. The text is "<process id>:<address>". F1 in game starts the launcher as a child program that
        // inherits this variable, and the address means nothing there (it crashed at once, 0xC0000005): only a copy made by
        // this very process is used.
        char text[48];
        const unsigned long pid = GetCurrentProcessId();
        if (GetEnvironmentVariableA("ETM_LAUNCHER_REG", text, sizeof(text)) && text[0]) {
            if (const char* colon = std::strchr(text, ':')) {
                if (std::strtoul(text, nullptr, 16) == pid) return reinterpret_cast<Registry*>(std::strtoull(colon + 1, nullptr, 16));
            }
        }
        Registry* fresh = new Registry;
        std::snprintf(text, sizeof(text), "%lx:%llx", pid, static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(fresh)));
        SetEnvironmentVariableA("ETM_LAUNCHER_REG", text);
        return fresh;
    }();
    return *r;
}
bool* FlagKey(const char* key) {
    for (const Option& o : kGame.options)
        if (o.flag && !std::strcmp(o.key, key)) return o.flag;
    return nullptr;
}
uint32_t* ValueKey(const char* key) {
    for (const Option& o : kGame.options)
        if (o.value && !std::strcmp(o.key, key)) return o.value;
    return nullptr;
}
Row MakeRow(const char* label, const char* help, std::function<std::string()> show, std::function<void(int)> step) {
    Row r;
    r.label = label;
    r.help = help;
    r.show = std::move(show);
    r.step = std::move(step);
    return r;
}
}  // namespace

Row Toggle(const char* label, bool* v, const char* help) {
    if (!v) return Info(label, [] { return std::string("n/a"); }, help);
    return MakeRow(label, help, [v] { return std::string(*v ? "On" : "Off"); }, [v](int) { *v = !*v; });
}
Row ToggleKey(const char* label, const char* key, const char* help) { return Toggle(label, FlagKey(key), help); }

Row Steps(const char* label, uint32_t* v, std::vector<uint32_t> steps, std::function<std::string(uint32_t)> show,
          const char* help) {
    if (!v || steps.empty()) return Info(label, [] { return std::string("n/a"); }, help);
    std::sort(steps.begin(), steps.end());
    return MakeRow(label, help, [v, show] { return show(*v); }, [v, steps](int dir) {
        if (dir > 0) {
            auto it = std::upper_bound(steps.begin(), steps.end(), *v);
            *v = it == steps.end() ? steps.front() : *it;
        } else {
            auto it = std::lower_bound(steps.begin(), steps.end(), *v);
            *v = it == steps.begin() ? steps.back() : *(it - 1);
        }
    });
}
Row StepsKey(const char* label, const char* key, std::vector<uint32_t> steps, std::function<std::string(uint32_t)> show,
             const char* help) {
    return Steps(label, ValueKey(key), std::move(steps), std::move(show), help);
}
Row Choice(const char* label, uint32_t* v, std::vector<const char*> names, const char* help) {
    if (!v || names.empty()) return Info(label, [] { return std::string("n/a"); }, help);
    uint32_t n = uint32_t(names.size());
    return MakeRow(label, help, [v, names, n] { return std::string(names[*v % n]); },
                   [v, n](int dir) { *v = (*v % n + (dir > 0 ? 1 : n - 1)) % n; });
}
Row Info(const char* label, std::function<std::string()> show, const char* help) {
    Row r = MakeRow(label, help, std::move(show), [](int) {});
    r.info = true;
    return r;
}
Row Action(const char* label, const char* caption, std::function<void()> run, const char* help) {
    Row r = MakeRow(label, help, [caption] { return std::string(caption); }, [run](int) { run(); });
    r.action = true;
    return r;
}
std::vector<uint32_t> Range(uint32_t from, uint32_t to, uint32_t by) {
    std::vector<uint32_t> r;
    for (uint32_t v = from; v <= to && by; v += by) r.push_back(v);
    return r;
}
std::string Percent(uint32_t v) { return std::to_string(v) + "%"; }

void AddRow(const char* page, Row row) { Reg().rows.emplace_back(page, std::move(row)); }
void AddValidator(std::function<void(bool, std::vector<std::string>&)> check) { Reg().validators.push_back(std::move(check)); }
void AddResetter(std::function<void()> reset) { Reg().resetters.push_back(std::move(reset)); }

}  // namespace launcher

namespace {

using launcher::Page;
using launcher::Row;

// settings that may be missing (a game repo without them): always give a place to read and write
bool g_dummy_flag = false;
uint32_t g_dummy_value = 0;
bool& F(const char* key) {
    for (const Option& o : kGame.options)
        if (o.flag && !std::strcmp(o.key, key)) return *o.flag;
    return g_dummy_flag;
}
uint32_t& V(const char* key) {
    for (const Option& o : kGame.options)
        if (o.value && !std::strcmp(o.key, key)) return *o.value;
    return g_dummy_value;
}

// The effect settings (fx_*) are the renderer's: each is used only if Settings has it, as an on/off switch or a strength
// in percent. S is Settings, a template so that a missing one compiles away.
template <class T>
Row Effect(const char* label, T& v, const char* help) {
    if constexpr (std::is_same_v<T, bool>) {
        return launcher::Toggle(label, &v, help);
    } else if constexpr (std::is_enum_v<T>) {  // the colour grade, a choice and not a strength
        static_assert(sizeof(T) == sizeof(uint32_t));
        return launcher::Choice(label, reinterpret_cast<uint32_t*>(&v), {"Original", "Matrix", "Contrast"}, help);
    } else {
        T* p = &v;
        Row r;
        r.label = label;
        r.help = help;
        r.show = [p] { return *p > T(0) ? std::to_string(int(std::lround(double(*p)))) + "%" : std::string("Off"); };
        r.step = [p](int dir) {
            int n = int(std::lround(double(*p))) + dir * 10;
            *p = T(n < 0 ? 100 : n > 100 ? 0 : n);
        };
        return r;
    }
}

template <class T>
void SetEffect(T& v, bool on, int strength) {
    if constexpr (std::is_same_v<T, bool>) v = on;
    else if constexpr (std::is_enum_v<T>) v = T(on ? 1 : 0);
    else v = T(on ? strength : 0);
}

template <class S>
void AddEffects(std::vector<Row>& rows, S& s) {
    if constexpr (requires { s.fx_colour_grade; })
        rows.push_back(Effect("Colour grade", s.fx_colour_grade, "Film-like contrast and colour. Direct3D 12 only."));
    if constexpr (requires { s.fx_antialiasing; })
        rows.push_back(Effect("Anti-aliasing", s.fx_antialiasing, "Smooths jagged edges (FXAA). Direct3D 12 only."));
    if constexpr (requires { s.fx_sharpen; })
        rows.push_back(Effect("Sharpening", s.fx_sharpen, "Brings out texture detail. Direct3D 12 only."));
    if constexpr (requires { s.fx_bloom; })
        rows.push_back(Effect("Bloom", s.fx_bloom, "Glow around bright lights. Direct3D 12 only."));
    if constexpr (requires { s.fx_ssao; })  // LOCAL (ETM)
        rows.push_back(Effect("Ambient occlusion", s.fx_ssao, "Soft shading in corners and where things meet the floor."));
}

// LOCAL (ETM): volumes, in steps of 10
template <class S>
void AddVolumes(std::vector<Row>& rows, S& s) {
    if constexpr (requires { s.vol_master; }) {
        rows.push_back(launcher::Steps("Master volume", &s.vol_master, launcher::Range(0, 100, 10), launcher::Percent, "Overall loudness."));
        rows.push_back(launcher::Steps("Effects volume", &s.vol_effects, launcher::Range(0, 100, 10), launcher::Percent,
                                       "Gunfire, footsteps and other sound effects."));
        rows.push_back(launcher::Steps("Music and speech", &s.vol_streams, launcher::Range(0, 100, 10), launcher::Percent,
                                       "Music, voices and movie sound."));
    }
}

template <class S>
void PresetEffects(S& s, bool on, bool ultra) {
    if constexpr (requires { s.fx_colour_grade; }) SetEffect(s.fx_colour_grade, on, 100);
    if constexpr (requires { s.fx_antialiasing; }) SetEffect(s.fx_antialiasing, on, 100);
    if constexpr (requires { s.fx_sharpen; }) SetEffect(s.fx_sharpen, on, ultra ? 50 : 30);
    if constexpr (requires { s.fx_bloom; }) SetEffect(s.fx_bloom, ultra, 50);
    if constexpr (requires { s.fx_ssao; }) SetEffect(s.fx_ssao, ultra, 25);  // LOCAL (ETM): Ultra only; was 50, reviewers found it too strong (ankle halo, dark)
}

template <class S>
bool SameEffects(const S& a, const S& b) {
    bool same = true;
    if constexpr (requires { a.fx_colour_grade; }) same &= a.fx_colour_grade == b.fx_colour_grade;
    if constexpr (requires { a.fx_antialiasing; }) same &= a.fx_antialiasing == b.fx_antialiasing;
    if constexpr (requires { a.fx_sharpen; }) same &= a.fx_sharpen == b.fx_sharpen;
    if constexpr (requires { a.fx_bloom; }) same &= a.fx_bloom == b.fx_bloom;
    if constexpr (requires { a.fx_ssao; }) same &= a.fx_ssao == b.fx_ssao;
    return same;
}

template <class S>
bool AnyEffect(const S& s) {
    bool any = false;
    if constexpr (requires { s.fx_colour_grade; }) any |= uint32_t(s.fx_colour_grade) != 0;
    if constexpr (requires { s.fx_antialiasing; }) any |= bool(s.fx_antialiasing);
    if constexpr (requires { s.fx_sharpen; }) any |= s.fx_sharpen != 0;
    if constexpr (requires { s.fx_bloom; }) any |= s.fx_bloom != 0;
    if constexpr (requires { s.fx_ssao; }) any |= s.fx_ssao != 0;
    return any;
}

// ---------------------------------------------------------------- the monitor

struct Monitor {
    uint32_t width = 1920, height = 1080, hz = 0;
    double ratio = 16.0 / 9;
    std::string kind = "16:9";  // "21:9 ultrawide" ...
    bool ultrawide = false, super = false;
};

Monitor ReadMonitor(HWND hwnd) {
    Monitor m;
    Mode d = Desktop();
    m.width = std::max(d.width, 1u);
    m.height = std::max(d.height, 1u);
    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof(mi);
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (GetMonitorInfoW(mon, &mi) && EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm)) m.hz = dm.dmDisplayFrequency;
    m.ratio = double(m.width) / m.height;
    m.super = m.ratio >= 3.2;
    m.ultrawide = m.ratio >= 2.2;
    m.kind = m.super ? "32:9 super ultrawide" : m.ultrawide ? "21:9 ultrawide" : m.ratio >= 1.7 ? "16:9"
             : m.ratio >= 1.55 ? "16:10" : m.ratio >= 1.45 ? "3:2" : "4:3";
    return m;
}

Monitor g_monitor;

// ---------------------------------------------------------------- presets

enum Preset { Original, Remastered, Ultra, kPresets };
const char* kPresetNames[] = {"Original", "Remastered", "Ultra"};
// everything a preset sets; display mode, camera feel, intro, statistics and bug fixes stay the player's
struct Look {
    Settings s;
    bool ultrawide, cutscenes, camera, movement;
    uint32_t span;
};

Look Now() { return {Get(), F("ultrawide"), F("ultrawide_cutscenes"), F("free_camera"), F("free_movement"), V("hud_span")}; }

void Put(const Look& l) {
    Get() = l.s;
    F("ultrawide") = l.ultrawide;
    F("ultrawide_cutscenes") = l.cutscenes;
    F("free_camera") = l.camera;
    F("free_movement") = l.movement;
    V("hud_span") = l.span;
}

Look Make(Preset p) {
    Look l = Now();
    bool original = p == Original, ultra = p == Ultra;
    uint32_t height = std::max(Desktop().height, 480u);
    l.s.render_percent = original ? (480 * 100 + height / 2) / height : ultra ? 150 : 100;
    l.s.aniso = original ? 0 : 16;
    l.s.motion_blur = ultra;
    PresetEffects(l.s, !original, ultra);
    l.ultrawide = !original;
    l.cutscenes = false;
    l.camera = l.movement = !original;
    l.span = original ? 0 : g_monitor.super ? 290 : 100;
    return l;
}

bool Matches(Preset p) {
    Look a = Make(p), b = Now();
    return a.s.render_percent == b.s.render_percent && a.s.aniso == b.s.aniso && a.s.motion_blur == b.s.motion_blur &&
           SameEffects(a.s, b.s) && a.ultrawide == b.ultrawide && a.cutscenes == b.cutscenes && a.camera == b.camera &&
           a.movement == b.movement && a.span == b.span;
}

// ---------------------------------------------------------------- validation

// notes for the player; with fix, also corrects what the game cannot use
void Validate(bool fix, std::vector<std::string>& notes) {
    Settings& s = Get();
    auto note = [&](const char* t) { notes.push_back(t); };
    if (s.render_percent < 25 || s.render_percent > 200) {
        note("Render resolution is outside 25% to 200%: it will be limited.");
        if (fix) s.render_percent = std::clamp(s.render_percent, 25u, 200u);
    }
    if (s.fps_cap > kFpsCapRefresh && (s.fps_cap < 20 || s.fps_cap > 1000)) {
        note("Frame rate is not usable: it will be set to 60.");
        if (fix) s.fps_cap = 60;
    }
    if ((s.width == 0) != (s.height == 0)) {
        note("Output resolution has only one side set: the desktop mode will be used.");
        if (fix) s.width = s.height = 0;
    }
    if (s.width && s.height && (s.width < 640 || s.height < 480)) {
        note("Output resolution is under 640 x 480: the desktop mode will be used.");
        if (fix) s.width = s.height = 0;
    }
    if (s.aniso != 0 && s.aniso != 2 && s.aniso != 4 && s.aniso != 8 && s.aniso != 16) {
        note("Anisotropic filtering must be 0, 2, 4, 8 or 16.");
        if (fix) s.aniso = 16;
    }
    if (s.audio_output > audio::kOutputMono) {
        note("Audio output is unknown: Auto will be used.");
        if (fix) s.audio_output = audio::kOutputAuto;
    }
    if (V("camera_sensitivity") < 10 || V("camera_sensitivity") > 400) {
        note("Camera sensitivity is outside 10% to 400%: it will be limited.");
        if (fix) V("camera_sensitivity") = std::clamp(V("camera_sensitivity"), 10u, 400u);
    }
    if (V("hud_span") > 300) {
        note("HUD span is above 300%: it will be limited.");
        if (fix) V("hud_span") = 300;
    }
    if (F("ultrawide_cutscenes") && !F("ultrawide")) {
        note("Ultrawide cutscenes need Ultrawide: they will be turned off.");
        if (fix) F("ultrawide_cutscenes") = false;
    }
    for (auto& v : launcher::Reg().validators) v(fix, notes);
}

// ---------------------------------------------------------------- pages

std::string Sized(uint32_t w, uint32_t h) { return std::to_string(w) + " x " + std::to_string(h); }

// the desktop's resolutions
std::vector<std::pair<uint32_t, uint32_t>> Modes() {
    std::vector<std::pair<uint32_t, uint32_t>> m;
    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &dm); i++)
        if (dm.dmPelsWidth >= 800 && dm.dmPelsHeight >= 600) m.emplace_back(dm.dmPelsWidth, dm.dmPelsHeight);
    std::sort(m.begin(), m.end(), [](auto& a, auto& b) { return a.first * a.second < b.first * b.second; });
    m.erase(std::unique(m.begin(), m.end()), m.end());
    return m;
}

// ---------------------------------------------------------------- the player's own controls (Gamepad, Keyboard & mouse)
// A row is one game button or action; its value is the button or key that does it. Accept on the row, then press the new
// one (Esc, or 8 seconds, cancels). The one that had it takes this one's old place, so nothing is left without a button.
struct Listen {
    int kind = 0;  // 1 gamepad, 2 keyboard and mouse
    int index = 0;
    bool armed = false;  // everything has been let go since the row was chosen
    double since = 0;
} g_listen;
std::atomic<bool> g_listening{false};
bool g_ps_names = false;

void ListenFor(int kind, int index) {
    g_listen = Listen{kind, index, false, 0};
    g_listening = kind != 0;
    input::SetRaw(kind != 0);  // the pad as it is, not with the player's own buttons
}

const char* PadName(int i) {
    static const char* xbox[16] = {"D-pad up", "D-pad down", "D-pad left", "D-pad right", "Menu", "View", "L3", "R3",
                                   "A", "B", "X", "Y", "RB", "LB", "LT", "RT"};
    static const char* ps[16] = {"D-pad up", "D-pad down", "D-pad left", "D-pad right", "Options", "Create", "L3", "R3",
                                 "Cross", "Circle", "Square", "Triangle", "R1", "L1", "L2", "R2"};
    return (g_ps_names ? ps : xbox)[i & 15];
}
int PadTarget(int f) {
    const uint32_t b = etm_pad_bind[f];
    return b == 0 ? f : b == 17 ? -1 : int(b) - 1;
}
std::string PadRowValue(int t) {
    if (g_listen.kind == 1 && g_listen.index == t) return "Press a button...";
    for (int f = 0; f < 16; f++)
        if (PadTarget(f) == t) return PadName(f);
    return "None";
}
void PadSet(int t, int f) {  // the physical button f now does what the game's button t is
    const int tf = PadTarget(f);
    for (int g = 0; g < 16; g++)
        if (g != f && PadTarget(g) == t) etm_pad_bind[g] = tf < 0 ? 17u : uint32_t(tf) + 1;
    etm_pad_bind[f] = uint32_t(t) + 1;
    for (int i = 0; i < 16; i++)
        if (etm_pad_bind[i] == uint32_t(i) + 1) etm_pad_bind[i] = 0;
}

constexpr int kKeyDefault[16] = {'W', 'A', 'S', 'D', VK_LSHIFT, VK_LCONTROL, VK_SPACE, 'Q', 'E', 'F', 'G', 'V',
                                 VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_TAB};
int KeyVk(int i) { return etm_key_bind[i] ? int(etm_key_bind[i]) : kKeyDefault[i]; }
std::string VkName(int vk) {
    switch (vk) {
        case VK_LBUTTON: return "Left click";
        case VK_RBUTTON: return "Right click";
        case VK_MBUTTON: return "Middle click";
        case VK_XBUTTON1: return "Mouse button 4";
        case VK_XBUTTON2: return "Mouse button 5";
        case VK_LSHIFT: return "Left Shift";
        case VK_RSHIFT: return "Right Shift";
        case VK_LCONTROL: return "Left Ctrl";
        case VK_RCONTROL: return "Right Ctrl";
        case VK_SPACE: return "Space";
        case VK_TAB: return "Tab";
        case VK_RETURN: return "Enter";
        case VK_BACK: return "Backspace";
    }
    LONG scan = LONG(MapVirtualKeyW(UINT(vk), MAPVK_VK_TO_VSC)) << 16;
    if ((vk >= VK_PRIOR && vk <= VK_DOWN) || vk == VK_INSERT || vk == VK_DELETE) scan |= 1 << 24;  // the extended keys
    wchar_t w[64] = {};
    if (GetKeyNameTextW(scan, w, 64) > 0) {
        char u[128] = {};
        WideCharToMultiByte(CP_UTF8, 0, w, -1, u, sizeof(u), nullptr, nullptr);
        return u;
    }
    return "Key " + std::to_string(vk);
}
std::string KeyRowValue(int i) {
    if (g_listen.kind == 2 && g_listen.index == i) return "Press a key...";
    return VkName(KeyVk(i));
}
void KeySet(int i, int vk) {
    const int old = KeyVk(i);
    for (int j = 0; j < 16; j++)
        if (j != i && KeyVk(j) == vk) etm_key_bind[j] = uint32_t(old);
    etm_key_bind[i] = uint32_t(vk);
    for (int j = 0; j < 16; j++)
        if (int(etm_key_bind[j]) == kKeyDefault[j]) etm_key_bind[j] = 0;
}
bool KeyCanBind(int vk) {
    if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU || vk == VK_LWIN ||
        vk == VK_RWIN || vk == VK_ESCAPE || vk == VK_CAPITAL || vk == VK_NUMLOCK || vk == VK_SCROLL)
        return false;
    return !(vk >= VK_F1 && vk <= VK_F12);  // the host's own shortcuts
}

// one frame of listening: ends it when a button or key goes down
void PollListen(double now) {
    if (!g_listen.kind) return;
    if (g_listen.since == 0) g_listen.since = now;
    int found = -1;
    if (g_listen.kind == 1) {
        for (int port = 0; port < 4 && found < 0; port++) {
            input::Pad p = input::Poll(port);
            if (!p.connected) continue;
            for (int i = 0; i < 8 && found < 0; i++)
                if ((p.buttons >> i) & 1) found = i;
            for (int i = 0; i < 8 && found < 0; i++)
                if (p.analog[i] > 100) found = 8 + i;
        }
    } else {
        for (int vk = 1; vk < 255 && found < 0; vk++)
            if ((GetAsyncKeyState(vk) & 0x8000) && vk != VK_ESCAPE && KeyCanBind(vk)) found = vk;
    }
    if (found < 0) {
        g_listen.armed = true;
    } else if (g_listen.armed) {
        if (g_listen.kind == 1) PadSet(g_listen.index, found);
        else KeySet(g_listen.index, found);
        ListenFor(0, 0);
        return;
    }
    if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) || now - g_listen.since > 8.0) ListenFor(0, 0);
}

launcher::Row MakeBindRow(const char* label, const char* help, std::function<std::string()> show, std::function<void(int)> step) {
    launcher::Row r;
    r.label = label;
    r.help = help;
    r.show = std::move(show);
    r.step = [step](int dir) { if (dir > 0) step(dir); };
    return r;
}

void ResetAll();

std::vector<Page> MakePages() {
    Settings& s = Get();
    using namespace launcher;
    std::vector<Page> pages{{"Display", {}}, {"Graphics", {}}, {"Controls", {}}, {"Gamepad", {}}, {"Keyboard", {}}, {"Audio", {}},
                            {"Game", {}},    {"Mods", {}},     {"Language", {}}, {"Saves", {}}, {"About", {}}};
    auto at = [&](const char* name) -> std::vector<Row>& {
        for (Page& p : pages)
            if (p.name == name) return p.rows;
        pages.insert(pages.end() - 1, Page{name, {}});
        return (pages.end() - 2)->rows;
    };

    {  // Display
        auto& d = at("Display");
        d.push_back(Choice("Display mode", reinterpret_cast<uint32_t*>(&s.display_mode), {"Fullscreen", "Borderless", "Windowed"},
                           "Borderless fills the screen and switches away cleanly. Fullscreen takes the display over."));
        static auto modes = Modes();
        Row res;
        res.label = "Output resolution";
        res.help = "Desktop uses your screen's own resolution. In Windowed mode this is the window's size.";
        res.show = [] { return Get().width && Get().height ? Sized(Get().width, Get().height) : std::string("Desktop"); };
        res.step = [](int dir) {
            Settings& s = Get();
            int n = int(modes.size()) + 1, cur = 0;  // 0 is the desktop
            for (int i = 0; i < int(modes.size()); i++)
                if (modes[i].first == s.width && modes[i].second == s.height) cur = i + 1;
            cur = (cur + n + dir) % n;
            s.width = cur ? modes[cur - 1].first : 0;
            s.height = cur ? modes[cur - 1].second : 0;
        };
        d.push_back(res);
        d.push_back(Steps("Render resolution", &s.render_percent, {25, 33, 44, 50, 67, 75, 100, 125, 150, 175, 200}, Percent,
                          "Percent of your screen's height. Above 100 is supersampling: smoother, and heavier."));
        d.push_back(Steps("Frame rate", &s.fps_cap, {30, 60, 90, 120, 144, 165, 240, kFpsCapRefresh, 0},  // LOCAL (ETM): the game's rate too
                          [](uint32_t v) {
                              return v == 0 ? std::string("Unlimited") : v == kFpsCapRefresh ? std::string("Monitor refresh")
                                     : v == 60 ? std::string("60 fps (original)") : std::to_string(v) + " fps";
                          },
                          "How fast the game runs during play. 60 is the console's own. Monitor refresh matches your screen; with VSync "
                          "on, rates above it are held to it."));
        d.push_back(Toggle("VSync", &s.vsync, "Stops tearing."));
        d.push_back(ToggleKey("Ultrawide", "ultrawide", "Fills 21:9 and 32:9 screens with a wider view, not a stretch."));
        Row cut = ToggleKey("Ultrawide cutscenes", "ultrawide_cutscenes",
                            "In-engine cutscenes fill the screen too. You may see actors waiting off stage.");
        cut.visible = [] { return F("ultrawide"); };
        d.push_back(cut);
        Row fill = ToggleKey("Movie side fill", "movie_fill",
                             "Films keep their shape; the screen sides get a dimmed copy of the picture instead of black bars.");
        fill.visible = [] { return F("ultrawide"); };
        d.push_back(fill);
        Row span = StepsKey("HUD span", "hud_span", Range(0, 300, 10), Percent,
                            "0 keeps the HUD in the 16:9 centre, 100 reaches the 21:9 edges, 290 the 32:9 edges.");
        span.visible = [] { return F("ultrawide"); };
        d.push_back(span);
    }
    {  // Graphics
        auto& g = at("Graphics");
        Row look;
        look.label = "Look";
        look.help = "Original: as on the Xbox, 480 lines. Remastered: your screen's resolution, light picture polish. "
                    "Ultra: everything up, for a strong graphics card. It changes the rows on this page and Display.";
        look.show = [] {
            for (int i = 0; i < kPresets; i++)
                if (Matches(Preset(i))) return std::string(kPresetNames[i]);
            return std::string("Custom");
        };
        look.step = [](int dir) {
            int now = -1;
            for (int i = 0; i < kPresets && now < 0; i++)
                if (Matches(Preset(i))) now = i;
            Put(Make(now < 0 ? Remastered : Preset((now + (dir > 0 ? 1 : kPresets - 1)) % kPresets)));
        };
        g.push_back(look);
        g.push_back(Choice("Renderer", reinterpret_cast<uint32_t*>(&s.renderer), {"Direct3D 11", "Direct3D 12", "Vulkan"},
                           "Direct3D 12 has every effect. One that fails to start gives way to the others. Changes when the game starts again."));
        g.push_back(Steps("Anisotropic filtering", &s.aniso, {0, 2, 4, 8, 16},
                          [](uint32_t v) { return v ? std::to_string(v) + "x" : std::string("Game"); },
                          "Keeps floors and walls sharp at an angle."));
        {  // LOCAL (ETM): low latency
            Row ll = Toggle("Low latency", &s.low_latency,
                            "Stops the graphics card queuing frames ahead, so the picture follows your input sooner. "
                            "Direct3D 12 only. Takes effect when the game starts.");
            ll.visible = [] { return Get().renderer == Renderer::D3D12; };
            g.push_back(ll);
        }
        g.push_back(Toggle("Motion blur",&s.motion_blur, "Camera motion blur. Direct3D 12 only. F2 switches it in game."));
        AddEffects(g, s);
    }
    {  // Gamepad and Keyboard & mouse: the player's own buttons (core/input.cpp, keyboard.cpp)
        auto& g = at("Gamepad");
        static const char* kLabel[16] = {"D-pad up (Up)", "D-pad down (Down)", "D-pad left (Left)", "D-pad right (Right)",
                                         "Menu / Options (Start)", "View / Create (Back)", "Left stick click (L3)",
                                         "Right stick click (R3)", "A / Cross", "B / Circle", "X / Square", "Y / Triangle",
                                         "RB / R1", "LB / L1", "LT / L2", "RT / R2"};
        static const int kOrder[16] = {8, 9, 10, 11, 12, 13, 14, 15, 0, 1, 2, 3, 4, 5, 6, 7};
        for (int k = 0; k < 16; k++) {
            const int t = kOrder[k];
            g.push_back(MakeBindRow(kLabel[t],
                                      "Select this, then press the button on your controller that should act as this game button. "
                                      "Esc or 8 seconds cancels.",
                                      [t] { return PadRowValue(t); }, [t](int) { ListenFor(1, t); }));
        }
        g.push_back(Action("Reset gamepad buttons", "Reset",
                           [] { for (uint32_t& b : etm_pad_bind) b = 0; },
                           "Puts every button back where the game has it."));
        auto& kb = at("Keyboard");
        static const char* kAct[16] = {"Move forward", "Move left", "Move back", "Move right", "Focus (bullet time)", "Walk",
                                       "Jump", "Punch", "Kick", "Action", "Secondary weapon", "First person", "Fire",
                                       "Target (hold)", "Throw", "Weapons menu"};
        for (int i = 0; i < 16; i++)
            kb.push_back(MakeBindRow(kAct[i],
                                       "Select this, then press the key or mouse button for it. Esc cancels. "
                                       "The mouse moves the camera, the wheel changes weapon.",
                                       [i] { return KeyRowValue(i); }, [i](int) { ListenFor(2, i); }));
        kb.push_back(Action("Reset keys", "Reset", [] { for (uint32_t& b : etm_key_bind) b = 0; },
                            "Puts every key back where it was."));
    }
    {  // Mods: what goes past the original game; the cheats add themselves below these (src/game/cheats.cpp)
        auto& m = at("Mods");
        Row fg = Toggle("Frame generation", &s.frame_generation,
                        "Draws extra pictures between the game's own, up to your screen's refresh rate. Adds a little input delay. "
                        "F3 switches it in game.");
        fg.visible = [] { return Get().renderer == Renderer::D3D12; };
        m.push_back(fg);
        m.push_back(Choice("On-screen stats", &s.stats_overlay, {"Off", "FPS", "Full"},
                           "A frame rate counter, or the full statistics, in the corner of the picture. F4 switches it in game."));
        m.push_back(Toggle("HD textures", &s.custom_textures,
                           "Uses images from textures\\replacement beside the game in place of the game's own."));
        m.push_back(Action("Texture mods folder", "Open",
                           [] {
                               std::filesystem::path dir = ExeDir() / L"textures" / L"replacement";
                               std::error_code ec;
                               std::filesystem::create_directories(dir, ec);
                               ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                           },
                           "Put texture packs for the game in this folder: images named like the ones in textures\\dumps."));
    }
    {  // Controls
        auto& c = at("Controls");
        c.push_back(ToggleKey("Free camera", "free_camera", "Third-person camera on the right stick."));
        c.push_back(ToggleKey("Free movement", "free_movement", "Left stick moves relative to the camera. Needs free camera."));
        c.push_back(StepsKey("Camera sensitivity", "camera_sensitivity", Range(10, 400, 10), Percent, "How fast the camera turns."));
        c.push_back(ToggleKey("Invert look X", "invert_look_x", "Left and right swapped."));
        c.push_back(ToggleKey("Invert look Y", "invert_look_y", "Up and down swapped."));
        c.push_back(ToggleKey("Adaptive triggers", "pad_adaptive_triggers",
                              "DualSense: the right trigger clicks like a weapon. Read when the pad is plugged in."));
        // LOCAL (ETM): 2 = combat layout (core/input.cpp LoadRemap); ETM_PAD_REMAP overrides both
        c.push_back(StepsKey("Back paddles", "pad_paddles", {0, 1, 2},
                             [](uint32_t v) { return std::string(v == 2 ? "Combat" : v ? "A X Y B" : "Off"); },
                             "Edge/Elite back buttons. A X Y B: right back A, left back X, right Fn Y, left Fn B. "
                             "Combat: jump, focus, first person, throw."));
    }
    {  // Audio
        auto& a = at("Audio");
        AddVolumes(a, s);
        a.push_back(Choice("Speakers", &s.audio_output, {"Auto", "Stereo", "Surround", "Mono"},
                           "Auto follows your Windows speaker setup. Surround needs a 5.1 or 7.1 output."));
    }
    {  // Game
        auto& g = at("Game");
        g.push_back(ToggleKey("Skip intro", "skip_intro", "Goes past the start-up logos when the game starts."));
        g.push_back(ToggleKey("Bug fixes", "bug_fixes", "Fixes for the original game's own bugs. Leave on to play. Changes when the game starts again."));
        g.push_back(ToggleKey("Achievements", "achievements", "Tracks your progress and shows a pop-up when you earn one."));
        g.push_back(Toggle("Title bar statistics", &s.title_stats, "FPS and frame times in the window title."));
        g.push_back(Action("All settings to default", "Reset", [] { ResetAll(); },
                           "Puts every setting on these pages back to its default. Your buttons and keys stay as they are."));
    }
    {  // Saves and extras
        auto& e = at("Saves");
        e.push_back(Action("Game folder", "Open", [] { ShellExecuteW(nullptr, L"open", ExeDir().c_str(), nullptr, nullptr, SW_SHOWNORMAL); },
                           "Opens the folder with the game, settings.toml and the logs."));
        e.push_back(Toggle("Dump textures", &s.dump_textures, "Saves each texture once to textures\\dumps, for making replacements."));
        e.push_back(Choice("Dump format", &s.texture_dump_format, {"PNG", "DDS"}, "File type for dumped textures."));
        e.push_back(Info("Co-op host", [] { return Get().join_ip.empty() ? std::string("Search the network") : Get().join_ip; },
                         "System link also asks this address. Its line in settings.toml is called join ip, with an underscore."));
    }
    {  // About
        auto& a = at("About");
        a.push_back(Info("Version", [] { return std::string(kVersion); }, "Enter the Matrix Remastered."));
        a.push_back(Info("Monitor",
                         [] {
                             std::string t = Sized(g_monitor.width, g_monitor.height);
                             if (g_monitor.hz) t += "  " + std::to_string(g_monitor.hz) + " Hz";
                             return t;
                         },
                         "The screen the game opens on."));
        a.push_back(Info("Shape", [] { return g_monitor.kind; }, "Ultrawide is detected from the screen's shape."));
        a.push_back(Info("Remastered by", [] { return std::string("TheRealAfsan"); },
                         "Enter the Matrix Remastered, a fan-made port. Developed by Twilight Orchard, created by TheRealAfsan."));
        a.push_back(Info("Built on", [] { return std::string("XboxXBE-Recomp"); },
                         "XboxXBE-Recomp by TGP482 (MIT). Also SDL (zlib), Dear ImGui, toml++, Zydis (MIT) and the DirectX Shader Compiler."));
        a.push_back(Info("Licences", [] { return std::string("In the game folder"); },
                         "The full licences are in the THIRD PARTY text file, in the game folder. The game and its names belong to their owners."));
    }
    // rows from the rest of the port
    for (auto& [page, row] : launcher::Reg().rows) at(page.c_str()).push_back(row);
    pages.erase(std::remove_if(pages.begin(), pages.end(), [](const Page& p) { return p.rows.empty(); }), pages.end());
    return pages;
}

void ResetAll() {
    Settings& s = Get();
    Put(Make(Remastered));
    s.display_mode = DisplayMode::Borderless;
    s.width = s.height = 0;
    s.vsync = s.title_stats = true;
    s.frame_generation = false;
    s.low_latency = false;  // LOCAL (ETM): low latency
    s.stats_overlay = 0;
    s.fps_cap = 60;
    s.renderer = DefaultRenderer();
    s.custom_textures = true;
    s.dump_textures = false;
    s.texture_dump_format = 0;
    s.audio_output = audio::kOutputAuto;
    if constexpr (requires { s.vol_master; }) s.vol_master = s.vol_effects = s.vol_streams = 100;
    V("camera_sensitivity") = 100;
    F("invert_look_x") = F("invert_look_y") = false;
    F("skip_intro") = F("bug_fixes") = true;
    for (auto& r : launcher::Reg().resetters) r();
}

}  // namespace

namespace launcher {

namespace {
struct Screen {
    DisplayMode mode;
    uint32_t width, height;
    bool operator==(const Screen&) const = default;
} g_screen;  // as last applied
Screen ScreenNow() { return {Get().display_mode, Get().width, Get().height}; }
}  // namespace

std::vector<Page> Pages() {
    g_monitor = ReadMonitor(static_cast<HWND>(Window()));
    const int family = input::Family(0);
    g_ps_names = family == 2 || family == 3;
    g_screen = ScreenNow();
    return MakePages();
}

void Changed() {
    audio::SetVolumes(Get().vol_master, Get().vol_effects, Get().vol_streams);
    audio::SetOutputMode(Get().audio_output);
    Save();  // the window can be closed with a page open
}

void Finish() {
    std::vector<std::string> notes;
    Validate(true, notes);
    Changed();
    if (const Screen now = ScreenNow(); !(now == g_screen)) {
        g_screen = now;
        ApplyDisplay();
    }
}

void FirstRun() {
    g_monitor = ReadMonitor(nullptr);
    if (!g_monitor.ultrawide) return;
    F("ultrawide") = true;
    V("hud_span") = g_monitor.super ? 290 : 100;
}

bool Listening() { return g_listening; }
void PollListening(double now) { PollListen(now); }

}  // namespace launcher

}  // namespace app
