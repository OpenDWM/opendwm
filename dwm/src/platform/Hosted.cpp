// PORT10: hosted mode, "frames only" (docs/win10-plan.md, Phase 3). See Hosted.h.
//
// The observer polls the real top-level windows (EnumWindows, every c_msTick) and tells the stack what win32k would:
// for a new window ChildCreate, ChildLink, OwnerChange, ChildMoveSize (Win7's DwmChildRectChange), CreateSprite,
// UpdateSprite with no surface, ShowSprite and TextChange (the order of xxxCreateWindowEx and then GreCreateSprite,
// dwmredir.md §5 rules 4-6); moves, style, owner, title, z-order and activation changes as they happen; and for a
// window that is gone or hidden DestroySprite, ChildUnlink and ChildDestroy (rule 7: the sprite first). The two
// z-orders name different neighbours, as Win7's win32k does: ChildLink the window above (LinkWindow's insert-after, 0
// the top), ZorderSprite the sprite below (0 the bottom; GreZorderSprite's callers, Win7 win32k 0xFFFFF97FFF159868
// TrackLayeredZorder). So ZorderSprite goes in a pass of its own, from the bottom up, where the sprite below already
// has its place. The desktop window comes first, with a null parent (rule 1). Sprite handles are made up from the HWND.
// The values a field gets where the observer has nothing better (the sprite's cached attributes, the border thickness)
// are those of the 10240 tapes' ordinary windows.

#define _CRT_SECURE_NO_WARNINGS     // _vsnwprintf is the original's import; no other printf is
#include "platform/Hosted.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "CPortClient.h"
#include "platform/Platform.h"

namespace
{
const DWORD c_msTick = 100;
const int c_cMaxWindows = 256;
const WCHAR c_szHostClass[] = L"OpenDwmHostedDesktop";

HANDLE s_hLog = INVALID_HANDLE_VALUE;

bool s_fHosted;
HWND s_hwndHost;
HANDLE s_hHostReady;
HANDLE volatile s_hPort;
HANDLE s_hObserver;
volatile LONG s_fStop;

// ---- the messages (Win7 kernel layouts, dwmredir/src/RedirectionCommands.h; offsets from the id) ----------------------

struct Builder
{
    static const USHORT c_cbMaxInject = 0x100;
    BYTE rgb[c_cbMaxInject];
    USHORT cb;

    Builder(UINT id, USHORT cbTotal) : cb(cbTotal)
    {
        memset(rgb, 0, sizeof(rgb));
        *(UINT *)rgb = id;
    }
    void U32(UINT off, UINT v) { *(UINT *)(rgb + off) = v; }
    void U64(UINT off, UINT64 v) { memcpy(rgb + off, &v, 8); }
    void Rect(UINT off, const RECT &rc) { memcpy(rgb + off, &rc, sizeof(rc)); }
};

// Every message the observer sends also goes to C:\opendwm\hosted.w7.tape, as the Receive records of a 10240 port tape
// (tools/win10/tape10/tape10.h) in Win7 form: what dwm_translate10 writes, so dwmredir's Seq10_TranslatedTapes10 and
// tools/win10/tape10/grammar10.py read it as they read a translated tape.
HANDLE s_hTape = INVALID_HANDLE_VALUE;
UINT s_uTapeSeq;

void Record(const Builder &b)
{
    DWORD cbDone;
    if (s_hTape == INVALID_HANDLE_VALUE)
    {
        s_hTape = CreateFileW(L"C:\\opendwm\\hosted.w7.tape", GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
        if (s_hTape == INVALID_HANDLE_VALUE)
            return;
        BYTE rgbHeader[40] = {};
        const UINT64 c_magic = 0x30315450414D5744ull;  // "DWMAPT10"
        memcpy(rgbHeader, &c_magic, 8);
        *(UINT *)(rgbHeader + 8) = 1;                   // version
        *(UINT *)(rgbHeader + 12) = *(volatile UINT *)0x7FFE0260 & 0xFFFF;   // KUSER_SHARED_DATA.NtBuildNumber
        *(UINT *)(rgbHeader + 24) = GetCurrentProcessId();
        WriteFile(s_hTape, rgbHeader, sizeof(rgbHeader), &cbDone, nullptr);
    }
    BYTE rgb[40 + 0x28 + Builder::c_cbMaxInject] = {};
    const UINT cbMessage = 0x28 + b.cb;
    const UINT cbRecord = (40 + cbMessage + 7) & ~7u;
    *(UINT *)rgb = cbRecord;
    *(USHORT *)(rgb + 4) = 1;                           // Receive
    *(USHORT *)(rgb + 6) = (USHORT)cbMessage;
    *(UINT *)(rgb + 8) = s_uTapeSeq++;
    *(UINT *)(rgb + 12) = GetCurrentThreadId();
    BYTE *pMsg = rgb + 40;
    *(USHORT *)pMsg = b.cb;
    *(USHORT *)(pMsg + 2) = (USHORT)cbMessage;
    *(USHORT *)(pMsg + 4) = 0x8003;                     // a kernel datagram
    memcpy(pMsg + 0x28, b.rgb, b.cb);
    WriteFile(s_hTape, rgb, cbRecord, &cbDone, nullptr);
}

void Send(const Builder &b)
{
    HANDLE hPort = s_hPort;
    if (!hPort)
        return;
    Record(b);
    CPortClient client(0, nullptr);
    client.ConnectWithPort(hPort);
    client.SendComplexAsyncRequest(Hosted::c_idInject, b.rgb, (SHORT)b.cb);
}

UINT64 H(HWND hwnd) { return (UINT64)(ULONG_PTR)hwnd; }
UINT64 Sprite(HWND hwnd) { return hwnd ? (H(hwnd) | 0x0F00000000000000ull) : 0; }

struct Win
{
    HWND hwnd;
    RECT rcWindow;
    RECT rcClient;          // screen coordinates
    DWORD dwStyle;
    DWORD dwExStyle;
    HWND hwndOwner;
    UINT uTextHash;
};

HWND s_hwndDesktop;
Win s_rgWin[c_cMaxWindows];         // tracked, in the z-order last sent (top first)
int s_cWin;
HWND s_hwndForeground;

void ChildCreate(HWND hwnd, HWND hwndParent, const Win &w, UINT uClassStyle)
{
    Builder b(0x40000010, 52);
    b.U64(4, H(hwnd));
    b.U64(12, H(hwndParent));
    b.U32(20, w.dwStyle);
    b.U32(24, w.dwExStyle);
    b.Rect(28, w.rcWindow);
    b.U32(44, uClassStyle);
    b.U32(48, 1);   // DPI aware
    Send(b);
}

void ChildLink(HWND hwnd, HWND hwndParent, HWND hwndAfter)
{
    Builder b(0x40000011, 28);
    b.U64(4, H(hwnd));
    b.U64(12, H(hwndParent));
    b.U64(20, H(hwndAfter));
    Send(b);
}

void ChildUnlink(HWND hwnd, HWND hwndParent)
{
    Builder b(0x40000012, 20);
    b.U64(4, H(hwnd));
    b.U64(12, H(hwndParent));
    Send(b);
}

void ChildDestroy(HWND hwnd)
{
    Builder b(0x40000013, 12);
    b.U64(4, H(hwnd));
    Send(b);
}

void ChildMoveSize(const Win &w)
{
    Builder b(0x40000014, 64);
    b.U64(4, H(w.hwnd));
    b.Rect(12, w.rcWindow);
    b.Rect(28, w.rcClient);
    b.Rect(44, w.rcClient);     // the content: no extended frame
    b.U32(60, 1);               // border thickness, as on the tapes
    Send(b);
}

void ChildStyleChange(HWND hwnd, int nIndex, DWORD dwValue)
{
    Builder b(0x40000015, 20);
    b.U64(4, H(hwnd));
    b.U32(12, (UINT)nIndex);
    b.U32(16, dwValue);
    Send(b);
}

void OwnerChange(HWND hwnd, HWND hwndOwner)
{
    Builder b(0x40000037, 20);
    b.U64(4, H(hwnd));
    b.U64(12, H(hwndOwner));
    Send(b);
}

void TextChange(HWND hwnd)
{
    Builder b(0x40000009, 12);
    b.U64(4, H(hwnd));
    Send(b);
}

void ActivationChange(HWND hwnd, bool fActive)
{
    Builder b(0x4000000C, 16);
    b.U64(4, H(hwnd));
    b.U32(12, fActive ? 1 : 0);
    Send(b);
}

// tagMINIWINDOWINFO (44 bytes): window and client rectangles, style, ex style, foreground.
void MiniInfo(Builder &b, UINT off, const Win &w, bool fInfoForeground)
{
    b.Rect(off, w.rcWindow);
    b.Rect(off + 16, w.rcClient);
    b.U32(off + 32, w.dwStyle);
    b.U32(off + 36, w.dwExStyle);
    if (fInfoForeground)
        b.U32(off + 40, w.hwnd == s_hwndForeground ? 1 : 0);
}

void CreateSprite(const Win &w)
{
    Builder b(0x40000002, 84);
    b.U64(4, Sprite(w.hwnd));
    b.U64(12, H(w.hwnd));
    b.Rect(20, w.rcWindow);
    b.U32(36, 0);       // flags: shown by ShowSprite, as on the tapes
    MiniInfo(b, 40, w, true);
    Send(b);
}

// fNewSurface: flag 0x10, as win32k sends when it (re)allocates the window's redirection surface (first show, resize).
// The HLSURF is null, as hosted mode has no surface; the surface size still has to be the window's, because dwmredir
// takes the window's size from it (CMilWindowContext::CreateSurface): on the 10240 tape 144 of 155 new-surface
// updates carry it.
void UpdateSprite(const Win &w, bool fNewSurface)
{
    Builder b(0x40000006, 92);
    b.U64(4, Sprite(w.hwnd));
    b.U32(12, fNewSurface ? 0x10 : 0);
    b.U32(16, 1);       // has window info
    MiniInfo(b, 20, w, false);
    b.U32(60, 0);               // _SpriteCachedAttributes: no layering,
    b.U32(64, 0x00FF0000);      // constant alpha 255 (dwmredir's default),
    b.U32(68, 0);               // no colour key
    b.U32(84, (UINT)(w.rcWindow.right - w.rcWindow.left));
    b.U32(88, (UINT)(w.rcWindow.bottom - w.rcWindow.top));
    Send(b);
}

void ZorderSprite(HWND hwnd, HWND hwndBelow)
{
    Builder b(0x40000005, 20);
    b.U64(4, Sprite(hwnd));
    b.U64(12, Sprite(hwndBelow));
    Send(b);
}

void ShowSprite(HWND hwnd, bool fShow)
{
    Builder b(0x40000007, 16);
    b.U64(4, Sprite(hwnd));
    b.U32(12, fShow ? 1 : 0);
    Send(b);
}

void DestroySprite(HWND hwnd)
{
    Builder b(0x40000003, 12);
    b.U64(4, Sprite(hwnd));
    Send(b);
}

// ---- observing ----------------------------------------------------------------------------------------------------

UINT TextHash(HWND hwnd)
{
    WCHAR sz[128];
    int cch = InternalGetWindowText(hwnd, sz, ARRAYSIZE(sz));
    UINT h = 2166136261u;
    for (int i = 0; i < cch; ++i)
        h = (h ^ sz[i]) * 16777619u;
    return h;
}

bool Read(HWND hwnd, Win *pw)
{
    pw->hwnd = hwnd;
    if (!GetWindowRect(hwnd, &pw->rcWindow))
        return false;
    RECT rc;
    if (!GetClientRect(hwnd, &rc))
        return false;
    POINT pt0 = {rc.left, rc.top}, pt1 = {rc.right, rc.bottom};
    ClientToScreen(hwnd, &pt0);
    ClientToScreen(hwnd, &pt1);
    pw->rcClient = {pt0.x, pt0.y, pt1.x, pt1.y};
    pw->dwStyle = (DWORD)GetWindowLongPtrW(hwnd, GWL_STYLE);
    pw->dwExStyle = (DWORD)GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    pw->hwndOwner = GetWindow(hwnd, GW_OWNER);
    pw->uTextHash = TextHash(hwnd);
    return true;
}

struct Snapshot
{
    Win rg[c_cMaxWindows];
    int c;
};

BOOL CALLBACK EnumProc(HWND hwnd, LPARAM lParam)
{
    Snapshot *ps = (Snapshot *)lParam;
    if (ps->c >= c_cMaxWindows || hwnd == s_hwndHost || !IsWindowVisible(hwnd) || IsIconic(hwnd))
        return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId())
        return TRUE;
    Win w;
    if (!Read(hwnd, &w) || w.rcWindow.right <= w.rcWindow.left || w.rcWindow.bottom <= w.rcWindow.top)
        return TRUE;
    ps->rg[ps->c++] = w;
    return TRUE;
}

int Find(const Win *rg, int c, HWND hwnd)
{
    for (int i = 0; i < c; ++i)
    {
        if (rg[i].hwnd == hwnd)
            return i;
    }
    return -1;
}

void CreateWindowSequence(const Win &w, HWND hwndAfter)
{
    ChildCreate(w.hwnd, s_hwndDesktop, w, (UINT)GetClassLongPtrW(w.hwnd, GCL_STYLE));
    ChildLink(w.hwnd, s_hwndDesktop, hwndAfter);
    OwnerChange(w.hwnd, w.hwndOwner);
    ChildMoveSize(w);
    CreateSprite(w);
    UpdateSprite(w, true);
    ShowSprite(w.hwnd, true);
    TextChange(w.hwnd);
}

void DestroyWindowSequence(HWND hwnd)
{
    DestroySprite(hwnd);
    ChildUnlink(hwnd, s_hwndDesktop);
    ChildDestroy(hwnd);
}

void Tick()
{
    static Snapshot s_now;
    s_now.c = 0;
    EnumWindows(EnumProc, (LPARAM)&s_now);
    HWND hwndForeground = GetForegroundWindow();

    // Gone or hidden: the sprite first (rule 7).
    for (int i = 0; i < s_cWin;)
    {
        if (Find(s_now.rg, s_now.c, s_rgWin[i].hwnd) < 0)
        {
            DestroyWindowSequence(s_rgWin[i].hwnd);
            memmove(&s_rgWin[i], &s_rgWin[i + 1], (s_cWin - i - 1) * sizeof(Win));
            --s_cWin;
        }
        else
            ++i;
    }

    // In the new z-order: create what is new, move what moved, report what changed.
    static Win s_rgNext[c_cMaxWindows];
    for (int i = 0; i < s_now.c; ++i)
    {
        const Win &w = s_now.rg[i];
        HWND hwndAfter = i ? s_now.rg[i - 1].hwnd : nullptr;
        int iOld = Find(s_rgWin, s_cWin, w.hwnd);
        if (iOld < 0)
        {
            CreateWindowSequence(w, hwndAfter);
        }
        else
        {
            const Win &o = s_rgWin[iOld];
            HWND hwndAfterOld = iOld ? s_rgWin[iOld - 1].hwnd : nullptr;
            if (hwndAfterOld != hwndAfter)
            {
                ChildUnlink(w.hwnd, s_hwndDesktop);
                ChildLink(w.hwnd, s_hwndDesktop, hwndAfter);
            }
            if (o.dwStyle != w.dwStyle)
                ChildStyleChange(w.hwnd, GWL_STYLE, w.dwStyle);
            if (o.dwExStyle != w.dwExStyle)
                ChildStyleChange(w.hwnd, GWL_EXSTYLE, w.dwExStyle);
            if (o.hwndOwner != w.hwndOwner)
                OwnerChange(w.hwnd, w.hwndOwner);
            bool fMoved = memcmp(&o.rcWindow, &w.rcWindow, sizeof(RECT)) || memcmp(&o.rcClient, &w.rcClient, sizeof(RECT));
            if (fMoved)
                ChildMoveSize(w);
            bool fResized = o.rcWindow.right - o.rcWindow.left != w.rcWindow.right - w.rcWindow.left ||
                            o.rcWindow.bottom - o.rcWindow.top != w.rcWindow.bottom - w.rcWindow.top;
            if (fMoved || o.dwStyle != w.dwStyle || o.dwExStyle != w.dwExStyle)
                UpdateSprite(w, fResized);
            if (o.uTextHash != w.uTextHash)
                TextChange(w.hwnd);
        }
        s_rgNext[i] = w;
    }

    // The sprites, from the bottom up: each new one, and each whose sprite below changed, goes above that sprite.
    for (int i = s_now.c - 1; i >= 0; --i)
    {
        HWND hwnd = s_now.rg[i].hwnd;
        HWND hwndBelow = i + 1 < s_now.c ? s_now.rg[i + 1].hwnd : nullptr;
        int iOld = Find(s_rgWin, s_cWin, hwnd);
        if (iOld < 0 || (iOld + 1 < s_cWin ? s_rgWin[iOld + 1].hwnd : nullptr) != hwndBelow)
            ZorderSprite(hwnd, hwndBelow);
    }
    memcpy(s_rgWin, s_rgNext, s_now.c * sizeof(Win));
    s_cWin = s_now.c;

    if (hwndForeground != s_hwndForeground)
    {
        if (Find(s_rgWin, s_cWin, s_hwndForeground) >= 0)
            ActivationChange(s_hwndForeground, false);
        s_hwndForeground = hwndForeground;
        if (Find(s_rgWin, s_cWin, s_hwndForeground) >= 0)
            ActivationChange(s_hwndForeground, true);
    }
}

DWORD WINAPI ObserverThread(void *)
{
    // The desktop window first, with a null parent (rule 1), over the virtual screen.
    s_hwndDesktop = GetDesktopWindow();
    Win d = {};
    d.hwnd = s_hwndDesktop;
    d.rcWindow.left = GetSystemMetrics(SM_XVIRTUALSCREEN);
    d.rcWindow.top = GetSystemMetrics(SM_YVIRTUALSCREEN);
    d.rcWindow.right = d.rcWindow.left + GetSystemMetrics(SM_CXVIRTUALSCREEN);
    d.rcWindow.bottom = d.rcWindow.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    d.rcClient = d.rcWindow;
    d.dwStyle = WS_POPUP | WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN;
    Hosted::Log(L"observer: desktop %p, port %p", s_hwndDesktop, s_hPort);
    ChildCreate(s_hwndDesktop, nullptr, d, 0);
    ChildMoveSize(d);
    int cTicks = 0;

    while (!s_fStop)
    {
        Tick();
        if (cTicks++ % 100 == 0)
            Hosted::Log(L"observer tick %d: %d windows", cTicks, s_cWin);
        Sleep(c_msTick);
    }
    return 0;
}

LRESULT CALLBACK HostWndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        BeginPaint(hwnd, &ps);
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}

DWORD WINAPI HostThread(void *)
{
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = HostWndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = c_szHostClass;
    RegisterClassExW(&wc);
    // The primary screen, topmost, never activated: the composition covers the real desktop it shows.
    s_hwndHost = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, c_szHostClass, L"opendwm (hosted)",
                                 WS_POPUP | WS_VISIBLE, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN),
                                 nullptr, nullptr, wc.hInstance, nullptr);
    Hosted::Log(L"host window %p (error %lu)", s_hwndHost, s_hwndHost ? 0 : GetLastError());
    SetEvent(s_hHostReady);
    if (!s_hwndHost)
        return 1;
    for (;;)
    {
        MsgWaitForMultipleObjectsEx(0, nullptr, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
                return 0;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}

const char *SkipSpace(const char *p)
{
    while (*p == ' ' || *p == '\t')
        ++p;
    return p;
}
}

bool Hosted::IsHostedCommandLine(const char *pszCmdLine)
{
    // "--hosted" as a whole token, quoted or not (vmrun quotes every argument).
    for (const char *p = SkipSpace(pszCmdLine ? pszCmdLine : ""); *p; p = SkipSpace(p))
    {
        bool fQuoted = *p == '"';
        const char *pStart = fQuoted ? p + 1 : p;
        const char *pEnd = pStart;
        while (*pEnd && (fQuoted ? *pEnd != '"' : (*pEnd != ' ' && *pEnd != '\t')))
            ++pEnd;
        static const char c_szToken[] = "--hosted";     // compared by hand: the original imports no strncmp
        if (pEnd - pStart == 8)
        {
            int i = 0;
            while (i < 8 && pStart[i] == c_szToken[i])
                ++i;
            if (i == 8)
                return true;
        }
        p = *pEnd ? pEnd + 1 : pEnd;
    }
    return false;
}

bool Hosted::IsHosted()
{
    return s_fHosted;
}

HRESULT Hosted::Start()
{
    s_fHosted = true;
    s_hHostReady = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!s_hHostReady)
        return HRESULT_FROM_WIN32(GetLastError());
    HANDLE hThread = CreateThread(nullptr, 0, HostThread, nullptr, 0, nullptr);
    if (!hThread)
        return HRESULT_FROM_WIN32(GetLastError());
    CloseHandle(hThread);
    WaitForSingleObject(s_hHostReady, INFINITE);
    return s_hwndHost ? S_OK : E_FAIL;
}

bool Hosted::OnReceive(HANDLE hPort, BYTE *pMsg)
{
    if (!s_hPort)
    {
        s_hPort = hPort;
        Log(L"first message on port %p", hPort);
    }
    return Unwrap(pMsg);
}

bool Hosted::Unwrap(BYTE *pMsg)
{
    USHORT *pw = (USHORT *)pMsg;
    // A user datagram (3) from this process, id c_idInject at +0x28, the kernel message from +0x30.
    if (pw[2] != 3 || *(ULONG_PTR *)(pMsg + 8) != GetCurrentProcessId() || pw[0] < 12 ||
        *(UINT *)(pMsg + 0x28) != c_idInject)
        return false;
    USHORT cb = (USHORT)(pw[0] - 8);
    memmove(pMsg + 0x28, pMsg + 0x30, cb);
    memset(pMsg + 0x28 + cb, 0, 8);
    pw[0] = cb;
    pw[1] = (USHORT)(cb + 0x28);
    pw[2] = 0x8003;                         // a kernel datagram
    memset(pMsg + 8, 0, 16);                // ClientId: none, as the kernel's
    return true;
}

void Hosted::StartObserver()
{
    Log(L"start observer");
    if (s_hObserver)
        return;
    s_fStop = 0;
    s_hObserver = CreateThread(nullptr, 0, ObserverThread, nullptr, 0, nullptr);
}

void Hosted::StopObserver()
{
    Log(L"stop observer");
    if (!s_hObserver)
        return;
    InterlockedExchange(&s_fStop, 1);
    WaitForSingleObject(s_hObserver, 5000);
    CloseHandle(s_hObserver);
    s_hObserver = nullptr;
    s_cWin = 0;
}

namespace
{
int Format(WCHAR *psz, size_t cch, const WCHAR *pszFormat, ...)
{
    va_list args;
    va_start(args, pszFormat);
    int c = _vsnwprintf(psz, cch - 1, pszFormat, args);
    va_end(args);
    if (c < 0)
        c = (int)cch - 1;
    *(psz + c) = 0;
    return c;
}
}

namespace
{
// 0 until decided, then 1 (log) or 2 (no log). Hosted mode logs to C:\opendwm\hosted.log. A takeover (Phase 4) logs to
// <LogDir>\dwm.log when HKLM\SOFTWARE\OpenDWM LogDir names a directory the DWM-n account can write; nothing else logs.
volatile LONG s_logState;
WCHAR s_szLogFile[MAX_PATH];

bool IsLogOn()
{
    if (s_logState == 0)
    {
        LONG state = 2;
        if (s_fHosted)
        {
            memcpy(s_szLogFile, L"C:\\opendwm\\hosted.log", sizeof(L"C:\\opendwm\\hosted.log"));
            state = 1;
        }
        else if (!Platform::IsWin7())
        {
            DWORD cb = sizeof(s_szLogFile) - 16 * sizeof(WCHAR);
            if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\OpenDWM", L"LogDir", RRF_RT_REG_SZ, nullptr, s_szLogFile,
                             &cb) == ERROR_SUCCESS && cb > sizeof(WCHAR))
            {
                size_t cch = cb / sizeof(WCHAR) - 1;
                memcpy(s_szLogFile + cch, L"\\dwm.log", sizeof(L"\\dwm.log"));
                state = 1;
            }
        }
        InterlockedCompareExchange(&s_logState, state, 0);
    }
    return s_logState == 1;
}
}

void Hosted::Log(const WCHAR *pszFormat, ...)
{
    if (!IsLogOn())
        return;
    if (s_hLog == INVALID_HANDLE_VALUE)
        s_hLog = CreateFileW(s_szLogFile, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    if (s_hLog == INVALID_HANDLE_VALUE)
        return;
    WCHAR wsz[400];
    int cchHead = Format(wsz, 32, L"%08lu [%5lu] ", GetTickCount(), GetCurrentThreadId());
    va_list args;
    va_start(args, pszFormat);
    int cchBody = _vsnwprintf(wsz + cchHead, ARRAYSIZE(wsz) - cchHead - 1, pszFormat, args);
    va_end(args);
    WCHAR *pEnd = cchBody < 0 ? wsz + ARRAYSIZE(wsz) - 1 : wsz + cchHead + cchBody;
    *pEnd = 0;
    char sz[ARRAYSIZE(wsz) + 2];
    int cch = 0;
    while (wsz[cch] && cch < (int)ARRAYSIZE(wsz))
    {
        sz[cch] = wsz[cch] < 0x80 ? (char)wsz[cch] : '?';
        ++cch;
    }
    sz[cch++] = '\r';
    sz[cch++] = '\n';
    DWORD cb;
    WriteFile(s_hLog, sz, (DWORD)cch, &cb, nullptr);
}
