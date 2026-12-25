// The VM side of layers 6 and 7: a window that hangs, what to do to it, and what to look at. Run in the guest's interactive session;
// report lines go to C:\dwm_test\ghost.txt, so that two runs can be compared with diff. HWNDs and pids are left out of the report.
//   dwmghost hang <title> <ms> [mode]   a window that pumps for a second, sleeps <ms> on its thread, then pumps for 4 seconds.
//                                       Mode 1: a second window on another thread of the process, which keeps pumping (a sibling).
//                                       Mode 2: an unowned top-level window with an owned dialog-like popup on the same thread.
//   dwmghost click <title>              a real left click at the middle of the window with that title
//   dwmghost key                        a real key press
//   dwmghost list                       reports the Ghost windows, the windows this tool made, and windows with a Ghost owner
//   dwmghost close <title>              WM_CLOSE to the ghost of that title
//   dwmghost press <text>               BM_CLICK on a button with that text, in any top-level window
//   dwmghost count                      reports the number of Ghost windows, and dwm.exe's handles and GDI and USER objects
//   dwmghost dialogs                    reports dwm.exe's top-level windows
//   dwmghost tdclick <id>               TDM_CLICK_BUTTON to dwm.exe's task dialog
//   dwmghost tray <wparam> <lparam>     WM_USER to dwm.exe's notification window, as the shell sends for an icon
//   dwmghost cycles <n>                 hang and recover n times, reporting dwm.exe's counts
//   dwmghost crash <title> <ms>         a window that pumps <ms>, then dereferences null: WER's crash path
//   dwmghost desktop <name> <ms>        runs a hung window on a new desktop, switched to, and reports the ghost there
//   dwmghost inject <rva> <type> <arg>  (elevated) calls OnTriggeredInfoNotification in dwm.exe with a MIL_MESSAGE
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>
#include <commctrl.h>
#include <share.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "advapi32.lib")
// Build with /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup: a console window would cover the window under test.

static FILE *s_pf;

#define REPORT(...) do { fprintf(s_pf, __VA_ARGS__); fputc('\n', s_pf); fflush(s_pf); } while (0)

static DWORD s_dwMode;

static LRESULT CALLBACK WndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_PAINT)
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rc;
        GetClientRect(hWnd, &rc);
        FillRect(hdc, &rc, (HBRUSH)GetStockObject(GRAY_BRUSH));
        DrawTextW(hdc, L"dwmghost", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        EndPaint(hWnd, &ps);
        return 0;
    }
    return DefWindowProcW(hWnd, uMsg, wParam, lParam);
}

static int s_cGhosts;

static bool IsGhost(HWND hWnd)
{
    WCHAR sz[64];
    return GetClassNameW(hWnd, sz, 64) && wcscmp(sz, L"Ghost") == 0;
}

static BOOL CALLBACK CountProc(HWND hWnd, LPARAM)
{
    if (IsGhost(hWnd))
        ++s_cGhosts;
    return TRUE;
}

static void Pump(DWORD dwMs)
{
    DWORD dwEnd = GetTickCount() + dwMs;
    while ((int)(dwEnd - GetTickCount()) > 0)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
    }
}

static HWND MakeWindow(const WCHAR *pszTitle, int x, HWND hWndOwner = nullptr)
{
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"dwmghosttest";
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&wc);
    return CreateWindowExW(0, L"dwmghosttest", pszTitle, (hWndOwner ? WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU : WS_OVERLAPPEDWINDOW) | WS_VISIBLE, x, 100, 320, 240, hWndOwner, nullptr, wc.hInstance, nullptr);
}

static DWORD WINAPI SiblingThread(void *pv)
{
    WCHAR sz[64];
    swprintf_s(sz, L"%s sibling", (const WCHAR *)pv);
    MakeWindow(sz, 480);
    Pump(120000);
    return 0;
}

static void Hang(const WCHAR *pszTitle, DWORD dwMs, DWORD dwMode)
{
    HWND hWnd = MakeWindow(pszTitle, 100);
    if (dwMode == 1)
        CreateThread(nullptr, 0, SiblingThread, (void *)pszTitle, 0, nullptr);
    if (dwMode == 2)
    {
        WCHAR sz[64];
        swprintf_s(sz, L"%s owned", pszTitle);
        MakeWindow(sz, 480, hWnd);
    }
    Pump(1000);
    Sleep(dwMs);
    Pump(4000);
}

static void Crash(const WCHAR *pszTitle, DWORD dwMs)
{
    MakeWindow(pszTitle, 100);
    Pump(dwMs);
    *(volatile int *)nullptr = 1;
}

static void Count();

static void Click(const WCHAR *pszTitle)
{
    HWND hWnd = FindWindowW(nullptr, pszTitle);
    if (!hWnd)
    {
        REPORT("click: no window [%ls]", pszTitle);
        return;
    }
    RECT rc;
    GetWindowRect(hWnd, &rc);
    SetCursorPos((rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2);
    Sleep(100);
    INPUT rg[2] = {};
    rg[0].type = rg[1].type = INPUT_MOUSE;
    rg[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    rg[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, rg, sizeof(INPUT));
}

static void Key()
{
    INPUT rg[2] = {};
    rg[0].type = rg[1].type = INPUT_KEYBOARD;
    rg[0].ki.wVk = rg[1].ki.wVk = VK_SPACE;
    rg[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, rg, sizeof(INPUT));
}

static HANDLE s_hHangStarts;

static DWORD WINAPI CycleThread(void *pv)
{
    HWND hWnd = MakeWindow(L"dwmghost cycle", 100);
    *static_cast<HWND *>(pv) = hWnd;
    for (;;)
    {
        Pump(1500);
        SetEvent(s_hHangStarts);
        Sleep(8000);
    }
}

// Hang and recover, n times, with a ghost each time: the window's thread sleeps, this one clicks. Reports dwm.exe's counts every ten.
static void Cycles(int cCycles)
{
    HWND hWnd = nullptr;
    s_hHangStarts = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    CreateThread(nullptr, 0, CycleThread, &hWnd, 0, nullptr);
    int cGhosts = 0;
    for (int i = 0; i < cCycles; ++i)
    {
        WaitForSingleObject(s_hHangStarts, INFINITE);
        Sleep(6200);
        Click(L"dwmghost cycle");
        Sleep(1000);
        s_cGhosts = 0;
        EnumWindows(CountProc, 0);
        cGhosts += s_cGhosts;
        if (i % 10 == 0)
            Count();
    }
    REPORT("cycles %d, with a ghost %d", cCycles, cGhosts);
    Count();
}

static bool ProcessName(DWORD dwPid, WCHAR *psz, DWORD cch)
{
    psz[0] = 0;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, dwPid);
    if (!h)
        return false;
    WCHAR szPath[MAX_PATH];
    DWORD c = MAX_PATH;
    bool f = QueryFullProcessImageNameW(h, 0, szPath, &c) != 0;
    CloseHandle(h);
    if (f)
    {
        const WCHAR *pszName = wcsrchr(szPath, L'\\');
        wcscpy_s(psz, cch, pszName ? pszName + 1 : szPath);
    }
    return f;
}

static BOOL CALLBACK ListProc(HWND hWnd, LPARAM)
{
    if (!IsWindowVisible(hWnd))
        return TRUE;
    WCHAR szClass[64], szTitle[128], szProcess[64];
    GetClassNameW(hWnd, szClass, 64);
    GetWindowTextW(hWnd, szTitle, 128);
    DWORD dwPid = 0;
    GetWindowThreadProcessId(hWnd, &dwPid);
    ProcessName(dwPid, szProcess, 64);
    HWND hOwner = GetWindow(hWnd, GW_OWNER);
    bool fOwnedByGhost = hOwner && IsGhost(hOwner);
    if (wcscmp(szClass, L"Ghost") != 0 && wcscmp(szClass, L"dwmghosttest") != 0 && !fOwnedByGhost)
        return TRUE;
    RECT rc;
    GetWindowRect(hWnd, &rc);
    REPORT("window [%ls] [%ls] %ls %ld,%ld,%ld,%ld style=0x%08X ex=0x%08X ghostowner=%d hung=%d", szClass, szTitle, szProcess, rc.left, rc.top, rc.right, rc.bottom,
           (DWORD)GetWindowLongPtrW(hWnd, GWL_STYLE), (DWORD)GetWindowLongPtrW(hWnd, GWL_EXSTYLE), fOwnedByGhost, IsHungAppWindow(hWnd));
    return TRUE;
}

static BOOL CALLBACK CloseProc(HWND hWnd, LPARAM lParam)
{
    WCHAR szTitle[128];
    GetWindowTextW(hWnd, szTitle, 128);
    if (IsGhost(hWnd) && wcsncmp(szTitle, (const WCHAR *)lParam, wcslen((const WCHAR *)lParam)) == 0)
    {
        REPORT("close [%ls]", szTitle);
        PostMessageW(hWnd, WM_CLOSE, 0, 0);
        return FALSE;
    }
    return TRUE;
}

static BOOL CALLBACK PressChildProc(HWND hWnd, LPARAM lParam)
{
    WCHAR szClass[32], szText[128];
    GetClassNameW(hWnd, szClass, 32);
    GetWindowTextW(hWnd, szText, 128);
    if (wcscmp(szClass, L"Button") == 0 && wcsstr(szText, (const WCHAR *)lParam))
    {
        REPORT("press [%ls]", szText);
        PostMessageW(hWnd, BM_CLICK, 0, 0);
        return FALSE;
    }
    return TRUE;
}

static BOOL CALLBACK PressProc(HWND hWnd, LPARAM lParam)
{
    return EnumChildWindows(hWnd, PressChildProc, lParam), TRUE;
}

static DWORD DwmPid()
{
    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry = {sizeof(entry)};
    DWORD dwPid = 0;
    for (BOOL f = Process32FirstW(hSnap, &entry); f; f = Process32NextW(hSnap, &entry))
    {
        if (_wcsicmp(entry.szExeFile, L"dwm.exe") == 0)
            dwPid = entry.th32ProcessID;
    }
    CloseHandle(hSnap);
    return dwPid;
}

static void Count()
{
    s_cGhosts = 0;
    EnumWindows(CountProc, 0);
    HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE, DwmPid());
    DWORD cHandles = 0;
    if (h)
        GetProcessHandleCount(h, &cHandles);
    fprintf(s_pf, "ghosts=%d handles=%u gdi=%u user=%u\n", s_cGhosts, cHandles, h ? GetGuiResources(h, GR_GDIOBJECTS) : 0, h ? GetGuiResources(h, GR_USEROBJECTS) : 0);
    fflush(s_pf);
    if (h)
        CloseHandle(h);
}

static BOOL CALLBACK DialogsProc(HWND hWnd, LPARAM lParam)
{
    DWORD dwPid = 0;
    GetWindowThreadProcessId(hWnd, &dwPid);
    if (dwPid != (DWORD)lParam)
        return TRUE;
    WCHAR szClass[64], szTitle[128];
    GetClassNameW(hWnd, szClass, 64);
    GetWindowTextW(hWnd, szTitle, 128);
    RECT rc;
    GetWindowRect(hWnd, &rc);
    REPORT("dwm window [%ls] [%ls] visible=%d %ldx%ld", szClass, szTitle, IsWindowVisible(hWnd), rc.right - rc.left, rc.bottom - rc.top);
    return TRUE;
}

static HWND s_hFound;

static BOOL CALLBACK FindDialogProc(HWND hWnd, LPARAM lParam)
{
    DWORD dwPid = 0;
    GetWindowThreadProcessId(hWnd, &dwPid);
    WCHAR szClass[64];
    GetClassNameW(hWnd, szClass, 64);
    if (dwPid == (DWORD)lParam && wcscmp(szClass, L"#32770") == 0 && IsWindowVisible(hWnd))
    {
        s_hFound = hWnd;
        return FALSE;
    }
    return TRUE;
}

static void TdClick(int nButton)
{
    s_hFound = nullptr;
    EnumWindows(FindDialogProc, DwmPid());
    REPORT("task dialog %d, click %d", s_hFound != nullptr, nButton);
    if (s_hFound)
        PostMessageW(s_hFound, WM_USER + 102, nButton, 0);     // TDM_CLICK_BUTTON
}

static void Tray(WPARAM wParam, LPARAM lParam)
{
    HWND hWnd = FindWindowW(L"Dwm", nullptr);
    REPORT("tray %d %Iu %Id", hWnd != nullptr, wParam, lParam);
    if (hWnd)
        PostMessageW(hWnd, WM_USER, wParam, lParam);
}

static void Inject(DWORD dwRva, DWORD dwType, DWORD dwArg)
{
    HANDLE hToken;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &hToken))
    {
        TOKEN_PRIVILEGES tp = {1};
        LookupPrivilegeValueW(nullptr, L"SeDebugPrivilege", &tp.Privileges[0].Luid);
        tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
        AdjustTokenPrivileges(hToken, FALSE, &tp, 0, nullptr, nullptr);
        CloseHandle(hToken);
    }

    DWORD dwPid = DwmPid();
    HANDLE hProcess = OpenProcess(PROCESS_ALL_ACCESS, FALSE, dwPid);
    if (!hProcess)
    {
        REPORT("inject: cannot open dwm.exe: %u", GetLastError());
        return;
    }
    HMODULE hModule;
    DWORD cb;
    EnumProcessModules(hProcess, &hModule, sizeof(hModule), &cb);
    DWORD rgMessage[15] = {dwType, 0, dwArg};     // MIL_MESSAGE, 60 bytes: the argument is at +8
    void *pv = VirtualAllocEx(hProcess, nullptr, sizeof(rgMessage), MEM_COMMIT, PAGE_READWRITE);
    WriteProcessMemory(hProcess, pv, rgMessage, sizeof(rgMessage), nullptr);
    HANDLE hThread = CreateRemoteThread(hProcess, nullptr, 0, (LPTHREAD_START_ROUTINE)((BYTE *)hModule + dwRva), pv, 0, nullptr);
    if (hThread)
    {
        WaitForSingleObject(hThread, 10000);
        DWORD dwExit = 0;
        GetExitCodeThread(hThread, &dwExit);
        REPORT("inject type %u arg %u -> 0x%X", dwType, dwArg, dwExit);
        CloseHandle(hThread);
    }
    else
    {
        REPORT("inject: no thread: %u", GetLastError());
    }
    CloseHandle(hProcess);
}

static void OnDesktop(const WCHAR *pszName, DWORD dwMs)
{
    HDESK hOld = GetThreadDesktop(GetCurrentThreadId());
    HDESK hDesk = CreateDesktopW(pszName, nullptr, nullptr, 0, GENERIC_ALL, nullptr);
    if (!hDesk)
    {
        REPORT("no desktop: %u", GetLastError());
        return;
    }
    SetThreadDesktop(hDesk);
    SwitchDesktop(hDesk);
    HWND hWnd = MakeWindow(L"dwmghost desktop", 100);
    Pump(1000);

    WCHAR szPath[MAX_PATH], szCommand[MAX_PATH + 64], szDesktop[64];
    GetModuleFileNameW(nullptr, szPath, MAX_PATH);
    swprintf_s(szCommand, L"\"%s\" click \"dwmghost desktop\"", szPath);
    wcscpy_s(szDesktop, pszName);
    STARTUPINFOW si = {sizeof(si)};
    si.lpDesktop = szDesktop;
    PROCESS_INFORMATION pi;

    // The helper clicks after the five seconds that make this thread hung.
    swprintf_s(szCommand, L"\"%s\" deskclick \"dwmghost desktop\"", szPath);
    CreateProcessW(nullptr, szCommand, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi);
    Sleep(dwMs);
    WaitForSingleObject(pi.hProcess, 5000);
    Pump(1000);
    DestroyWindow(hWnd);
    SwitchDesktop(hOld);
    SetThreadDesktop(hOld);
    CloseDesktop(hDesk);
}

int wmain(int argc, wchar_t **argv)
{
    s_pf = _wfsopen(L"C:\\dwm_test\\ghost.txt", L"a", _SH_DENYNO);    // a hanging instance has it open too
    if (!s_pf || argc < 2)
        return 2;
    if (wcscmp(argv[1], L"hang") == 0 && argc >= 4)
        Hang(argv[2], _wtoi(argv[3]), argc > 4 ? _wtoi(argv[4]) : 0);
    else if (wcscmp(argv[1], L"cycles") == 0 && argc >= 3)
        Cycles(_wtoi(argv[2]));
    else if (wcscmp(argv[1], L"crash") == 0 && argc >= 4)
        Crash(argv[2], _wtoi(argv[3]));
    else if (wcscmp(argv[1], L"click") == 0 && argc >= 3)
        Click(argv[2]);
    else if (wcscmp(argv[1], L"key") == 0)
        Key();
    else if (wcscmp(argv[1], L"list") == 0)
    {
        REPORT("--- list");
        EnumWindows(ListProc, 0);
    }
    else if (wcscmp(argv[1], L"close") == 0 && argc >= 3)
        EnumWindows(CloseProc, (LPARAM)argv[2]);
    else if (wcscmp(argv[1], L"press") == 0 && argc >= 3)
        EnumWindows(PressProc, (LPARAM)argv[2]);
    else if (wcscmp(argv[1], L"count") == 0)
        Count();
    else if (wcscmp(argv[1], L"dialogs") == 0)
    {
        REPORT("--- dialogs");
        EnumWindows(DialogsProc, DwmPid());
    }
    else if (wcscmp(argv[1], L"tdclick") == 0 && argc >= 3)
        TdClick(_wtoi(argv[2]));
    else if (wcscmp(argv[1], L"tray") == 0 && argc >= 4)
        Tray(_wtoi(argv[2]), _wtoi(argv[3]));
    else if (wcscmp(argv[1], L"inject") == 0 && argc >= 5)
        Inject(wcstoul(argv[2], nullptr, 16), _wtoi(argv[3]), _wtoi(argv[4]));
    else if (wcscmp(argv[1], L"desktop") == 0 && argc >= 4)
        OnDesktop(argv[2], _wtoi(argv[3]));
    else if (wcscmp(argv[1], L"deskclick") == 0 && argc >= 3)
    {
        Sleep(7000);
        Click(argv[2]);
        Sleep(1500);
        REPORT("--- desktop");
        EnumDesktopWindows(GetThreadDesktop(GetCurrentThreadId()), ListProc, 0);
    }
    fclose(s_pf);
    return 0;
}
