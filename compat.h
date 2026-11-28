#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0501
#endif

#ifndef WINVER
#define WINVER 0x0501
#endif

#ifndef _WIN32_IE
#define _WIN32_IE 0x0501
#endif

#include <windows.h>
#include <cstdio>
#include <cstdarg>

// ============================================================================
// Windows XP Compatibility Layer
// ----------------------------------------------------------------------------
// Windows XP 32-bit (SP2/SP3) lacks several newer APIs and CRT functions:
// 1. GetTickCount64 in KERNEL32.dll (introduced in Windows Vista)
// 2. swprintf_s and vswprintf_s in msvcrt.dll (introduced in Vista / MSVCR80)
// ============================================================================

// 1. GetTickCount64 XP-compatible implementation
inline ULONGLONG CompatGetTickCount64() {
    typedef ULONGLONG (WINAPI *pfnGetTickCount64_t)(void);
    static pfnGetTickCount64_t s_pfn = NULL;
    static bool s_checked = false;
    if (!s_checked) {
        HMODULE hKernel = GetModuleHandleW(L"kernel32.dll");
        if (hKernel) {
            s_pfn = (pfnGetTickCount64_t)(void*)GetProcAddress(hKernel, "GetTickCount64");
        }
        s_checked = true;
    }
    if (s_pfn) {
        return s_pfn();
    }

    // High-resolution fallback for Windows XP / 2000
    // QueryPerformanceCounter provides 64-bit microsecond precision without 49-day rollover.
    static LARGE_INTEGER s_freq = { 0 };
    static LARGE_INTEGER s_baseQPC = { 0 };
    static ULONGLONG s_baseTick = 0;
    static bool s_timeInit = false;

    if (!s_timeInit) {
        QueryPerformanceFrequency(&s_freq);
        QueryPerformanceCounter(&s_baseQPC);
        s_baseTick = (ULONGLONG)GetTickCount();
        s_timeInit = true;
    }

    if (s_freq.QuadPart > 0) {
        LARGE_INTEGER nowQPC;
        QueryPerformanceCounter(&nowQPC);
        LONGLONG diffTicks = nowQPC.QuadPart - s_baseQPC.QuadPart;
        if (diffTicks >= 0) {
            return s_baseTick + (ULONGLONG)((diffTicks * 1000) / s_freq.QuadPart);
        }
    }

    return (ULONGLONG)GetTickCount();
}

#undef GetTickCount64
#define GetTickCount64 CompatGetTickCount64

// 2. Safe swprintf_s and vswprintf_s implementations for Windows XP
// Windows XP's msvcrt.dll provides _vsnwprintf and _snwprintf instead of *_s.
inline int compat_vswprintf_s(wchar_t* buffer, size_t numberOfElements, const wchar_t* format, va_list argptr) {
    if (!buffer || numberOfElements == 0) return -1;
    buffer[0] = L'\0';
    int ret = _vsnwprintf(buffer, numberOfElements - 1, format, argptr);
    if (ret < 0 || (size_t)ret >= numberOfElements) {
        buffer[numberOfElements - 1] = L'\0';
        return -1;
    }
    buffer[ret] = L'\0';
    return ret;
}

inline int compat_swprintf_s(wchar_t* buffer, size_t numberOfElements, const wchar_t* format, ...) {
    va_list args;
    va_start(args, format);
    int ret = compat_vswprintf_s(buffer, numberOfElements, format, args);
    va_end(args);
    return ret;
}

template <size_t Size>
inline int compat_swprintf_s(wchar_t (&buffer)[Size], const wchar_t* format, ...) {
    va_list args;
    va_start(args, format);
    int ret = compat_vswprintf_s(buffer, Size, format, args);
    va_end(args);
    return ret;
}

template <size_t Size>
inline int compat_vswprintf_s(wchar_t (&buffer)[Size], const wchar_t* format, va_list argptr) {
    return compat_vswprintf_s(buffer, Size, format, argptr);
}

#undef swprintf_s
#undef vswprintf_s
#define swprintf_s compat_swprintf_s
#define vswprintf_s compat_vswprintf_s
