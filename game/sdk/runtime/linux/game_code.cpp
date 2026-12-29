// LOCAL (ETM): app/game_code.cpp for Linux. The recompiled game code is built on the player's PC, so a release carries
// none of it: xbe_recomp translates the xbe to C++, clang compiles that and links it into <exe>.so beside the
// executable. The first start does this behind a progress window. clang and lld are the ones in the compiler folder,
// else the system's. Finished objects are kept, so a closed window loses only the files in progress.
#include <SDL3/SDL.h>

#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fstream>
#include <string_view>
#include <thread>

#include <toml++/toml.hpp>

#include "app/app.h"
#include "core/log.h"
#include "image_symbols.h"
#include "kernel/disc.h"
#include "linux/host.h"
#include "xbe/xbe.h"

extern const char kImageSha1[];  // the xbe this executable was made from, written by CMake

namespace dispatch {
bool Load(const std::filesystem::path& library);  // cpu/dispatch.cpp
}

namespace app {

namespace {

namespace fs = std::filesystem;

struct Image {
    std::string exe;
    std::string xbe;
    fs::path config;
};

// as XbeRecomp.cmake compiles it (add_xbe_image_linux, CMakePresets.json)
const std::vector<std::string> kClangFlags = {
    "-target", "x86_64-linux-gnu", "-std=c++20", "-O2", "-march=x86-64-v2", "-fPIC", "-fno-strict-aliasing",
    "-DNDEBUG", "-DX86_GAME_CODE", "-nostdinc", "-nostdinc++", "-w"};
constexpr uint64_t kJobMemory = 512ull << 20;  // a compiler's peak on the biggest file is about half of this
constexpr uint64_t kDiskNeeded = 1ull << 30;
constexpr int kOldestClang = 14, kNewestClang = 30;  // clang-NN names looked for

enum class Stage { Translating, Compiling, Linking, Ready };

// written by the build thread, read by the window
struct Progress {
    std::atomic<Stage> stage{Stage::Translating};
    std::atomic<uint64_t> bytes_done{0};
    std::atomic<uint64_t> bytes_total{0};
    std::atomic<uint32_t> files_done{0};
    std::atomic<uint32_t> files_total{0};
    std::atomic<uint32_t> first_wave{1};  // files compiled before the time left is worth showing
    std::atomic<int64_t> compile_start{0};  // steady clock ms
    std::atomic<bool> cancel{false};
};

Progress g_progress;
std::string g_failure;  // the step that failed, written by the build thread before it ends
std::atomic<bool> g_quiet_build{false};

int64_t NowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

fs::path CompilerDir() { return ExeDir() / "compiler"; }
fs::path WorkDir(const Image& image) { return CompilerDir() / "work" / image.exe; }
fs::path CodeLibrary(const Image& image) { return ExeDir() / (image.exe + ".so"); }
fs::path Overrides(const Image& image) { return CompilerDir() / (image.exe + ".ver"); }
fs::path StampFile(const Image& image) { return ExeDir() / (image.exe + "_built.txt"); }
fs::path CompileLog() { return ExeDir() / "logs" / "compile.log"; }

bool RecordFailure(const std::string& what) {
    g_failure = what;
    LOGE("Game code: %s", what.c_str());
    return false;
}

// the clang and ld.lld that come with the release, in bin, with the libraries they need in lib
fs::path BundledTools() { return CompilerDir() / "llvm"; }

// a file of the release that can be started; one whose permission got lost in unpacking gets it back
bool Runs(const fs::path& file) {
    if (access(file.c_str(), X_OK) == 0) return true;
    return chmod(file.c_str(), 0755) == 0 && access(file.c_str(), X_OK) == 0;
}

// a program that came with the release, else on the PATH under its plain name or with a version
fs::path FindTool(const std::string& name) {
    for (const fs::path& own : {BundledTools() / "bin" / name, CompilerDir() / name})
        if (Runs(own)) return own;
    std::vector<std::string> names{name};
    for (int v = kNewestClang; v >= kOldestClang; v--) names.push_back(name + "-" + std::to_string(v));
    const char* env = std::getenv("PATH");
    const std::string path = std::string(env ? env : "/usr/local/bin:/usr/bin:/bin") + ":/usr/lib/llvm/bin";
    for (const std::string& n : names)
        for (size_t at = 0; at <= path.size();) {
            const size_t end = std::min(path.find(':', at), path.size());
            const fs::path tool = fs::path(path.substr(at, end - at)) / n;
            if (end > at && access(tool.c_str(), X_OK) == 0) return tool;
            at = end + 1;
        }
    return {};
}
fs::path Clang() {
    if (const char* own = std::getenv("ETM_CLANG")) return own;
    return FindTool("clang");
}

uint32_t EntryOf(const std::vector<uint8_t>& xbe) {
    xbe::Image image;
    std::string error;
    return image.Parse(xbe, error) ? image.entry : 0;
}

// the config whose [xbe] path is this xbe; releases of one xbe are told apart by the entry point
fs::path ConfigFor(const std::string& xbe, const std::vector<uint8_t>& data) {
    const uint32_t entry = EntryOf(data);
    fs::path first;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(CompilerDir() / "config", ec)) {
        try {
            toml::table t = toml::parse_file(e.path().string());
            if (fs::path(t["xbe"]["path"].value_or(std::string())).filename() != xbe) continue;
            if (entry && t["xbe"]["entry"].value_or(int64_t(0)) == entry) return e.path();
            if (first.empty()) first = e.path();
        } catch (const toml::parse_error&) {
        }
    }
    return first;
}

struct Target {
    Image image;
    std::vector<uint8_t> xbe;
    std::string stamp;
};

// a library serves the executable it was linked for and the xbe it was translated from
bool StampFor(const Image& image, const std::vector<uint8_t>& xbe, std::string& stamp) {
    struct stat st{};
    if (stat((ExeDir() / image.exe).c_str(), &st) != 0) return false;
    stamp = std::to_string(st.st_size) + " " + std::to_string(st.st_mtim.tv_sec) + "." + std::to_string(st.st_mtim.tv_nsec) + " " + Sha1(xbe);
    return true;
}

// the build tree's own library has no stamp: it is current when newer than its executable and the game is the release
// it was built from
bool Current(const Target& target) {
    std::error_code ec;
    fs::file_time_type built = fs::last_write_time(CodeLibrary(target.image), ec);
    if (ec) return false;
    std::ifstream f(StampFile(target.image));
    if (!f) return Sha1(target.xbe) == kImageSha1 && built > fs::last_write_time(ExeDir() / target.image.exe, ec);
    std::string line;
    return std::getline(f, line) && line == target.stamp;
}

bool ReadXbe(const GameFiles& game, const std::string& name, std::vector<uint8_t>& out) {
    if (name == IMAGE_XBE) {
        out = game.xbe;
        return true;
    }
    std::ifstream f(GameFile(game.dir, name.c_str()), std::ios::binary);
    if (f) {
        out.assign(std::istreambuf_iterator<char>(f), {});
        return true;
    }
    const kernel::Disc* disc = kernel::MountedDisc();
    return disc && disc->Load(name, out);
}

std::vector<Target> StaleTargets(const GameFiles& game) {
    std::vector<Target> stale;
    for (auto& [xbe, exe] : kGame.images) {
        Target target{{exe, xbe, {}}, {}, {}};
        if (!ReadXbe(game, xbe, target.xbe)) {
            LOGR("Game code: no %s in the game files, %s is not built", xbe, exe);
            continue;
        }
        target.image.config = ConfigFor(xbe, target.xbe);
        if (!StampFor(target.image, target.xbe, target.stamp) || Current(target)) continue;
        stale.push_back(std::move(target));
    }
    return stale;
}

struct Job {
    fs::path source;
    fs::path object;
    uint64_t bytes = 0;
};

uint32_t PartitionCount(const Image& image) {
    try {
        toml::table t = toml::parse_file(image.config.string());
        return uint32_t(t["xbe"]["partitions"].value_or(int64_t(0)));
    } catch (const toml::parse_error&) {
        return 0;
    }
}

std::vector<std::string> SourceNames(const Image& image) {
    std::vector<std::string> names{"x86_func_mapping"};
    for (uint32_t i = 0; i < PartitionCount(image); i++) names.push_back("x86_recomp." + std::to_string(i));
    return names;
}

// the image's sources whose object is missing or older than what it is built from
void AddJobs(const Image& image, std::vector<Job>& jobs) {
    const fs::path work = WorkDir(image);
    std::error_code ec;
    fs::file_time_type shared = fs::last_write_time(work / "x86_recomp_shared.h", ec);
    shared = std::max(shared, fs::last_write_time(Clang(), ec));
    for (auto& e : fs::recursive_directory_iterator(CompilerDir() / "include", ec)) shared = std::max(shared, e.last_write_time(ec));
    for (const std::string& name : SourceNames(image)) {
        Job job{work / (name + ".cpp"), work / (name + ".o")};
        job.bytes = fs::file_size(job.source, ec);
        fs::file_time_type built = fs::last_write_time(job.object, ec);
        if (!ec && built > shared && built > fs::last_write_time(job.source, ec)) continue;
        jobs.push_back(std::move(job));
    }
}

// compilers that run at once: one a logical processor, as many as the free memory holds
size_t Slots() {
    uint64_t available = 0;
    std::ifstream f("/proc/meminfo");
    for (std::string line; std::getline(f, line);)
        if (line.starts_with("MemAvailable:")) available = std::strtoull(line.c_str() + 13, nullptr, 10) << 10;
    return std::clamp<size_t>(std::min<size_t>(size_t(available / kJobMemory), std::thread::hardware_concurrency()), 1, 256);
}

// the build's processes; one still running is ended with this object, or with the thread that started it
class Processes {
public:
    Processes() { log_ = open(CompileLog().c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0644); }
    ~Processes() {
        Cancel();
        if (log_ >= 0) close(log_);
    }

    // 0 when it did not start; its output goes to logs/compile.log
    pid_t Start(const std::vector<std::string>& command, const fs::path& dir) {
        std::vector<char*> argv, envp;
        for (const std::string& a : command) argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        // the release's own compiler uses its own libraries, not those a launcher or Steam put in the way
        const bool bundled = command[0].starts_with(BundledTools().string() + "/");
        std::string libraries = "LD_LIBRARY_PATH=" + (BundledTools() / "lib").string();
        for (char** e = environ; *e; e++) {
            const std::string_view v = *e;
            if (!bundled || !(v.starts_with("LD_LIBRARY_PATH=") || v.starts_with("LD_PRELOAD="))) envp.push_back(*e);
        }
        if (bundled) envp.push_back(libraries.data());
        envp.push_back(nullptr);
        const std::string at = dir.string();
        const pid_t pid = fork();
        if (pid == 0) {
            // only calls that are safe in a copy of a process with threads
            prctl(PR_SET_PDEATHSIG, SIGKILL);
            setpgid(0, 0);
            if (nice(10) == -1) {}
            if (log_ >= 0) {
                dup2(log_, 1);
                dup2(log_, 2);
            }
            if (chdir(at.c_str()) != 0) _exit(126);
            execve(argv[0], argv.data(), envp.data());
            _exit(127);
        }
        if (pid < 0) {
            LOGE("Game code: could not start %s: %s", command[0].c_str(), std::strerror(errno));
            return 0;
        }
        setpgid(pid, pid);
        running_.push_back(pid);
        return pid;
    }

    // the next one of `pids` to end, its exit code in `code`; -1 when cancelled
    pid_t WaitAny(const std::vector<pid_t>& pids, int& code) {
        while (!g_progress.cancel) {
            for (pid_t pid : pids) {
                int status = 0;
                if (waitpid(pid, &status, WNOHANG) != pid) continue;
                std::erase(running_, pid);
                code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
                return pid;
            }
            poll(nullptr, 0, 20);
        }
        return -1;
    }

    bool Cancel() {
        for (pid_t pid : running_) kill(-pid, SIGKILL);
        for (pid_t pid : running_) waitpid(pid, nullptr, 0);
        running_.clear();
        return false;
    }

private:
    int log_ = -1;
    std::vector<pid_t> running_;
};

bool Translate(const std::vector<Target>& targets, Processes& run) {
    for (const Target& target : targets) {
        const fs::path work = WorkDir(target.image), xbe = work / target.image.xbe;
        std::ofstream(xbe, std::ios::binary).write(reinterpret_cast<const char*>(target.xbe.data()), std::streamsize(target.xbe.size()));
        const pid_t pid = run.Start({(CompilerDir() / "xbe_recomp").string(), target.image.config.string(), xbe.string(),
                                     work.string(), "--xdk", (CompilerDir() / "xdk").string()}, work);
        if (!pid) return RecordFailure("xbe_recomp could not be started.");
        int code = 0;
        if (run.WaitAny({pid}, code) < 0) return run.Cancel();
        if (code) return RecordFailure("Translating " + target.image.xbe + " failed.");
    }
    return true;
}

std::vector<std::string> CompileCommand(const Job& job) {
    const fs::path include = CompilerDir() / "include";
    std::vector<std::string> command{Clang().string()};
    command.insert(command.end(), kClangFlags.begin(), kClangFlags.end());
    for (const std::string& a : {std::string("-isystem"), (include / "freestanding").string(), "-I" + include.string(), std::string("-c"),
                                 job.source.filename().string(), std::string("-o"), job.object.filename().string() + ".tmp"})
        command.push_back(a);
    return command;
}

// the biggest files first, as many at once as Slots allows; an object gets its final name once whole
bool Compile(std::vector<Job>& jobs, Processes& run) {
    std::sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) { return a.bytes > b.bytes; });
    const size_t slots = Slots();
    LOGR("Game code: compiling %zu files, %zu at a time, with %s", jobs.size(), slots, Clang().c_str());
    for (const Job& job : jobs) g_progress.bytes_total += job.bytes;
    g_progress.files_total = uint32_t(jobs.size());
    g_progress.first_wave = uint32_t(std::min(slots, jobs.size()));
    g_progress.compile_start = NowMs();
    g_progress.stage = Stage::Compiling;

    std::vector<pid_t> running;
    std::vector<const Job*> running_jobs;
    size_t next = 0;
    while (next < jobs.size() || !running.empty()) {
        for (; running.size() < slots && next < jobs.size(); next++) {
            const pid_t pid = run.Start(CompileCommand(jobs[next]), jobs[next].source.parent_path());
            if (!pid) {
                RecordFailure("clang could not be started.");
                return run.Cancel();
            }
            running.push_back(pid);
            running_jobs.push_back(&jobs[next]);
        }
        int code = 0;
        const pid_t done = run.WaitAny(running, code);
        if (done < 0) return run.Cancel();
        const size_t i = size_t(std::find(running.begin(), running.end(), done) - running.begin());
        const Job& job = *running_jobs[i];
        const std::string name = job.source.parent_path().filename().string() + "/" + job.source.filename().string();
        std::error_code ec;
        if (!code) fs::rename(job.object.string() + ".tmp", job.object, ec);
        if (code || ec) {
            RecordFailure(code ? "Compiling " + name + " failed." : "Saving the compiled " + name + " failed.");
            return run.Cancel();
        }
        g_progress.bytes_done += job.bytes;
        g_progress.files_done++;
        running.erase(running.begin() + ptrdiff_t(i));
        running_jobs.erase(running_jobs.begin() + ptrdiff_t(i));
    }
    return true;
}

// under a name of its own first: another copy of the game may be running with the library there is
bool Link(const Target& target, Processes& run) {
    const Image& image = target.image;
    const fs::path library = CodeLibrary(image), fresh = library.string() + ".tmp";
    std::vector<std::string> command{Clang().string(), "-target", "x86_64-linux-gnu", "-shared", "-nostdlib", "-Wl,-z,noexecstack",
                                     "-Wl,--version-script=" + Overrides(image).string(), "-o", fresh.string()};
    if (const fs::path lld = FindTool("ld.lld"); !lld.empty()) command.push_back("--ld-path=" + lld.string());
    for (const std::string& name : SourceNames(image)) command.push_back(name + ".o");
    const pid_t pid = run.Start(command, WorkDir(image));
    if (!pid) return RecordFailure("The linker could not be started.");
    int code = 0;
    if (run.WaitAny({pid}, code) < 0) return run.Cancel();
    std::error_code ec;
    if (!code) fs::rename(fresh, library, ec);
    if (code || ec) return RecordFailure("Linking " + library.filename().string() + " failed.");
    std::ofstream(StampFile(image)) << target.stamp << "\n";
    return true;
}

bool Build(const std::vector<Target>& targets) {
    Processes run;
    if (!Translate(targets, run)) return false;
    std::vector<Job> jobs;
    for (const Target& target : targets) AddJobs(target.image, jobs);
    if (!Compile(jobs, run)) return false;
    g_progress.stage = Stage::Linking;
    for (const Target& target : targets)
        if (!Link(target, run)) return false;
    return true;
}

// what stops a build before it starts, for the player to fix; empty when nothing does
std::string Blocker(const std::vector<Target>& targets) {
    const std::string missing = "The compiler folder is missing files. Extract the whole release again, then start the game.";
    std::error_code ec;
    if (!fs::exists(CompilerDir() / "xbe_recomp", ec)) return missing;
    if (!Runs(CompilerDir() / "xbe_recomp"))
        return "Programs in the game's folder are not allowed to run. Move it to a drive that allows it, such as your home folder.";
    for (const Target& target : targets) {
        if (target.image.config.empty() || !fs::exists(Overrides(target.image), ec)) return missing;
        fs::create_directories(WorkDir(target.image), ec);
        if (ec) return "The game's folder cannot be written to. Move it somewhere you can write to, such as your home folder.";
    }
    if (Clang().empty())
        return "The compiler that comes with the game (the folder compiler/llvm) is missing. Extract the whole release again, or "
               "install the packages clang and lld with your system's package manager, then start the game again.";
    struct statvfs disk{};
    if (statvfs(CompilerDir().c_str(), &disk) == 0 && uint64_t(disk.f_bavail) * disk.f_frsize < kDiskNeeded)
        return "Preparing the game needs 1 GB of free space on the drive it is on.";
    return {};
}

std::string StageText() {
    switch (g_progress.stage.load()) {
        case Stage::Translating: return "Translating the game's code";
        case Stage::Compiling:
            return "Compiling the game's code, file " + std::to_string(std::min(g_progress.files_done + 1, g_progress.files_total.load())) +
                   " of " + std::to_string(g_progress.files_total);
        case Stage::Linking: return "Linking the game's code";
        default: return "Starting the game";
    }
}

// from the rate the files compiled so far went at, once every compiler has finished one
std::string TimeLeftText() {
    if (g_progress.stage != Stage::Compiling) return {};
    const uint64_t done = g_progress.bytes_done;
    if (g_progress.files_done < g_progress.first_wave || !done) return "Working out the time left";
    const double elapsed = double(NowMs() - g_progress.compile_start);
    const int minutes = int(elapsed * double(g_progress.bytes_total - done) / double(done) / 60000.0 + 0.5);
    if (minutes < 1) return "Less than a minute left";
    return "About " + std::to_string(minutes) + (minutes == 1 ? " minute left" : " minutes left");
}

float Fraction() {
    switch (g_progress.stage.load()) {
        case Stage::Translating: return 0.0f;
        case Stage::Compiling: return g_progress.bytes_total ? float(g_progress.bytes_done) / float(g_progress.bytes_total) : 0.0f;
        default: return 1.0f;
    }
}

// the window's colours
constexpr host::Colour kBackground{10, 11, 10}, kText{227, 232, 219}, kDim{145, 153, 138}, kBarEmpty{28, 33, 26}, kBarFull{145, 158, 130};

void Paint(host::Canvas& c) {
    const int line = c.LineHeight(), margin = line, right = c.Width() - margin;
    c.Fill(0, 0, c.Width(), c.Height(), kBackground);
    int y = margin;
    c.Text(margin, y, "Preparing the game for this PC. This only happens once.", kText);
    y += line * 2;
    c.Text(margin, y, StageText(), kDim);
    y += line * 3 / 2;
    c.Fill(margin, y, right - margin, line, kBarEmpty);
    c.Fill(margin, y, int(float(right - margin) * Fraction()), line, kBarFull);
    y += line * 3 / 2;
    c.Text(margin, y, std::to_string(int(Fraction() * 100.0f)) + "%", kDim);
    const std::string left = TimeLeftText();
    c.Text(right - c.TextWidth(left), y, left, kDim);
    c.Show();
}

bool AskToStop(SDL_Window* window) {
    const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Carry on"}, {0, 1, "Stop"}};
    const std::string title = host::Utf8(kGame.title);
    const SDL_MessageBoxData box{SDL_MESSAGEBOX_INFORMATION, window, title.c_str(),
                                 "Stop preparing the game? What is done so far is kept, and the next start carries on.", 2, buttons, nullptr};
    int id = 0;
    return !SDL_ShowMessageBox(&box, &id) || id == 1;
}

void ShowError(const std::string& text) {
    LOGE("%s", text.c_str());
    std::fprintf(stderr, "%s\n", text.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, host::Utf8(kGame.title).c_str(), text.c_str(), nullptr);
}

std::string CompileLogTail() {
    constexpr std::streamoff kTailBytes = 1500;
    std::ifstream f(CompileLog(), std::ios::binary | std::ios::ate);
    if (!f) return {};
    const std::streamoff size = f.tellg(), start = std::max<std::streamoff>(size - kTailBytes, 0);
    std::string tail(size_t(size - start), '\0');
    f.seekg(start);
    f.read(tail.data(), std::streamsize(tail.size()));
    if (start) tail.erase(0, tail.find('\n') + 1);  // from a whole line
    return tail;
}

// the build on its own thread, the window on this one; false when it failed or the player stopped it
bool BuildWithWindow(const std::vector<Target>& targets) {
    if (const std::string blocker = Blocker(targets); !blocker.empty()) {
        ShowError(blocker);
        return false;
    }
    const float scale = std::max(SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()), 1.0f);
    SDL_Window* window = SDL_CreateWindow(host::Utf8(kGame.title).c_str(), int(520 * scale), int(118 * scale), SDL_WINDOW_HIGH_PIXEL_DENSITY);
    std::atomic<bool> done{false};
    bool ok = false;
    std::thread worker([&] {
        ok = Build(targets);
        if (ok) g_progress.stage = Stage::Ready;
        done = true;
    });
    {
        std::unique_ptr<host::Canvas> canvas;
        if (window) canvas = std::make_unique<host::Canvas>(window);
        while (!done) {
            SDL_Event e;
            while (SDL_PollEvent(&e))
                if ((e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) && !g_progress.cancel && AskToStop(window))
                    g_progress.cancel = true;
            if (canvas) Paint(*canvas);
            SDL_Delay(50);
        }
    }
    worker.join();
    if (window) SDL_DestroyWindow(window);
    SDL_FlushEvents(SDL_EVENT_QUIT, SDL_EVENT_QUIT);  // closing the last window is no wish to quit
    if (!ok && !g_progress.cancel) {
        std::string text = "Preparing the game failed. " + g_failure;
        if (const std::string tail = CompileLogTail(); !tail.empty()) text += "\n\nThe last lines of the log:\n\n" + tail;
        ShowError(text + "\n\nThe full details are in logs/compile.log.");
    }
    return ok;
}

// one build at a time, across copies of the game: a second one waits, then finds the library current
class BuildLock {
public:
    BuildLock() : fd_(open((ExeDir() / "compiler").c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)) {
        if (fd_ >= 0) flock(fd_, LOCK_EX);
    }
    ~BuildLock() {
        if (fd_ >= 0) close(fd_);
    }

private:
    int fd_;
};

}  // namespace

bool GameCodeCurrent(const GameFiles& game) { return StaleTargets(game).empty(); }

bool BuildGameCode(const GameFiles& game, std::string& error) {
    g_progress.stage = Stage::Translating;
    g_progress.bytes_done = g_progress.bytes_total = 0;
    g_progress.files_done = g_progress.files_total = 0;
    g_failure.clear();
    BuildLock lock;
    const std::vector<Target> stale = StaleTargets(game);
    if (stale.empty()) return true;
    if (error = Blocker(stale); !error.empty()) return false;
    g_quiet_build = true;
    const bool ok = Build(stale);
    g_quiet_build = false;
    if (!ok && !g_progress.cancel) error = g_failure + " Details: logs/compile.log.";
    return ok;
}

void CancelGameCode(bool cancel) { g_progress.cancel = cancel; }

bool GameCodeProgress(std::string& text, float& fraction) {
    if (!g_quiet_build) return false;
    text = StageText();
    if (const std::string left = TimeLeftText(); !left.empty()) text += ". " + left + ".";
    fraction = Fraction();
    return true;
}

bool PrepareGameCode(const GameFiles& game) {
    {
        BuildLock lock;
        const std::vector<Target> stale = StaleTargets(game);
        for (const Target& target : stale) LOGR("Game code: building %s.so", target.image.exe.c_str());
        if (!stale.empty() && !BuildWithWindow(stale)) return false;
    }
    for (auto& [xbe, exe] : kGame.images)
        if (std::string_view(xbe) == IMAGE_XBE && dispatch::Load(CodeLibrary({exe, xbe, {}}))) return true;
    ShowError("The game's code could not be loaded, see the log in the logs folder.");
    return false;
}

}  // namespace app
