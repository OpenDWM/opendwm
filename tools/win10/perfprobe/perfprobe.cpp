// perfprobe.exe <log> [-s <seconds a case>] [case...]: what the session's DWM costs while its windows do ordinary things.
//
// Each case drives windows of its own, one step a composed frame (DwmFlush), and reports the processor time and cycles
// of dwm.exe, the frames composed meanwhile, and the cost of one frame. Cycles are the number to compare: the processor
// time counts in 15.6 ms steps. "gpu" is the time the display adapter was busy, whoever for (the kernel's node
// statistics). Compare builds in alternating runs, with nothing else moving on the desktop. It takes the foreground and
// covers part of the desktop, and needs no rights. Standalone tool (static CRT).
//
// blur and blurstrips repaint a window that DwmEnableBlurBehindWindow blurs behind: the whole client area, or a strip at
// its top and one at its bottom (as an application with a glass toolbar and status bar asks for).
//
// Build (from the repo root, in a VS x64 prompt):
//   cl /nologo /O2 /MT /W4 tools\win10\perfprobe\perfprobe.cpp /Fe:build\perfprobe\perfprobe.exe
//      /Fo:build\perfprobe\ user32.lib gdi32.lib dwmapi.lib ntdll.lib

#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <dwmapi.h>
#include <winternl.h>
#include <d3dkmthk.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static DWORD g_session;
static FILE *g_pLog;
static double g_seconds = 3.0;
static HWND g_rgBack[8];
static HWND g_hwnd;
static UINT g_step;
static bool g_fBlurred;     // g_hwnd is painted black, which its blur shows through

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH hbr = CreateSolidBrush(g_fBlurred && hwnd == g_hwnd ? 0 : RGB(g_step * 5 & 255, 160, (UINT_PTR)hwnd >> 2 & 255));
        FillRect(hdc, &rc, hbr);
        DeleteObject(hbr);
        TextOutW(hdc, 10, 10, L"perfprobe", 9);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_ERASEBKGND)
        return 1;
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void Pump()
{
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        DispatchMessageW(&msg);
}

static void PumpFor(DWORD ms)
{
    for (DWORD start = GetTickCount(); GetTickCount() - start < ms; Sleep(5))
        Pump();
}

static HWND MakeWindow(int x, int y, int cx, int cy, DWORD exStyle)
{
    HWND hwnd = CreateWindowExW(exStyle | WS_EX_TOPMOST, L"perfprobe", L"perfprobe", WS_OVERLAPPEDWINDOW, x, y, cx, cy, nullptr,
                                nullptr, GetModuleHandleW(nullptr), nullptr);
    if (exStyle & WS_EX_LAYERED)
        SetLayeredWindowAttributes(hwnd, 0, 200, LWA_ALPHA);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);
    return hwnd;
}

// The steps, one a frame.
static void StepIdle() {}
static void StepMove()
{
    double a = g_step * 0.05;
    SetWindowPos(g_hwnd, nullptr, 420 + (int)(300 * cos(a)), 230 + (int)(180 * sin(a)), 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}
static void StepSize()
{
    SetWindowPos(g_hwnd, nullptr, 0, 0, 500 + (int)(200 * sin(g_step * 0.05)), 400 + (int)(150 * cos(g_step * 0.05)),
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    UpdateWindow(g_hwnd);
}
static void StepPaint()
{
    InvalidateRect(g_hwnd, nullptr, FALSE);
    UpdateWindow(g_hwnd);
}
static void StepSmall()
{
    HDC hdc = GetDC(g_hwnd);
    RECT rc = {40, 40, 56, 56};
    FillRect(hdc, &rc, (HBRUSH)GetStockObject(g_step & 1 ? BLACK_BRUSH : WHITE_BRUSH));
    ReleaseDC(g_hwnd, hdc);
}
static void StepUnderGlass()   // paints the window whose content the top window's glass blurs
{
    InvalidateRect(g_rgBack[7], nullptr, FALSE);
    UpdateWindow(g_rgBack[7]);
}
static void StepFade() { SetLayeredWindowAttributes(g_hwnd, 0, (BYTE)(100 + g_step * 3 % 150), LWA_ALPHA); }
static void StepMinimize()
{
    if (g_step % 40 == 0)
        ShowWindow(g_hwnd, g_step % 80 ? SW_SHOWNOACTIVATE : SW_SHOWMINNOACTIVE);
}
static void StepOpenClose()
{
    if (g_step % 30 == 0)
    {
        DestroyWindow(g_hwnd);
        g_hwnd = MakeWindow(420, 230, 500, 400, 0);
    }
}
static void StepActivate() { SetForegroundWindow(g_rgBack[g_step / 10 % 8]); }

static void Blur(bool fStrips)
{
    g_fBlurred = true;
    SetWindowPos(g_hwnd, nullptr, 60, 40, 1000, 700, SWP_NOZORDER | SWP_NOACTIVATE);
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    DWM_BLURBEHIND blur = {DWM_BB_ENABLE | DWM_BB_BLURREGION, TRUE, CreateRectRgnIndirect(&rc), FALSE};
    if (fStrips)
    {
        HRGN hrgnMiddle = CreateRectRgn(0, 32, rc.right, rc.bottom - 32);
        CombineRgn(blur.hRgnBlur, blur.hRgnBlur, hrgnMiddle, RGN_DIFF);
        DeleteObject(hrgnMiddle);
    }
    DwmEnableBlurBehindWindow(g_hwnd, &blur);
    DeleteObject(blur.hRgnBlur);
    InvalidateRect(g_hwnd, nullptr, FALSE);
}
static void InitBlur() { Blur(false); }
static void InitBlurStrips() { Blur(true); }

static const struct
{
    const char *pszName;
    void (*pfnStep)();
    DWORD exStyle;
    void (*pfnInit)();
} c_rgCases[] = {
    {"idle", StepIdle, 0},           {"move", StepMove, 0},          {"size", StepSize, 0},
    {"paint", StepPaint, 0},         {"small", StepSmall, 0},        {"underglass", StepUnderGlass, 0},
    {"fade", StepFade, WS_EX_LAYERED}, {"minimize", StepMinimize, 0}, {"openclose", StepOpenClose, 0},
    {"activate", StepActivate, 0},   {"blur", StepPaint, 0, InitBlur}, {"blurstrips", StepPaint, 0, InitBlurStrips},
};

// How long the primary display's adapter has been busy (its busiest engine), in microseconds; 0 if it does not say.
static LONGLONG GpuTime()
{
    D3DKMT_OPENADAPTERFROMHDC open = {GetDC(nullptr)};
    LONGLONG busiest = 0;
    if (D3DKMTOpenAdapterFromHdc(&open) >= 0)
    {
        D3DKMT_QUERYSTATISTICS query = {D3DKMT_QUERYSTATISTICS_ADAPTER, open.AdapterLuid};
        ULONG cNodes = D3DKMTQueryStatistics(&query) >= 0 ? query.QueryResult.AdapterInformation.NodeCount : 0;
        for (ULONG i = 0; i < cNodes; ++i)
        {
            query = {D3DKMT_QUERYSTATISTICS_NODE, open.AdapterLuid};
            query.QueryNode.NodeId = i;
            if (D3DKMTQueryStatistics(&query) >= 0)
                busiest = max(busiest, query.QueryResult.NodeInformation.GlobalInformation.RunningTime.QuadPart);
        }
        D3DKMT_CLOSEADAPTER close = {open.hAdapter};
        D3DKMTCloseAdapter(&close);
    }
    ReleaseDC(nullptr, open.hDc);
    return busiest;
}

// The session's dwm.exe: its cycles and its processor time (100 ns), as the kernel lists every process.
static bool DwmUsage(ULONG64 *pCycles, ULONG64 *pTime)
{
    struct Process   // SYSTEM_PROCESS_INFORMATION as Windows 7 and later fill it
    {
        ULONG NextEntryOffset, NumberOfThreads;
        LARGE_INTEGER WorkingSetPrivateSize;
        ULONG HardFaultCount, NumberOfThreadsHighWatermark;
        ULONG64 CycleTime;
        LARGE_INTEGER CreateTime, UserTime, KernelTime;
        UNICODE_STRING ImageName;
        LONG BasePriority;
        HANDLE UniqueProcessId, InheritedFromUniqueProcessId;
        ULONG HandleCount, SessionId;
    };
    static BYTE s_rgBuffer[4 << 20];
    if (NtQuerySystemInformation(SystemProcessInformation, s_rgBuffer, sizeof(s_rgBuffer), nullptr) < 0)
        return false;
    for (Process *p = (Process *)s_rgBuffer;; p = (Process *)((BYTE *)p + p->NextEntryOffset))
    {
        if (p->SessionId == g_session && p->ImageName.Buffer && !_wcsicmp(p->ImageName.Buffer, L"dwm.exe"))
        {
            *pCycles = p->CycleTime;
            *pTime = p->UserTime.QuadPart + p->KernelTime.QuadPart;
            return true;
        }
        if (!p->NextEntryOffset)
            return false;
    }
}

static void RunCase(int i)
{
    g_step = 0;
    g_hwnd = MakeWindow(420, 230, 500, 400, c_rgCases[i].exStyle);
    if (c_rgCases[i].pfnInit)
        c_rgCases[i].pfnInit();
    PumpFor(700);   // the opening animation

    DWM_TIMING_INFO t0 = {sizeof(t0)}, t1 = {sizeof(t1)};
    ULONG64 c0 = 0, c1 = 0, p0 = 0, p1 = 0;
    LARGE_INTEGER freq, q0, q1;
    QueryPerformanceFrequency(&freq);
    DwmGetCompositionTimingInfo(nullptr, &t0);
    DwmUsage(&c0, &p0);
    LONGLONG gpu = GpuTime();
    QueryPerformanceCounter(&q0);
    double elapsed;
    do
    {
        c_rgCases[i].pfnStep();
        Pump();
        if (c_rgCases[i].pfnStep == StepIdle)
            Sleep(16);
        else
            DwmFlush();
        ++g_step;
        QueryPerformanceCounter(&q1);
        elapsed = double(q1.QuadPart - q0.QuadPart) / freq.QuadPart;
    } while (elapsed < g_seconds);
    DwmUsage(&c1, &p1);
    gpu = GpuTime() - gpu;
    DwmGetCompositionTimingInfo(nullptr, &t1);

    ULONGLONG frames = t1.cFrame - t0.cFrame;
    double mc = (c1 - c0) / 1e6;
    fprintf(g_pLog, "%-11s %5.2f s  %4u steps  %4llu frames  cpu %6.0f ms  %8.1f Mcycles  %7.3f Mcycles/step  gpu %6.0f us/step  qpc %lld-%lld\n",
            c_rgCases[i].pszName, elapsed, g_step, frames, (p1 - p0) / 1e4, mc, mc / g_step,
            double(gpu) / g_step, q0.QuadPart, q1.QuadPart);
    fflush(g_pLog);
    DestroyWindow(g_hwnd);
    g_fBlurred = false;
    PumpFor(400);
}

int main(int argc, char **argv)
{
    if (argc < 2 || fopen_s(&g_pLog, argv[1], "w"))
        return 1;
    ProcessIdToSessionId(GetCurrentProcessId(), &g_session);
    ULONG64 cycles, time;
    if (!DwmUsage(&cycles, &time))
    {
        fprintf(g_pLog, "no dwm.exe\n");
        return 1;
    }

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"perfprobe";
    RegisterClassW(&wc);
    for (int i = 0; i < 8; ++i)
        g_rgBack[i] = MakeWindow(60 + i * 60, 40 + i * 40, 560, 420, 0);
    PumpFor(1000);

    bool fNamed = false;
    for (int a = 2; a < argc; ++a)
    {
        if (!strcmp(argv[a], "-s") && a + 1 < argc)
        {
            g_seconds = atof(argv[++a]);
            continue;
        }
        fNamed = true;
        for (int i = 0; i < ARRAYSIZE(c_rgCases); ++i)
            if (!strcmp(argv[a], c_rgCases[i].pszName))
                RunCase(i);
    }
    if (!fNamed)
        for (int i = 0; i < ARRAYSIZE(c_rgCases); ++i)
            RunCase(i);
    fprintf(g_pLog, "done\n");
    fclose(g_pLog);
    return 0;
}
