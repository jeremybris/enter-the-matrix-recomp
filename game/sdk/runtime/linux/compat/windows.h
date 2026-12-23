#pragma once
// Linux: the few Windows names the shared sources use, so that they build as they are. What they do is in
// linux/win32.cpp and linux/window.cpp. Files that are Windows through and through (app/main.cpp, audio/xaudio2.cpp,
// the Direct3D renderers) have a counterpart in linux/ instead.
#include <strings.h>
#include <unistd.h>
#include <wchar.h>
#include <x86intrin.h>

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using BYTE = uint8_t;
using WORD = uint16_t;
using DWORD = uint32_t;
using UINT = uint32_t;
using UINT32 = uint32_t;
using BOOL = int;
using LONG = long;
using LPARAM = intptr_t;
using WPARAM = uintptr_t;
using LRESULT = intptr_t;
using ULONGLONG = unsigned long long;
using HRESULT = int32_t;
using HANDLE = void*;
using HMODULE = void*;
using HWND = void*;
using HMONITOR = void*;
using HCURSOR = void*;
using HRAWINPUT = void*;
using LANGID = uint16_t;
using PCWSTR = const wchar_t*;
#define WINAPI
#define CALLBACK
#define TRUE 1
#define FALSE 0
#define MAX_PATH 4096
#define INVALID_HANDLE_VALUE (reinterpret_cast<HANDLE>(intptr_t(-1)))
#define SUCCEEDED(hr) ((hr) >= 0)
#define FAILED(hr) ((hr) < 0)
#define LOWORD(v) (WORD(uintptr_t(v) & 0xFFFF))
#define HIWORD(v) (WORD((uintptr_t(v) >> 16) & 0xFFFF))
#define MAKELPARAM(l, h) (LPARAM(DWORD(WORD(l)) | DWORD(WORD(h)) << 16))

struct RECT {
    LONG left, top, right, bottom;
};
struct POINT {
    LONG x, y;
};
struct SYSTEMTIME {
    WORD wYear, wMonth, wDayOfWeek, wDay, wHour, wMinute, wSecond, wMilliseconds;
};
void GetLocalTime(SYSTEMTIME* t);

// ---- process
void Sleep(DWORD ms);
DWORD GetCurrentProcessId();
inline HANDLE GetCurrentThread() { return nullptr; }
[[noreturn]] inline void ExitProcess(UINT code) { std::_Exit(int(code)); }
// the arguments as Windows would hold them: quoted where they have spaces, each after one space
const wchar_t* GetCommandLineW();
DWORD GetEnvironmentVariableW(const wchar_t* name, wchar_t* out, DWORD size);
BOOL SetEnvironmentVariableW(const wchar_t* name, const wchar_t* value);
DWORD GetEnvironmentVariableA(const char* name, char* out, DWORD size);
BOOL SetEnvironmentVariableA(const char* name, const char* value);
inline int _putenv_s(const char* name, const char* value) { return setenv(name, value, 1); }
inline HMODULE GetModuleHandleW(const wchar_t*) { return nullptr; }
inline void* GetProcAddress(HMODULE, const char*) { return nullptr; }
#define ES_CONTINUOUS 0x80000000u
#define ES_SYSTEM_REQUIRED 1u
inline DWORD SetThreadExecutionState(DWORD) { return 0; }
inline DWORD GetLastError() { return 0; }
#define __debugbreak() raise(SIGTRAP)

// ---- text and files. Paths are UTF-8 here, so what takes a path takes char
#define CP_UTF8 65001
int MultiByteToWideChar(UINT, DWORD, const char* s, int n, wchar_t* out, int size);
int WideCharToMultiByte(UINT, DWORD, const wchar_t* s, int n, char* out, int size, const char*, BOOL*);
FILE* _wfopen(const char* path, const wchar_t* mode);
int _wcsicmp(const char* a, const wchar_t* b);
inline int _wtoi(const wchar_t* s) { return int(wcstol(s, nullptr, 10)); }
inline int _fseeki64(FILE* f, int64_t at, int from) { return fseeko(f, off_t(at), from); }
inline int64_t _ftelli64(FILE* f) { return int64_t(ftello(f)); }
#define MOVEFILE_REPLACE_EXISTING 1
#define MOVEFILE_WRITE_THROUGH 8
inline BOOL MoveFileExW(const char* from, const char* to, DWORD) { return std::rename(from, to) == 0; }
#define STD_OUTPUT_HANDLE 1u
inline HANDLE GetStdHandle(DWORD n) { return reinterpret_cast<HANDLE>(uintptr_t(n)); }
BOOL WriteFile(HANDLE f, const void* data, DWORD size, DWORD* written, void*);
// a folder and everything under it: signalled when a file there changed
#define FILE_NOTIFY_CHANGE_FILE_NAME 1
#define FILE_NOTIFY_CHANGE_DIR_NAME 2
#define FILE_NOTIFY_CHANGE_SIZE 8
#define FILE_NOTIFY_CHANGE_LAST_WRITE 16
#define WAIT_OBJECT_0 0u
#define WAIT_TIMEOUT 258u
HANDLE FindFirstChangeNotificationW(const char* dir, BOOL subtree, DWORD);
BOOL FindNextChangeNotification(HANDLE h);
void FindCloseChangeNotification(HANDLE h);
DWORD WaitForSingleObject(HANDLE change, DWORD ms);

// ---- message boxes
#define MB_ICONERROR 0x10u
#define MB_ICONQUESTION 0x20u
#define MB_ICONWARNING 0x30u
#define MB_ICONINFORMATION 0x40u
#define MB_OKCANCEL 1u
#define MB_YESNO 4u
#define MB_DEFBUTTON2 0x100u
#define MB_SETFOREGROUND 0x10000u
#define MB_TOPMOST 0x40000u
#define IDOK 1
#define IDCANCEL 2
#define IDYES 6
#define IDNO 7
int MessageBoxW(HWND, const wchar_t* text, const wchar_t* title, UINT flags);

// ---- the game window and its monitor
#define MONITOR_DEFAULTTOPRIMARY 1u
#define MONITOR_DEFAULTTONEAREST 2u
#define ENUM_CURRENT_SETTINGS 0xFFFFFFFFu
#define SM_CXSCREEN 0
#define SM_CYSCREEN 1
#define SMTO_ABORTIFHUNG 2u
struct MONITORINFOEXW {
    DWORD cbSize;
    wchar_t szDevice[32];
};
struct DEVMODEW {
    WORD dmSize;
    DWORD dmPelsWidth, dmPelsHeight, dmDisplayFrequency;
};
HWND GetForegroundWindow();
BOOL GetClientRect(HWND, RECT* r);
BOOL IsIconic(HWND);
HMONITOR MonitorFromWindow(HWND, DWORD);
BOOL GetMonitorInfoW(HMONITOR, MONITORINFOEXW*);
BOOL EnumDisplaySettingsW(const wchar_t*, DWORD, DEVMODEW* mode);
int GetSystemMetrics(int what);
BOOL PostMessageW(HWND, UINT msg, WPARAM wp, LPARAM lp);
// WM_SETTEXT alone
LRESULT SendMessageTimeoutW(HWND, UINT msg, WPARAM wp, LPARAM lp, UINT, UINT, void*);

// ---- messages: the window thread makes them from SDL's events
#define WM_ACTIVATE 0x0006u
#define WM_SETTEXT 0x000Cu
#define WM_SETCURSOR 0x0020u
#define WM_INPUT 0x00FFu
#define WM_KEYDOWN 0x0100u
#define WM_KEYUP 0x0101u
#define WM_CHAR 0x0102u
#define WM_SYSKEYDOWN 0x0104u
#define WM_SYSKEYUP 0x0105u
#define WM_SYSCHAR 0x0106u
#define WM_MOUSEMOVE 0x0200u
#define WA_INACTIVE 0
#define HTCLIENT 1

// ---- keyboard and mouse
short GetAsyncKeyState(int vk);
inline short GetKeyState(int vk) { return GetAsyncKeyState(vk); }
#define MAPVK_VK_TO_VSC 0u
inline UINT MapVirtualKeyW(UINT vk, UINT) { return vk; }  // GetKeyNameTextW takes it back
int GetKeyNameTextW(LONG key, wchar_t* out, int size);
#define RID_INPUT 0x10000003u
#define RIM_TYPEMOUSE 0u
#define MOUSE_MOVE_ABSOLUTE 1
#define RI_MOUSE_WHEEL 0x0400
struct RAWINPUTDEVICE {
    WORD usUsagePage, usUsage;
    DWORD dwFlags;
    HWND hwndTarget;
};
struct RAWINPUTHEADER {
    DWORD dwType;
};
struct RAWMOUSE {
    WORD usFlags, usButtonFlags, usButtonData;
    LONG lLastX, lLastY;
};
struct RAWINPUT {  // WM_INPUT's lp points at one
    RAWINPUTHEADER header;
    struct {
        RAWMOUSE mouse;
    } data;
};
inline BOOL RegisterRawInputDevices(const RAWINPUTDEVICE*, UINT, UINT) { return TRUE; }
UINT GetRawInputData(HRAWINPUT, UINT, void* out, UINT* size, UINT);
inline int MapWindowPoints(HWND, HWND, POINT*, UINT) { return 0; }
// a rectangle: the mouse belongs to the game (relative, hidden); null: it is free again
BOOL ClipCursor(const RECT* r);
HCURSOR SetCursor(HCURSOR c);

#define VK_LBUTTON 0x01
#define VK_RBUTTON 0x02
#define VK_MBUTTON 0x04
#define VK_XBUTTON1 0x05
#define VK_XBUTTON2 0x06
#define VK_BACK 0x08
#define VK_TAB 0x09
#define VK_RETURN 0x0D
#define VK_SHIFT 0x10
#define VK_CONTROL 0x11
#define VK_MENU 0x12
#define VK_PAUSE 0x13
#define VK_CAPITAL 0x14
#define VK_ESCAPE 0x1B
#define VK_SPACE 0x20
#define VK_PRIOR 0x21
#define VK_NEXT 0x22
#define VK_END 0x23
#define VK_HOME 0x24
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28
#define VK_SNAPSHOT 0x2C
#define VK_INSERT 0x2D
#define VK_DELETE 0x2E
#define VK_LWIN 0x5B
#define VK_RWIN 0x5C
#define VK_APPS 0x5D
#define VK_NUMPAD0 0x60
#define VK_MULTIPLY 0x6A
#define VK_ADD 0x6B
#define VK_SUBTRACT 0x6D
#define VK_DECIMAL 0x6E
#define VK_DIVIDE 0x6F
#define VK_F1 0x70
#define VK_F2 0x71
#define VK_F3 0x72
#define VK_F4 0x73
#define VK_F5 0x74
#define VK_F6 0x75
#define VK_F7 0x76
#define VK_F8 0x77
#define VK_F9 0x78
#define VK_F10 0x79
#define VK_F11 0x7A
#define VK_F12 0x7B
#define VK_NUMLOCK 0x90
#define VK_SCROLL 0x91
#define VK_LSHIFT 0xA0
#define VK_RSHIFT 0xA1
#define VK_LCONTROL 0xA2
#define VK_RCONTROL 0xA3
#define VK_LMENU 0xA4
#define VK_RMENU 0xA5
#define VK_OEM_1 0xBA
#define VK_OEM_PLUS 0xBB
#define VK_OEM_COMMA 0xBC
#define VK_OEM_MINUS 0xBD
#define VK_OEM_PERIOD 0xBE
#define VK_OEM_2 0xBF
#define VK_OEM_3 0xC0
#define VK_OEM_4 0xDB
#define VK_OEM_5 0xDC
#define VK_OEM_6 0xDD
#define VK_OEM_7 0xDE
#define VK_OEM_102 0xE2

// ---- the desktop's language, by primary language
#define PRIMARYLANGID(l) ((l) & 0x3FF)
#define LANG_JAPANESE 0x11
#define LANG_KOREAN 0x12
#define LANG_GERMAN 0x07
#define LANG_ENGLISH 0x09
#define LANG_SPANISH 0x0A
#define LANG_FRENCH 0x0C
#define LANG_ITALIAN 0x10
LANGID GetUserDefaultUILanguage();
