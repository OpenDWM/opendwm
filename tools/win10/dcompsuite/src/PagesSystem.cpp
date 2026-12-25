// Page 11: targets (topmost or not, with a window's GDI content and a GDI child window), the debug visuals (heat maps, redraw
// regions, the debug counters) and the device's own calls (state, statistics, commits).

#include "Suite.h"

#include <string.h>

namespace
{
// A 160x160 popup window over the cell's canvas, owned by the suite's window: blue GDI checks and "GDI" (none with
// noRedirection: WS_EX_NOREDIRECTIONBITMAP); its child windows orange checks. Destroyed when the page ends.
LRESULT CALLBACK PopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        bool child = (GetWindowLongW(hwnd, GWL_STYLE) & WS_CHILD) != 0;
        HBRUSH a = CreateSolidBrush(child ? RGB(230, 120, 0) : RGB(40, 80, 200)),
               b = CreateSolidBrush(child ? RGB(255, 200, 120) : RGB(150, 180, 255));
        for (int y = 0; y < 160; y += 20)
            for (int x = 0; x < 160; x += 20)
            {
                RECT rc = {x, y, x + 20, y + 20};
                FillRect(dc, &rc, ((x + y) / 20) & 1 ? a : b);
            }
        RECT rc = {0, 130, 160, 160};
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        DrawTextW(dc, L"GDI", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DeleteObject(a);
        DeleteObject(b);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_MOUSEACTIVATE)
        return MA_NOACTIVATE;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HRESULT Popup(Ctx &c, bool noRedirection, HWND *phwnd)
{
    static bool registered = false;
    if (!registered)
    {
        WNDCLASSW wc = {};
        wc.lpfnWndProc = PopupProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.lpszClassName = L"dcompsuite_popup";
        RegisterClassW(&wc);
        registered = true;
    }
    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | (noRedirection ? WS_EX_NOREDIRECTIONBITMAP : 0);
    HWND hwnd = CreateWindowExW(ex, L"dcompsuite_popup", L"", WS_POPUP, c.screenOrigin.x + c.canvas.x,
                                c.screenOrigin.y + c.canvas.y, c_canvas, c_canvas, c.hwnd, nullptr,
                                GetModuleHandleW(nullptr), nullptr);
    if (!hwnd)
        return HRESULT_FROM_WIN32(GetLastError());
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);
    c.AtEnd([](Ctx &, void *state, unsigned) { DestroyWindow((HWND)state); }, hwnd);
    *phwnd = hwnd;
    return S_OK;
}

// A target for hwnd with a root holding one box.
HRESULT TargetBox(Ctx &c, HWND hwnd, BOOL topmost, float x, float y, UINT w, UINT h, Col col)
{
    IDCompositionTarget *t;
    V root;
    HRESULT hr = c.desk->CreateTargetForHwnd(hwnd, topmost, &t);
    if (FAILED(hr))
        return hr;
    c.Keep(t);
    c.AtEnd([](Ctx &, void *state, unsigned) { ((IDCompositionTarget *)state)->SetRoot(nullptr); }, t);
    if (FAILED(hr = c.Make(&IDCompositionDevice2::CreateVisual, &root)) ||
        FAILED(hr = c.Box(root, x, y, w, h, col)))
        return hr;
    return t->SetRoot(root);
}

HRESULT Debug(V v, IDCompositionVisualDebug **pp)
{
    return v->QueryInterface(__uuidof(IDCompositionVisualDebug), (void **)pp);
}

const Test c_system[] = {
    {"target.topmost", "Topmost target, GDI window", "A popup window's GDI checks; its topmost target's red square "
     "over them.", 0,
     [](Ctx &c, V) {
         HWND hwnd;
         HR(Popup(c, false, &hwnd));
         return TargetBox(c, hwnd, TRUE, 40.f, 40.f, 80, 80, Colors::Red);
     }},
    {"target.nontopmost", "Non-topmost target, GDI window", "The green square over the GDI checks too: topmost "
     "orders a target against child windows only.", 0,
     [](Ctx &c, V) {
         HWND hwnd;
         HR(Popup(c, false, &hwnd));
         return TargetBox(c, hwnd, FALSE, 40.f, 40.f, 80, 80, Colors::Green);
     }},
    {"target.child", "Both targets and a GDI child window", "Green (non-topmost) over the popup, the red topmost "
     "square on it; the orange GDI child (40, 40, 80x80) between them per the documentation (19045: under both).", 0,
     [](Ctx &c, V) {
         HWND hwnd;
         HR(Popup(c, false, &hwnd));
         if (!CreateWindowExW(0, L"dcompsuite_popup", L"", WS_CHILD | WS_VISIBLE, 40, 40, 80, 80, hwnd, nullptr,
                              GetModuleHandleW(nullptr), nullptr))
             return HRESULT_FROM_WIN32(GetLastError());
         UpdateWindow(hwnd);
         HR(TargetBox(c, hwnd, FALSE, 0.f, 0.f, 160, 160, Colors::Green));
         return TargetBox(c, hwnd, TRUE, 90.f, 90.f, 50, 50, Colors::Red);
     }},
    {"target.twice", "A second topmost target", "The card; a second topmost target for this window fails (note).", 0,
     [](Ctx &c, V v) {
         ComPtr<IDCompositionTarget> t;
         HRESULT hr = c.desk->CreateTargetForHwnd(c.hwnd, TRUE, &t);
         c.Note("second target: %s", HrName(hr));
         return c.CardBox(v, 30.f, 30.f, 100);
     }},
    {"heatmap.opaque", "Heat map, opaque green", "Green where the card is (its heat map replaces it).", 0,
     [](Ctx &c, V v) {
         V card;
         ComPtr<IDCompositionVisualDebug> d;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(Debug(card, &d));
         return d->EnableHeatMap(D2D1::ColorF(0, 1, 0, 1));
     }},
    {"heatmap.translucent", "Heat maps, blue at 0.5, overlapping", "Two squares of half blue; darker where they "
     "overlap.", 0,
     [](Ctx &c, V v) {
         for (int i = 0; i < 2; ++i)
         {
             V box;
             ComPtr<IDCompositionVisualDebug> d;
             HR(c.Box(v, 20.f + 50 * i, 20.f + 50 * i, 90, 90, Colors::Red, &box));
             HR(Debug(box, &d));
             HR(d->EnableHeatMap(D2D1::ColorF(0, 0, 1, 0.5f)));
         }
         return S_OK;
     }},
    {"heatmap.parent", "Heat map on a parent without content", "Green over the child card (the parent's heat map "
     "covers its subtree).", 0,
     [](Ctx &c, V v) {
         V parent;
         ComPtr<IDCompositionVisualDebug> d;
         HR(c.Visual(v, 0.f, 0.f, nullptr, &parent));
         HR(c.CardBox(parent, 30.f, 30.f, 100));
         HR(Debug(parent, &d));
         return d->EnableHeatMap(D2D1::ColorF(0, 1, 0, 1));
     }},
    {"heatmap.disabled", "Heat map enabled, then disabled", "The card as it is.", 0,
     [](Ctx &c, V v) {
         V card;
         ComPtr<IDCompositionVisualDebug> d;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(Debug(card, &d));
         HR(d->EnableHeatMap(D2D1::ColorF(0, 1, 0, 1)));
         return d->DisableHeatMap();
     }},
    {"redraw.regions", "Redraw regions", "The card under a translucent colour that changes every frame it is "
     "redrawn (an animation keeps it redrawn).", T_DYNAMIC,
     [](Ctx &c, V v) {
         V card, ball;
         ComPtr<IDCompositionVisualDebug> d;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Box(card, 10.f, 10.f, 20, 20, Colors::White, &ball));
         HR(c.Make(&IDCompositionDevice2::CreateAnimation, &a));
         HR(a->AddSinusoidal(0.0, 40, 30, 1, 0));
         HR(ball->SetOffsetX(a));
         HR(Debug(card, &d));
         return d->EnableRedrawRegions();
     }},
    {"debug.counters", "Debug counters", "The compositor's frame counters drawn somewhere on the screen (note: the "
     "call's result).", T_DYNAMIC,
     [](Ctx &c, V v) {
         ComPtr<IDCompositionDeviceDebug> d;
         HR(c.desk.As(&d));
         HR(d->EnableDebugCounters());
         IDCompositionDeviceDebug *keep = d.Detach();
         c.Keep(keep);
         c.AtEnd([](Ctx &, void *state, unsigned) { ((IDCompositionDeviceDebug *)state)->DisableDebugCounters(); },
                 keep);
         c.Note("EnableDebugCounters S_OK");
         return c.Box(v, 40.f, 40.f, 80, 80, Colors::Gray);
     }},
    {"device.state", "CheckDeviceState", "The device valid (note); a grey square.", 0,
     [](Ctx &c, V v) {
         BOOL valid = FALSE;
         HR(c.dev8->CheckDeviceState(&valid));
         c.Note("valid %d", valid);
         return c.Box(v, 40.f, 40.f, 80, 80, Colors::Gray);
     }},
    {"device.stats", "GetFrameStatistics", "The composition rate and frame times (note, at build time).", 0,
     [](Ctx &c, V v) {
         DCOMPOSITION_FRAME_STATISTICS s = {};
         HR(c.desk->GetFrameStatistics(&s));
         double f = (double)s.timeFrequency.QuadPart;
         c.Note("rate %u/%u; last frame %+.1f ms, next %+.1f ms from now", s.currentCompositionRate.Numerator,
                s.currentCompositionRate.Denominator, (s.lastFrameTime.QuadPart - s.currentTime.QuadPart) * 1000 / f,
                (s.nextEstimatedFrameTime.QuadPart - s.currentTime.QuadPart) * 1000 / f);
         return c.Box(v, 40.f, 40.f, 80, 80, Colors::Gray);
     }},
    {"device.wait", "WaitForCommitCompletion", "How long the compositor took to take a commit (note).", 0,
     [](Ctx &c, V v) {
         HR(c.Box(v, 40.f, 40.f, 80, 80, Colors::Gray));
         LARGE_INTEGER t0, t1, f;
         QueryPerformanceFrequency(&f);
         HR(c.desk->Commit());
         QueryPerformanceCounter(&t0);
         HR(c.desk->WaitForCommitCompletion());
         QueryPerformanceCounter(&t1);
         c.Note("waited %.2f ms", (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart);
         return S_OK;
     }},
    {"device.commits", "300 commits", "An orange square at (100, 100), moved one step per commit (time in the note).",
     0,
     [](Ctx &c, V v) {
         V box;
         HR(c.Box(v, 0.f, 0.f, 40, 40, Colors::Orange, &box));
         LARGE_INTEGER t0, t1, f;
         QueryPerformanceFrequency(&f);
         QueryPerformanceCounter(&t0);
         for (int i = 1; i <= 300; ++i)
         {
             box->SetOffsetX(i / 3.f);
             box->SetOffsetY(i / 3.f);
             HR(c.desk->Commit());
         }
         QueryPerformanceCounter(&t1);
         c.Note("300 commits in %.1f ms", (t1.QuadPart - t0.QuadPart) * 1000.0 / f.QuadPart);
         return S_OK;
     }},
    {"api.inventory", "What the system offers", "Interfaces and dcomp.dll exports present (note).", 0,
     [](Ctx &c, V v) {
         HMODULE dcomp = GetModuleHandleW(L"dcomp.dll");
         static const char *const exports[] = {"DCompositionCreateDevice3", "DCompositionCreateSurfaceHandle",
                                               "DCompositionAttachMouseWheelToHwnd",
                                               "DCompositionAttachMouseDragToHwnd", "DCompositionGetFrameId",
                                               "DCompositionGetStatistics", "DCompositionWaitForCompositorClock"};
         char present[200] = "", absent[200] = "";
         for (const char *e : exports)
         {
             char *list = GetProcAddress(dcomp, e) ? present : absent;
             if (*list)
                 strncat_s(list, 200, " ", _TRUNCATE);
             strncat_s(list, 200, e + 12, _TRUNCATE);  // without "DComposition"
         }
         ComPtr<IUnknown> debug;
         c.Note("Device3 %s, DeviceDebug %s; exports: %s; absent: %s", c.dev3 ? "yes" : "no",
                SUCCEEDED(c.desk->QueryInterface(__uuidof(IDCompositionDeviceDebug), (void **)debug.GetAddressOf()))
                    ? "yes"
                    : "no",
                present, absent[0] ? absent : "none");
         return c.Box(v, 40.f, 40.f, 80, 80, Colors::Gray);
     }},
};
}  // namespace

extern const Page g_pageSystem = {"Targets, debug", "targets and GDI, heat maps, redraw regions, counters, device "
                                  "calls", c_system, sizeof(c_system) / sizeof(c_system[0]), 8};
