#pragma once
// LOCAL (ETM): what the Linux files share. The shared sources reach them through app/app.h and linux/compat/windows.h.
#include <filesystem>
#include <string>
#include <vector>

struct SDL_Window;
union SDL_Event;

namespace app::host {

extern std::vector<std::string> g_arguments;  // this executable's, its own name first
bool HasArgument(const char* name);

std::string Utf8(const std::wstring& text);
std::wstring Wide(const std::string& text);

// process.cpp
// this process becomes that executable beside it, with the same arguments and the added ones; returns only on failure
void Become(const std::string& exe, const std::vector<std::string>& added = {});
void InstallCrashLog();

// window.cpp, all on the window thread, which is the main one
bool StartVideo();  // before anything asks for the desktop's size; false without a display
bool CreateGameWindow();
SDL_Window* GameWindow();
void ApplyDisplayNow();
void ShowGameWindow(bool apply);
void CreateOverlay();    // ImGui's context
bool Handle(const SDL_Event& e);  // false: the player closed the game
void RestoreDisplay();   // any thread, before the process ends: the desktop's own mode back

// text.cpp: lines of text on a plain window surface, for the windows before the renderer
struct Colour {
    unsigned char r, g, b;
};
class Canvas {
public:
    explicit Canvas(SDL_Window* window);
    ~Canvas();
    int Width() const;
    int Height() const;
    int LineHeight() const;
    void Fill(int x, int y, int w, int h, Colour colour);
    int TextWidth(const std::string& text) const;
    void Text(int x, int y, const std::string& text, Colour colour);
    void Show();

private:
    struct State;
    State* s_;
};

}  // namespace app::host
