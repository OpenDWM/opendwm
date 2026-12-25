// Layer 9's driver of SnapshotWindow (0x8000000A) in the guest: dwmsnap.exe <tag>. Shows a window with a fixed pattern at a few places,
// makes it the foreground window, presses Alt+PrintScreen (win32k's xxxSnapWindow sends the message under composition), and writes
// what the clipboard then holds as C:\dwm_test\snap\<tag>_<n>.bmp, with a line per case in C:\dwm_test\snap\<tag>.txt: the clipboard's
// sequence number before and after, the formats, and the bitmap's size. A case whose sequence number does not move put nothing there.
// Built by build_dwmsnap.cmd, static CRT. Run it in the user's session (vmrun runProgramInGuest -interactive).

#include <windows.h>
#include <stdio.h>

namespace
{
    const wchar_t c_szClass[] = L"DwmSnapProbe";
    FILE *s_pLog;

    LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM w, LPARAM l)
    {
        if (msg == WM_PAINT)
        {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            // Bands of colour and a grid, so a shifted or flipped image shows.
            for (int y = 0; y < rc.bottom; y += 16)
            {
                for (int x = 0; x < rc.right; x += 16)
                {
                    RECT rcCell = {x, y, x + 16, y + 16};
                    HBRUSH hbr = CreateSolidBrush(RGB((x * 3) & 0xFF, (y * 5) & 0xFF, ((x + y) * 7) & 0xFF));
                    FillRect(hdc, &rcCell, hbr);
                    DeleteObject(hbr);
                }
            }
            SetBkMode(hdc, TRANSPARENT);
            TextOutW(hdc, 10, 10, L"dwmsnap 0x8000000A", 18);
            EndPaint(hwnd, &ps);
            return 0;
        }
        return DefWindowProcW(hwnd, msg, w, l);
    }

    void PressAltPrintScreen()
    {
        INPUT rg[4] = {};
        for (INPUT &input : rg)
            input.type = INPUT_KEYBOARD;
        rg[0].ki.wVk = VK_MENU;
        rg[1].ki.wVk = VK_SNAPSHOT;
        rg[2].ki.wVk = VK_SNAPSHOT;
        rg[2].ki.dwFlags = KEYEVENTF_KEYUP;
        rg[3].ki.wVk = VK_MENU;
        rg[3].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(4, rg, sizeof(INPUT));
    }

    void Pump(DWORD dwMs)
    {
        const DWORD dwEnd = GetTickCount() + dwMs;
        while (static_cast<int>(dwEnd - GetTickCount()) > 0)
        {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            Sleep(10);
        }
    }

    // The clipboard's CF_DIB, which user32 makes from the CF_BITMAP dwmredir put there, as a .bmp file.
    void SaveClipboard(const wchar_t *pszTag, int iCase, DWORD dwSeqBefore)
    {
        const DWORD dwSeq = GetClipboardSequenceNumber();
        fprintf(s_pLog, "case %d: seq %lu -> %lu", iCase, dwSeqBefore, dwSeq);
        if (!OpenClipboard(nullptr))
        {
            fprintf(s_pLog, ", OpenClipboard failed %lu\n", GetLastError());
            return;
        }
        fprintf(s_pLog, ", bitmap %d, dib %d", IsClipboardFormatAvailable(CF_BITMAP), IsClipboardFormatAvailable(CF_DIB));
        HANDLE h = GetClipboardData(CF_DIB);
        if (h)
        {
            const BITMAPINFOHEADER *pHeader = static_cast<const BITMAPINFOHEADER *>(GlobalLock(h));
            const SIZE_T cb = GlobalSize(h);
            fprintf(s_pLog, ", %ld x %ld, %u bpp, compression %lu, %Iu bytes", pHeader->biWidth, pHeader->biHeight, pHeader->biBitCount,
                    pHeader->biCompression, cb);
            DWORD cbColors = pHeader->biClrUsed * 4;
            if (pHeader->biCompression == BI_BITFIELDS)
                cbColors = 12;
            BITMAPFILEHEADER file = {};
            file.bfType = 0x4D42;
            file.bfSize = static_cast<DWORD>(sizeof(file) + cb);
            file.bfOffBits = sizeof(file) + pHeader->biSize + cbColors;
            wchar_t szPath[MAX_PATH];
            swprintf_s(szPath, L"C:\\dwm_test\\snap\\%s_%d.bmp", pszTag, iCase);
            FILE *pFile = nullptr;
            if (_wfopen_s(&pFile, szPath, L"wb") == 0)
            {
                fwrite(&file, sizeof(file), 1, pFile);
                fwrite(pHeader, cb, 1, pFile);
                fclose(pFile);
            }
            GlobalUnlock(h);
        }
        fprintf(s_pLog, "\n");
        CloseClipboard();
    }
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR pszCmdLine, int)
{
    // vmrun quotes each argument, and the raw command line keeps the quotes.
    wchar_t szTag[64] = L"";
    for (size_t i = 0, c = 0; pszCmdLine && pszCmdLine[i] && c + 1 < ARRAYSIZE(szTag); ++i)
    {
        if (pszCmdLine[i] != L'"' && pszCmdLine[i] != L' ')
            szTag[c++] = pszCmdLine[i];
    }
    const wchar_t *pszTag = *szTag ? szTag : L"run";
    CreateDirectoryW(L"C:\\dwm_test\\snap", nullptr);
    wchar_t szLog[MAX_PATH];
    swprintf_s(szLog, L"C:\\dwm_test\\snap\\%s.txt", pszTag);
    const errno_t err = _wfopen_s(&s_pLog, szLog, L"w");
    if (err != 0)
        return 100 + err;

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = c_szClass;
    RegisterClassW(&wc);

    const int cxScreen = GetSystemMetrics(SM_CXSCREEN);
    const int cyScreen = GetSystemMetrics(SM_CYSCREEN);
    fprintf(s_pLog, "screen %d x %d, virtual %d %d %d %d\n", cxScreen, cyScreen, GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
            GetSystemMetrics(SM_CXVIRTUALSCREEN), GetSystemMetrics(SM_CYVIRTUALSCREEN));

    struct Case
    {
        int x, y, cx, cy;
        DWORD dwStyle;
    };
    const Case c_rgCases[] = {
        {100, 100, 400, 300, WS_OVERLAPPEDWINDOW},          // on screen, glass frame
        {-150, -100, 400, 300, WS_OVERLAPPEDWINDOW},        // across the top left: clipped to the screen
        {cxScreen - 200, cyScreen - 150, 400, 300, WS_OVERLAPPEDWINDOW},   // across the bottom right
        {200, 150, 333, 211, WS_POPUP | WS_BORDER},          // no frame, odd size
        {150, 120, 500, 360, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU},     // a dialog-like frame
    };

    for (int i = 0; i < ARRAYSIZE(c_rgCases); ++i)
    {
        const Case &c = c_rgCases[i];
        HWND hwnd = CreateWindowExW(0, c_szClass, L"dwmsnap", c.dwStyle, c.x, c.y, c.cx, c.cy, nullptr, nullptr, hInstance, nullptr);
        ShowWindow(hwnd, SW_SHOWNORMAL);
        // A key press first lifts the foreground lock, which can keep the first window behind another. Shift, as Alt alone would
        // put the window in its menu loop.
        INPUT rgAlt[2] = {};
        rgAlt[0].type = rgAlt[1].type = INPUT_KEYBOARD;
        rgAlt[0].ki.wVk = rgAlt[1].ki.wVk = VK_SHIFT;
        rgAlt[1].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(2, rgAlt, sizeof(INPUT));
        Pump(100);
        SetForegroundWindow(hwnd);
        UpdateWindow(hwnd);
        Pump(1500);
        RECT rc;
        GetWindowRect(hwnd, &rc);
        fprintf(s_pLog, "case %d: window %ld %ld %ld %ld, foreground %d\n", i, rc.left, rc.top, rc.right, rc.bottom, GetForegroundWindow() == hwnd);
        const DWORD dwSeq = GetClipboardSequenceNumber();
        PressAltPrintScreen();
        Pump(1500);
        SaveClipboard(pszTag, i, dwSeq);
        DestroyWindow(hwnd);
        Pump(300);
    }
    fclose(s_pLog);
    return 0;
}
