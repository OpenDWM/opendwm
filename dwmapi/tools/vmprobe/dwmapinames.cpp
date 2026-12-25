// Windows 10's callers' view of a dwmapi.dll: every public export by name and every private one by ordinal, as programs
// import them, each result one line, so that Windows' own dwmapi and OpenDWM's diff under the same DWM (dwmapiprobe.cpp
// binds by Windows 7's ordinals, which the portable table gives to other names).
//
//   dwmapinames <dwmapi.dll> <output file>                 the calls (run on the user's desktop)
//   dwmapinames <dwmapi.dll> <output file> event <session> #170 only: the session's shutdown event (run as SYSTEM)
//
// What changes something is put back or belongs to this process's own windows. The user's colorization is written back
// as it was read, without being stored (#131's flag 1), and #168, which would delete it, is not called.
//
// Build (x64, VS developer prompt): cl /O2 /MT /W4 dwmapinames.cpp user32.lib gdi32.lib advapi32.lib /Fe:dwmapinames.exe
#include <windows.h>
#include <cstdio>
#include <cstring>

static FILE *s_pf;
static HMODULE s_h;

#define REPORT(...) do { fprintf(s_pf, __VA_ARGS__); fputc('\n', s_pf); fflush(s_pf); } while (0)

static FARPROC Fn(const char *psz) { FARPROC p = GetProcAddress(s_h, psz); if (!p) REPORT("MISSING %s", psz); return p; }
static FARPROC Fn(int i) { FARPROC p = GetProcAddress(s_h, MAKEINTRESOURCEA(i)); if (!p) REPORT("MISSING #%d", i); return p; }
#define CALL(fn, proto, args) ((HRESULT(WINAPI *) proto)Fn(fn)) args

#pragma pack(push, 1)
struct ThumbnailProperties { DWORD dwFlags; RECT rcDestination, rcSource; BYTE opacity; BOOL fVisible, fClient; };
struct Blur { DWORD dwFlags; BOOL fEnable; HRGN hrgn; BOOL fMax; };
#pragma pack(pop)

static HBITMAP Dib(int cx, int cy)
{
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = cx;
    bi.bmiHeader.biHeight = -cy;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void *pv = nullptr;
    HBITMAP h = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, &pv, nullptr, 0);
    if (h) memset(pv, 0x80, cx * cy * 4);
    return h;
}

static void Pump(DWORD ms)
{
    for (DWORD t = GetTickCount(); GetTickCount() - t < ms; Sleep(5))
        for (MSG m; PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);) DispatchMessageW(&m);
}

static void Calls(const char *pszAwareness)
{
    REPORT("== %s", pszAwareness);
    HWND h = CreateWindowExW(0, L"OpenDwmNames", L"dwmapinames A", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 200, 150, 400, 300, nullptr, nullptr, nullptr, nullptr);
    HWND h2 = CreateWindowExW(0, L"OpenDwmNames", L"dwmapinames B", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 650, 150, 300, 200, nullptr, nullptr, nullptr, nullptr);
    HWND hChild = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE, 0, 0, 50, 50, h, nullptr, nullptr, nullptr);
    Pump(500);

    BOOL f = 0x55;
    HRESULT hr = CALL("DwmIsCompositionEnabled", (BOOL *), (&f));
    REPORT("DwmIsCompositionEnabled %08lX %d", hr, f);
    REPORT("DwmIsCompositionEnabled(null) %08lX", CALL("DwmIsCompositionEnabled", (BOOL *), (nullptr)));
    f = 0x55; hr = CALL("DwmpDxgiIsThreadDesktopComposited", (BOOL *), (&f)); REPORT("DwmpDxgiIsThreadDesktopComposited %08lX %d", hr, f);
    REPORT("DwmFlush %08lX", CALL("DwmFlush", (), ()));
    REPORT("DwmEnableMMCSS %08lX %08lX", CALL("DwmEnableMMCSS", (BOOL), (TRUE)), CALL("DwmEnableMMCSS", (BOOL), (FALSE)));
    BOOL a = 9, b = 9; DWORD g = 9;
    hr = CALL("DwmGetTransportAttributes", (BOOL *, BOOL *, DWORD *), (&a, &b, &g)); REPORT("DwmGetTransportAttributes %08lX %d %d %lu", hr, a, b, g);

    static const DWORD rgAttributes[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 33, 35, 38, 0x10000, 0x10001, 0x10002, 0x10003};
    for (DWORD i : rgAttributes)
    {
        RECT rc = {-1, -1, -1, -1};
        const DWORD cb = i == 5 || i == 9 ? 16 : 4;
        hr = CALL("DwmGetWindowAttribute", (HWND, DWORD, void *, DWORD), (h, i, &rc, cb));
        REPORT("Get attribute %lX: %08lX (%ld,%ld,%ld,%ld)", i, hr, rc.left, rc.top, rc.right, rc.bottom);
    }
    for (DWORD i : rgAttributes)
    {
        if (i == 13 || i >= 0x10000) continue;     // cloak: below
        BOOL v = i == 2 ? 2 : TRUE, z = 0;
        hr = CALL("DwmSetWindowAttribute", (HWND, DWORD, const void *, DWORD), (h, i, &v, sizeof(v)));
        HRESULT hr2 = CALL("DwmSetWindowAttribute", (HWND, DWORD, const void *, DWORD), (h, i, &z, sizeof(z)));
        REPORT("Set attribute %lX: %08lX, back %08lX", i, hr, hr2);
    }
    BOOL v = TRUE; DWORD c = 9;
    hr = CALL("DwmSetWindowAttribute", (HWND, DWORD, const void *, DWORD), (h2, 13, &v, 4));
    CALL("DwmGetWindowAttribute", (HWND, DWORD, void *, DWORD), (h2, 14, &c, 4));
    v = FALSE; HRESULT hrBack = CALL("DwmSetWindowAttribute", (HWND, DWORD, const void *, DWORD), (h2, 13, &v, 4));
    REPORT("Cloak %08lX cloaked %lu, back %08lX", hr, c, hrBack);
    REPORT("Get attribute of a child %08lX", CALL("DwmGetWindowAttribute", (HWND, DWORD, void *, DWORD), (hChild, 9, &c, 4)));

    int rgMargins[4] = {10, 10, 40, 10}, rgZero[4] = {};
    REPORT("DwmExtendFrameIntoClientArea %08lX, child %08lX", CALL("DwmExtendFrameIntoClientArea", (HWND, const int *), (h, rgMargins)),
           CALL("DwmExtendFrameIntoClientArea", (HWND, const int *), (hChild, rgMargins)));
    RECT rcWindow; GetWindowRect(h, &rcWindow);
    const POINT rgPoints[] = {{20, 5}, {200, 12}, {380, 10}, {340, 10}, {290, 10}, {2, 150}, {200, 298}, {200, 150}};
    for (POINT p : rgPoints)
    {
        LRESULT l = -99;
        BOOL fHandled = ((BOOL(WINAPI *)(HWND, UINT, WPARAM, LPARAM, LRESULT *))Fn("DwmDefWindowProc"))
            (h, WM_NCHITTEST, 0, MAKELPARAM(rcWindow.left + p.x, rcWindow.top + p.y), &l);
        REPORT("DwmDefWindowProc hit (%ld,%ld): %d %lld", p.x, p.y, fHandled, (long long)l);
    }
    REPORT("DwmExtendFrameIntoClientArea back %08lX", CALL("DwmExtendFrameIntoClientArea", (HWND, const int *), (h, rgZero)));
    HRGN hrgn = CreateRectRgn(10, 10, 100, 100);
    Blur blur = {3, TRUE, hrgn, FALSE}, blurOff = {1, FALSE, nullptr, FALSE};
    hr = CALL("DwmEnableBlurBehindWindow", (HWND, const Blur *), (h, &blur));
    REPORT("DwmEnableBlurBehindWindow %08lX, back %08lX", hr, CALL("DwmEnableBlurBehindWindow", (HWND, const Blur *), (h, &blurOff)));
    DeleteObject(hrgn);

    ULONG_PTR id = 0; SIZE s = {-1, -1};
    hr = CALL("DwmRegisterThumbnail", (HWND, HWND, ULONG_PTR *), (h, h2, &id));
    REPORT("DwmRegisterThumbnail %08lX %s", hr, id ? "set" : "zero");
    hr = CALL("DwmQueryThumbnailSourceSize", (ULONG_PTR, SIZE *), (id, &s)); REPORT("DwmQueryThumbnailSourceSize %08lX %ldx%ld", hr, s.cx, s.cy);
    ThumbnailProperties tp = {0x1 | 0x4 | 0x8, {10, 10, 210, 150}, {}, 255, TRUE, FALSE};
    hr = CALL("DwmUpdateThumbnailProperties", (ULONG_PTR, const ThumbnailProperties *), (id, &tp)); REPORT("DwmUpdateThumbnailProperties %08lX", hr);
    c = 99; hr = CALL(114, (DWORD, DWORD *), ((DWORD)id, &c)); REPORT("#114 QueryThumbnailType %08lX %lu", hr, c);
    REPORT("DwmUnregisterThumbnail %08lX again %08lX", CALL("DwmUnregisterThumbnail", (ULONG_PTR), (id)), CALL("DwmUnregisterThumbnail", (ULONG_PTR), (id)));
    REPORT("DwmRegisterThumbnail(self) %08lX", CALL("DwmRegisterThumbnail", (HWND, HWND, ULONG_PTR *), (h, h, &id)));
    id = 0; hr = CALL(124, (HWND, HWND, UINT, UINT, ULONG_PTR *), (h, h2, 2, 0, &id)); REPORT("#124 RegisterThumbnail %08lX %s", hr, id ? "set" : "zero");
    if (id) CALL("DwmUnregisterThumbnail", (ULONG_PTR), (id));
    s = {-1, -1}; hr = CALL(162, (HWND, BOOL, SIZE *), (h2, FALSE, &s)); REPORT("#162 QueryWindowThumbnailSourceSize %08lX %ldx%ld", hr, s.cx, s.cy);
    s = {-1, -1}; hr = CALL(162, (HWND, BOOL, SIZE *), (h2, TRUE, &s)); REPORT("#162 client %08lX %ldx%ld", hr, s.cx, s.cy);

    v = TRUE;
    CALL("DwmSetWindowAttribute", (HWND, DWORD, const void *, DWORD), (h, 10, &v, 4));
    HBITMAP hbm = Dib(120, 90);
    REPORT("DwmSetIconicThumbnail %08lX", CALL("DwmSetIconicThumbnail", (HWND, HBITMAP, DWORD), (h, hbm, 0)));
    REPORT("DwmSetIconicLivePreviewBitmap %08lX", CALL("DwmSetIconicLivePreviewBitmap", (HWND, HBITMAP, POINT *, DWORD), (h, hbm, nullptr, 0)));
    REPORT("DwmInvalidateIconicBitmaps %08lX", CALL("DwmInvalidateIconicBitmaps", (HWND), (h)));
    DeleteObject(hbm);

    BYTE rgbTiming[0x200] = {}; *(UINT *)rgbTiming = 0x128;
    hr = CALL("DwmGetCompositionTimingInfo", (HWND, void *), (nullptr, rgbTiming));
    REPORT("DwmGetCompositionTimingInfo %08lX rate %u/%u refresh %s", hr, *(UINT *)(rgbTiming + 4), *(UINT *)(rgbTiming + 8), *(ULONGLONG *)(rgbTiming + 12) ? "set" : "zero");
    REPORT("DwmGetCompositionTimingInfo(hwnd) %08lX", CALL("DwmGetCompositionTimingInfo", (HWND, void *), (h, rgbTiming)));
    REPORT("DwmSetDxFrameDuration %08lX DwmModifyPreviousDxFrameDuration %08lX", CALL("DwmSetDxFrameDuration", (HWND, INT), (h, 1)), CALL("DwmModifyPreviousDxFrameDuration", (HWND, INT, BOOL), (h, 1, FALSE)));

    DWORD cr = 0; BOOL fOpaque = 9;
    hr = CALL("DwmGetColorizationColor", (DWORD *, BOOL *), (&cr, &fOpaque)); REPORT("DwmGetColorizationColor %08lX %08lX %d", hr, cr, fOpaque);
    DWORD rg[8] = {};
    hr = CALL("DwmpGetColorizationParameters", (DWORD *), (rg));
    REPORT("DwmpGetColorizationParameters %08lX %08lX %08lX %lu %lu %lu %lu %lu", hr, rg[0], rg[1], rg[2], rg[3], rg[4], rg[5], rg[6]);
    BYTE rgbState[16] = {}; hr = CALL(107, (void *), (rgbState));
    REPORT("#107 GetGlobalState %08lX %lu %lu %lu %lu", hr, ((DWORD *)rgbState)[0], ((DWORD *)rgbState)[1], ((DWORD *)rgbState)[2], ((DWORD *)rgbState)[3]);
    c = 9; hr = CALL(106, (BOOL, DWORD *), (0, &c)); REPORT("#106 IsCompositionCapable %08lX %lu", hr, c);
    memset(rgbTiming, 0, sizeof(rgbTiming)); *(UINT *)rgbTiming = 0x128;
    DWORD fmt = 0; ULONGLONG hSurface = 0, idUpdate = 0; LUID luid = {};
    hr = CALL("DwmpDxGetWindowSharedSurface", (HWND, LUID, HMONITOR, DWORD, DWORD *, ULONGLONG *, ULONGLONG *), (h, luid, nullptr, 0x10, &fmt, &hSurface, &idUpdate));
    REPORT("DwmpDxGetWindowSharedSurface %08lX format %lu surface %s", hr, fmt, hSurface ? "set" : "zero");
    RECT rcBlur = {0, 0, 100, 100}, rcNone = {};
    REPORT("#159 UpdateAccentBlurRect %08lX back %08lX", CALL(159, (HWND, const RECT *), (h, &rcBlur)), CALL(159, (HWND, const RECT *), (h, &rcNone)));
    REPORT("#139 TransitionWindow %08lX", CALL(139, (HWND, DWORD), (h, 1)));
    REPORT("#161 SetImmersiveIconicNotifyWindow %08lX", CALL(161, (HWND), (h)));
    REPORT("DwmTransitionOwnedWindow %08lX", CALL("DwmTransitionOwnedWindow", (HWND, DWORD), (h, 0xFFFFFFFF)));
    PSECURITY_DESCRIPTOR psd = nullptr;
    hr = CALL("DwmpAllocateSecurityDescriptor", (PSECURITY_DESCRIPTOR *, ACCESS_MASK), (&psd, SYNCHRONIZE));
    REPORT("DwmpAllocateSecurityDescriptor %08lX %d", hr, psd && IsValidSecurityDescriptor(psd));
    if (psd) ((BOOLEAN(WINAPI *)(PSECURITY_DESCRIPTOR))Fn("DwmpFreeSecurityDescriptor"))(psd);

    DestroyWindow(h2);
    DestroyWindow(h);
    Pump(200);
}

int wmain(int argc, wchar_t **argv)
{
    if (argc < 3 || _wfopen_s(&s_pf, argv[2], L"w") || !s_pf) return 2;
    s_h = LoadLibraryW(argv[1]);
    if (!s_h) { REPORT("LoadLibrary failed %lu", GetLastError()); return 3; }
    if (argc == 5 && !wcscmp(argv[3], L"event"))
    {
        HANDLE hEvent = nullptr, hAgain = nullptr;
        const DWORD id = (DWORD)_wtoi(argv[4]);
        HRESULT hr = CALL(170, (DWORD, HANDLE *), (id, &hEvent));
        if (hEvent)
        {
            const DWORD dwBefore = WaitForSingleObject(hEvent, 0);
            const BOOL fSet = SetEvent(hEvent);
            REPORT("#170 session %lu: %08lX, wait %lu, set %d, wait %lu", id, hr, dwBefore, fSet, WaitForSingleObject(hEvent, 0));
        }
        else REPORT("#170 session %lu: %08lX", id, hr);
        hr = CALL(170, (DWORD, HANDLE *), (id, &hAgain));
        REPORT("#170 again: %08lX %s", hr, hAgain ? "set" : "zero");
        return 0;
    }
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.lpszClassName = L"OpenDwmNames";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    typedef HANDLE(WINAPI *PFN)(HANDLE);
    PFN pfn = (PFN)GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetThreadDpiAwarenessContext");
    const struct { const char *psz; LONG_PTR ctx; } rg[] = {{"unaware", -1}, {"system aware", -2}, {"per monitor v2", -4}};
    for (auto &r : rg)
    {
        if (pfn) pfn((HANDLE)r.ctx);
        Calls(r.psz);
        if (!pfn) break;
    }
    REPORT("DONE");
    fclose(s_pf);
    return 0;
}
