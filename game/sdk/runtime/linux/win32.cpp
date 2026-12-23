// LOCAL (ETM): linux/compat/windows.h, all of it but the window (window.cpp)
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <winsock2.h>

#include <SDL3/SDL.h>

#include <atomic>
#include <chrono>
#include <clocale>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <sys/inotify.h>
#include <poll.h>

#include "core/log.h"
#include "linux/host.h"

using app::host::Utf8;
using app::host::Wide;

namespace app::host {

std::vector<std::string> g_arguments;

bool HasArgument(const char* name) {
    for (const std::string& a : g_arguments)
        if (a.starts_with(name)) return true;
    return false;
}

std::string Utf8(const std::wstring& text) {
    std::string s;
    for (wchar_t w : text) {
        const uint32_t c = uint32_t(w);
        if (c < 0x80) {
            s += char(c);
        } else if (c < 0x800) {
            s += char(0xC0 | c >> 6);
            s += char(0x80 | (c & 63));
        } else if (c < 0x10000) {
            s += char(0xE0 | c >> 12);
            s += char(0x80 | (c >> 6 & 63));
            s += char(0x80 | (c & 63));
        } else {
            s += char(0xF0 | c >> 18);
            s += char(0x80 | (c >> 12 & 63));
            s += char(0x80 | (c >> 6 & 63));
            s += char(0x80 | (c & 63));
        }
    }
    return s;
}

std::wstring Wide(const std::string& text) {
    std::wstring w;
    for (size_t i = 0; i < text.size();) {
        const uint8_t c = uint8_t(text[i++]);
        int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
        uint32_t v = more == 3 ? c & 7 : more == 2 ? c & 15 : more == 1 ? c & 31 : c;
        if (c >= 0x80 && c < 0xC0) v = 0xFFFD;
        for (; more; more--) {
            if (i >= text.size() || (uint8_t(text[i]) & 0xC0) != 0x80) {
                v = 0xFFFD;
                break;
            }
            v = v << 6 | (uint8_t(text[i++]) & 63);
        }
        w += wchar_t(v);
    }
    return w;
}

}  // namespace app::host

void GetLocalTime(SYSTEMTIME* t) {
    timespec now{};
    clock_gettime(CLOCK_REALTIME, &now);
    tm l{};
    localtime_r(&now.tv_sec, &l);
    *t = {WORD(l.tm_year + 1900), WORD(l.tm_mon + 1), WORD(l.tm_wday), WORD(l.tm_mday), WORD(l.tm_hour), WORD(l.tm_min),
          WORD(l.tm_sec), WORD(now.tv_nsec / 1000000)};
}

// ---- process

void Sleep(DWORD ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
DWORD GetCurrentProcessId() { return DWORD(getpid()); }

const wchar_t* GetCommandLineW() {
    static const std::wstring line = [] {
        std::wstring s;
        for (const std::string& a : app::host::g_arguments) {
            if (!s.empty()) s += L' ';
            const bool quote = s.empty() || a.empty() || a.find(' ') != std::string::npos;
            s += quote ? L"\"" + Wide(a) + L"\"" : Wide(a);
        }
        return s;
    }();
    return line.c_str();
}

DWORD GetEnvironmentVariableA(const char* name, char* out, DWORD size) {
    const char* v = std::getenv(name);
    if (!v) return 0;
    const size_t n = std::strlen(v);
    if (n + 1 > size) return DWORD(n + 1);
    std::memcpy(out, v, n + 1);
    return DWORD(n);
}
BOOL SetEnvironmentVariableA(const char* name, const char* value) {
    return (value ? setenv(name, value, 1) : unsetenv(name)) == 0;
}
DWORD GetEnvironmentVariableW(const wchar_t* name, wchar_t* out, DWORD size) {
    const char* v = std::getenv(Utf8(name).c_str());
    if (!v) return 0;
    const std::wstring w = Wide(v);
    if (w.size() + 1 > size) return DWORD(w.size() + 1);
    std::wmemcpy(out, w.c_str(), w.size() + 1);
    return DWORD(w.size());
}
BOOL SetEnvironmentVariableW(const wchar_t* name, const wchar_t* value) {
    return SetEnvironmentVariableA(Utf8(name).c_str(), value ? Utf8(value).c_str() : nullptr);
}

LANGID GetUserDefaultUILanguage() {
    std::string lang;
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"})
        if (const char* v = std::getenv(name); v && *v) {
            lang = v;
            break;
        }
    for (auto [code, id] : {std::pair{"fr", LANG_FRENCH}, {"de", LANG_GERMAN}, {"it", LANG_ITALIAN}, {"es", LANG_SPANISH},
                            {"ja", LANG_JAPANESE}, {"ko", LANG_KOREAN}})
        if (lang.starts_with(code)) return LANGID(id);
    return LANG_ENGLISH;
}

// ---- text and files

int MultiByteToWideChar(UINT, DWORD, const char* s, int n, wchar_t* out, int size) {
    const std::wstring w = Wide(n < 0 ? std::string(s, std::strlen(s) + 1) : std::string(s, size_t(n)));
    if (!size) return int(w.size());
    if (int(w.size()) > size) return 0;
    std::wmemcpy(out, w.data(), w.size());
    return int(w.size());
}
int WideCharToMultiByte(UINT, DWORD, const wchar_t* w, int n, char* out, int size, const char*, BOOL*) {
    const std::string s = Utf8(n < 0 ? std::wstring(w, std::wcslen(w) + 1) : std::wstring(w, size_t(n)));
    if (!size) return int(s.size());
    if (int(s.size()) > size) return 0;
    std::memcpy(out, s.data(), s.size());
    return int(s.size());
}
FILE* _wfopen(const char* path, const wchar_t* mode) { return std::fopen(path, Utf8(mode).c_str()); }
int _wcsicmp(const char* a, const wchar_t* b) { return strcasecmp(a, Utf8(b).c_str()); }

BOOL WriteFile(HANDLE f, const void* data, DWORD size, DWORD* written, void*) {
    if (reinterpret_cast<uintptr_t>(f) != STD_OUTPUT_HANDLE) return FALSE;
    *written = DWORD(std::fwrite(data, 1, size, stdout));
    std::fflush(stdout);
    return *written == size;
}

namespace {

// inotify watches one folder each, so a tree has a watch a folder
struct Change {
    int fd = -1;
    std::string root;
    bool alive = true;
    void Watch() {
        constexpr uint32_t kEvents = IN_CREATE | IN_DELETE | IN_MOVE | IN_CLOSE_WRITE | IN_DELETE_SELF | IN_MOVE_SELF;
        alive = inotify_add_watch(fd, root.c_str(), kEvents) >= 0;
        std::error_code ec;
        for (auto& e : std::filesystem::recursive_directory_iterator(root, ec))
            if (e.is_directory(ec)) inotify_add_watch(fd, e.path().c_str(), kEvents);
    }
};

}  // namespace

HANDLE FindFirstChangeNotificationW(const char* dir, BOOL, DWORD) {
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return INVALID_HANDLE_VALUE;
    auto* c = new Change;
    c->fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    c->root = dir;
    if (c->fd >= 0) c->Watch();
    if (c->fd < 0 || !c->alive) {
        FindCloseChangeNotification(c);
        return INVALID_HANDLE_VALUE;
    }
    return c;
}
BOOL FindNextChangeNotification(HANDLE h) {
    auto* c = static_cast<Change*>(h);
    alignas(inotify_event) char buf[4096];
    while (read(c->fd, buf, sizeof buf) > 0) {}
    c->Watch();  // folders made since; one already watched stays as it is
    return c->alive;
}
void FindCloseChangeNotification(HANDLE h) {
    auto* c = static_cast<Change*>(h);
    if (c->fd >= 0) close(c->fd);
    delete c;
}
DWORD WaitForSingleObject(HANDLE h, DWORD ms) {
    pollfd p{static_cast<Change*>(h)->fd, POLLIN, 0};
    return poll(&p, 1, int(ms)) > 0 ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
}

void* ShellExecuteW(HWND, const wchar_t*, const char* path, const wchar_t*, const wchar_t*, int) {
    const std::string text = path;
    const std::string url = text.find("://") == std::string::npos ? "file://" + text : text;
    return reinterpret_cast<void*>(uintptr_t(SDL_OpenURL(url.c_str()) ? 33 : 2));  // over 32: opened
}

// ---- dialogs, which SDL shows from the window thread

int MessageBoxW(HWND, const wchar_t* text, const wchar_t* title, UINT flags) {
    struct Box {
        std::string text, title;
        UINT flags;
        int answer;
    } box{Utf8(text), Utf8(title), flags, 0};
    LOGR("Message: %s", box.text.c_str());
    logx::Flush();
    auto show = [](void* p) {
        Box& b = *static_cast<Box*>(p);
        const bool yes_no = (b.flags & 0xF) == MB_YESNO, ok_cancel = (b.flags & 0xF) == MB_OKCANCEL;
        const bool second = b.flags & MB_DEFBUTTON2;
        constexpr SDL_MessageBoxButtonFlags kEnter = SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, kEsc = SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT;
        SDL_MessageBoxButtonData buttons[2] = {{second ? 0 : kEnter, yes_no ? IDYES : IDOK, yes_no ? "Yes" : "OK"},
                                               {second ? kEnter | kEsc : kEsc, yes_no ? IDNO : IDCANCEL, yes_no ? "No" : "Cancel"}};
        const UINT icon = b.flags & 0xF0;
        SDL_MessageBoxData data{};
        data.flags = icon == MB_ICONERROR ? SDL_MESSAGEBOX_ERROR : icon == MB_ICONWARNING ? SDL_MESSAGEBOX_WARNING : SDL_MESSAGEBOX_INFORMATION;
        data.window = app::host::GameWindow();
        data.title = b.title.c_str();
        data.message = b.text.c_str();
        data.numbuttons = yes_no || ok_cancel ? 2 : 1;
        data.buttons = buttons;
        b.answer = yes_no ? IDNO : ok_cancel ? IDCANCEL : IDOK;
        int id = 0;
        if (!SDL_ShowMessageBox(&data, &id)) {
            LOGE("message box: %s", SDL_GetError());
            std::fprintf(stderr, "%s: %s\n", b.title.c_str(), b.text.c_str());
        } else if (id > 0) {
            b.answer = id;
        }
    };
    if (SDL_IsMainThread() || !SDL_WasInit(SDL_INIT_VIDEO)) show(&box);
    else SDL_RunOnMainThread(show, &box, true);
    return box.answer;
}

BOOL GetOpenFileNameW(OPENFILENAMEW* ofn) {
    std::vector<std::string> text;
    for (const wchar_t* p = ofn->lpstrFilter; p && *p; p += std::wcslen(p) + 1) text.push_back(Utf8(p));
    std::vector<SDL_DialogFileFilter> filters;
    for (size_t i = 0; i + 1 < text.size(); i += 2) {
        // SDL's patterns are extensions
        if (const size_t dot = text[i + 1].rfind('.'); dot != std::string::npos) text[i + 1].erase(0, dot + 1);
        filters.push_back({text[i].c_str(), text[i + 1].c_str()});
    }
    struct Answer {
        std::atomic<bool> done{false};
        std::string path;
    } answer;
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, filters.data());
    SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, Sint64(filters.size()));
    SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, Utf8(ofn->lpstrTitle).c_str());
    SDL_ShowFileDialogWithProperties(SDL_FILEDIALOG_OPENFILE, [](void* p, const char* const* files, int) {
        auto& a = *static_cast<Answer*>(p);
        if (!files) LOGE("file dialog: %s", SDL_GetError());
        else if (*files) a.path = *files;
        a.done = true;
    }, &answer, props);
    while (!answer.done) {
        SDL_PumpEvents();
        SDL_Delay(10);
    }
    SDL_DestroyProperties(props);
    const std::wstring path = Wide(answer.path);
    if (path.empty() || path.size() + 1 > ofn->nMaxFile) return FALSE;
    std::wmemcpy(ofn->lpstrFile, path.c_str(), path.size() + 1);
    return TRUE;
}
