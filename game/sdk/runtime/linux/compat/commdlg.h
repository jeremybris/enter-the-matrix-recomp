#pragma once
#include <windows.h>
#define OFN_NOCHANGEDIR 0x8u
#define OFN_PATHMUSTEXIST 0x800u
#define OFN_FILEMUSTEXIST 0x1000u
#define OFN_EXPLORER 0x80000u
struct OPENFILENAMEW {
    DWORD lStructSize;
    const wchar_t* lpstrFilter;  // pairs of name and patterns, each with its terminator, then an empty one
    wchar_t* lpstrFile;
    DWORD nMaxFile;
    const wchar_t* lpstrTitle;
    DWORD Flags;
};
BOOL GetOpenFileNameW(OPENFILENAMEW* ofn);
