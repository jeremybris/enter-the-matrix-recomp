#pragma once
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace input {
struct Pad;
}

// the host side: window, settings
namespace app {

// LOCAL (ETM): the port's version, set here only
inline constexpr const char* kVersion = "0.14.2";
// LOCAL (ETM): the game's presents so far, for the FPS in the window title (title_stats.cpp)
inline std::atomic<uint64_t> g_frames_presented{0};
inline std::atomic<uint64_t> g_frames_shown{0};  // LOCAL (ETM): pictures on the screen, the generated ones too (gpu\framegen.cpp)
// LOCAL (ETM): XBE_BACKGROUND=1 for self tests while someone uses the PC: no splash, the windows open without
// activation at the bottom of the z-order and never take the foreground
inline bool Background() {
    static const bool on = [] { const char* v = std::getenv("XBE_BACKGROUND"); return v && *v && *v != '0'; }();
    return on;
}

enum class DisplayMode : uint32_t { Fullscreen, Borderless, Windowed };
inline constexpr uint32_t kFpsCapRefresh = 1;  // fps_cap: the monitor's refresh rate

// what draws the frame
enum class Renderer : uint32_t { D3D11, D3D12, Vulkan };
inline std::atomic<Renderer> g_renderer{};  // LOCAL (ETM): the one that is running; the setting is for the next start
inline char g_gpu_name[256] = {};  // LOCAL (ETM): the one the Vulkan renderer picked
inline const char* RendererName(Renderer r) {
    if (r == Renderer::D3D11) return "Direct3D 11";
    return r == Renderer::Vulkan ? "Vulkan" : "Direct3D 12";
}
Renderer DefaultRenderer();  // Vulkan on Wine and Proton, Direct3D 12 where it runs, else Direct3D 11

// LOCAL (ETM): the built-in colour grades, fx_colour_grade
enum class ColourGrade : uint32_t { Original, Matrix, Contrast };

struct Settings {
    DisplayMode display_mode = DisplayMode::Borderless;
    uint32_t width = 0, height = 0;  // 0 is the desktop mode
    uint32_t render_percent = 100;   // of the output height
    uint32_t fps_cap = 60;           // 0 unlimited, kFpsCapRefresh the monitor's refresh rate; LOCAL (ETM): the game's own rate too
    bool vsync = true;
    uint32_t aniso = 16;  // LOCAL (ETM): 0 as the game asks
    Renderer renderer = DefaultRenderer();  // one that fails to start, or loses the GPU, gives way to the others
    bool custom_textures = true;     // images in textures\replacement\ beside the exe replace the game's
    bool dump_textures = false;      // each texture once into textures\dumps\ beside the exe
    uint32_t texture_dump_format = 0;  // 0 PNG, 1 DDS
    uint32_t vol_master = 100, vol_effects = 100, vol_streams = 100;  // LOCAL (ETM): percent, audio::SetVolumes
    uint32_t audio_output = 0;         // audio::kOutputAuto, Stereo, Surround or Mono
    std::string join_ip;                   // co-op: a host past the LAN the system link search also asks
    bool title_stats = true;                // LOCAL (ETM): statistics in the window title
    uint32_t stats_overlay = 0;             // LOCAL (ETM): on the picture, F4: 0 off, 1 frame rate, 2 everything
    bool frame_generation = false;          // LOCAL (ETM): F3 (Direct3D 12 only), gpu\framegen.h
    bool low_latency = false;               // LOCAL (ETM): low latency: Direct3D 12 waitable swap chain, read at start
    bool motion_blur = false;             // LOCAL (ETM): camera motion blur, F2 (Direct3D 12 only)
    // LOCAL (ETM): post effects on the 3D scene, under the HUD (Direct3D 12 only); ETM_FX_* override them
    bool fx_antialiasing = false;                        // FXAA
    ColourGrade fx_colour_grade = ColourGrade::Original;
    uint32_t fx_sharpen = 0, fx_bloom = 0;               // 0 to 100
    uint32_t fx_ssao = 0;                                // LOCAL (ETM): ambient occlusion, 0 to 100
};

Settings& Get();
void Load();
void Save();
void SaveFlag(const char* key, bool value);  // LOCAL (ETM): this one key in the settings file, the rest as it is there
void LogSettings();  // every setting, as the settings file has them
void LogSystem();    // the machine and the settings, at a run's start
std::string OsVersion();
void ApplyDisplay();  // any thread
struct Mode {
    uint32_t width, height;
};
Mode Desktop();
Mode Output();
float RenderScale(uint32_t guest_height);
// the output is 3:2 or wider: the console reports a widescreen TV and the frame is shown 16:9, else 4:3 as on a 4:3 TV
bool Widescreen();
uint32_t ScreenRefreshRate();  // LOCAL (ETM): the game window's monitor's, 0 unknown
uint32_t FrameRateLimit();  // LOCAL (ETM): the frame rate setting as a number, 0 for no limit
// LOCAL (ETM): the last second's figures, for the overlay (title_stats.cpp)
struct LiveStats {
    double fps = 0, shown = 0, ms = 0, low = 0, worst_ms = 0, cpu = 0, gpu = -1, ram_gb = 0, vram_gb = 0;
    uint32_t width = 0, height = 0;
    double wait_ms = -1;  // LOCAL (ETM): latency stats: average ms per frame in the low latency wait; -1 when it is not waiting
    std::string gpu_name;
};
LiveStats ReadLiveStats();

std::filesystem::path ExeDir();
// LOCAL (ETM), old_saves.cpp: once, copies the old port's saved games into this hard disk folder
void BringOldSaves(const std::filesystem::path& hdd);
void RemoveOldPrograms();  // etm.exe and etm_rev0.exe of the old port, beside this executable
// the game in assets (game_files.cpp): its folder and this executable's xbe, from the extracted files or a disc
// image (.iso), which it mounts as D:; false after telling the player what is missing
struct GameFiles {
    std::filesystem::path dir;
    std::vector<uint8_t> xbe;
};
bool FindGame(GameFiles& game);
// LOCAL (ETM): the game file check. state: 0 not usable, 1 this game, 2 another release of it, 3 the
// other USA release, which the other executable beside this one runs
struct GameProbe {
    int state = 0;
    std::string name;    // file name
    std::string detail;  // one or two sentences for the player
    std::filesystem::path path;
};
bool IsGameFolder(const std::filesystem::path& path);                     // an extracted copy, not an image
std::filesystem::path GameFolderOf(const std::filesystem::path& path);
// its xbe, whichever release; the disc's own copy of the xbe this build was made from comes back with the media patch
bool ReadGame(const std::filesystem::path& path, GameFiles& game);
// `file` (a path on the disc) is the xbe, and ReadGame's copy of it starts its SHA-1 with these 8 bytes
bool GameXbeIs(const std::filesystem::path& path, std::string_view file, uint64_t sha_head);
// LOCAL (ETM): a file of an extracted game, whatever its case where file names have one; as asked for when missing
std::filesystem::path GameFile(const std::filesystem::path& dir, const char* name);
std::string PathText(const std::filesystem::path& path);                  // UTF-8
GameProbe CheckGamePath(const std::filesystem::path& path);  // one image, folder or default.xbe
GameProbe ProbeGame();                                       // what would start now
bool AskForGame(GameProbe& found);  // no usable game: says so, and lets the player choose their disc image
// LOCAL (ETM): starts the other USA release's executable with this one's arguments; its exit code after waiting for it
// to end, 0 without waiting, -1 when it did not start
int RunSibling(bool wait);
bool RememberGamePath(const std::filesystem::path& path);    // game_path.txt beside the exe
std::filesystem::path RememberedGamePath();
std::string Sha1(const std::vector<uint8_t>& data);  // lower case hex
// the recompiled code, <exe>.dll, built from the game in assets when missing or out of date (game_code.cpp) and
// loaded; false after telling the player why the game cannot start, or when they chose not to start it yet
bool PrepareGameCode(const GameFiles& game);
// LOCAL (ETM): the same build without its window, for --prepare (game_setup.cpp)
bool GameCodeCurrent(const GameFiles& game);                    // nothing to build
bool BuildGameCode(const GameFiles& game, std::string& error);  // blocks; error is empty when cancelled
void CancelGameCode(bool cancel = true);  // false: arms it again before a build
bool GameCodeProgress(std::string& text, float& fraction);      // false while no build runs
int Instance();  // --instance N on the command line, 0 without: a second copy on this PC for system link tests
void* Window();  // HWND
// boot splash: GameInfo::splash .bmp or .png beside the exe, up before the game window
bool OpenSplash();        // window thread, at launch; false without one, and the game window opens at once
void SplashFirstFrame();  // the game's first Swap: waits out the splash's minimum, then opens the game window
void CloseSplash();       // window thread
void OpenGameWindow(bool apply = true);  // any thread but the window thread's; returns once the window is up
// relaunched: the previous instance keeps its window up until this one has shown its first frames (handover.cpp)
bool StartHandover();   // window thread, at launch; true: the game window starts hidden
bool HandingOver();
void FinishHandover();  // any thread but the window thread's: opens the game window, lets the old instance go

// LOCAL (ETM): once, the game window up and the settings loaded
void StartTitleStats();

// held around ImGui: the window thread's messages and the renderer's frame
std::recursive_mutex& UiLock();

// what the game repo defines once
struct Option {  // a setting in the settings file, flag or value
    const char* key;
    bool* flag;
    uint32_t* value;
};
struct GameInfo {
    const wchar_t* title;        // window and splash
    const wchar_t* short_title;  // message boxes
    const wchar_t* name;         // window classes, crash dumps, handover event
    const char* log;             // log prefix
    const char* settings;        // settings file beside the exe
    const wchar_t* splash;       // .bmp or .png beside the exe
    const wchar_t* missing;      // message when neither the game files nor a disc image are found
    std::vector<std::pair<const char*, const char*>> images;  // xbe file name, executable name
    std::vector<Option> options;
    // the settings file's toml::table, for what options cannot hold
    void (*load)(const void* table);
    void (*save)(void* table);
    void (*init)();                // after the settings load, before the window and boot
    void (*loaded)();              // image in memory, before its entry runs
    void (*window)(void* hwnd);    // the game window is up, before boot
    // window thread, each message after ImGui's; true returns result instead of the host's handling
    bool (*message)(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result);
    void (*ui)(double fps);        // each frame inside the ImGui frame, UiLock held
    void (*pad)(int port, input::Pad& pad);  // a polled pad before the game gets it
    void (*rumble)(int port, uint16_t& left, uint16_t& right);
    // xbe file name, SHA-1: other releases the executable runs, each from its own [xbe] named config
    std::vector<std::pair<const char*, const char*>> releases;
};
extern const GameInfo kGame;

// sleeps out the rest of the frame for the fps cap
void Pace();

}  // namespace app
