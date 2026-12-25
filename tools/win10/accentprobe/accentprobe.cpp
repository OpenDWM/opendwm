// accentprobe.exe (docs/accent-plan.md, steps 1 and 5; §9 for 19041): accent policies (WCA_ACCENT_POLICY, attribute
// 19) on 10240 and 19041-19045.
//
//   accentprobe list [-all] [-o <file>]
//       Every window whose composition info (user32 GetWindowCompositionInfo, 40 bytes on 10240; any process may read
//       it, win32kfull NtUserGetWindowCompositionInfo 0x1C021EE80) holds an accent at +8..+0x17: its process, class,
//       title, rectangle, z-band and policy, and the info's other bytes. -all lists every window. Reads what win32k
//       stores, so it works under any DWM. Walks the window handle table, not EnumWindows, which skips the immersive
//       bands (Start, the Action Center, and the taskbar while Start is open).
//
//   accentprobe demo [seconds] [-o <file>]
//       A striped backdrop and, over it, one window per case below, each with a black client (transparent where the
//       content's alpha counts), labelled on the backdrop. Captures of it under each DWM are compared cell by cell.
//       Topmost; closes after the given seconds (default 60).
//
// A 10240 and 19041 tool: Windows 7's win32k refuses attribute 19, and its composition info has no accent. 19041's info
// keeps 10240's 40 bytes and the accent at +8 (docs/win10-19041-plan.md §7 Q7). Standalone (static CRT).
//
// Build (from the repo root, in a VS x64 prompt):
//   cl /nologo /O2 /MT /W4 tools\win10\accentprobe\accentprobe.cpp /Fe:build\accentprobe\accentprobe.exe
//      /Fo:build\accentprobe\ user32.lib gdi32.lib

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

// Not in the SDK. As 10240's win32k reads them (win32kfull SetWindowCompositionAccentPolicy 0x1C00EF258).
struct ACCENT_POLICY
{
    DWORD state;      // 0 none, 1 opaque fill, 2 fill at the colour's alpha, 3 blur (docs/accent-plan.md §3);
                      // 19041: 4 acrylic, 5 host backdrop, 6 none (§9)
    DWORD flags;
    DWORD colour;     // 0xAABBGGRR
    DWORD animation;
};

struct WINDOWCOMPOSITIONATTRIBDATA
{
    DWORD attribute;
    void *pvData;
    SIZE_T cbData;
};

typedef BOOL(WINAPI *PFN_SetWindowCompositionAttribute)(HWND, WINDOWCOMPOSITIONATTRIBDATA *);
typedef BOOL(WINAPI *PFN_GetWindowCompositionInfo)(HWND, void *);
typedef BOOL(WINAPI *PFN_GetWindowBand)(HWND, DWORD *);

static const DWORD c_attributeAccentPolicy = 19;
static const UINT c_cbCompositionInfo = 40;     // 10240's WINDOWCOMPOSITIONINFO
static const UINT c_offsetAccent = 8;

static FILE *g_pOut;

// Output in UTF-8.
static void Print(const wchar_t *pszFormat, ...)
{
    wchar_t sz[2048];
    va_list args;
    va_start(args, pszFormat);
    _vsnwprintf_s(sz, _countof(sz), _TRUNCATE, pszFormat, args);
    va_end(args);
    char szUtf8[4096];
    int cb = WideCharToMultiByte(CP_UTF8, 0, sz, -1, szUtf8, sizeof(szUtf8), nullptr, nullptr);
    if (cb > 0)
    {
        fputs(szUtf8, g_pOut);
        fflush(g_pOut);
    }
}

// ---- list ----

struct ListState
{
    PFN_GetWindowCompositionInfo pfnGetInfo;
    PFN_GetWindowBand pfnGetBand;
    bool fAll;
    UINT cWindows;
    UINT cAccents;
    UINT cFailed;
};

static void ProcessImage(DWORD pid, wchar_t *pszImage, DWORD cch)
{
    wcscpy_s(pszImage, cch, L"?");
    HANDLE hProcess = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProcess)
        return;
    wchar_t szPath[MAX_PATH];
    DWORD cchPath = _countof(szPath);
    if (QueryFullProcessImageNameW(hProcess, 0, szPath, &cchPath))
    {
        const wchar_t *pszName = wcsrchr(szPath, L'\\');
        wcscpy_s(pszImage, cch, pszName ? pszName + 1 : szPath);
    }
    CloseHandle(hProcess);
}

static void ListWindow(ListState *pState, HWND hwnd)
{
    pState->cWindows++;

    BYTE info[c_cbCompositionInfo] = {};
    if (!pState->pfnGetInfo(hwnd, info))
    {
        pState->cFailed++;
        if (pState->fAll)
            Print(L"%p: GetWindowCompositionInfo failed, %lu\n", hwnd, GetLastError());
        return;
    }

    ACCENT_POLICY policy;
    memcpy(&policy, info + c_offsetAccent, sizeof(policy));
    bool fAccent = policy.state || policy.flags || policy.colour || policy.animation;
    if (fAccent)
        pState->cAccents++;
    if (!fAccent && !pState->fAll)
        return;

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    wchar_t szImage[MAX_PATH];
    ProcessImage(pid, szImage, _countof(szImage));
    wchar_t szClass[128] = L"";
    GetClassNameW(hwnd, szClass, _countof(szClass));
    wchar_t szTitle[64] = L"";
    GetWindowTextW(hwnd, szTitle, _countof(szTitle));
    RECT rc = {};
    GetWindowRect(hwnd, &rc);
    DWORD band = 0;
    if (!pState->pfnGetBand || !pState->pfnGetBand(hwnd, &band))
        band = (DWORD)-1;
    bool fTopLevel = GetAncestor(hwnd, GA_PARENT) == GetDesktopWindow();

    Print(L"%p pid %lu %s class \"%s\" title \"%s\" rect (%ld,%ld)-(%ld,%ld) %s %s band %ld\n", hwnd, pid, szImage,
          szClass, szTitle, rc.left, rc.top, rc.right, rc.bottom, IsWindowVisible(hwnd) ? L"visible" : L"hidden",
          fTopLevel ? L"top-level" : L"child", (long)band);
    Print(L"    accent state %lu flags 0x%lX colour 0x%08lX animation %lu\n", policy.state, policy.flags,
          policy.colour, policy.animation);
    wchar_t szHex[c_cbCompositionInfo * 3 + 1] = L"";
    for (UINT i = 0; i < c_cbCompositionInfo; i++)
        swprintf_s(szHex + 3 * i, 4, L"%02X%s", info[i], (i % 8 == 7) ? L"|" : L" ");
    Print(L"    info %s\n", szHex);
}

static int List(bool fAll)
{
    ListState state = {};
    state.pfnGetInfo = (PFN_GetWindowCompositionInfo)GetProcAddress(GetModuleHandleW(L"user32.dll"),
                                                                    "GetWindowCompositionInfo");
    state.pfnGetBand = (PFN_GetWindowBand)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetWindowBand");
    state.fAll = fAll;
    if (!state.pfnGetInfo)
    {
        Print(L"user32 has no GetWindowCompositionInfo\n");
        return 1;
    }
    SYSTEMTIME st;
    GetLocalTime(&st);
    Print(L"accentprobe list %04u-%02u-%02u %02u:%02u:%02u\n", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute,
          st.wSecond);
    // A handle whose upper word is 0xFFFF names the table entry whatever its uniqueness (10240 win32kbase ValidateHwndEx
    // 0x1C0033F10). For a top-level window GA_ROOT gives the handle in full.
    for (UINT index = 1; index <= 0xFFFF; index++)
    {
        HWND hwnd = (HWND)(LONG_PTR)(LONG)(0xFFFF0000 | index);
        if (!IsWindow(hwnd))
            continue;
        HWND hwndRoot = GetAncestor(hwnd, GA_ROOT);
        if (hwndRoot && ((ULONG_PTR)hwndRoot & 0xFFFF) == index)
            hwnd = hwndRoot;
        ListWindow(&state, hwnd);
    }
    Print(L"%u windows, %u with an accent, %u unreadable\n", state.cWindows, state.cAccents, state.cFailed);
    return 0;
}

// ---- demo ----

enum CellShape
{
    ShapeRect,
    ShapeEllipse,   // a window region (SetWindowRgn)
};

struct Cell
{
    const wchar_t *pszLabel;
    ACCENT_POLICY policy;
    CellShape shape;
};

// Red is 0xC02020 (AABBGGRR 0x..2020C0). docs/accent-plan.md §3 and §5 decision 5: the states, the colour fallback,
// the tint, the clip; then the flags the first pass leaves for later, and a cell without an accent. Cells 16 to 20 are
// 19041's states (§9), after the others so that cells 1 to 15 keep their places.
static const Cell c_rgCells[] =
{
    { L"1  s1 red",                 { 1, 0x000, 0xFF2020C0, 0 }, ShapeRect },
    { L"2  s2 red 50%",             { 2, 0x000, 0x802020C0, 0 }, ShapeRect },
    { L"3  s2 colour 0",            { 2, 0x000, 0x00000000, 0 }, ShapeRect },
    { L"4  s2 colour 0, f2",        { 2, 0x002, 0x00000000, 0 }, ShapeRect },
    { L"5  s3",                     { 3, 0x000, 0x00000000, 0 }, ShapeRect },
    { L"6  s3 f2 red 50%",          { 3, 0x002, 0x802020C0, 0 }, ShapeRect },
    { L"7  s3, region",             { 3, 0x000, 0x00000000, 0 }, ShapeEllipse },
    { L"8  s3 f10, region",         { 3, 0x010, 0x00000000, 0 }, ShapeEllipse },
    { L"9  s2 f12 black D9",        { 2, 0x012, 0xD9000000, 0 }, ShapeRect },  // the taskbar's, less flag 1 (global)
    { L"10 s2 white 25%",           { 2, 0x000, 0x40FFFFFF, 0 }, ShapeRect },
    { L"11 s1 f1E0 (shadows)",      { 1, 0x1E0, 0xFF2020C0, 0 }, ShapeRect },
    { L"12 s1 f800",                { 1, 0x800, 0xFF2020C0, 0 }, ShapeRect },
    { L"13 s3 f400",                { 3, 0x400, 0x00000000, 0 }, ShapeRect },
    { L"14 s3 f420",                { 3, 0x420, 0x00000000, 0 }, ShapeRect },
    { L"15 none",                   { 0, 0x000, 0x00000000, 0 }, ShapeRect },
    { L"16 s4 red 50%",             { 4, 0x000, 0x802020C0, 0 }, ShapeRect },
    { L"17 s4 colour 0",            { 4, 0x000, 0x00000000, 0 }, ShapeRect },
    { L"18 s4 f12 black 80",        { 4, 0x012, 0x80000000, 0 }, ShapeRect },  // the taskbar's form, less flag 1
    { L"19 s5",                     { 5, 0x000, 0x00000000, 0 }, ShapeRect },
    { L"20 s6",                     { 6, 0x000, 0x802020C0, 0 }, ShapeRect },
};

static const int c_cColumns = 5;
static const int c_cxCell = 200;
static const int c_cyCell = 120;
static const int c_cxGap = 24;
static const int c_cyLabel = 26;
static const int c_xOrigin = 40;
static const int c_yOrigin = 40;

static int Rows()
{
    return (_countof(c_rgCells) + c_cColumns - 1) / c_cColumns;
}

// The cell's rectangle in backdrop coordinates; its label sits under it.
static RECT CellRect(UINT i)
{
    int column = (int)i % c_cColumns;
    int row = (int)i / c_cColumns;
    RECT rc;
    rc.left = c_cxGap + column * (c_cxCell + c_cxGap);
    rc.top = c_cxGap + row * (c_cyCell + c_cyLabel + c_cxGap);
    rc.right = rc.left + c_cxCell;
    rc.bottom = rc.top + c_cyCell;
    return rc;
}

// Stripes of six colours with white lines across: detail a blur visibly smears.
static void PaintBackdrop(HWND hwnd, HDC hdc)
{
    static const COLORREF c_rgStripes[] = { RGB(230, 40, 40), RGB(250, 220, 30), RGB(40, 180, 60), RGB(30, 160, 230),
                                            RGB(120, 60, 200), RGB(20, 20, 20) };
    RECT rcClient;
    GetClientRect(hwnd, &rcClient);
    for (int x = 0, i = 0; x < rcClient.right; x += 6, i++)
    {
        HBRUSH hBrush = CreateSolidBrush(c_rgStripes[i % _countof(c_rgStripes)]);
        RECT rc = { x, 0, x + 6, rcClient.bottom };
        FillRect(hdc, &rc, hBrush);
        DeleteObject(hBrush);
    }
    for (int y = 0; y < rcClient.bottom; y += 20)
    {
        RECT rc = { 0, y, rcClient.right, y + 2 };
        FillRect(hdc, &rc, (HBRUSH)GetStockObject(WHITE_BRUSH));
    }

    HFONT hFont = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, 0, 0, L"Segoe UI");
    HGDIOBJ hOld = SelectObject(hdc, hFont);
    SetBkMode(hdc, TRANSPARENT);
    for (UINT i = 0; i < _countof(c_rgCells); i++)
    {
        RECT rcCell = CellRect(i);
        RECT rcLabel = { rcCell.left, rcCell.bottom + 2, rcCell.right, rcCell.bottom + c_cyLabel };
        FillRect(hdc, &rcLabel, (HBRUSH)GetStockObject(WHITE_BRUSH));
        SetTextColor(hdc, RGB(0, 0, 0));
        DrawTextW(hdc, c_rgCells[i].pszLabel, -1, &rcLabel, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
    }
    SelectObject(hdc, hOld);
    DeleteObject(hFont);
}

static LRESULT CALLBACK BackdropProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        PaintBackdrop(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_TIMER:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// Black: transparent where the window's content alpha counts (any accent state but 0).
static LRESULT CALLBACK CellProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_PAINT)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        FillRect(hdc, &ps.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static int Demo(UINT cSeconds)
{
    PFN_SetWindowCompositionAttribute pfnSet = (PFN_SetWindowCompositionAttribute)GetProcAddress(
        GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute");
    if (!pfnSet)
    {
        Print(L"user32 has no SetWindowCompositionAttribute\n");
        return 1;
    }

    HINSTANCE hInstance = GetModuleHandleW(nullptr);
    WNDCLASSW wc = {};
    wc.lpfnWndProc = BackdropProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));  // IDC_ARROW
    wc.lpszClassName = L"AccentProbeBackdrop";
    RegisterClassW(&wc);
    wc.lpfnWndProc = CellProc;
    wc.lpszClassName = L"AccentProbeCell";
    RegisterClassW(&wc);

    int cx = c_cColumns * (c_cxCell + c_cxGap) + c_cxGap;
    int cy = Rows() * (c_cyCell + c_cyLabel + c_cxGap) + c_cxGap;
    HWND hwndBackdrop = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"AccentProbeBackdrop", L"accentprobe",
                                        WS_POPUP, c_xOrigin, c_yOrigin, cx, cy, nullptr, nullptr, hInstance, nullptr);
    if (!hwndBackdrop)
    {
        Print(L"backdrop: %lu\n", GetLastError());
        return 1;
    }
    ShowWindow(hwndBackdrop, SW_SHOWNOACTIVATE);
    UpdateWindow(hwndBackdrop);
    Print(L"backdrop %p at (%d,%d) %dx%d\n", hwndBackdrop, c_xOrigin, c_yOrigin, cx, cy);

    int cFailed = 0;
    for (UINT i = 0; i < _countof(c_rgCells); i++)
    {
        const Cell &cell = c_rgCells[i];
        RECT rc = CellRect(i);
        OffsetRect(&rc, c_xOrigin, c_yOrigin);
        HWND hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, L"AccentProbeCell",
                                    cell.pszLabel, WS_POPUP, rc.left, rc.top, rc.right - rc.left,
                                    rc.bottom - rc.top, hwndBackdrop, nullptr, hInstance, nullptr);
        if (!hwnd)
        {
            Print(L"cell %u: CreateWindowEx %lu\n", i + 1, GetLastError());
            cFailed++;
            continue;
        }
        if (cell.shape == ShapeEllipse)
            SetWindowRgn(hwnd, CreateEllipticRgn(0, 0, rc.right - rc.left, rc.bottom - rc.top), FALSE);

        BOOL fSet = TRUE;
        DWORD error = 0;
        if (cell.policy.state || cell.policy.flags || cell.policy.colour || cell.policy.animation)
        {
            ACCENT_POLICY policy = cell.policy;
            WINDOWCOMPOSITIONATTRIBDATA data = { c_attributeAccentPolicy, &policy, sizeof(policy) };
            fSet = pfnSet(hwnd, &data);
            error = fSet ? 0 : GetLastError();
            if (!fSet)
                cFailed++;
        }
        ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        UpdateWindow(hwnd);
        Print(L"cell \"%s\" %p (%ld,%ld)-(%ld,%ld) state %lu flags 0x%lX colour 0x%08lX: %s %lu\n", cell.pszLabel, hwnd,
              rc.left, rc.top, rc.right, rc.bottom, cell.policy.state, cell.policy.flags, cell.policy.colour,
              fSet ? L"set" : L"FAILED", error);
    }

    // Above any topmost window already there (its owned cells come along).
    SetWindowPos(hwndBackdrop, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetTimer(hwndBackdrop, 1, cSeconds * 1000, nullptr);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    Print(L"demo done\n");
    return cFailed ? 1 : 0;
}

static void Usage()
{
    Print(L"accentprobe list [-all] [-o <file>]\naccentprobe demo [seconds] [-o <file>]\n");
}

int wmain(int argc, wchar_t **argv)
{
    g_pOut = stdout;
    const wchar_t *pszMode = argc > 1 ? argv[1] : L"";
    bool fAll = false;
    UINT cSeconds = 60;
    for (int i = 2; i < argc; i++)
    {
        if (!wcscmp(argv[i], L"-o") && i + 1 < argc)
        {
            FILE *pFile = nullptr;
            if (_wfopen_s(&pFile, argv[++i], L"wb") || !pFile)
            {
                fwprintf(stderr, L"cannot write %s\n", argv[i]);
                return 2;
            }
            g_pOut = pFile;
        }
        else if (!wcscmp(argv[i], L"-all"))
        {
            fAll = true;
        }
        else if (iswdigit(argv[i][0]))
        {
            cSeconds = (UINT)_wtoi(argv[i]);
        }
        else
        {
            Usage();
            return 2;
        }
    }

    int result;
    if (!wcscmp(pszMode, L"list"))
        result = List(fAll);
    else if (!wcscmp(pszMode, L"demo"))
        result = Demo(cSeconds);
    else
    {
        Usage();
        result = 2;
    }
    if (g_pOut != stdout)
        fclose(g_pOut);
    return result;
}
