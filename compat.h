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
// GDI+ Font Helper for Windows XP Compatibility
// ----------------------------------------------------------------------------
// "Segoe UI" and "Consolas" do not ship with Windows XP.
// GDI+ FontFamily construction silently fails when the face is missing,
// and Font objects in an error state cause DrawString to draw nothing at all.
// This helper probes for the preferred font at runtime and falls back to
// "Tahoma" (always present on XP) so text is always visible.
// ----------------------------------------------------------------------------
// Usage:  Font myFont(GetUISansSerifName(), 9, FontStyleBold);
//         HFONT hf = CreateUISansSerifFont(14, FW_NORMAL);
// ============================================================================

#ifndef COMPAT_FONT_HELPERS_DEFINED
#define COMPAT_FONT_HELPERS_DEFINED

// GdiplusFontFamily is the raw C GDI+ type; include gdiplus.h before compat.h
// if you need GDI+ objects. The helpers below are thin wrappers over raw APIs
// so this header stays self-contained with just <windows.h>.

// Named static callback — must be __stdcall to match FONTENUMPROCW.
struct _FontProbeCtx { bool found; };
static int CALLBACK _FontEnumProc(const LOGFONTW*, const TEXTMETRICW*, DWORD, LPARAM lp) {
    reinterpret_cast<_FontProbeCtx*>(lp)->found = true;
    return 0; // stop at first hit
}

static inline bool FontFamilyExists(const wchar_t* name) {
    _FontProbeCtx ctx = { false };
    HDC hdc = GetDC(NULL);
    LOGFONTW lf = {};
    lf.lfCharSet = DEFAULT_CHARSET;
    wcsncpy(lf.lfFaceName, name, LF_FACESIZE - 1);
    EnumFontFamiliesExW(hdc, &lf, _FontEnumProc, (LPARAM)&ctx, 0);
    ReleaseDC(NULL, hdc);
    return ctx.found;
}

// Returns the best available UI sans-serif font name for GDI+.
// Priority: Segoe UI (Vista+) → Tahoma (XP) → MS Shell Dlg 2 (always)
static inline const wchar_t* GetUISansSerifName() {
    static const wchar_t* s_name = NULL;
    if (!s_name) {
        if (FontFamilyExists(L"Segoe UI"))    s_name = L"Segoe UI";
        else if (FontFamilyExists(L"Tahoma")) s_name = L"Tahoma";
        else                                   s_name = L"MS Shell Dlg 2";
    }
    return s_name;
}

// Returns the best available monospace font name for GDI+/Win32.
// Priority: Consolas (Vista+) → Lucida Console (XP) → Courier New
static inline const wchar_t* GetUIMonospaceName() {
    static const wchar_t* s_name = NULL;
    if (!s_name) {
        if (FontFamilyExists(L"Consolas"))          s_name = L"Consolas";
        else if (FontFamilyExists(L"Lucida Console")) s_name = L"Lucida Console";
        else                                           s_name = L"Courier New";
    }
    return s_name;
}

// Create a Win32 HFONT using the best sans-serif face.
// Always uses DEFAULT_CHARSET so multi-byte (CJK, etc.) glyphs render.
static inline HFONT CreateUISansSerifFont(int height, int weight = FW_NORMAL, bool italic = false) {
    return CreateFontW(
        height, 0, 0, 0,
        weight,
        italic ? TRUE : FALSE,
        FALSE, FALSE,
        DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE,
        GetUISansSerifName()
    );
}

// Create a Win32 HFONT using the best monospace face.
static inline HFONT CreateUIMonospaceFont(int height, int weight = FW_NORMAL) {
    return CreateFontW(
        height, 0, 0, 0,
        weight,
        FALSE, FALSE, FALSE,
        DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        DEFAULT_QUALITY,
        FIXED_PITCH | FF_DONTCARE,
        GetUIMonospaceName()
    );
}

#endif // COMPAT_FONT_HELPERS_DEFINED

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
