// LOCAL (ETM): the port's settings inside the game's own menus: "Recomp" on the Options screen and in the pause menu.
//
// Everything on the pages is drawn by the game: its text, its framed box (0x14ED50), its button bar (0x152C40), its
// highlight pulse ([0x339A20], stepped by 0x14BBC0) and its menu sounds. The rows are the tables of app/launcher.cpp.
//
// Options: 0x157A40 (thiscall, ecx = front end [0x37C820], no arguments, returns 1) runs and draws that screen. fe + 0x24
// is its state, 1 while its list is up. The fifth row is added when the list is built (0x148A00's call at 0x157B9A);
// the accepted row goes to fe + 0xC90. While a page is open the function is replaced: background film, page, button bar.
//
// Pause: [0x374B8C] is the pause menu's object while it is up: +0 the selected row, +0xD4 its page, 0 the first one.
// 0x12DF70 updates it (and leaves on Start), 0x12DEE0 draws it once [HUD + 0xAA8], its fade, is at 180. The first page's
// rows are 31 apart from y 170. It has 5 rows, 4 in one language, 2 in co-op; ours comes after them.
//
// Hacking: 0x173D60 (thiscall, no arguments) runs and draws the hacking system, 0x15A290 (thiscall, text id) prints a
// text: 80 is what CHEAT and CHEAT.EXE answer without a code, 0x1656E0 (thiscall) runs CHEAT with one. Either opens the
// Cheats page alone, in place of the system's screen; back leads to its prompt. The system has an action table of its own
// and keeps the menus' at + 0xD20.
//
// F1 opens the pages from play (it presses Start) and from the pause menu and the Options screen, and closes them.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <string>
#include <vector>

#include "app/app.h"
#include "app/launcher_api.h"
#include "core/input.h"
#include "core/log.h"
#include "cpu/x86_ops.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

X86_EXTERN_FUNC(__imp__sub_00148A00);
X86_EXTERN_FUNC(__imp__sub_00157A40);
X86_EXTERN_FUNC(__imp__sub_0012DF70);
X86_EXTERN_FUNC(__imp__sub_0012DEE0);
X86_EXTERN_FUNC(__imp__sub_00173D60);
X86_EXTERN_FUNC(__imp__sub_0015A290);

void EtmToast(const std::string& text);  // shortcuts.cpp
bool EtmPlaying();                       // keyboard.cpp

namespace {
using app::launcher::Page;
using app::launcher::Row;

constexpr uint32_t kFrontEnd = 0x37C820, kHud = 0x3746E0, kPause = 0x374B8C, kLevel = 0x376FD0, kLanguage = 0x376FD8, kHudFlags = 0x37649C;
constexpr uint32_t kAddElement = 0x148ED0, kOptionsReturn = 0x157B9F;
// the first USA release has one front end screen less before Options, and the front end's later fields 4 lower
#ifdef ETM_REV0
constexpr uint32_t kOptionsScreen = 7, kPicked = 0xC8C, kFilm = 0x6428;
#else
constexpr uint32_t kOptionsScreen = 8, kPicked = 0xC90, kFilm = 0x642C;
#endif
constexpr uint32_t kFilms = 0x1CC, kRecompRow = 4;
constexpr char16_t kLabel[] = u"Recomp";

// the page's place on the game's 640 x 480 screen; the button bar starts at 377
constexpr int kLeft = 66, kValue = 340, kTop = 74, kStep = 24, kRows = 10, kHelpTop = 322, kWidth = 508;

enum class Where { None, Options, Pause, Hacking };
struct Menu {
    Where where = Where::None;
    std::vector<Page> pages;
    int page = -1;  // -1 the list of pages
    int category = 0, row = 0, top = 0;
    bool settle = true;  // until every button is up
    int direction = 0;   // held: 1 up, 2 down, 3 left, 4 right
    double repeat = 0;
} g_menu;
std::atomic<bool> g_f1{false};
uint32_t g_hacking = 0;      // the hacking system's object while its CHEAT page is open
double g_hacking_seen = 0;   // when it last ran
double g_open_pause = 0;  // until this time, a pause menu that comes up opens on our pages

double Now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
uint32_t Read(uint32_t object, uint32_t offset) {
    return object >= 0x10000 && !(object & 3) && mem::IsCommitted(object + offset) ? kernel::R32(object + offset) : 0;
}

// ---------------------------------------------------------------- calls into the game

// Calls a function of the game from inside a hook and leaves the registers as they were.
uint32_t Call(X86Context& ctx, uint32_t fn, std::initializer_list<uint32_t> args, uint32_t ecx = 0) {
    const X86Context saved = ctx;
    ctx.ecx = ecx;
    const uint32_t result = kernel::CallGuest(ctx, fn, args);
    ctx = saved;
    return result;
}
uint32_t CallAt(X86Context& ctx, uint32_t pointer, std::initializer_list<uint32_t> args) {
    return Call(ctx, kernel::R32(pointer), args);
}

void Sound(X86Context& ctx, uint32_t id) { CallAt(ctx, 0x3766B8, {1, id, 0, 0, 0, 0, 0}); }
void MoveSound(X86Context& ctx) { Sound(ctx, 0x35D); }
void BackSound(X86Context& ctx) { Sound(ctx, 0x359); }

// what the game's menus ask for, by its numbers; the table at 0x3736F0 has the action of each of its 25 buttons and
// stick directions, so more than one can do the same
enum Action : uint32_t { kUp, kDown, kLess, kMore, kAccept, kPauseBack, kOptionsBack };
constexpr uint32_t kActions = 0x3736F0, kButtons = 25, kStart = 1, kB = 6;

bool ButtonPressed(X86Context& ctx, uint32_t button) {
    return (Call(ctx, 0x112680, {button}, Call(ctx, 0x1127C0, {0, 0})) & 0xFF) != 0;
}
uint32_t ActionOf(uint32_t button) {
    return kernel::R32((g_menu.where == Where::Hacking ? g_hacking + 0xD20 : kActions) + button * 4);
}
bool Pressed(X86Context& ctx, Action action) {
    if (g_menu.where == Where::Hacking) {
        for (uint32_t i = 0; i < kButtons; i++)
            if (ActionOf(i) == action && ButtonPressed(ctx, i)) return true;
        return false;
    }
    return (Call(ctx, 0x112850, {action}, Call(ctx, 0x1127C0, {0, 0})) & 0xFF) != 0;
}
bool ButtonHeld(X86Context& ctx, uint32_t button) {
    return (Call(ctx, 0x1125D0, {button}, Call(ctx, 0x1127C0, {0, 0})) & 0xFF) != 0;
}
bool Held(X86Context& ctx, Action action) {
    for (uint32_t i = 0; i < kButtons; i++)
        if (ActionOf(i) == action && ButtonHeld(ctx, i)) return true;
    // the left stick, which the table can leave out
    return action <= kMore && ButtonHeld(ctx, action == kUp ? 16 : action == kMore ? 17 : action == kDown ? 18 : 19);
}
bool BackPressed(X86Context& ctx) {
    if (g_menu.where == Where::Hacking && ButtonPressed(ctx, kB)) return true;  // no back in the table it keeps
    return Pressed(ctx, g_menu.where == Where::Pause ? kPauseBack : kOptionsBack);
}
bool StartPressed(X86Context& ctx) { return ButtonPressed(ctx, kStart); }

uint32_t Font() {
    if (g_menu.where != Where::Pause) {
        const uint32_t fe = kernel::R32(kFrontEnd);
        return fe && kernel::R32(fe + 0x74) ? fe + 0x2C : kernel::R32(0x376788);
    }
    return Read(kernel::R32(kHud), 0xF0);
}

struct Style {
    int x, y, w, h;           // of a character
    int r = 160, g = 160, b = 160;
    int width = 0;            // wraps here, 0 never
    int gap = 4;              // between lines
};

// Draws a text, or only measures it; its width comes back.
int Text(X86Context& ctx, const std::string& text, const Style& s, bool measure = false) {
    if (text.empty()) return 0;
    const X86Context saved = ctx;
    const size_t n = std::min<size_t>(text.size(), 400);
    ctx.esp = (ctx.esp - 0x600) & ~15u;
    const uint32_t cfg = ctx.esp, element = cfg + 0x80, size = cfg + 0xA0, chars = cfg + 0xC0;
    for (uint32_t i = 0; i < 0xC0; i += 4) kernel::W32(cfg + i, 0);
    kernel::W32(cfg, Font());
    kernel::W32(cfg + 0x30, uint32_t(s.x));
    kernel::W32(cfg + 0x34, uint32_t(s.y));
    kernel::W32(cfg + 0x38, g_menu.where == Where::Pause ? 10 : 0);
    kernel::W32(cfg + 0x3C, uint32_t(s.w));
    kernel::W32(cfg + 0x40, uint32_t(s.h));
    kernel::W32(cfg + 0x44, 2);
    kernel::W32(cfg + 0x48, uint32_t(s.gap));
    kernel::W32(cfg + 0x4C, uint32_t(s.r));
    kernel::W32(cfg + 0x50, uint32_t(s.g));
    kernel::W32(cfg + 0x54, uint32_t(s.b));
    kernel::W32(cfg + 0x58, 255);
    kernel::W32(cfg + 0x5C, uint32_t(s.width));
    for (size_t i = 0; i < n; i++) kernel::W16(chars + uint32_t(i) * 2, uint8_t(text[i]) < 0x80 ? uint8_t(text[i]) : '?');
    kernel::W16(chars + uint32_t(n) * 2, 0);
    kernel::W32(element, cfg);
    kernel::W32(element + 4, chars);
    kernel::CallGuest(ctx, kernel::R32(0x376760), {element, 0, measure ? 1u : 0u, measure ? size : 0u, measure ? size + 4 : 0u});
    const int width = measure ? int(kernel::R32(size)) : 0;
    ctx = saved;
    return width;
}

// a text on one line, its letters narrowed when it is wider than there is room for
void Line(X86Context& ctx, const std::string& text, Style s, int room) {
    const int width = Text(ctx, text, s, true);
    if (width > room) s.w = std::max(6, s.w * room / width);
    Text(ctx, text, s);
}

void Box(X86Context& ctx, int x, int y, int w, int h, int alpha, int r, int g, int b) {
    Call(ctx, 0x14ED50, {uint32_t(x), uint32_t(y), uint32_t(w), uint32_t(h), uint32_t(alpha), uint32_t(r), uint32_t(g),
                         uint32_t(b), 0x326918, g_menu.where == Where::Pause ? 10u : 0u, 0});
}

int PulseLevel() {
    const uint32_t bits = kernel::R32(0x339A20);
    float f;
    std::memcpy(&f, &bits, 4);
    return std::clamp(int(f), 0, 255);
}

// behind the selected row, as each of the two menus marks its own
void Highlight(X86Context& ctx, int y, int h) {
    if (g_menu.where == Where::Pause) Box(ctx, kLeft - 8, y - 7, kWidth + 16, h + 14, 255, 0, PulseLevel() / 4, 0);
    else Box(ctx, kLeft - 8, y - 7, kWidth + 16, h + 14, PulseLevel(), 0x3C, 0x80, 0x3C);
}

// ---------------------------------------------------------------- the pages

std::vector<const Row*> Rows() {
    std::vector<const Row*> rows;
    if (g_menu.page >= 0 && g_menu.page < int(g_menu.pages.size()))
        for (const Row& r : g_menu.pages[size_t(g_menu.page)].rows)
            if (!r.visible || r.visible()) rows.push_back(&r);
    return rows;
}

void Open(Where where) {
    g_menu = Menu{};
    g_menu.where = where;
    g_menu.pages = app::launcher::Pages();
    if (where == Where::Hacking)
        for (size_t i = 0; i < g_menu.pages.size(); i++)
            if (g_menu.pages[i].name == "Cheats") g_menu.page = int(i);
    LOGR("etm: Recomp settings opened from the %s", where == Where::Pause ? "pause menu" : where == Where::Hacking ? "hacking system" : "Options screen");
}

void Close() {
    if (g_menu.where == Where::None) return;
    app::launcher::Finish();
    g_menu = Menu{};
    LOGR("etm: Recomp settings closed");
}

// one frame of input; the pages can be closed after it
void Update(X86Context& ctx) {
    Menu& m = g_menu;
    if (app::launcher::Listening()) {
        app::launcher::PollListening(Now());
        m.settle = true;
        return;
    }
    if (m.settle) {  // what opened the page, or was just chosen as a button, is not a press here
        for (uint32_t i = 0; i < kButtons; i++)
            if (ButtonHeld(ctx, i)) return;
        m.settle = false;
        return;
    }
    const std::vector<const Row*> rows = Rows();
    const int count = m.page < 0 ? int(m.pages.size()) : int(rows.size());
    int& at = m.page < 0 ? m.category : m.row;
    at = std::clamp(at, 0, std::max(count - 1, 0));

    const int direction = Held(ctx, kUp) ? 1 : Held(ctx, kDown) ? 2 : Held(ctx, kLess) ? 3 : Held(ctx, kMore) ? 4 : 0;
    const double now = Now();
    bool step = false;
    if (direction != m.direction) {
        m.direction = direction;
        m.repeat = now + 0.4;
        step = direction != 0;
    } else if (direction && now >= m.repeat) {
        m.repeat = now + 0.1;
        step = true;
    }
    if (step && count && direction <= 2) {
        at = (at + (direction == 1 ? count - 1 : 1)) % count;
        MoveSound(ctx);
    }
    const bool accept = Pressed(ctx, kAccept);
    if (m.page < 0) {
        if (accept && count) {
            m.page = m.category;
            m.row = m.top = 0;
            MoveSound(ctx);
        } else if (BackPressed(ctx)) {
            BackSound(ctx);
            Close();
        }
        return;
    }
    if (count && !rows[size_t(at)]->info) {
        const Row& r = *rows[size_t(at)];
        const int by = accept ? 1 : step && direction == 3 ? -1 : step && direction == 4 ? 1 : 0;
        if (by && (accept || !r.action)) {
            r.step(by);
            app::launcher::Changed();
            MoveSound(ctx);
            return;
        }
    }
    if (BackPressed(ctx)) {
        BackSound(ctx);
        if (m.where == Where::Hacking) return Close();
        app::launcher::Finish();
        m.page = -1;
    }
}

void Draw(X86Context& ctx) {
    Menu& m = g_menu;
    const bool pause = m.where == Where::Pause;
    const std::string title = m.page < 0 ? "Recomp" : m.where == Where::Hacking ? "Cheats" : "Recomp: " + m.pages[size_t(m.page)].name;
    if (pause) {  // the panel and title strip of the pause menu's pages (0x12C060)
        Box(ctx, 48, 40, 544, 383, 128, 1, 1, 1);
        CallAt(ctx, 0x376764, {0, 32, 0, 255, 0});
        CallAt(ctx, 0x376754, {0});
        CallAt(ctx, 0x376768, {0, 0, 0, 0, 48, 40, 10, 544, 20});
        Text(ctx, title, {58, 43, 15, 15, 100, 100, 100});
    } else {
        Text(ctx, title, {kLeft, 44, 20, 18});
    }

    const std::vector<const Row*> rows = Rows();
    const bool list = m.page < 0;
    const int count = list ? int(m.pages.size()) : int(rows.size());
    const int shown = list ? 12 : kRows;
    int& at = list ? m.category : m.row;
    at = std::clamp(at, 0, std::max(count - 1, 0));
    if (list) m.top = 0;
    m.top = std::clamp(m.top, std::max(at - shown + 1, 0), at);
    m.top = std::min(m.top, std::max(count - shown, 0));
    for (int i = m.top; i < std::min(count, m.top + shown); i++) {
        const int y = kTop + (i - m.top) * kStep;
        if (i == at) Highlight(ctx, y, 14);
        if (list) {
            Line(ctx, m.pages[size_t(i)].name, {kLeft, y, 17, 15}, kWidth);
            continue;
        }
        const Row& r = *rows[size_t(i)];
        Line(ctx, r.label, {kLeft, y, 16, 14}, kValue - kLeft - 12);
        Line(ctx, r.show ? r.show() : std::string(), {kValue, y, 16, 14}, kLeft + kWidth - kValue);
    }
    if (count > shown) {
        const std::string place = std::to_string(at + 1) + " / " + std::to_string(count);
        const int width = Text(ctx, place, {0, 0, 14, 13}, true);
        Text(ctx, place, {kLeft + kWidth - width, pause ? 43 : 46, 14, 13, 100, 100, 100});
    }
    if (!list && count) {
        Style help{kLeft, kHelpTop, 12, 12, 110, 130, 110};
        help.width = kWidth;
        help.gap = 3;
        Text(ctx, rows[size_t(at)]->help, help);
    }
    Call(ctx, 0x152C40, {0});  // the A and B hints
}

// ---------------------------------------------------------------- the pause menu's own first page

int PauseRows() {
    if (Read(kernel::R32(kLevel), 0xF8) == 7) return 2;
#ifdef ETM_REV0
    return 5;
#else
    return kernel::R32(kLanguage) == 5 ? 4 : 5;
#endif
}

bool PauseUp() { return Read(kernel::R32(kHud), 0xAA8) >= 180 && !(kernel::R32(kHudFlags) & 2); }

// true: this frame's input was for our row
bool PauseRow(X86Context& ctx) {
    const uint32_t pause = kernel::R32(kPause);
    const int rows = PauseRows(), at = int(kernel::R32(pause));
    const bool up = Pressed(ctx, kUp), down = Pressed(ctx, kDown);
    int to = at;
    if (at == rows) {
        if (Pressed(ctx, kAccept)) {
            MoveSound(ctx);
            Open(Where::Pause);
            return true;
        }
        if (!up && !down) return false;
        to = up ? rows - 1 : down ? 0 : at;
    } else if ((at == 0 && up) || (at == rows - 1 && down)) {
        to = rows;
    } else {
        return false;
    }
    if (to != at) {
        kernel::W32(pause, uint32_t(to));
        MoveSound(ctx);
    }
    return true;
}
}  // namespace

// Once a frame on the game's thread (recomp_extras.cpp)
void EtmRecompMenuTick() {
    const uint32_t fe = kernel::R32(0x376550) == 1 ? kernel::R32(kFrontEnd) : 0;
    const bool options = fe && Read(fe, 0x20) == kOptionsScreen && Read(fe, 0x24) == 1;
    const bool paused = kernel::R32(kPause) != 0;
    if (g_menu.where == Where::Hacking && Now() - g_hacking_seen > 1) Close();
    if (g_menu.where == Where::Options ? !options : g_menu.where == Where::Pause && !paused) Close();
    if (!g_f1.exchange(false) || app::launcher::Listening()) return;
    if (g_menu.where != Where::None) Close();
    else if (options) Open(Where::Options);
    else if (paused) g_open_pause = Now() + 1;
    else if (EtmPlaying()) {
        g_open_pause = Now() + 3;
        input::Tap(0x10, 120);  // Start
    } else {
        EtmToast("Settings: Options, then Recomp");
    }
}

void EtmRecompMenuKey() { g_f1 = true; }  // F1, any thread

X86_FUNC(sub_00157A40) {
    const uint32_t fe = ctx.ecx;
    if (g_menu.where == Where::Options && kernel::R32(fe + 0x24) == 1) {
        CallAt(ctx, 0x377054, {kernel::R32(fe + kFilms + 4 * kernel::R32(fe + kFilm)), 1, 0, 0, 0, 0});
        Call(ctx, 0x14BBC0, {}, 0x339A18);
        Update(ctx);
        CallAt(ctx, 0x37676C, {});
        if (g_menu.where == Where::Options) Draw(ctx);
        ctx.eax = 1;
        ctx.esp += 4;
        return;
    }
    // the row the player accepts is told from the one remembered from before by a mark
    constexpr uint32_t kNone = 99;
    const bool list = kernel::R32(fe + 0x24) == 1;
    const uint32_t before = kernel::R32(fe + kPicked);
    if (list) kernel::W32(fe + kPicked, kNone);
    __imp__sub_00157A40(ctx, base);
    if (!list) return;
    const uint32_t picked = kernel::R32(fe + kPicked);
    if (picked == kNone) kernel::W32(fe + kPicked, before);
    else if (picked == kRecompRow && kernel::R32(fe + 0x24) == 1) Open(Where::Options);
}

// List::Select, thiscall, ret 4: called by the Options builder once its four rows are in. The fifth is added here with
// List::AddElement (thiscall (const {cfg, text}* init, int parent), ret 8, UTF-16 text, copied).
X86_FUNC(sub_00148A00) {
    if (kernel::R32(ctx.esp) == kOptionsReturn) {
        const X86Context saved = ctx;
        ctx.esp -= 40;
        const uint32_t init = ctx.esp, text = init + 8;
        for (uint32_t i = 0; i < sizeof(kLabel) / 2; i++) kernel::W16(text + i * 2, kLabel[i]);
        kernel::W32(init, 0);
        kernel::W32(init + 4, text);
        kernel::CallGuest(ctx, kAddElement, {init, 0xFFFFFFFFu});
        ctx = saved;
    }
    __imp__sub_00148A00(ctx, base);
}

X86_FUNC(sub_0012DF70) {
    if (g_open_pause && kernel::R32(kPause) && g_menu.where == Where::None) {
        if (Now() > g_open_pause) {
            g_open_pause = 0;
        } else if (PauseUp()) {
            g_open_pause = 0;
            kernel::W32(kernel::R32(kPause) + 0xD4, 0);
            Open(Where::Pause);
        }
    }
    const uint32_t pause = kernel::R32(kPause);
    if (g_menu.where != Where::Pause) {
        if (!pause || kernel::R32(pause + 0xD4) || !PauseUp() || !PauseRow(ctx)) return __imp__sub_0012DF70(ctx, base);
    } else {
        if (!app::launcher::Listening() && !g_menu.settle && StartPressed(ctx)) {  // Start: back to the game, as from every page
            Close();
            return __imp__sub_0012DF70(ctx, base);
        }
        Update(ctx);
    }
    Call(ctx, 0x14BBC0, {}, 0x339A18);
    ctx.esp += 4;
}

X86_FUNC(sub_0012DEE0) {
    const uint32_t pause = kernel::R32(kPause);
    const bool first = pause && !kernel::R32(pause + 0xD4) && PauseUp();
    if (g_menu.where != Where::Pause) __imp__sub_0012DEE0(ctx, base);
    else ctx.esp += 4;
    if (!first) return;
    if (g_menu.where == Where::Pause) {
        Draw(ctx);
    } else {  // our row under the others, in their size
        const uint32_t language = kernel::R32(kLanguage);
        const bool large = language == 5 || language == 7 || language == 8;
        g_menu.where = Where::Pause;  // for the font
        Style s{0, 170 + 31 * PauseRows(), large ? 30 : 20, large ? 26 : 18};
        const std::string label = "Recomp";
        s.x = 320 - Text(ctx, label, s, true) / 2;
        Text(ctx, label, s);
        g_menu.where = Where::None;
    }
    Call(ctx, 0x216D60, {0, 0xFFFFFFFFu, 0xFFFFFFFFu, 0, 1}, kernel::R32(0x39AD00));  // as the first page's own drawing ends
}

// CHEAT with a code: the page, and the system back at its prompt (0x164850) behind it
X86_FUNC(sub_001656E0) {
    g_hacking = ctx.ecx;
    g_hacking_seen = Now();
    Call(ctx, 0x164850, {}, g_hacking);
    Open(Where::Hacking);
    ctx.esp += 4;
}

// CHEAT without one: the page instead of the text; the prompt follows by itself
X86_FUNC(sub_0015A290) {
    if (kernel::R32(ctx.esp + 4) != 80) return __imp__sub_0015A290(ctx, base);
    g_hacking = ctx.ecx;
    g_hacking_seen = Now();
    Open(Where::Hacking);
    ctx.esp += 8;
}

X86_FUNC(sub_00173D60) {
    if (g_menu.where != Where::Hacking || ctx.ecx != g_hacking) return __imp__sub_00173D60(ctx, base);
    g_hacking_seen = Now();
    Call(ctx, 0x14BBC0, {}, 0x339A18);
    Update(ctx);
    CallAt(ctx, 0x37676C, {});
    if (g_menu.where == Where::Hacking) Draw(ctx);
    ctx.esp += 4;
}
