// LOCAL (ETM): how a setting gets a row in the port's settings: Options > Recomp and the pause menu's Recomp.
//
//   #include "app/launcher_api.h"
//   static app::launcher::RegisterRow r1("Audio", app::launcher::Steps("Music volume", &etm_music, app::launcher::Range(0, 100, 10),
//                                                                     app::launcher::Percent, "How loud the music is."));
//
// Pages by name: Display, Graphics, Controls, Audio, Game, Cheats, Mods, Language, Saves, About (shown in that order, empty ones hidden);
// any other name makes a new page before About. The row's value must outlive the menu (a global or a static).
// Nothing here draws: src/game/recomp_menu.cpp does, with the game's own menu code.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace app::launcher {

struct Row {
    const char* label = "";
    const char* help = "";                  // one or two short sentences, shown under the rows while this one is selected
    std::function<std::string()> show;      // the value as text
    std::function<void(int)> step;          // -1 or +1; Accept on the row steps +1
    std::function<bool()> visible;          // empty: always shown
    bool info = false;                      // read only: no arrows
    bool action = false;                    // a button: step(1) runs it, the value is its caption
};

Row Toggle(const char* label, bool* value, const char* help);
Row ToggleKey(const char* label, const char* key, const char* help);   // a GameInfo::options flag by key
Row StepsKey(const char* label, const char* key, std::vector<uint32_t> steps,
             std::function<std::string(uint32_t)> show, const char* help);  // ... a value by key
// a number through a sorted list; a hand written value in between moves to its neighbour
Row Steps(const char* label, uint32_t* value, std::vector<uint32_t> steps, std::function<std::string(uint32_t)> show,
          const char* help);
// 0, 1, 2 ... named; wraps
Row Choice(const char* label, uint32_t* value, std::vector<const char*> names, const char* help);
Row Info(const char* label, std::function<std::string()> show, const char* help);
Row Action(const char* label, const char* caption, std::function<void()> run, const char* help);
std::vector<uint32_t> Range(uint32_t from, uint32_t to, uint32_t by);
std::string Percent(uint32_t v);

void AddRow(const char* page, Row row);
// called when the menu closes, with fix true: correct what is invalid
void AddValidator(std::function<void(bool fix, std::vector<std::string>& notes)> check);
// called by "All settings to default", after the built in defaults
void AddResetter(std::function<void()> reset);

struct RegisterRow {
    RegisterRow(const char* page, Row row) { AddRow(page, std::move(row)); }
};

// for the menu that shows the rows
struct Page {
    std::string name;
    std::vector<Row> rows;
};
std::vector<Page> Pages();
void Changed();   // after a row was stepped: applies what has to be told of it at once, and saves
void Finish();    // on leaving a page: corrects what is invalid, saves, applies a new display mode or size
void FirstRun();  // no settings file yet: the wide view on an ultrawide screen
// a Gamepad or Keyboard row waits for the button or key to use; the game must not act on it meanwhile
bool Listening();
void PollListening(double now);  // seconds; once a frame while Listening

}  // namespace app::launcher
