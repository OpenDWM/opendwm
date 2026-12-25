// dcompsuite.exe: every feature of Windows 10 10240's DirectComposition API for Win32 clients, one labelled cell
// each, on eleven pages (README.md).
//
//   dcompsuite [--page N] [--still] [--seconds S] [--layout file.json] [--capture file.bmp] [--delay ms]
//              [--capture-all dir] [--at x,y] [--list file.txt] [--cells id,id,...]
//     --page N          the first page shown (1-11, default 1)
//     --still           animations settle within 2 s and swap chains stop presenting: a screenshot after 3 s is
//                       deterministic but for the cells marked dynamic (the comparisons use it)
//     --seconds S       close after S seconds
//     --layout f        after the page is built, its cells (canvases in screen coordinates, results) as JSON
//     --capture f       after --delay ms (default 3000), the window's pixels from the screen (GDI) as a BMP
//     --capture-all d   every page in turn: d\page-NN.json and d\page-NN.bmp, then exit
//     --at x,y          the window's place (default 20,16); its client area is 1680x864
//     --list f          the pages and tests as text, then exit
//     --cells a,b       build only these cells (by id); the others show their label only (to find a cell that
//                       disturbs its page)
// Keys: Left/Right or PageUp/PageDown or 1-9, 0, - (pages), F5 (rebuild), Esc (quit); a click on a tab shows its page;
// the buttons at the tab row's right end minimize and close the window.

#include "Suite.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tlhelp32.h>

namespace
{
const int c_clientW = 1680, c_clientH = 864, c_headerH = 56;
// The window has no frame: its minimize and close buttons end the tab row.
const int c_buttonW = 46, c_tabsW = c_clientW - 2 * c_buttonW;
const Page *const g_pages[] = {&g_pageSurfaces, &g_pageSources, &g_pageTree,      &g_pageTransforms,
                               &g_pageTransforms3D, &g_pageClips, &g_pageAnimation, &g_pageEffects,
                               &g_pageBlend, &g_pageComposite, &g_pageSystem};
const int c_cPages = sizeof(g_pages) / sizeof(g_pages[0]);

Ctx g_c;
int g_page = 0;
CellState g_cells[40];
wchar_t g_system[256];      // OS build, DWM, dwmapi, device: the header's right side
char g_systemUtf8[512];
const wchar_t *g_layoutPath = nullptr;
char g_cellFilter[1024];    // --cells: ",id,id," or empty for every cell
bool Selected(const char *id)
{
    if (!g_cellFilter[0])
        return true;
    char key[128];
    _snprintf_s(key, _TRUNCATE, ",%s,", id);
    return strstr(g_cellFilter, key) != nullptr;
}

// Changes frame by frame in this mode: not compared.
bool IsDynamic(const Test &t)
{
    return (t.flags & T_DYNAMIC) || ((t.flags & T_DYNAMIC_LIVE) && !g_c.still);
}

void Widen(const char *s, wchar_t *w, int cch)
{
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, cch);
}

// The cell's rectangles in client coordinates.
void CellRect(const Page &page, int i, D2D1_RECT_F *cell, D2D1_RECT_F *canvas)
{
    int rows = (page.count + page.cols - 1) / page.cols;
    if (rows < 3)
        rows = 3;
    float w = (float)c_clientW / page.cols, h = (float)(c_clientH - c_headerH) / rows;
    float x = floorf(w * (i % page.cols)), y = floorf(c_headerH + h * (i / page.cols));
    *cell = D2D1::RectF(x + 3, y + 3, floorf(x + w) - 3, floorf(y + h) - 3);
    float cx = floorf(x + (w - c_canvas) / 2);
    *canvas = D2D1::RectF(cx, y + 24, cx + c_canvas, y + 24 + c_canvas);
}

// ---- the system line --------------------------------------------------------------------------------------------

void DescribeSystem()
{
    typedef LONG(WINAPI * PFN_RtlGetVersion)(OSVERSIONINFOW *);
    OSVERSIONINFOW os = {sizeof(os)};
    PFN_RtlGetVersion pfn = (PFN_RtlGetVersion)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (pfn)
        pfn(&os);
    // The session's dwm.exe and where it runs from (C:\opendwm\dwm.exe is OpenDWM).
    wchar_t dwm[MAX_PATH] = L"no dwm.exe";
    DWORD session = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &session);
    // A process its session can't be read from (the DWM's refuses a user on 19045) counts unless one of this session
    // is found.
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe = {sizeof(pe)};
    bool matched = false;
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe))
    {
        DWORD s;
        if (_wcsicmp(pe.szExeFile, L"dwm.exe"))
            continue;
        if (ProcessIdToSessionId(pe.th32ProcessID, &s))
        {
            if (s != session)
                continue;
            matched = true;
        }
        else if (matched)
            continue;
        _snwprintf_s(dwm, _TRUNCATE, L"dwm.exe pid %lu", pe.th32ProcessID);
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
        DWORD cch = MAX_PATH;
        if (h)
        {
            QueryFullProcessImageNameW(h, 0, dwm, &cch);
            CloseHandle(h);
        }
    }
    if (snap != INVALID_HANDLE_VALUE)
        CloseHandle(snap);
    wchar_t dwmapi[MAX_PATH] = L"dwmapi not loaded";
    HMODULE hDwmapi = LoadLibraryW(L"dwmapi.dll");
    if (hDwmapi)
        GetModuleFileNameW(hDwmapi, dwmapi, MAX_PATH);
    _snwprintf_s(g_system, _TRUNCATE, L"Windows %lu.%lu.%lu  ·  %ls  ·  %ls  ·  %hs%ls", os.dwMajorVersion,
                 os.dwMinorVersion, os.dwBuildNumber, dwm, dwmapi, g_c.deviceKind, g_c.warp ? L" (WARP)" : L"");
    WideCharToMultiByte(CP_UTF8, 0, g_system, -1, g_systemUtf8, sizeof(g_systemUtf8), nullptr, nullptr);
}

// ---- the chrome: the page's background, tabs, cells and labels, one surface under the cells ----------------------

void Text(ID2D1DeviceContext *dc, IDWriteTextFormat *f, const char *s, D2D1_RECT_F rc, ID2D1Brush *b)
{
    wchar_t w[1024];
    Widen(s, w, 1024);
    dc->DrawText(w, (UINT32)wcslen(w), f, rc, b);
}

void PaintChrome(Ctx &c, ID2D1DeviceContext *dc, float, float, const void *arg)
{
    const Page &page = *(const Page *)arg;
    dc->Clear(D2D1::ColorF(0x202124));
    ComPtr<ID2D1SolidColorBrush> text, dim, panel, light, dark, ok, bad, dyn, tabOn, closeRed;
    dc->CreateSolidColorBrush(D2D1::ColorF(0xE8EAED), &text);
    dc->CreateSolidColorBrush(D2D1::ColorF(0xA8ACB2), &dim);
    dc->CreateSolidColorBrush(D2D1::ColorF(0x2D2F33), &panel);
    dc->CreateSolidColorBrush(D2D1::ColorF(0xFFFFFF), &light);
    dc->CreateSolidColorBrush(D2D1::ColorF(0xCCCCCC), &dark);
    dc->CreateSolidColorBrush(D2D1::ColorF(0x81C995), &ok);
    dc->CreateSolidColorBrush(D2D1::ColorF(0xF28B82), &bad);
    dc->CreateSolidColorBrush(D2D1::ColorF(0xFDD663), &dyn);
    dc->CreateSolidColorBrush(D2D1::ColorF(0x3C4043), &tabOn);
    dc->CreateSolidColorBrush(D2D1::ColorF(0xE81123), &closeRed);

    // Header: the suite, the page's summary, the system; then the tabs.
    char head[512];
    _snprintf_s(head, _TRUNCATE, "DirectComposition feature suite  ·  %d/%d  %s: %s%s", g_page + 1, c_cPages,
                page.name, page.about, c.still ? "  ·  still" : "  ·  live");
    Text(dc, c.fmtHeader.Get(), head, D2D1::RectF(10, 4, 1000, 22), text.Get());
    dc->DrawText(g_system, (UINT32)wcslen(g_system), c.fmtSmall.Get(), D2D1::RectF(1000, 6, c_clientW - 8.0f, 22),
                 dim.Get());
    float tabW = (float)c_tabsW / c_cPages;
    for (int i = 0; i < c_cPages; ++i)
    {
        D2D1_RECT_F rc = D2D1::RectF(i * tabW + 2, 27, (i + 1) * tabW - 2, c_headerH - 5.0f);
        if (i == g_page)
            dc->FillRectangle(rc, tabOn.Get());
        char tab[64];
        _snprintf_s(tab, _TRUNCATE, "%d  %s", i + 1, g_pages[i]->name);
        Text(dc, c.fmtTitle.Get(), tab, D2D1::RectF(rc.left + 8, rc.top + 4, rc.right, rc.bottom),
             i == g_page ? text.Get() : dim.Get());
    }
    // Minimize (a dash) and close (a cross on red).
    D2D1_RECT_F rcMin = D2D1::RectF(c_tabsW + 2.0f, 27, c_tabsW + c_buttonW - 2.0f, c_headerH - 5.0f);
    D2D1_RECT_F rcClose = D2D1::RectF(c_tabsW + c_buttonW + 2.0f, 27, c_clientW - 2.0f, c_headerH - 5.0f);
    dc->FillRectangle(rcMin, tabOn.Get());
    dc->FillRectangle(rcClose, closeRed.Get());
    float cx = (rcMin.left + rcMin.right) / 2, cy = (rcMin.top + rcMin.bottom) / 2;
    dc->DrawLine(D2D1::Point2F(cx - 5, cy + 0.5f), D2D1::Point2F(cx + 5, cy + 0.5f), text.Get());
    cx = (rcClose.left + rcClose.right) / 2;
    dc->DrawLine(D2D1::Point2F(cx - 5, cy - 5), D2D1::Point2F(cx + 5, cy + 5), light.Get());
    dc->DrawLine(D2D1::Point2F(cx - 5, cy + 5), D2D1::Point2F(cx + 5, cy - 5), light.Get());

    for (int i = 0; i < page.count; ++i)
    {
        const Test &t = page.tests[i];
        const CellState &s = g_cells[i];
        D2D1_RECT_F cell, canvas;
        CellRect(page, i, &cell, &canvas);
        dc->FillRectangle(cell, panel.Get());
        Text(dc, c.fmtTitle.Get(), t.title, D2D1::RectF(cell.left + 6, cell.top + 3, cell.right - 4, cell.top + 20),
             text.Get());
        // The checkerboard under the canvas: 8 px, white and light grey.
        dc->FillRectangle(canvas, light.Get());
        for (int y = 0; y < c_canvas / 8; ++y)
            for (int x = (y & 1); x < c_canvas / 8; x += 2)
                dc->FillRectangle(D2D1::RectF(canvas.left + x * 8, canvas.top + y * 8, canvas.left + x * 8 + 8,
                                              canvas.top + y * 8 + 8),
                                  dark.Get());
        // Status, expectation, notes.
        bool dynamic = IsDynamic(t);
        char status[300];
        ID2D1Brush *statusBrush = ok.Get();
        if (FAILED(s.hr))
        {
            _snprintf_s(status, _TRUNCATE, "FAILED %s", s.error);
            statusBrush = bad.Get();
        }
        else
        {
            _snprintf_s(status, _TRUNCATE, "built%s", dynamic ? " · dynamic" : "");
            if (dynamic)
                statusBrush = dyn.Get();
        }
        float y = canvas.bottom + 3;
        Text(dc, c.fmtSmall.Get(), status, D2D1::RectF(cell.left + 6, y, cell.right - 4, y + 28), statusBrush);
        y += FAILED(s.hr) && strlen(status) > 34 ? 27 : 14;
        char body[600];
        _snprintf_s(body, _TRUNCATE, "%s%s%s", t.expect, s.note[0] ? "\n" : "", s.note);
        Text(dc, c.fmtSmall.Get(), body, D2D1::RectF(cell.left + 6, y, cell.right - 4, cell.bottom - 2), dim.Get());
    }
}

// ---- pages ------------------------------------------------------------------------------------------------------

void JsonString(FILE *f, const char *s)
{
    fputc('"', f);
    for (; *s; ++s)
    {
        if (*s == '"' || *s == '\\')
            fprintf(f, "\\%c", *s);
        else if (*s == '\n')
            fputs("\\n", f);
        else if ((unsigned char)*s < 0x20)
            fprintf(f, "\\u%04x", *s);
        else
            fputc(*s, f);
    }
    fputc('"', f);
}

void WriteLayout(const wchar_t *path, HRESULT hrCommit)
{
    FILE *f = nullptr;
    if (_wfopen_s(&f, path, L"wb") || !f)
        return;
    const Page &page = *g_pages[g_page];
    POINT o = g_c.screenOrigin;
    fprintf(f, "{\n  \"page\": %d,\n  \"name\": ", g_page + 1);
    JsonString(f, page.name);
    fprintf(f, ",\n  \"commit\": \"0x%08lX\",\n  \"still\": %s,\n  \"client\": [%ld, %ld, %d, %d],\n  \"system\": ",
            (unsigned long)hrCommit, g_c.still ? "true" : "false", o.x, o.y, c_clientW, c_clientH);
    JsonString(f, g_systemUtf8);
    fprintf(f, ",\n  \"cells\": [\n");
    for (int i = 0; i < page.count; ++i)
    {
        const Test &t = page.tests[i];
        D2D1_RECT_F cell, canvas;
        CellRect(page, i, &cell, &canvas);
        fprintf(f, "    {\"id\": ");
        JsonString(f, t.id);
        fprintf(f, ", \"title\": ");
        JsonString(f, t.title);
        fprintf(f, ", \"expect\": ");
        JsonString(f, t.expect);
        fprintf(f, ", \"dynamic\": %s, \"hr\": \"0x%08lX\", \"error\": ", IsDynamic(t) ? "true" : "false",
                (unsigned long)g_cells[i].hr);
        JsonString(f, g_cells[i].error);
        fprintf(f, ", \"note\": ");
        JsonString(f, g_cells[i].note);
        fprintf(f, ", \"canvas\": [%ld, %ld, %d, %d]}%s\n", o.x + (long)canvas.left, o.y + (long)canvas.top, c_canvas,
                c_canvas, i + 1 < page.count ? "," : "");
    }
    fprintf(f, "  ]\n}\n");
    fclose(f);
}

void ShowPage(int index)
{
    g_page = (index % c_cPages + c_cPages) % c_cPages;
    const Page &page = *g_pages[g_page];
    g_c.BeginPage();
    memset(g_cells, 0, sizeof(g_cells));

    // The chrome first (bottom), drawn once the cells are built and their results known.
    IDCompositionSurface *chrome = nullptr;
    HRESULT hrChrome = g_c.Surface(c_clientW, c_clientH, &chrome);
    if (SUCCEEDED(hrChrome))
        hrChrome = g_c.Visual(g_c.root.Get(), 0.0f, 0.0f, chrome);

    for (int i = 0; i < page.count && i < (int)(sizeof(g_cells) / sizeof(g_cells[0])); ++i)
    {
        const Test &t = page.tests[i];
        D2D1_RECT_F cell, canvas;
        CellRect(page, i, &cell, &canvas);
        g_c.cell = &g_cells[i];
        g_c.canvas = {(LONG)canvas.left, (LONG)canvas.top};
        V v = nullptr;
        HRESULT hr = g_c.Visual(g_c.root.Get(), canvas.left, canvas.top, nullptr, &v);
        if (SUCCEEDED(hr) && !Selected(t.id))
            g_c.Note("not built (--cells)");
        else if (SUCCEEDED(hr) && (t.flags & T_DEVICE3) && !g_c.dev3)
        {
            hr = E_NOINTERFACE;
            g_c.Fail(hr, "QueryInterface(IDCompositionDevice3)");
        }
        else if (SUCCEEDED(hr))
            hr = t.build(g_c, v);
        if (FAILED(hr) && !g_cells[i].error[0])
            g_c.Fail(hr, "the test");
        g_cells[i].hr = hr;
        g_c.cell = nullptr;
    }
    if (SUCCEEDED(hrChrome))
        g_c.Paint(chrome, {0, 0, c_clientW, c_clientH}, PaintChrome, &page);
    HRESULT hrCommit = g_c.desk->Commit();
    if (g_layoutPath)
        WriteLayout(g_layoutPath, hrCommit);
}

// The window's pixels on the screen, through GDI, as a 24-bit BMP.
bool CaptureBmp(const wchar_t *path)
{
    HDC screen = GetDC(nullptr), mem = CreateCompatibleDC(screen);
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = c_clientW, bi.bmiHeader.biHeight = c_clientH;
    bi.bmiHeader.biPlanes = 1, bi.bmiHeader.biBitCount = 24, bi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, bmp);
    BitBlt(mem, 0, 0, c_clientW, c_clientH, screen, g_c.screenOrigin.x, g_c.screenOrigin.y, SRCCOPY | CAPTUREBLT);
    GdiFlush();
    DWORD cbRow = (c_clientW * 3 + 3) & ~3u, cbBits = cbRow * c_clientH;
    BITMAPFILEHEADER fh = {0x4D42, (DWORD)(sizeof(fh) + sizeof(bi.bmiHeader) + cbBits), 0, 0,
                           (DWORD)(sizeof(fh) + sizeof(bi.bmiHeader))};
    FILE *f = nullptr;
    bool ok = !_wfopen_s(&f, path, L"wb") && f;
    if (ok)
    {
        fwrite(&fh, sizeof(fh), 1, f);
        fwrite(&bi.bmiHeader, sizeof(bi.bmiHeader), 1, f);
        fwrite(bits, cbBits, 1, f);
        fclose(f);
    }
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    return ok;
}

void WriteList(const wchar_t *path)
{
    FILE *f = nullptr;
    if (_wfopen_s(&f, path, L"wb") || !f)
        return;
    int total = 0;
    for (int p = 0; p < c_cPages; ++p)
    {
        fprintf(f, "%d %s: %s\n", p + 1, g_pages[p]->name, g_pages[p]->about);
        for (int i = 0; i < g_pages[p]->count; ++i, ++total)
            fprintf(f, "  %-28s %s\n", g_pages[p]->tests[i].id, g_pages[p]->tests[i].title);
    }
    fprintf(f, "%d tests\n", total);
    fclose(f);
}

// ---- the source window: GDI content for the thumbnail and CreateSurfaceFromHwnd -------------------------------------

LRESULT CALLBACK SourceProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH yellow = CreateSolidBrush(RGB(255, 220, 0)), navy = CreateSolidBrush(RGB(0, 0, 128));
        FillRect(dc, &rc, yellow);
        RECT bar = {0, 0, rc.right, 30};
        FillRect(dc, &bar, navy);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        DrawTextW(dc, L"GDI source", -1, &bar, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        SetTextColor(dc, RGB(0, 0, 0));
        RECT body = {0, 30, rc.right, rc.bottom};
        DrawTextW(dc, L"thumbnail", -1, &body, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DeleteObject(yellow);
        DeleteObject(navy);
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---- the window -------------------------------------------------------------------------------------------------

UINT_PTR const c_timerTick = 1, c_timerQuit = 2, c_timerCapture = 3, c_timerCaptureAll = 4;
const wchar_t *g_capturePath = nullptr, *g_captureDir = nullptr;
UINT g_delay = 3000;
unsigned g_tick = 0;

// --capture-all: the layout of page index goes to dir\page-NN.json.
void LayoutInCaptureDir(int index)
{
    static wchar_t path[MAX_PATH];
    _snwprintf_s(path, _TRUNCATE, L"%ls\\page-%02d.json", g_captureDir, index + 1);
    g_layoutPath = path;
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg)
    {
    case WM_KEYDOWN:
        switch (wp)
        {
        case VK_ESCAPE: DestroyWindow(hwnd); return 0;
        case VK_RIGHT: case VK_NEXT: ShowPage(g_page + 1); return 0;
        case VK_LEFT: case VK_PRIOR: ShowPage(g_page - 1); return 0;
        case VK_HOME: ShowPage(0); return 0;
        case VK_END: ShowPage(c_cPages - 1); return 0;
        case VK_F5: ShowPage(g_page); return 0;
        case '0': ShowPage(9); return 0;
        case VK_OEM_MINUS: ShowPage(10); return 0;
        }
        if (wp >= '1' && wp <= '9')
            ShowPage((int)(wp - '1'));
        return 0;
    case WM_LBUTTONDOWN:
    {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp);
        if (y < 27 || y >= c_headerH)
            return 0;
        if (x < c_tabsW)
            ShowPage(x * c_cPages / c_tabsW);
        else if (x < c_tabsW + c_buttonW)
            ShowWindow(hwnd, SW_MINIMIZE);
        else
            DestroyWindow(hwnd);
        return 0;
    }
    case WM_SIZE:
        // The GDI source window sits under this one and has no taskbar button: it hides while this one is minimized.
        if (g_c.hwndSource && !IsWindowVisible(g_c.hwndSource) != (wp == SIZE_MINIMIZED))
            ShowWindow(g_c.hwndSource, wp == SIZE_MINIMIZED ? SW_HIDE : SW_SHOWNOACTIVATE);
        return 0;
    case WM_TIMER:
        if (wp == c_timerTick && g_c.HasTicks())
        {
            g_c.Tick(++g_tick);
            g_c.desk->Commit();
        }
        else if (wp == c_timerQuit)
            DestroyWindow(hwnd);
        else if (wp == c_timerCapture)
        {
            KillTimer(hwnd, c_timerCapture);
            CaptureBmp(g_capturePath);
        }
        else if (wp == c_timerCaptureAll)
        {
            wchar_t path[MAX_PATH];
            _snwprintf_s(path, _TRUNCATE, L"%ls\\page-%02d.bmp", g_captureDir, g_page + 1);
            CaptureBmp(path);
            if (g_page + 1 >= c_cPages)
            {
                DestroyWindow(hwnd);
                return 0;
            }
            LayoutInCaptureDir(g_page + 1);
            ShowPage(g_page + 1);
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    SetProcessDPIAware();
    int startPage = 0, seconds = 0, x = 20, y = 16;
    bool still = false;
    for (int i = 1; i < __argc; ++i)
    {
        const wchar_t *a = __wargv[i], *next = i + 1 < __argc ? __wargv[i + 1] : nullptr;
        if (!wcscmp(a, L"--still"))
            still = true;
        else if (!next)
            break;
        else if (!wcscmp(a, L"--page"))
            startPage = _wtoi(__wargv[++i]) - 1;
        else if (!wcscmp(a, L"--seconds"))
            seconds = _wtoi(__wargv[++i]);
        else if (!wcscmp(a, L"--layout"))
            g_layoutPath = __wargv[++i];
        else if (!wcscmp(a, L"--capture"))
            g_capturePath = __wargv[++i];
        else if (!wcscmp(a, L"--capture-all"))
            g_captureDir = __wargv[++i];
        else if (!wcscmp(a, L"--delay"))
            g_delay = (UINT)_wtoi(__wargv[++i]);
        else if (!wcscmp(a, L"--cells"))
        {
            char list[1000];
            WideCharToMultiByte(CP_UTF8, 0, __wargv[++i], -1, list, sizeof(list), nullptr, nullptr);
            _snprintf_s(g_cellFilter, _TRUNCATE, ",%s,", list);
        }
        else if (!wcscmp(a, L"--at"))
            swscanf_s(__wargv[++i], L"%d,%d", &x, &y);
        else if (!wcscmp(a, L"--list"))
        {
            WriteList(__wargv[++i]);
            return 0;
        }
    }
    if (g_captureDir)
    {
        LayoutInCaptureDir(0);
        startPage = 0;
        still = true;
    }

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"dcompsuite";
    RegisterClassW(&wc);
    wc.lpfnWndProc = SourceProc;
    wc.lpszClassName = L"dcompsuite_source";
    RegisterClassW(&wc);

    // No redirection bitmap: everything in the window is DirectComposition's. Topmost, at a fixed place.
    HWND hwnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST, L"dcompsuite", L"dcompsuite", WS_POPUP, x, y,
                             c_clientW, c_clientH, nullptr, nullptr, instance, nullptr);
    // The GDI source window (no taskbar button), on the screen under the suite's topmost window: Windows 10 (19045)
    // shows nothing of a window off every monitor through CreateSurfaceFromHwnd or a thumbnail.
    g_c.hwndSource = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"dcompsuite_source", L"dcompsuite source",
                                     WS_POPUP, x + 400, y + 400, 200, 150, nullptr, nullptr, instance, nullptr);
    if (!hwnd)
        return 1;
    ShowWindow(g_c.hwndSource, SW_SHOWNOACTIVATE);
    UpdateWindow(g_c.hwndSource);
    g_c.screenOrigin = {x, y};
    HRESULT hr = g_c.Init(hwnd, still);
    if (FAILED(hr))
    {
        wchar_t m[128];
        _snwprintf_s(m, _TRUNCATE, L"The DirectComposition device failed: 0x%08lX", (unsigned long)hr);
        MessageBoxW(nullptr, m, L"dcompsuite", MB_ICONERROR);
        return 2;
    }
    DescribeSystem();
    ShowWindow(hwnd, SW_SHOW);
    ShowPage(startPage);

    SetTimer(hwnd, c_timerTick, 250, nullptr);
    if (seconds > 0)
        SetTimer(hwnd, c_timerQuit, seconds * 1000, nullptr);
    if (g_capturePath)
        SetTimer(hwnd, c_timerCapture, g_delay, nullptr);
    if (g_captureDir)
        SetTimer(hwnd, c_timerCaptureAll, g_delay, nullptr);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    g_c.EndPage();
    DestroyWindow(g_c.hwndSource);
    return 0;
}
