// The layer 0 oracle (docs/plan.md, layer 0 step 5): calls every export of dwmapi.dll with valid and invalid arguments and
// prints each result and out-parameter, one line per call, so that two runs (genuine and ours, or genuine three times) diff.
//
//   dwmapiprobe <output file> [phase ...]
//     basic     (default) every export that is read-only or only touches this process's own windows
//     off       DwmEnableComposition(off), the basic phase again, then composition back on
//     write     writes back the values just read: colorization parameters (#131) and CompositionPolicy (#120)
//     startup   DwmpStartupViaUserInit (#115) with a 100 ms wait
//     shell     Flip3D on and off (#105) and live preview (#113): visible on the desktop
//     restart   DwmpRestartComposition (#103): the DWM restarts, then the next call must reconnect
//
// dwmapi.dll is loaded by name at run time, never imported, so a copy beside the executable is the one used (dwmapi is not a
// KnownDLL on the VM). The first line names the module that was loaded and the pid (to filter an ETW trace by). Every export is resolved by ordinal, because the
// private ones have no name. Values that differ between runs by nature (window handles, pids, QPC times) are not printed,
// or printed as "set"/"zero".
//
// Build (x64 and x86, from a VS developer prompt of each architecture; the static CRT runs on Windows 7):
//   cl /O2 /MT /EHsc /W4 /wd4127 dwmapiprobe.cpp user32.lib gdi32.lib advapi32.lib /Fe:dwmapiprobe64.exe
//   cl /O2 /MT /EHsc /W4 /wd4127 dwmapiprobe.cpp user32.lib gdi32.lib advapi32.lib /Fe:dwmapiprobe32.exe
#include <windows.h>
#include <cstdio>
#include <cstring>

static FILE *s_pf;
static HMODULE s_hDwmapi;

#define REPORT(...) do { fprintf(s_pf, __VA_ARGS__); fputc('\n', s_pf); fflush(s_pf); } while (0)

template <typename T> static T Ord(int ordinal)
{
    return reinterpret_cast<T>(GetProcAddress(s_hDwmapi, MAKEINTRESOURCEA(ordinal)));
}

// Prototypes as read from the binary (docs/Globals.md); the SDK's dwmapi.h is Windows 10's and is not used.
typedef HRESULT(WINAPI *PFN_V)();
typedef HRESULT(WINAPI *PFN_U)(UINT);
typedef HRESULT(WINAPI *PFN_PB)(BOOL *);
typedef HRESULT(WINAPI *PFN_UPU)(UINT, UINT *);
typedef HRESULT(WINAPI *PFN_UU)(UINT, UINT);
typedef HRESULT(WINAPI *PFN_PV)(void *);
typedef HRESULT(WINAPI *PFN_PVU)(void *, UINT);
typedef HRESULT(WINAPI *PFN_HP)(HWND, void *);
typedef HRESULT(WINAPI *PFN_HUPU)(HWND, DWORD, void *, DWORD);
typedef HRESULT(WINAPI *PFN_HI)(HWND, INT);
typedef HRESULT(WINAPI *PFN_HIB)(HWND, INT, BOOL);
typedef HRESULT(WINAPI *PFN_Q)(ULONGLONG);
typedef HRESULT(WINAPI *PFN_T)(UINT_PTR);           // HTHUMBNAIL is pointer-sized
typedef HRESULT(WINAPI *PFN_TP)(UINT_PTR, void *);
typedef BOOL(WINAPI *PFN_DefWindowProc)(HWND, UINT, WPARAM, LPARAM, LRESULT *);
typedef HRESULT(WINAPI *PFN_RegisterThumbnail)(HWND, HWND, UINT_PTR *);
typedef HRESULT(WINAPI *PFN_pRegisterThumbnail)(HWND, HWND, UINT, UINT, UINT_PTR *);
typedef HRESULT(WINAPI *PFN_ActivateLivePreview)(UINT, HWND, HWND, UINT);
typedef HRESULT(WINAPI *PFN_GetTransportAttributes)(BOOL *, BOOL *, DWORD *);
typedef HRESULT(WINAPI *PFN_GetColorizationColor)(DWORD *, BOOL *);
typedef HRESULT(WINAPI *PFN_SetIconicThumbnail)(HWND, HBITMAP, DWORD);
typedef HRESULT(WINAPI *PFN_SetIconicLivePreviewBitmap)(HWND, HBITMAP, POINT *, DWORD);
typedef HRESULT(WINAPI *PFN_DxGetWindowSharedSurface)(HWND, ULONGLONG, ULONGLONG, DWORD, DWORD *, ULONGLONG *, ULONGLONG *);
typedef HRESULT(WINAPI *PFN_DxUpdateWindowSharedSurface)(HWND, ULONGLONG, DWORD, HMONITOR, const RECT *);
typedef HRESULT(WINAPI *PFN_DxUpdateRedirBlt)(HWND, ULONGLONG, ULONGLONG, ULONGLONG, ULONGLONG, DWORD, const RECT *);
typedef HRESULT(WINAPI *PFN_DxSetContentHosting)(ULONGLONG, DWORD);
typedef HRESULT(WINAPI *PFN_DxBindSwapChain)(HWND, void *, ULONGLONG);

struct MARGINS7 { int cxLeftWidth, cxRightWidth, cyTopHeight, cyBottomHeight; };
struct BLURBEHIND7 { DWORD dwFlags; BOOL fEnable; HRGN hRgnBlur; BOOL fTransitionOnMaximized; };
#pragma pack(push, 1)
struct THUMBPROPS7 { DWORD dwFlags; RECT rcDestination; RECT rcSource; BYTE opacity; BOOL fVisible; BOOL fSourceClientAreaOnly; };
#pragma pack(pop)
struct PRESENTPARAMS7 { UINT cbSize; BOOL fQueue; ULONGLONG cRefreshStart; UINT cBuffer; BOOL fUseSourceRate; UINT uiNumerator, uiDenominator; UINT cRefreshesPerFrame; UINT eSampling; };

static HWND s_hWnd, s_hWnd2;

static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

static HWND MakeWindow(const wchar_t *pszTitle, int x)
{
    return CreateWindowExW(0, L"dwmapiprobe", pszTitle, WS_OVERLAPPEDWINDOW | WS_VISIBLE, x, 40, 320, 200, nullptr, nullptr,
                           GetModuleHandleW(nullptr), nullptr);
}

static void PumpMessages()
{
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

static HBITMAP MakeBitmap(int cx, int cy, int bpp, bool fAlpha)
{
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
    bmi.bmiHeader.biWidth = cx;
    bmi.bmiHeader.biHeight = -cy;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = static_cast<WORD>(bpp);
    void *pv = nullptr;
    HBITMAP hbm = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &pv, nullptr, 0);
    if (hbm && pv && bpp == 32)
    {
        DWORD *p = static_cast<DWORD *>(pv);
        for (int i = 0; i < cx * cy; ++i)
            p[i] = fAlpha ? 0x80402010u : 0x00402010u;
    }
    return hbm;
}

static void Retired()
{
    static const int s_rgOrd[] = {104, 108, 109, 110, 111, 112, 117, 139, 140};
    for (int ordinal : s_rgOrd)
    {
        PFN_V pfn = Ord<PFN_V>(ordinal);
        REPORT("#%d retired -> 0x%08X", ordinal, pfn ? static_cast<unsigned>(pfn()) : 0xDEADu);
    }
}

static void CompositionState()
{
    BOOL f = 2;
    PFN_PB pfnIs = Ord<PFN_PB>(144);
    {
        HRESULT hrCall = pfnIs(&f);   // called before the out-parameter is read
        REPORT("#144 DwmIsCompositionEnabled(&f) -> 0x%08X f=%d", hrCall, f);
    }
    REPORT("#144 DwmIsCompositionEnabled(null) -> 0x%08X", pfnIs(nullptr));
    f = 2;
    PFN_PB pfnDxgi = Ord<PFN_PB>(128);
    {
        HRESULT hrCall = pfnDxgi(&f);   // called before the out-parameter is read
        REPORT("#128 DwmpDxgiIsThreadDesktopComposited(&f) -> 0x%08X f=%d", hrCall, f);
    }
    REPORT("#128 DwmpDxgiIsThreadDesktopComposited(null) -> 0x%08X", pfnDxgi(nullptr));
    UINT u = 7;
    PFN_UPU pfnCapable = Ord<PFN_UPU>(106);
    for (UINT a = 0; a < 3; ++a)
    {
        u = 7;
        {
            HRESULT hrCall = pfnCapable(a, &u);   // called before the out-parameter is read
            REPORT("#106 DwmpIsCompositionCapable(%u, &u) -> 0x%08X u=%u", a, hrCall, u);
        }
    }
    REPORT("#106 DwmpIsCompositionCapable(0, null) -> 0x%08X", pfnCapable(0, nullptr));
    BYTE rgState[20];
    memset(rgState, 0, sizeof(rgState));
    PFN_PV pfnState = Ord<PFN_PV>(107);
    HRESULT hr = pfnState(rgState);
    char sz[64] = {};
    for (int i = 0; i < 20; ++i)
        sprintf_s(sz + 2 * i, sizeof(sz) - 2 * i, "%02X", rgState[i]);
    REPORT("#107 DwmpGetGlobalState(&s) -> 0x%08X s=%s", hr, sz);
    REPORT("#107 DwmpGetGlobalState(null) -> 0x%08X", pfnState(nullptr));
    BOOL fRemoting = 2, fConnected = 2;
    DWORD dwGeneration = 0;
    PFN_GetTransportAttributes pfnTransport = Ord<PFN_GetTransportAttributes>(141);
    hr = pfnTransport(&fRemoting, &fConnected, &dwGeneration);
    REPORT("#141 DwmGetTransportAttributes -> 0x%08X remoting=%d connected=%d generation=%s", hr, fRemoting, fConnected,
           dwGeneration ? "set" : "zero");
    REPORT("#141 DwmGetTransportAttributes(null, ..) -> 0x%08X", pfnTransport(nullptr, &fConnected, &dwGeneration));
    REPORT("#141 DwmGetTransportAttributes(.., null) -> 0x%08X", pfnTransport(&fRemoting, &fConnected, nullptr));
    DWORD dwPid = GetCurrentProcessId();
    PFN_UPU pfnSession = Ord<PFN_UPU>(121);
    u = 7;
    {
        HRESULT hrCall = pfnSession(dwPid, &u);   // called before the out-parameter is read
        REPORT("#121 DwmpIsSessionDWM(own pid, &u) -> 0x%08X u=%u", hrCall, u);
    }
    REPORT("#121 DwmpIsSessionDWM(0, null) -> 0x%08X", pfnSession(0, nullptr));
}

static void Assessment()
{
    UINT u = 7;
    PFN_UPU pfnGetUsage = Ord<PFN_UPU>(119);
    {
        HRESULT hrCall = pfnGetUsage(0, &u);   // called before the out-parameter is read
        REPORT("#119 DwmpGetAssessmentUsage(0, &u) -> 0x%08X u=%u", hrCall, u);
    }
    REPORT("#119 DwmpGetAssessmentUsage(1, &u) -> 0x%08X", pfnGetUsage(1, &u));
    REPORT("#119 DwmpGetAssessmentUsage(0, null) -> 0x%08X", pfnGetUsage(0, nullptr));
    PFN_UU pfnSetUsage = Ord<PFN_UU>(120);
    REPORT("#120 DwmpSetAssessmentUsage(1, 0) -> 0x%08X", pfnSetUsage(1, 0));
    REPORT("#120 DwmpSetAssessmentUsage(0, 3) -> 0x%08X", pfnSetUsage(0, 3));

    typedef HRESULT(WINAPI * PFN_Assess)(void *, int *);
    PFN_Assess pfnAssess = Ord<PFN_Assess>(118);
    // _DWM_ASSESSMENT_INPUT (0x28 bytes, docs/Assessor.md): cbSize, reserved (must be 0), then the dwords the Assessor reads.
    static const DWORD s_rgGrid[][10] = {
        {0x28, 0, 1, 1, 0, 1024, 1280, 1024, 4000, 512},
        {0x28, 0, 1, 2, 0, 1024, 1920, 1200, 2000, 256},
        {0x28, 0, 0, 1, 0, 1024, 1024, 768, 500, 64},
        {0x28, 0, 1, 1, 0, 1024, 2560, 1600, 1500, 128},
        {0x28, 0, 1, 1, 0, 0, 1280, 1024, 4000, 512},
    };
    for (const auto &input : s_rgGrid)
    {
        DWORD rg[10];
        memcpy(rg, input, sizeof(rg));
        int f = 7;
        HRESULT hr = pfnAssess(rg, &f);
        REPORT("#118 DwmpGetAssessment(%u,%u,%u,%u,%u,%u,%u,%u) -> 0x%08X f=%d", rg[2], rg[3], rg[4], rg[5], rg[6], rg[7], rg[8],
               rg[9], hr, f);
    }
    DWORD rgBad[10] = {0x27};
    int f = 7;
    {
        HRESULT hrCall = pfnAssess(rgBad, &f);   // called before the out-parameter is read
        REPORT("#118 DwmpGetAssessment(cbSize 0x27) -> 0x%08X f=%d", hrCall, f);
    }
    rgBad[0] = 0x28;
    rgBad[1] = 1;
    {
        HRESULT hrCall = pfnAssess(rgBad, &f);   // called before the out-parameter is read
        REPORT("#118 DwmpGetAssessment(reserved 1) -> 0x%08X f=%d", hrCall, f);
    }
    REPORT("#118 DwmpGetAssessment(null, &f) -> 0x%08X", pfnAssess(nullptr, &f));
    REPORT("#118 DwmpGetAssessment(&in, null) -> 0x%08X", pfnAssess(rgBad, nullptr));
}

static void Colorization()
{
    DWORD rgParams[7];
    memset(rgParams, 0xCC, sizeof(rgParams));
    PFN_PV pfnGet = Ord<PFN_PV>(127);
    HRESULT hr = pfnGet(rgParams);
    REPORT("#127 DwmpGetColorizationParameters -> 0x%08X p=%08X %u %u %u %u %u %u", hr, rgParams[0], rgParams[1], rgParams[2],
           rgParams[3], rgParams[4], rgParams[5], rgParams[6]);
    REPORT("#127 DwmpGetColorizationParameters(null) -> 0x%08X", pfnGet(nullptr));
    DWORD dwColor = 0;
    BOOL fOpaque = 2;
    PFN_GetColorizationColor pfnColor = Ord<PFN_GetColorizationColor>(137);
    hr = pfnColor(&dwColor, &fOpaque);
    REPORT("#137 DwmGetColorizationColor -> 0x%08X color=%08X opaque=%d", hr, dwColor, fOpaque);
    REPORT("#137 DwmGetColorizationColor(null, &f) -> 0x%08X", pfnColor(nullptr, &fOpaque));
    REPORT("#137 DwmGetColorizationColor(&c, null) -> 0x%08X", pfnColor(&dwColor, nullptr));
    PFN_PVU pfnSet = Ord<PFN_PVU>(131);
    REPORT("#131 DwmpSetColorizationParameters(null, 0) -> 0x%08X", pfnSet(nullptr, 0));
}

static void WindowAttributes(HWND hWnd)
{
    PFN_HUPU pfnGet = Ord<PFN_HUPU>(142);
    PFN_HUPU pfnSet = Ord<PFN_HUPU>(152);
    static const DWORD s_rgAttr[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0xFFFF, 0x10000, 0x10001, 0x10002, 0x10003};
    for (DWORD attr : s_rgAttr)
    {
        BYTE rg[32];
        memset(rg, 0xCC, sizeof(rg));
        HRESULT hrGet = pfnGet(hWnd, attr, rg, sizeof(rg));
        HRESULT hrGet3 = pfnGet(hWnd, attr, rg, 3);
        HRESULT hrGetNull = pfnGet(hWnd, attr, nullptr, 4);
        // Set the value just read back only for the attributes that are documented as settable and harmless (2..4, 6, 7);
        // the others are set with a short buffer only, which stops at the size check.
        DWORD dwZero = 0;
        HRESULT hrSet3 = pfnSet(hWnd, attr, &dwZero, 3);
        HRESULT hrSet = 0xDEAD;
        if (attr == 2 || attr == 3 || attr == 4 || attr == 6 || attr == 7)
            hrSet = pfnSet(hWnd, attr, &dwZero, 4);
        REPORT("#142/#152 attr 0x%X: get32 0x%08X first=%08X get3 0x%08X getnull 0x%08X set3 0x%08X set4 0x%08X", attr, hrGet,
               *reinterpret_cast<DWORD *>(rg), hrGet3, hrGetNull, hrSet3, hrSet);
    }
    DWORD dw = 0;
    REPORT("#142 DwmGetWindowAttribute(null hwnd, 1) -> 0x%08X", pfnGet(nullptr, 1, &dw, 4));
    REPORT("#152 DwmSetWindowAttribute(null hwnd, 2) -> 0x%08X", pfnSet(nullptr, 2, &dw, 4));
}

static void Frame(HWND hWnd)
{
    PFN_HP pfnExtend = Ord<PFN_HP>(135);
    MARGINS7 m = {1, 2, 3, 4};
    REPORT("#135 DwmExtendFrameIntoClientArea(hwnd, 1 2 3 4) -> 0x%08X", pfnExtend(hWnd, &m));
    MARGINS7 mAll = {-1, -1, -1, -1};
    REPORT("#135 DwmExtendFrameIntoClientArea(hwnd, -1) -> 0x%08X", pfnExtend(hWnd, &mAll));
    MARGINS7 mNone = {0, 0, 0, 0};
    REPORT("#135 DwmExtendFrameIntoClientArea(hwnd, 0) -> 0x%08X", pfnExtend(hWnd, &mNone));
    REPORT("#135 DwmExtendFrameIntoClientArea(null hwnd) -> 0x%08X", pfnExtend(nullptr, &m));
    REPORT("#135 DwmExtendFrameIntoClientArea(desktop) -> 0x%08X", pfnExtend(GetDesktopWindow(), &m));

    PFN_HP pfnBlur = Ord<PFN_HP>(122);
    BLURBEHIND7 bb = {1, TRUE, nullptr, FALSE};
    REPORT("#122 DwmEnableBlurBehindWindow(enable) -> 0x%08X", pfnBlur(hWnd, &bb));
    HRGN hRgn = CreateRectRgn(0, 0, 50, 50);
    HRGN hRgn2 = CreateRectRgn(60, 0, 100, 30);
    CombineRgn(hRgn, hRgn, hRgn2, RGN_OR);
    BLURBEHIND7 bbRgn = {3, TRUE, hRgn, FALSE};
    REPORT("#122 DwmEnableBlurBehindWindow(region of 2) -> 0x%08X", pfnBlur(hWnd, &bbRgn));
    BLURBEHIND7 bbAll = {7, TRUE, hRgn, TRUE};
    REPORT("#122 DwmEnableBlurBehindWindow(flags 7) -> 0x%08X", pfnBlur(hWnd, &bbAll));
    BLURBEHIND7 bbBad = {8, TRUE, nullptr, FALSE};
    REPORT("#122 DwmEnableBlurBehindWindow(flags 8) -> 0x%08X", pfnBlur(hWnd, &bbBad));
    BLURBEHIND7 bbZero = {0, TRUE, nullptr, FALSE};
    REPORT("#122 DwmEnableBlurBehindWindow(flags 0) -> 0x%08X", pfnBlur(hWnd, &bbZero));
    REPORT("#122 DwmEnableBlurBehindWindow(null) -> 0x%08X", pfnBlur(hWnd, nullptr));
    BLURBEHIND7 bbOff = {1, FALSE, nullptr, FALSE};
    REPORT("#122 DwmEnableBlurBehindWindow(disable) -> 0x%08X", pfnBlur(hWnd, &bbOff));
    DeleteObject(hRgn);
    DeleteObject(hRgn2);

    PFN_DefWindowProc pfnDef = Ord<PFN_DefWindowProc>(116);
    static const UINT s_rgMsg[] = {WM_NCHITTEST, WM_NCLBUTTONDOWN, WM_NCMOUSEHOVER, WM_NCMOUSELEAVE, WM_MOUSEMOVE};
    RECT rc;
    GetWindowRect(hWnd, &rc);
    for (UINT msg : s_rgMsg)
    {
        LRESULT lr = 0x7777;
        // A point on the caption buttons (top right) and one in the client area.
        LPARAM lpButtons = MAKELPARAM(rc.right - 20, rc.top + 10);
        LPARAM lpClient = MAKELPARAM(rc.left + 100, rc.top + 100);
        BOOL f1 = pfnDef(hWnd, msg, 0, lpButtons, &lr);
        LRESULT lr1 = lr;
        lr = 0x7777;
        BOOL f2 = pfnDef(hWnd, msg, 0, lpClient, &lr);
        REPORT("#116 DwmDefWindowProc(0x%X) buttons %d lr=%Id, client %d lr=%Id", msg, f1, lr1, f2, lr);
    }
}

static void Thumbnails(HWND hWnd, HWND hWnd2)
{
    PFN_RegisterThumbnail pfnRegister = Ord<PFN_RegisterThumbnail>(147);
    PFN_T pfnUnregister = Ord<PFN_T>(153);
    PFN_TP pfnSize = Ord<PFN_TP>(146);
    PFN_TP pfnUpdate = Ord<PFN_TP>(154);
    PFN_UPU pfnType = Ord<PFN_UPU>(114);
    PFN_pRegisterThumbnail pfnpRegister = Ord<PFN_pRegisterThumbnail>(124);

    UINT_PTR h = 0;
    HRESULT hr = pfnRegister(hWnd, hWnd2, &h);
    REPORT("#147 DwmRegisterThumbnail(own, own2) -> 0x%08X h=%llu", hr, static_cast<unsigned long long>(h));
    SIZE size = {-1, -1};
    {
        HRESULT hrCall = pfnSize(h, &size);   // called before the out-parameter is read
        REPORT("#146 DwmQueryThumbnailSourceSize(h) -> 0x%08X size=%ldx%ld", hrCall, size.cx, size.cy);
    }
    REPORT("#146 DwmQueryThumbnailSourceSize(h, null) -> 0x%08X", pfnSize(h, nullptr));
    REPORT("#146 DwmQueryThumbnailSourceSize(12345) -> 0x%08X", pfnSize(12345, &size));
    UINT type = 7;
    {
        HRESULT hrCall = pfnType(static_cast<UINT>(h), &type);   // called before the out-parameter is read
        REPORT("#114 DwmpQueryThumbnailType(h) -> 0x%08X type=%u", hrCall, type);
    }
    REPORT("#114 DwmpQueryThumbnailType(h, null) -> 0x%08X", pfnType(static_cast<UINT>(h), nullptr));
    THUMBPROPS7 props = {};
    props.dwFlags = 0x1F;
    SetRect(&props.rcDestination, 0, 0, 100, 80);
    SetRect(&props.rcSource, 0, 0, 200, 160);
    props.opacity = 200;
    props.fVisible = TRUE;
    props.fSourceClientAreaOnly = TRUE;
    REPORT("#154 DwmUpdateThumbnailProperties(all) -> 0x%08X", pfnUpdate(h, &props));
    THUMBPROPS7 bad = props;
    bad.rcDestination.right = -5;
    REPORT("#154 DwmUpdateThumbnailProperties(dest inverted) -> 0x%08X", pfnUpdate(h, &bad));
    bad = props;
    bad.dwFlags = 0;
    REPORT("#154 DwmUpdateThumbnailProperties(flags 0) -> 0x%08X", pfnUpdate(h, &bad));
    REPORT("#154 DwmUpdateThumbnailProperties(null) -> 0x%08X", pfnUpdate(h, nullptr));
    REPORT("#154 DwmUpdateThumbnailProperties(0, &p) -> 0x%08X", pfnUpdate(0, &props));
    REPORT("#153 DwmUnregisterThumbnail(h) -> 0x%08X", pfnUnregister(h));
    REPORT("#153 DwmUnregisterThumbnail(h again) -> 0x%08X", pfnUnregister(h));
    REPORT("#153 DwmUnregisterThumbnail(0) -> 0x%08X", pfnUnregister(0));

    h = 0;
    REPORT("#147 DwmRegisterThumbnail(own, own) -> 0x%08X", pfnRegister(hWnd, hWnd, &h));
    REPORT("#147 DwmRegisterThumbnail(own, desktop) -> 0x%08X", pfnRegister(hWnd, GetDesktopWindow(), &h));
    HWND hTray = FindWindowW(L"Shell_TrayWnd", nullptr);
    h = 0;
    hr = pfnRegister(hWnd, hTray, &h);
    REPORT("#147 DwmRegisterThumbnail(own, taskbar) -> 0x%08X h=%llu", hr, static_cast<unsigned long long>(h));
    if (SUCCEEDED(hr))
        REPORT("#153 DwmUnregisterThumbnail(taskbar) -> 0x%08X", pfnUnregister(h));
    h = 0;
    REPORT("#147 DwmRegisterThumbnail(taskbar, own) -> 0x%08X", pfnRegister(hTray, hWnd, &h));
    for (UINT a3 = 0; a3 < 3; ++a3)
    {
        h = 0;
        hr = pfnpRegister(hWnd, hWnd2, a3, a3 == 2 ? 1 : 0, &h);
        REPORT("#124 DwmpRegisterThumbnail(own, own2, %u, %u) -> 0x%08X h=%llu", a3, a3 == 2 ? 1 : 0, hr, static_cast<unsigned long long>(h));
        if (SUCCEEDED(hr))
        {
            type = 7;
            {
                HRESULT hrCall = pfnType(static_cast<UINT>(h), &type);   // called before the out-parameter is read
                REPORT("#114 DwmpQueryThumbnailType -> 0x%08X type=%u", hrCall, type);
            }
            pfnUnregister(h);
        }
    }
}

static void Iconic(HWND hWnd)
{
    PFN_SetIconicThumbnail pfnThumb = Ord<PFN_SetIconicThumbnail>(150);
    PFN_SetIconicLivePreviewBitmap pfnPeek = Ord<PFN_SetIconicLivePreviewBitmap>(149);
    typedef HRESULT(WINAPI * PFN_H)(HWND);
    PFN_H pfnInv = Ord<PFN_H>(143);

    BOOL fTrue = TRUE;
    Ord<PFN_HUPU>(152)(hWnd, 7, &fTrue, 4);    // DWMWA_FORCE_ICONIC_REPRESENTATION
    Ord<PFN_HUPU>(152)(hWnd, 10, &fTrue, 4);   // DWMWA_HAS_ICONIC_BITMAP
    static const int s_rgSize[][3] = {{0, 0, 32}, {1, 1, 32}, {100, 60, 32}, {101, 61, 32}, {200, 200, 32}, {201, 10, 32}, {2000, 2000, 32}, {100, 60, 24}};
    for (const auto &s : s_rgSize)
    {
        HBITMAP hbmA = MakeBitmap(s[0] ? s[0] : 1, s[1] ? s[1] : 1, s[2], true);
        HBITMAP hbmO = MakeBitmap(s[0] ? s[0] : 1, s[1] ? s[1] : 1, s[2], false);
        POINT pt = {5, 6};
        REPORT("#150 DwmSetIconicThumbnail(%dx%d %d alpha) -> 0x%08X", s[0], s[1], s[2], pfnThumb(hWnd, hbmA, 0));
        REPORT("#150 DwmSetIconicThumbnail(%dx%d %d opaque, frame) -> 0x%08X", s[0], s[1], s[2], pfnThumb(hWnd, hbmO, 1));
        REPORT("#149 DwmSetIconicLivePreviewBitmap(%dx%d %d alpha, pt) -> 0x%08X", s[0], s[1], s[2], pfnPeek(hWnd, hbmA, &pt, 0));
        REPORT("#149 DwmSetIconicLivePreviewBitmap(%dx%d %d opaque, null pt) -> 0x%08X", s[0], s[1], s[2], pfnPeek(hWnd, hbmO, nullptr, 1));
        DeleteObject(hbmA);
        DeleteObject(hbmO);
    }
    REPORT("#150 DwmSetIconicThumbnail(null bitmap) -> 0x%08X", pfnThumb(hWnd, nullptr, 0));
    REPORT("#150 DwmSetIconicThumbnail(foreign window) -> 0x%08X", pfnThumb(FindWindowW(L"Shell_TrayWnd", nullptr), nullptr, 0));
    REPORT("#149 DwmSetIconicLivePreviewBitmap(null hwnd) -> 0x%08X", pfnPeek(nullptr, nullptr, nullptr, 0));
    REPORT("#143 DwmInvalidateIconicBitmaps(own) -> 0x%08X", pfnInv(hWnd));
    REPORT("#143 DwmInvalidateIconicBitmaps(null) -> 0x%08X", pfnInv(nullptr));
    REPORT("#143 DwmInvalidateIconicBitmaps(taskbar) -> 0x%08X", pfnInv(FindWindowW(L"Shell_TrayWnd", nullptr)));
}

static void Shell(HWND hWnd)
{
    // Flip3D is started and stopped by the same call: run it twice so the desktop ends as it began.
    PFN_V pfnFlip = Ord<PFN_V>(105);
    REPORT("#105 DwmpStartOrStopFlip3D -> 0x%08X", pfnFlip());
    Sleep(1500);
    REPORT("#105 DwmpStartOrStopFlip3D -> 0x%08X", pfnFlip());
    Sleep(1500);
    PFN_ActivateLivePreview pfnPeek = Ord<PFN_ActivateLivePreview>(113);
    for (UINT mode = 0; mode <= 7; ++mode)
        REPORT("#113 DwmpActivateLivePreview(0, hwnd, null, %u) -> 0x%08X", mode, pfnPeek(0, hWnd, nullptr, mode));
    REPORT("#113 DwmpActivateLivePreview(1, hwnd, null, 1) -> 0x%08X", pfnPeek(1, hWnd, nullptr, 1));
    Sleep(500);
    REPORT("#113 DwmpActivateLivePreview(0, hwnd, null, 1) -> 0x%08X", pfnPeek(0, hWnd, nullptr, 1));
}

static void Timing(HWND hWnd)
{
    BYTE rg[400];
    PFN_HP pfnPublic = Ord<PFN_HP>(138);
    PFN_HP pfnEx = Ord<PFN_HP>(132);
    static const UINT s_rgCb[] = {0, 291, 292, 293, 316, 317};
    for (UINT cb : s_rgCb)
    {
        memset(rg, 0xCC, sizeof(rg));
        *reinterpret_cast<UINT *>(rg) = cb;
        HRESULT hr1 = pfnPublic(nullptr, rg);
        UINT cbOut1 = *reinterpret_cast<UINT *>(rg);
        memset(rg, 0xCC, sizeof(rg));
        *reinterpret_cast<UINT *>(rg) = cb;
        HRESULT hr2 = pfnEx(nullptr, rg);
        UINT cbOut2 = *reinterpret_cast<UINT *>(rg);
        int cTouched = 0;
        for (int i = 4; i < 400; ++i)
            cTouched += rg[i] != 0xCC;
        REPORT("#138 DwmGetCompositionTimingInfo(null, cb %u) -> 0x%08X cb=%u; #132 Ex -> 0x%08X cb=%u, %s", cb, hr1, cbOut1, hr2,
               cbOut2, cTouched ? "written" : "untouched");
    }
    REPORT("#138 DwmGetCompositionTimingInfo(null, null) -> 0x%08X", pfnPublic(nullptr, nullptr));
    *reinterpret_cast<UINT *>(rg) = 292;
    REPORT("#138 DwmGetCompositionTimingInfo(hwnd, 292) -> 0x%08X", pfnPublic(hWnd, rg));
    REPORT("#136 DwmFlush -> 0x%08X", Ord<PFN_V>(136)());
    PFN_U pfnMMCSS = Ord<PFN_U>(123);
    REPORT("#123 DwmEnableMMCSS(TRUE) -> 0x%08X", pfnMMCSS(TRUE));
    REPORT("#123 DwmEnableMMCSS(FALSE) -> 0x%08X", pfnMMCSS(FALSE));
}

static void Presentation(HWND hWnd)
{
    PFN_HP pfnPresent = Ord<PFN_HP>(151);
    PRESENTPARAMS7 pp = {};
    pp.cbSize = 39;
    REPORT("#151 DwmSetPresentParameters(cbSize 39) -> 0x%08X", pfnPresent(hWnd, &pp));
    pp.cbSize = 40;
    pp.fQueue = FALSE;
    {
        HRESULT hrCall = pfnPresent(hWnd, &pp);   // called before the out-parameter is read
        REPORT("#151 DwmSetPresentParameters(no queue) -> 0x%08X cBuffer=%u", hrCall, pp.cBuffer);
    }
    pp.fQueue = TRUE;
    pp.fUseSourceRate = TRUE;
    REPORT("#151 DwmSetPresentParameters(queue, rate 0/0) -> 0x%08X", pfnPresent(hWnd, &pp));
    pp.fUseSourceRate = FALSE;
    pp.eSampling = 2;
    REPORT("#151 DwmSetPresentParameters(queue, sampling 2) -> 0x%08X", pfnPresent(hWnd, &pp));
    pp.eSampling = 0;
    pp.cRefreshesPerFrame = 0;
    REPORT("#151 DwmSetPresentParameters(queue, 0 refreshes) -> 0x%08X", pfnPresent(hWnd, &pp));
    pp.cRefreshesPerFrame = 1;
    pp.cBuffer = 1;
    REPORT("#151 DwmSetPresentParameters(queue, 1 buffer) -> 0x%08X", pfnPresent(hWnd, &pp));
    pp.cBuffer = 4;
    {
        HRESULT hrCall = pfnPresent(hWnd, &pp);   // called before the out-parameter is read
        REPORT("#151 DwmSetPresentParameters(queue, 4 buffers, GDI window) -> 0x%08X cBuffer=%u", hrCall, pp.cBuffer);
    }
    pp.fQueue = FALSE;
    pfnPresent(hWnd, &pp);
    REPORT("#148 DwmSetDxFrameDuration(hwnd, 2) -> 0x%08X", Ord<PFN_HI>(148)(hWnd, 2));
    REPORT("#145 DwmModifyPreviousDxFrameDuration(hwnd, 1, TRUE) -> 0x%08X", Ord<PFN_HIB>(145)(hWnd, 1, TRUE));
}

static void DxRedirection(HWND hWnd)
{
    // Only argument checks and the win32k half: no D3D device exists in this process, so the valid paths that need one are
    // covered by the layer 7 D3D applications instead.
    PFN_DxGetWindowSharedSurface pfnGet = Ord<PFN_DxGetWindowSharedSurface>(100);
    DWORD fmt = 0;
    ULONGLONG hSurface = 7, hOut = 7;
    REPORT("#100 DwmpDxGetWindowSharedSurface(null fmt) -> 0x%08X", pfnGet(hWnd, 0, 0, 0, nullptr, &hSurface, &hOut));
    // Not called with a null handle pointer: the original's Stop event reads *pHandle unconditionally, so that call crashes
    // whenever the Dwm-Api provider is traced (docs/dwmapi.md, known bugs). Without a trace it returns S_OK.
    fmt = 21;
    hSurface = 7;
    hOut = 7;
    HRESULT hr = pfnGet(hWnd, 0, 0, 0, &fmt, &hSurface, &hOut);
    REPORT("#100 DwmpDxGetWindowSharedSurface(hwnd, luid 0, flags 0, fmt 21) -> 0x%08X fmt=%u handle=%s out=%s", hr, fmt,
           hSurface ? "set" : "zero", hOut ? "set" : "zero");
    PFN_DxUpdateWindowSharedSurface pfnUpdate = Ord<PFN_DxUpdateWindowSharedSurface>(101);
    RECT rc = {0, 0, 10, 10};
    REPORT("#101 DwmpDxUpdateWindowSharedSurface(hwnd, 0, 0, null, rc) -> 0x%08X", pfnUpdate(hWnd, 0, 0, nullptr, &rc));
    PFN_DxUpdateRedirBlt pfnBlt = Ord<PFN_DxUpdateRedirBlt>(133);
    REPORT("#133 DwmpDxUpdateWindowRedirectionBltSurface(hwnd, zeros, 0x40, rc) -> 0x%08X", pfnBlt(hWnd, 0, 0, 0, 0, 0x40, &rc));
    PFN_DxSetContentHosting pfnHost = Ord<PFN_DxSetContentHosting>(134);
    REPORT("#134 DwmpDxSetContentHostingInformation(0, 0) -> 0x%08X", pfnHost(0, 0));
    PFN_Q pfnUnbind = Ord<PFN_Q>(126);
    REPORT("#126 DwmpDxUnbindSwapChain(0) -> 0x%08X", pfnUnbind(0));
    BYTE rgBind[0x220] = {};
    PFN_DxBindSwapChain pfnBind = Ord<PFN_DxBindSwapChain>(125);
    REPORT("#125 DwmpDxBindSwapChain(null hwnd, zeros, 0) -> 0x%08X", pfnBind(nullptr, rgBind, 0));
    REPORT("#130 DwmpDxgiEnableRedirection -> 0x%08X", Ord<PFN_V>(130)());
    REPORT("#129 DwmpDxgiDisableRedirection(FALSE) -> 0x%08X", Ord<PFN_U>(129)(FALSE));
    REPORT("#129 DwmpDxgiDisableRedirection(FALSE) again -> 0x%08X", Ord<PFN_U>(129)(FALSE));
}

static void Basic()
{
    // On x86 these are stdcall: calling a retired ordinal or a DX entry point with the wrong number of arguments unbalances
    // the stack, and their 32-bit arity is not known (only the x64 DLL is in scope). The x86 build skips them.
    if (sizeof(void *) == 8)
        Retired();
    CompositionState();
    Assessment();
    Colorization();
    WindowAttributes(s_hWnd);
    Frame(s_hWnd);
    PumpMessages();
    Thumbnails(s_hWnd, s_hWnd2);
    Iconic(s_hWnd);
    Timing(s_hWnd);
    Presentation(s_hWnd);
    if (sizeof(void *) == 8)
        DxRedirection(s_hWnd);
    PumpMessages();
    REPORT("#102 DwmEnableComposition(3) -> 0x%08X", Ord<PFN_U>(102)(3));
}

int wmain(int argc, wchar_t **argv)
{
    if (argc < 2 || _wfopen_s(&s_pf, argv[1], L"w") != 0)
        return 2;
    s_hDwmapi = LoadLibraryW(L"dwmapi.dll");
    wchar_t szPath[MAX_PATH] = {};
    GetModuleFileNameW(s_hDwmapi, szPath, MAX_PATH);
    REPORT("dwmapi.dll loaded from %ls (%s), pid %lu", szPath, sizeof(void *) == 8 ? "x64" : "x86", GetCurrentProcessId());
    if (!s_hDwmapi)
        return 3;

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"dwmapiprobe";
    RegisterClassW(&wc);
    s_hWnd = MakeWindow(L"dwmapiprobe", 40);
    s_hWnd2 = MakeWindow(L"dwmapiprobe 2", 400);
    PumpMessages();
    Sleep(300);

    bool fAny = false;
    for (int i = 2; i < argc; ++i)
    {
        fAny = true;
        if (!wcscmp(argv[i], L"basic"))
        {
            REPORT("== basic");
            Basic();
        }
        else if (!wcscmp(argv[i], L"off"))
        {
            REPORT("== off");
            REPORT("#102 DwmEnableComposition(0) -> 0x%08X", Ord<PFN_U>(102)(0));
            Sleep(3000);
            PumpMessages();
            Basic();
            REPORT("#102 DwmEnableComposition(1) -> 0x%08X", Ord<PFN_U>(102)(1));
            Sleep(3000);
            PumpMessages();
        }
        else if (!wcscmp(argv[i], L"write"))
        {
            REPORT("== write");
            DWORD rgParams[7] = {};
            HRESULT hr = Ord<PFN_PV>(127)(rgParams);
            REPORT("#127 DwmpGetColorizationParameters -> 0x%08X", hr);
            if (SUCCEEDED(hr))
                REPORT("#131 DwmpSetColorizationParameters(same, 0) -> 0x%08X", Ord<PFN_PVU>(131)(rgParams, 0));
            UINT u = 0;
            hr = Ord<PFN_UPU>(119)(0, &u);
            if (SUCCEEDED(hr))
                REPORT("#120 DwmpSetAssessmentUsage(0, same %u) -> 0x%08X", u, Ord<PFN_UU>(120)(0, u));
        }
        else if (!wcscmp(argv[i], L"startup"))
        {
            REPORT("== startup");
            REPORT("#115 DwmpStartupViaUserInit(100) -> 0x%08X", Ord<PFN_U>(115)(100));
        }
        else if (!wcscmp(argv[i], L"restart"))
        {
            REPORT("== restart");
            REPORT("#103 DwmpRestartComposition -> 0x%08X", Ord<PFN_V>(103)());
            Sleep(8000);
            BOOL f = 2;
            REPORT("#144 DwmIsCompositionEnabled after restart -> 0x%08X f=%d", Ord<PFN_PB>(144)(&f), f);
            REPORT("#136 DwmFlush after restart (reconnects) -> 0x%08X", Ord<PFN_V>(136)());
        }
        else if (!wcscmp(argv[i], L"shell"))
        {
            REPORT("== shell");
            Shell(s_hWnd);
        }
        else
            REPORT("unknown phase %ls", argv[i]);
    }
    if (!fAny)
    {
        REPORT("== basic");
        Basic();
    }
    DestroyWindow(s_hWnd);
    DestroyWindow(s_hWnd2);
    REPORT("== end");
    fclose(s_pf);
    return 0;
}
