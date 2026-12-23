// LOCAL (ETM): app/splash.cpp for Linux: GameInfo::splash .bmp or .png beside the executable, in a borderless window
// until the game's first frame, at least kMinimum
#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "app/app.h"
#include "core/log.h"
#include "linux/host.h"

namespace app {

namespace {

constexpr auto kMinimum = std::chrono::seconds(1);

SDL_Window* g_splash = nullptr;
std::atomic<bool> g_waiting{false};
std::chrono::steady_clock::time_point g_until;

}  // namespace

bool OpenSplash() {
    if (host::HasArgument("--relaunched") || Background()) return false;
    SDL_Surface* picture = nullptr;
    for (const char* ext : {".bmp", ".png"}) {
        const std::filesystem::path path = ExeDir() / (host::Utf8(kGame.splash) + ext);
        std::error_code ec;
        if (picture || !std::filesystem::exists(path, ec)) continue;
        picture = SDL_LoadSurface(path.c_str());
        if (!picture) LOGW("splash: %s: %s", path.c_str(), SDL_GetError());
    }
    if (!picture) return false;
    g_splash = SDL_CreateWindow(host::Utf8(kGame.title).c_str(), picture->w, picture->h, SDL_WINDOW_BORDERLESS | SDL_WINDOW_TRANSPARENT);
    SDL_Surface* screen = g_splash ? SDL_GetWindowSurface(g_splash) : nullptr;
    if (screen) {
        SDL_ClearSurface(screen, 0, 0, 0, 0);
        SDL_BlitSurface(picture, nullptr, screen, nullptr);
        SDL_UpdateWindowSurface(g_splash);
    }
    SDL_DestroySurface(picture);
    if (!screen) {
        CloseSplash();
        return false;
    }
    g_until = std::chrono::steady_clock::now() + kMinimum;
    g_waiting = true;
    return true;
}

void SplashFirstFrame() {
    if (!g_waiting.exchange(false)) return;
    std::this_thread::sleep_until(g_until);
    OpenGameWindow();
}

void CloseSplash() {
    if (g_splash) SDL_DestroyWindow(g_splash);
    g_splash = nullptr;
}

}  // namespace app
