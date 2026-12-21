// LOCAL (ETM): saved games of the old port (v0.10.0 and earlier) are brought over the first time the game starts.
// The old port kept the console's save folders (UDATA\49470022\<save>) in "saves" beside etm.exe, in
// <RecompLauncher data>\saves, and before that in %LOCALAPPDATA%\xboxrecomp. Here they live in hdd\E\UDATA.
// A save that is already here is never replaced, the old files are left where they are, and hdd\old_saves.txt
// records that it was done, so a save deleted afterwards does not come back. The old port's settings
// (recomp.ini, and the game's own TDATA\MatrixSettings) are not brought over.
#include <windows.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <vector>

#include "app/app.h"
#include "core/log.h"

namespace app {
namespace {
namespace fs = std::filesystem;
constexpr const wchar_t* kTitle = L"49470022";

fs::path EnvPath(const wchar_t* name) {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(name, buf, MAX_PATH);
    return n && n < MAX_PATH ? fs::path(buf) : fs::path();
}

// Copies what is missing in `to` from `from`; returns the number of save folders brought.
int Bring(const fs::path& from, const fs::path& to) {
    std::error_code ec;
    int saves = 0;
    fs::create_directories(to, ec);
    for (const auto& e : fs::directory_iterator(from, ec)) {
        fs::path dest = to / e.path().filename();
        if (fs::exists(dest, ec)) continue;
        std::error_code err;
        if (e.is_directory(err)) {
            fs::copy(e.path(), dest, fs::copy_options::recursive, err);
            if (!err) saves++;
        } else {
            fs::copy_file(e.path(), dest, err);  // the title's picture and name
        }
        if (err) LOGR("old saves: could not copy %s: %s", e.path().string().c_str(), err.message().c_str());
    }
    return saves;
}
}  // namespace

void BringOldSaves(const std::filesystem::path& hdd) {
    std::error_code ec;
    fs::path done = hdd / L"old_saves.txt";
    if (fs::exists(done, ec)) return;
    std::vector<fs::path> roots = {ExeDir() / L"saves"};
    if (fs::path p = EnvPath(L"RECOMPLAUNCHER_DATA"); !p.empty()) roots.push_back(p / L"saves");
    if (fs::path p = EnvPath(L"LOCALAPPDATA"); !p.empty()) roots.push_back(p / L"xboxrecomp");
    bool found = false;
    std::string note;
    for (const fs::path& root : roots) {
        fs::path from = root / L"UDATA" / kTitle;
        if (!fs::is_directory(from, ec)) continue;
        found = true;
        int n = Bring(from, hdd / L"E" / L"UDATA" / kTitle);
        LOGR("old saves: %d brought from %s", n, from.string().c_str());
        note += std::to_string(n) + " from " + from.string() + "\n";
    }
    if (!found) return;
    std::ofstream(done) << "Saved games of the old version were copied here once:\n" << note;
}
}  // namespace app
