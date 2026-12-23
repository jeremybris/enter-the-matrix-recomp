// LOCAL (ETM): app/main.cpp for Linux: the same steps, with SDL's window and events (window.cpp)
#include <windows.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <clocale>
#include <csignal>
#include <cwchar>
#include <filesystem>

#include "app/app.h"
#include "app/game_setup.h"
#include "app/launcher_api.h"
#include "core/input.h"
#include "core/log.h"
#include "image_symbols.h"
#include "kernel/kernel.h"
#include "linux/host.h"

namespace app {

int Instance() {
    static const int n = [] {
        const wchar_t* p = std::wcsstr(GetCommandLineW(), L"--instance");
        return p ? std::max(0, std::min(8, _wtoi(p + 10))) : 0;
    }();
    return n;
}

}  // namespace app

int main(int argc, char** argv) {
    std::setlocale(LC_CTYPE, "C.UTF-8");  // wide text in the log; numbers stay the C locale's
    app::host::g_arguments.assign(argv, argv + argc);
    app::host::InstallCrashLog();
    std::signal(SIGPIPE, SIG_IGN);  // a closed connection is an error to its socket call alone
    const bool relaunched = app::host::HasArgument("--relaunched"), prepare = app::host::HasArgument("--prepare");
    std::string log = app::kGame.log;
    if (app::Instance() > 1) log += "-" + std::to_string(app::Instance());
    logx::Init((app::ExeDir() / "logs").string(), log, relaunched);
    std::error_code ec;
    const bool first_run = !std::filesystem::exists(app::ExeDir() / app::kGame.settings, ec);
    const bool video = prepare || app::host::StartVideo();
    app::Load();
    if (first_run) app::launcher::FirstRun();
    app::RemoveOldPrograms();
    if (prepare) {
        const int code = app::setup::RunPrepare();
        logx::Flush();
        std::_Exit(code);
    }
    if (!video) {
        std::fprintf(stderr, "Enter the Matrix needs a desktop (Wayland or X11): %s\n", SDL_GetError());
        return 1;
    }
    app::GameProbe found = app::ProbeGame();
    if (found.state != 1 && found.state != 3 && !app::AskForGame(found)) return 1;
    if (found.state == 3) app::RunSibling(true);  // comes back only when the other executable did not start
    if (app::kGame.init) app::kGame.init();
    if (relaunched && !logx::kVerbose) LOGR("Relaunched: %s", IMAGE_XBE);
    else app::LogSystem();

    app::GameFiles game;
    if (!app::FindGame(game)) return 1;
    if (!app::PrepareGameCode(game)) return 1;

    const bool splash = app::OpenSplash();
    if (!app::host::CreateGameWindow()) {
        MessageBoxW(nullptr, L"The game's window could not be opened. The game needs a graphics card and driver with Vulkan 1.3.",
                    app::kGame.short_title, MB_ICONERROR);
        return 1;
    }
    if (!splash) app::host::ShowGameWindow(true);  // behind a splash it opens at the game's first frame
    app::host::CreateOverlay();
    input::Init();
    if (app::kGame.window) app::kGame.window(app::Window());
    const std::string hdd = app::Instance() > 1 ? "hdd" + std::to_string(app::Instance()) : "hdd";
    if (app::Instance() <= 1) app::BringOldSaves(app::ExeDir() / hdd);
    if (!kernel::Boot(std::move(game.xbe), IMAGE_XBE, game.dir.string(), (app::ExeDir() / hdd).string())) {
        MessageBoxW(app::Window(), L"The game failed to start, see the log in the logs folder.", app::kGame.short_title, MB_ICONERROR);
        return 1;
    }
    app::StartTitleStats();

    SDL_Event e;
    while (SDL_WaitEvent(&e) && app::host::Handle(e)) {}
    kernel::Shutdown(0);
}
