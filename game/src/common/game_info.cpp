#include <cstdlib>
#include <string>
#include <vector>

#include <imgui.h>

#include "app/app.h"

extern uint32_t etm_pad_bind[16], etm_key_bind[16];  // LOCAL (ETM): sdk/runtime/core/input.cpp
// src/game/camera.cpp
extern bool etm_free_camera, etm_free_movement, etm_invert_look_y, etm_invert_look_x;
extern uint32_t etm_camera_sensitivity;
// LOCAL (ETM): src/game/control_scheme.cpp and recomp_extras.cpp
extern uint32_t etm_control_scheme, etm_hdr_paper_white, etm_hdr_peak;
extern bool etm_shot_rumble, etm_hdr_highlights;
// sdk/runtime/core/input.cpp
extern bool etm_pad_adaptive, etm_pad_health_light, etm_pad_follow;  // LOCAL (ETM): last two
extern uint32_t etm_pad_paddles, etm_pad_rumble, etm_pad_deadzone_left, etm_pad_deadzone_right;  // LOCAL (ETM): pad_rumble
// src/game/ultrawide.cpp
extern bool etm_ultrawide, etm_ultrawide_cutscenes, etm_movie_fill;
extern uint32_t etm_hud_span;
// src/game/intro_skip.cpp
extern bool etm_skip_intro;
// src/game/language.cpp (LOCAL ETM)
extern uint32_t etm_language;
// src/game/achievements.cpp (LOCAL ETM)
extern bool etm_achievements;
bool etm_ach_toast(std::string& title, std::string& text, float& age);
static void EtmAchUi(double) {
    std::string t, d; float age;
    if (!etm_ach_toast(t, d, age)) return;
    ImGuiIO& io = ImGui::GetIO();
    float a = age < 0.3f ? age / 0.3f : (age > 4.6f ? (5.0f - age) / 0.4f : 1.0f);
    ImGui::SetNextWindowBgAlpha(0.85f * a);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 16, io.DisplaySize.y - 16), ImGuiCond_Always, ImVec2(1, 1));
    ImGui::Begin("##etm_ach", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, a), "Achievement unlocked");
    ImGui::Text("%s", t.c_str());
    ImGui::TextDisabled("%s", d.c_str());
    ImGui::End();
}
// src/game/quicksave.cpp (LOCAL ETM): F5/F9 and Back+L3/R3, a short line at the top while it is fresh
extern bool etm_quick_save, etm_quick_save_pad, etm_ps2_controls;
bool etm_qs_toast(std::string& text, float& age);
void EtmQuickSavePad(int port, input::Pad& pad);
static void EtmQsUi() {
    std::string t; float age;
    if (!etm_qs_toast(t, age)) return;
    ImGuiIO& io = ImGui::GetIO();
    float a = age > 2.5f ? (3.0f - age) / 0.5f : 1.0f;
    ImGui::SetNextWindowBgAlpha(0.75f * a);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, 24), ImGuiCond_Always, ImVec2(0.5f, 0));
    ImGui::Begin("##etm_qs", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, a), "%s", t.c_str());
    ImGui::End();
}
// src/game/fixes4.cpp (LOCAL ETM): ETM_ERROR_OVERLAY=1 shows the game's developer errors bottom-left for 6 s
// instead of its blocking "Press L1 to try to recover" screen
int etm_error_overlay(std::string* text, uint32_t* count, float* age, int max);
static void EtmErrUi() {
    std::string t[8]; uint32_t c[8]; float age[8];
    int n = etm_error_overlay(t, c, age, 8);
    if (!n) return;
    ImGuiIO& io = ImGui::GetIO();
    float newest = age[n - 1];
    float a = newest > 5.0f ? (6.0f - newest) : 1.0f;
    if (a < 0.0f) a = 0.0f;
    ImGui::SetNextWindowBgAlpha(0.7f * a);
    ImGui::SetNextWindowPos(ImVec2(16, io.DisplaySize.y - 16), ImGuiCond_Always, ImVec2(0, 1));
    ImGui::SetNextWindowSizeConstraints(ImVec2(0, 0), ImVec2(io.DisplaySize.x * 0.6f, io.DisplaySize.y * 0.5f));
    ImGui::Begin("##etm_err", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.3f, a), "Game error (recovered)");
    ImGui::PushTextWrapPos(io.DisplaySize.x * 0.58f);
    for (int i = 0; i < n; i++) {
        float la = age[i] > 5.0f ? (6.0f - age[i]) : 1.0f;
        if (la < 0.0f) la = 0.0f;
        if (c[i] > 1) ImGui::TextColored(ImVec4(1, 1, 1, la), "%s  (x%u)", t[i].c_str(), c[i]);
        else ImGui::TextColored(ImVec4(1, 1, 1, la), "%s", t[i].c_str());
    }
    ImGui::PopTextWrapPos();
    ImGui::End();
}
// src/game/unlock_all.cpp (LOCAL ETM): finished saves + hacking files, research/savefile.md
extern bool etm_unlock_hacking;
extern bool etm_cheat_health, etm_cheat_focus, etm_cheat_ammo, etm_cheat_weapons, etm_cheat_fast_focus, etm_cheat_invisible,
    etm_cheat_silent, etm_cheat_turbo, etm_cheat_gravity, etm_cheat_logos, etm_cheat_taxi, etm_cheat_fighting,
    etm_cheat_bonus;  // LOCAL (ETM): cheats.cpp
bool etm_unlock_toast(std::string& text, float& age);
static void EtmUnlockUi() {
    std::string t; float age;
    if (!etm_unlock_toast(t, age)) return;
    ImGuiIO& io = ImGui::GetIO();
    float a = age > 4.5f ? (5.0f - age) / 0.5f : 1.0f;
    ImGui::SetNextWindowBgAlpha(0.75f * a);
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, 64), ImGuiCond_Always, ImVec2(0.5f, 0));
    ImGui::Begin("##etm_unlock", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing);
    ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.4f, a), "%s", t.c_str());
    ImGui::End();
}
// src/game/shortcuts.cpp (LOCAL ETM): H / F1 shortcut menu, F-key toggles
extern bool etm_shortcut_menu;
void EtmShortcutsUi();
bool EtmShortcutsMessage(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
static void EtmUi(double fps) {
    EtmAchUi(fps);
    EtmQsUi();
    EtmErrUi();  // LOCAL (ETM)
    EtmUnlockUi();  // LOCAL (ETM)
    EtmShortcutsUi();  // LOCAL (ETM)
}

// Settings file: bug_fixes. Off sets each fix's ETM_FIX_* switch (src/game, runtime) to 0 before the game runs; a
// switch set in the environment keeps its value.
static bool etm_bug_fixes = true;
extern bool etm_game_loaded, etm_keyboard, etm_film_full;  // LOCAL (ETM): keyboard.cpp, ultrawide.cpp
extern uint32_t etm_mouse_sensitivity, etm_mouse_smoothing;  // LOCAL (ETM): hotfix mouse
extern uint32_t etm_shadow_casters, etm_aim_smoothing, etm_aim_assist, etm_reticle_style;  // LOCAL (ETM): issue #9
static void ApplyBugFixes() {
    etm_game_loaded = true;
    if (etm_bug_fixes) return;
    for (const char* name : {"ETM_FIX_AIJUMP", "ETM_FIX_AIM", "ETM_FIX_CARRESCUE", "ETM_FIX_CORNER", "ETM_FIX_DRAWLIST",
                             "ETM_FIX_EVENTFAIR", "ETM_FIX_FIGHTCAM", "ETM_FIX_FLASHLIGHT", "ETM_FIX_FREEZE",
                             "ETM_FIX_LOADRETRY", "ETM_FIX_LOADSCREEN", "ETM_FIX_PACE", "ETM_FIX_PARTNER",
                             "ETM_FIX_PORTALS", "ETM_FIX_SPAWNID", "ETM_FIX_TRIGGERID", "ETM_FIX_VBLANK",
                             "ETM_FIX_LOWGRAVITY", "ETM_FIX_TRIGGERSWEEP",
                             "ETM_FIX_AICOLLIDE"})  // LOCAL (ETM): last three, fixes4.cpp / ai_collision.cpp
        if (!std::getenv(name)) {
#ifdef _WIN32
            _putenv_s(name, "0");
#else
            setenv(name, "0", 1);
#endif
        }
}

// the settings the game has, and the player's own buttons and keys (Recomp, Gamepad and Keyboard)
static std::vector<app::Option> EtmOptions() {
    std::vector<app::Option> o = {{"free_camera", &etm_free_camera, nullptr},
                {"free_movement", &etm_free_movement, nullptr},
                {"invert_look_y", &etm_invert_look_y, nullptr},
                {"invert_look_x", &etm_invert_look_x, nullptr},
                {"camera_sensitivity", nullptr, &etm_camera_sensitivity},
                {"ultrawide", &etm_ultrawide, nullptr},
                {"ultrawide_cutscenes", &etm_ultrawide_cutscenes, nullptr},
                {"movie_fill", &etm_movie_fill, nullptr},
                {"hud_span", nullptr, &etm_hud_span},
                {"skip_intro", &etm_skip_intro, nullptr},
                {"language", nullptr, &etm_language},
                {"bug_fixes", &etm_bug_fixes, nullptr},
                {"achievements", &etm_achievements, nullptr},
                {"pad_adaptive_triggers", &etm_pad_adaptive, nullptr},
                {"pad_paddles", nullptr, &etm_pad_paddles},
                {"pad_rumble", nullptr, &etm_pad_rumble},  // LOCAL (ETM): research/input_pad.md
                {"pad_health_light", &etm_pad_health_light, nullptr},
                {"pad_follow", &etm_pad_follow, nullptr},
                {"pad_deadzone_left", nullptr, &etm_pad_deadzone_left},  // LOCAL (ETM): research/input_drift.md
                {"pad_deadzone_right", nullptr, &etm_pad_deadzone_right},
                {"quick_save", &etm_quick_save, nullptr},  // LOCAL (ETM): research/quicksave.md
                {"quick_save_pad", &etm_quick_save_pad, nullptr},
                {"ps2_controls", &etm_ps2_controls, nullptr},  // LOCAL (ETM): ps2_controls.cpp
                {"keyboard_mouse", &etm_keyboard, nullptr},  // LOCAL (ETM): keyboard.cpp
                {"mouse_sensitivity", nullptr, &etm_mouse_sensitivity},
                {"mouse_smoothing", nullptr, &etm_mouse_smoothing},  // LOCAL (ETM): hotfix mouse
                {"film_full", &etm_film_full, nullptr},
                {"shortcut_menu", &etm_shortcut_menu, nullptr},  // LOCAL (ETM): research/shortcuts.md
                {"cheat_infinite_health", &etm_cheat_health, nullptr},  // LOCAL (ETM): research/cheats.md
                {"cheat_infinite_focus", &etm_cheat_focus, nullptr},
                {"cheat_infinite_ammo", &etm_cheat_ammo, nullptr},
                {"cheat_all_weapons", &etm_cheat_weapons, nullptr},
                {"cheat_fast_focus", &etm_cheat_fast_focus, nullptr},
                {"cheat_invisibility", &etm_cheat_invisible, nullptr},
                {"cheat_silent", &etm_cheat_silent, nullptr},
                {"cheat_turbo", &etm_cheat_turbo, nullptr},
                {"cheat_low_gravity", &etm_cheat_gravity, nullptr},
                {"cheat_fast_logos", &etm_cheat_logos, nullptr},
                {"cheat_taxi", &etm_cheat_taxi, nullptr},
                {"cheat_multiplayer", &etm_cheat_fighting, nullptr},
                {"cheat_bonus_level", &etm_cheat_bonus, nullptr},
                {"unlock_hacking", &etm_unlock_hacking, nullptr},  // LOCAL (ETM): research/savefile.md
                {"shadow_casters", nullptr, &etm_shadow_casters},  // LOCAL (ETM): issue #9, these four were never saved
                {"aim_smoothing", nullptr, &etm_aim_smoothing},
                {"aim_assist", nullptr, &etm_aim_assist},
                {"reticle_style", nullptr, &etm_reticle_style},
                {"control_scheme", nullptr, &etm_control_scheme},  // LOCAL (ETM): control_scheme.cpp
                {"shot_rumble", &etm_shot_rumble, nullptr},  // LOCAL (ETM): recomp_extras.cpp, these four
                {"hdr_highlights", &etm_hdr_highlights, nullptr},
                {"hdr_paper_white", nullptr, &etm_hdr_paper_white},
                {"hdr_peak", nullptr, &etm_hdr_peak}};
    static const char* const kPad[16] = {"up", "down", "left", "right", "start", "back", "l3", "r3",
                                         "a", "b", "x", "y", "rb", "lb", "lt", "rt"};
    static const char* const kKey[16] = {"forward", "left", "back", "right", "focus", "walk", "jump", "punch",
                                         "kick", "action", "weapon2", "first_person", "fire", "target", "throw", "weapons"};
    static std::vector<std::string> names;
    names.reserve(32);
    for (int i = 0; i < 16; i++) {
        names.push_back(std::string("pad_bind_") + kPad[i]);
        o.push_back({names.back().c_str(), nullptr, &etm_pad_bind[i]});
        names.push_back(std::string("key_bind_") + kKey[i]);
        o.push_back({names.back().c_str(), nullptr, &etm_key_bind[i]});
    }
    return o;
}

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"Enter the Matrix Remastered",
    .short_title = L"Enter the Matrix Remastered",
#ifdef ETM_REV0  // LOCAL (ETM): the first USA release's executable (CMakeLists.txt)
    .name = L"EnterTheMatrixRev0",
#else
    .name = L"EnterTheMatrix",
#endif
    .log = "etm",
    .settings = "settings.toml",
    .splash = L"splash",
#ifdef _WIN32
    .missing = L"Put your disc image of Enter the Matrix (Xbox, USA) in the same folder as EnterTheMatrix.exe. Its name can be anything that ends in .iso.",
#else
    .missing = L"Put your disc image of Enter the Matrix (Xbox, USA) in the same folder as EnterTheMatrix. Its name can be anything that ends in .iso.",
#endif
#ifdef ETM_REV0
    .images = {{"default.xbe", "EnterTheMatrixRev0"}},
#else
    .images = {{"default.xbe", "EnterTheMatrix"}},
#endif
    .options = EtmOptions(),
    .load = nullptr,
    .save = nullptr,
    .init = nullptr,
    .loaded = ApplyBugFixes,
    .window = nullptr,
    .message = EtmShortcutsMessage,  // LOCAL (ETM): H/F1 menu and F-key toggles
    .ui = EtmUi,  // LOCAL (ETM): achievements + quick save lines
    .pad = EtmQuickSavePad,  // LOCAL (ETM): quick save pad shortcut
    .rumble = nullptr,
};
