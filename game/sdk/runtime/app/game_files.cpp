// The game in assets: its files, or a disc image (.iso) with this executable's xbe on it. The xbe must be the one
// this executable was recompiled from; another release's would run its own data under this code.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commdlg.h>
#ifdef _WIN32
#pragma comment(lib, "comdlg32.lib")
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <fstream>
#include <string_view>

#include "app/app.h"
#include "core/log.h"
#include "image_symbols.h"
#include "kernel/crypto.h"
#include "kernel/disc.h"
#include "xbe/xbe.h"
#ifndef _WIN32
#include "linux/host.h"
#endif

extern const char kImageSha1[];  // the xbe recompiled into this executable, written by CMake

namespace app {

namespace {

namespace fs = std::filesystem;

// assets beside the exe or in any folder above it (the build output)
fs::path FindAssets() {
    auto dir = ExeDir();
    std::error_code ec;
    for (int i = 0; i < 6; i++) {
        if (fs::is_directory(dir / "assets", ec)) return dir / "assets";
        if (!dir.has_parent_path() || dir.parent_path() == dir) break;
        dir = dir.parent_path();
    }
    return {};
}

// the xbe this executable was recompiled from, or another release of it with its own config
bool Runs(const std::string& sha) {
    if (sha == kImageSha1) return true;
    for (auto& [xbe, release] : kGame.releases)
        if (std::string_view(xbe) == IMAGE_XBE && sha == release) return true;
    return false;
}

}  // namespace

fs::path GameFile(const fs::path& dir, const char* name) {
#ifdef _WIN32
    return dir / name;
#else
    fs::path at = dir;
    std::string_view rest = name;
    while (!rest.empty()) {
        const size_t end = std::min(rest.find_first_of("/\\"), rest.size());
        const std::string part(rest.substr(0, end));
        rest.remove_prefix(std::min(end + 1, rest.size()));
        std::error_code ec;
        fs::path next = at / part;
        if (!fs::exists(next, ec))
            for (auto& e : fs::directory_iterator(at, ec))
                if (strcasecmp(e.path().filename().c_str(), part.c_str()) == 0) {
                    next = e.path();
                    break;
                }
        at = next;
    }
    return at;
#endif
}

namespace {

bool ReadHostFile(const fs::path& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {});
    return true;
}

// The media patch of extract-xiso and the tools that follow it: writing an image, they turn the jge after the xbe's
// media check into a jmp (7D -> EB), so the game also starts from a burned disc. A disc copied without it has the
// same xbe but for that byte. False when the xbe has no such check.
bool MediaPatch(std::vector<uint8_t>& xbe) {
    static const uint8_t kCheck[] = {0xE8, 0xCA, 0xFD, 0xFF, 0xFF, 0x85, 0xC0, 0x7D};
    bool found = false;
    for (auto at = xbe.begin();; at += sizeof kCheck) {
        at = std::search(at, xbe.end(), std::begin(kCheck), std::end(kCheck));
        if (at == xbe.end()) return found;
        at[sizeof kCheck - 1] = 0xEB;
        found = true;
    }
}

// An xbe this executable does not run as it is on the disc, but does with the media patch, is given the patch: the
// build was made from a patched copy and this one is the disc's own. Everything after reads the same bytes then.
void Settle(std::vector<uint8_t>& xbe) {
    if (Runs(Sha1(xbe))) return;
    std::vector<uint8_t> patched = xbe;
    if (!MediaPatch(patched) || !Runs(Sha1(patched))) return;
    LOGR("Game: %s is the disc's own copy, used with the media patch this build was made from", IMAGE_XBE);
    xbe = std::move(patched);
}

// LOCAL (ETM): the two USA releases have an executable each, built from the same sources (CMakeLists.txt). The one
// that finds the other's game starts the other and stays as its parent. A release is told by its entry point.
#ifdef _WIN32
#define SIBLING_EXE(name) L"" name ".exe"
#else
#define SIBLING_EXE(name) name
#endif
#ifdef ETM_REV0
constexpr auto& kSiblingExe = SIBLING_EXE("EnterTheMatrix");
constexpr uint32_t kSiblingEntry = 0x27FC57;
constexpr char kThisRelease[] = "first release", kSiblingRelease[] = "Rev 1";
#else
constexpr auto& kSiblingExe = SIBLING_EXE("EnterTheMatrixRev0");
constexpr uint32_t kSiblingEntry = 0x288C7F;
constexpr char kThisRelease[] = "Rev 1", kSiblingRelease[] = "first release";
#endif

// the xbe is the other release's and its executable is here; never in a process the other executable started
bool SiblingRuns(const std::vector<uint8_t>& xbe) {
    if (GetEnvironmentVariableW(L"ETM_HANDOVER", nullptr, 0)) return false;
    xbe::Image image;
    std::string error;
    std::error_code ec;
    return image.Parse(xbe, error) && image.entry == kSiblingEntry && fs::exists(ExeDir() / kSiblingExe, ec);
}

}  // namespace

#ifndef _WIN32
int RunSibling(bool) {  // takes this process's place, so there is nothing to wait for
    SetEnvironmentVariableA("ETM_HANDOVER", "1");
    LOGR("Game: the %s of the game, starting %s", kSiblingRelease, kSiblingExe);
    host::Become(kSiblingExe);
    SetEnvironmentVariableA("ETM_HANDOVER", nullptr);
    return -1;
}
#else
int RunSibling(bool wait) {
    std::wstring command = L"\"" + (ExeDir() / kSiblingExe).wstring() + L"\"";
    // this executable's arguments, after its own name
    const wchar_t* args = GetCommandLineW();
    if (*args == L'"') {
        for (args++; *args && *args != L'"'; args++) {}
        if (*args) args++;
    } else {
        while (*args && *args != L' ') args++;
    }
    command += args;
    SetEnvironmentVariableW(L"ETM_HANDOVER", L"1");
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    // its setup lines (progress, a refused file) go where this one's go: RecompLauncher reads them
    const HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE), err = GetStdHandle(STD_ERROR_HANDLE);
    const bool piped = out && out != INVALID_HANDLE_VALUE && SetHandleInformation(out, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    if (piped) {
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = out;
        if (err && err != INVALID_HANDLE_VALUE && SetHandleInformation(err, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT)) si.hStdError = err;
    }
    LOGR("Game: the %s of the game, starting %ls", kSiblingRelease, kSiblingExe);
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, piped, 0, nullptr, ExeDir().c_str(), &si, &pi)) {
        LOGE("Game: %ls could not be started, error %lu", kSiblingExe, GetLastError());
        SetEnvironmentVariableW(L"ETM_HANDOVER", nullptr);
        return -1;
    }
    DWORD code = 0;
    if (wait) {
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &code);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return int(code);
}
#endif

std::string Sha1(const std::vector<uint8_t>& data) {
    alignas(8) uint8_t ctx[128];
    uint8_t digest[20];
    crypto::ShaInit(ctx);
    crypto::ShaUpdate(ctx, data.data(), data.size());
    crypto::ShaFinal(ctx, digest);
    std::string hex;
    for (uint8_t b : digest) {
        hex += "0123456789abcdef"[b >> 4];
        hex += "0123456789abcdef"[b & 15];
    }
    return hex;
}

// as written, whether or not it is still there
static fs::path ChosenPath() {
    std::ifstream f(ExeDir() / "game_path.txt", std::ios::binary);
    std::string line;
    if (!f || !std::getline(f, line)) return {};
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.pop_back();
    return line.empty() ? fs::path{} : fs::u8path(line);
}

fs::path RememberedGamePath() {
    std::error_code ec;
    fs::path p = ChosenPath();
    return fs::exists(p, ec) ? p : fs::path{};
}

bool RememberGamePath(const fs::path& path) {
    std::ofstream f(ExeDir() / "game_path.txt", std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << reinterpret_cast<const char*>(path.u8string().c_str()) << "\n";
    return bool(f);
}

std::string PathText(const fs::path& path) {
    const auto u = path.u8string();
    return {reinterpret_cast<const char*>(u.c_str()), u.size()};
}

static std::wstring LowerExtension(const fs::path& path) {
    std::wstring ext = path.extension().wstring();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](wchar_t c) { return wchar_t(std::towlower(c)); });
    return ext;
}

bool IsGameFolder(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(path, ec) || LowerExtension(path) == L".xbe";
}

fs::path GameFolderOf(const fs::path& path) {
    std::error_code ec;
    return fs::is_directory(path, ec) ? path : path.parent_path();
}

bool ReadGame(const fs::path& path, GameFiles& game) {
    game.dir = GameFolderOf(path);
    kernel::Disc disc;
    std::string error;
    if (IsGameFolder(path) ? !ReadHostFile(GameFile(game.dir, IMAGE_XBE), game.xbe) : !(disc.Open(path, error) && disc.Load(IMAGE_XBE, game.xbe)))
        return false;
    Settle(game.xbe);
    return true;
}

bool GameXbeIs(const fs::path& path, std::string_view file, uint64_t sha_head) {
    if (file.size() != std::strlen(IMAGE_XBE) ||
        !std::equal(file.begin(), file.end(), IMAGE_XBE, [](char a, char b) { return std::tolower(uint8_t(a)) == std::tolower(uint8_t(b)); }))
        return false;
    GameFiles game;
    if (!ReadGame(path, game)) return false;
    char head[17];
    std::snprintf(head, sizeof head, "%016llx", static_cast<unsigned long long>(sha_head));
    return Sha1(game.xbe).compare(0, 16, head) == 0;
}

// why an image is no Xbox disc, by what it is instead
static std::string NotXbox(const fs::path& path) {
    std::ifstream f(path, std::ios::binary);
    std::string head(0x8100, '\0');
    f.read(head.data(), std::streamsize(head.size()));
    head.resize(size_t(f.gcount()));
    if (head.size() >= 0x8028 && head.compare(0x8001, 5, "CD001") == 0 && head.compare(0x8008, 11, "PLAYSTATION") == 0)
        return "That is a PlayStation 2 disc. This port needs the original Xbox version.";
    if (head.size() >= 0x20 && head.compare(0x1C, 4, "\xC2\x33\x9F\x3D") == 0)
        return "That is a GameCube disc. This port needs the original Xbox version.";
    return "That is not an Xbox disc image, or it is damaged.";
}

// one file, folder or image: is it this game? (LOCAL ETM)
GameProbe CheckGamePath(const fs::path& path) {
    GameProbe r;
    r.path = path;
    std::error_code ec;
    if (!fs::exists(path, ec)) {
        r.detail = "That file is not there any more.";
        return r;
    }
    const std::wstring ext = LowerExtension(path);
    const bool folder = IsGameFolder(path);
    r.name = folder ? "Extracted game files" : PathText(path.filename());
    if (ext == L".7z" || ext == L".zip" || ext == L".rar") {
        r.detail = "That is a compressed archive. Extract it first, then choose the .iso inside.";
        return r;
    }
    if (!folder && ext != L".iso") {
        r.detail = "That is not a disc image. Choose a file that ends in .iso.";
        return r;
    }
    GameFiles game;
    if (!ReadGame(path, game)) {
        if (folder) {
            r.detail = "There is no default.xbe in that folder.";
            return r;
        }
        kernel::Disc disc;
        std::string error;
        r.detail = disc.Open(path, error) ? "That Xbox disc image has no default.xbe on it, so it is damaged or incomplete." : NotXbox(path);
        return r;
    }
    const std::string sha = Sha1(game.xbe);
    const bool right = Runs(sha);
    LOGR("Game check: %s sha1 %s%s", PathText(path).c_str(), sha.c_str(), right ? "" : ", not this release");
    if (right) {
        r.state = 1;
        r.detail = std::string("Enter the Matrix, Xbox, USA (") + kThisRelease + "). Ready to play.";
        return r;
    }
    // LOCAL (ETM): the other USA release, which the other executable runs
    if (SiblingRuns(game.xbe)) {
        r.state = 3;
        r.detail = std::string("Enter the Matrix, Xbox, USA (") + kSiblingRelease + "). Ready to play.";
        return r;
    }
    // the title ID in the xbe's certificate tells another release of this game from another game
    uint32_t base = 0, cert = 0, title = 0;
    if (game.xbe.size() > 0x180) {
        std::memcpy(&base, &game.xbe[0x104], 4);
        std::memcpy(&cert, &game.xbe[0x118], 4);
        if (const uint64_t at = uint64_t(cert) - base + 8; cert >= base && at + 4 <= game.xbe.size()) std::memcpy(&title, &game.xbe[size_t(at)], 4);
    }
    r.state = title == 0x49470022 ? 2 : 0;
    r.detail = r.state == 2 ? "That is Enter the Matrix for Xbox, but a different release. This port needs a USA version (the first release or Rev 1)."
                            : "That is an Xbox disc, but not a USA version of Enter the Matrix.";
    return r;
}

// LOCAL (ETM): where a copy of the game can be, best first: beside this executable (its files, then every disc image,
// whatever its name), the one the player chose before, and the assets folder.
// RecompLauncher links the player's pick into this folder under its own name and leaves what it put there for an
// earlier pick. So the copy chosen last comes before the others in the folder, and `chosen` says that it is first.
static std::vector<fs::path> Places(bool* chosen_first = nullptr) {
    std::vector<fs::path> places;
    std::error_code ec;
    if (const fs::path chosen = ChosenPath(); LowerExtension(chosen) == L".iso") {
        if (const fs::path here = ExeDir() / chosen.filename(); fs::is_regular_file(here, ec)) places.push_back(here);
    } else if (!chosen.empty() && IsGameFolder(chosen) && fs::exists(GameFile(ExeDir(), IMAGE_XBE), ec)) {
        places.push_back(chosen);
    }
    if (chosen_first) *chosen_first = !places.empty();
    auto folder = [&](const fs::path& dir) {
        if (fs::exists(GameFile(dir, IMAGE_XBE), ec)) places.push_back(dir);
        std::vector<fs::path> isos;
        for (auto& e : fs::directory_iterator(dir, ec))
            if (LowerExtension(e.path()) == L".iso" && e.is_regular_file(ec)) isos.push_back(e.path());
        std::sort(isos.begin(), isos.end());
        places.insert(places.end(), isos.begin(), isos.end());
    };
    folder(ExeDir());
    if (places.size() > 1) places.erase(std::remove(places.begin() + 1, places.end(), places.front()), places.end());
    if (fs::path chosen = RememberedGamePath(); !chosen.empty()) places.push_back(chosen);
    if (fs::path assets = FindAssets(); !assets.empty()) folder(assets);
    return places;
}

// what the game search would find now, without asking the player anything: this executable's release before the other,
// unless the player chose the other (EnterTheMatrix.exe only: who starts the other executable wants its release)
GameProbe ProbeGame() {
    bool chosen_first = false;
    const std::vector<fs::path> tries = Places(&chosen_first);
#ifdef ETM_REV0
    chosen_first = false;
#endif
    GameProbe other;
    for (const fs::path& t : tries) {
        GameProbe r = CheckGamePath(t);
        if (r.state == 1 || (r.state == 3 && chosen_first && &t == &tries.front())) return r;
        if (other.state != 3 && r.state > other.state) other = r;
        else if (!other.state && other.detail.empty()) other = r;
    }
    return other;
}

static std::wstring Wide(const std::string& s) {
    std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
}

bool AskForGame(GameProbe& found) {
    for (;;) {
        std::wstring text;
        if (!found.name.empty()) text = Wide(found.name) + L": " + Wide(found.detail) + L"\n\n";
        else text = L"The game was not found.\n\n";
        LOGR("Game: not found (%s)", found.detail.empty() ? "no disc image" : found.detail.c_str());
        text += std::wstring(kGame.missing) + L"\n\nPress OK to choose your disc image now.";
        if (MessageBoxW(nullptr, text.c_str(), kGame.short_title, MB_ICONINFORMATION | MB_OKCANCEL | MB_SETFOREGROUND) != IDOK) return false;
        wchar_t file[MAX_PATH * 2] = {};
        OPENFILENAMEW ofn{sizeof(ofn)};
        ofn.lpstrFilter = L"Xbox disc image (*.iso)\0*.iso\0Extracted game (default.xbe)\0default.xbe\0";
        ofn.lpstrFile = file;
        ofn.nMaxFile = MAX_PATH * 2;
        ofn.lpstrTitle = L"Choose Enter the Matrix (Xbox, USA)";
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
        if (!GetOpenFileNameW(&ofn)) return false;
        found = CheckGamePath(file);
        if (found.state == 1 || found.state == 3) {
            RememberGamePath(found.path);
            return true;
        }
    }
}

bool FindGame(GameFiles& game) {
    const fs::path assets = FindAssets();

    // the first copy with this xbe wins, the extracted files before any image; another release is kept to offer
    GameFiles other;
    std::unique_ptr<kernel::Disc> other_disc;
    fs::path other_name;
    auto consider = [&](const fs::path& name, std::vector<uint8_t> xbe, std::unique_ptr<kernel::Disc> disc, fs::path dir) {
        Settle(xbe);
        std::string sha = Sha1(xbe);
        bool match = Runs(sha);
        LOGR("Game: %s in %s, sha1 %s%s", IMAGE_XBE, name.string().c_str(), sha.c_str(), match ? "" : ", another release");
        if (match) {
            game = {dir, std::move(xbe)};
            kernel::MountDisc(std::move(disc));
            return true;
        }
        if (other_name.empty()) {
            other = {dir, std::move(xbe)};
            other_disc = std::move(disc);
            other_name = name;
        }
        return false;
    };

    std::vector<uint8_t> xbe;
    for (const fs::path& iso : Places()) {
        if (IsGameFolder(iso)) {
            const fs::path dir = GameFolderOf(iso);
            if (ReadHostFile(GameFile(dir, IMAGE_XBE), xbe) && consider(dir, std::move(xbe), nullptr, dir)) return true;
            continue;
        }
        auto disc = std::make_unique<kernel::Disc>();
        std::string error;
        if (!disc->Open(iso, error)) {
            LOGW("game: %s: %s", iso.string().c_str(), error.c_str());
            continue;
        }
        if (!disc->Load(IMAGE_XBE, xbe)) {
            LOGW("game: %s has no %s", iso.string().c_str(), IMAGE_XBE);
            continue;
        }
        if (consider(iso, std::move(xbe), std::move(disc), assets)) return true;
    }

    if (other_name.empty()) {
        MessageBoxW(nullptr, kGame.missing, kGame.short_title, MB_ICONERROR);
        return false;
    }
    // LOCAL (ETM): the other USA release goes to its own executable
    if (SiblingRuns(other.xbe)) {
        const int code = RunSibling(true);
        if (code >= 0) ExitProcess(UINT(code));
    }
    std::wstring text = other_name.filename().wstring() +
                        L" is a different release of the game than this build was made from, and will most likely "
                        L"crash.\n\nStart it anyway?";
    if (MessageBoxW(nullptr, text.c_str(), kGame.short_title, MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) return false;
    game = std::move(other);
    kernel::MountDisc(std::move(other_disc));
    return true;
}

}  // namespace app
