#pragma once
#include <windows.h>
#define SW_SHOWNORMAL 1
// opens a folder in the desktop's file manager
void* ShellExecuteW(HWND, const wchar_t* verb, const char* path, const wchar_t*, const wchar_t*, int);
