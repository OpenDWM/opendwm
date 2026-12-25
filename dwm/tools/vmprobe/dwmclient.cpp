// An unmodified dwmapi client for layer 5's checks; runs in the VM's interactive session. Results go to C:\dwm_test\client.txt.
//   dwmclient api              DwmIsCompositionEnabled, colorization, MMCSS, flush, a thumbnail of the taskbar
//   dwmclient theme <ms>       switches theming off and on: OnThemeChanged both ways
//   dwmclient bpp <w> <h> <b>  changes the display mode with a colour depth
//   dwmclient hold <ms>        DwmEnableComposition(off), stays alive, then exits holding it, so the disconnect releases it
#include <windows.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "user32.lib")

static FILE *s_pf;

#define REPORT(...) do { fprintf(s_pf, __VA_ARGS__); fputc('\n', s_pf); fflush(s_pf); } while (0)

static void Api()
{
    BOOL fEnabled = FALSE;
    REPORT("DwmIsCompositionEnabled 0x%X %d", DwmIsCompositionEnabled(&fEnabled), fEnabled);
    DWORD dwColor = 0;
    BOOL fOpaque = FALSE;
    REPORT("DwmGetColorizationColor 0x%X 0x%X %d", DwmGetColorizationColor(&dwColor, &fOpaque), dwColor, fOpaque);
    REPORT("DwmEnableMMCSS on 0x%X", DwmEnableMMCSS(TRUE));
    REPORT("DwmEnableMMCSS off 0x%X", DwmEnableMMCSS(FALSE));
    REPORT("DwmFlush 0x%X", DwmFlush());

    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"dwmclient";
    RegisterClassW(&wc);
    HWND hWnd = CreateWindowExW(0, L"dwmclient", L"dwmclient", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 200, nullptr, nullptr, wc.hInstance, nullptr);
    HWND hTray = FindWindowW(L"Shell_TrayWnd", nullptr);
    HTHUMBNAIL hThumbnail = nullptr;
    REPORT("DwmRegisterThumbnail 0x%X", DwmRegisterThumbnail(hWnd, hTray, &hThumbnail));
    SIZE size = {};
    REPORT("DwmQueryThumbnailSourceSize 0x%X %d", DwmQueryThumbnailSourceSize(hThumbnail, &size), size.cx > 0 && size.cy > 0);
    DWM_THUMBNAIL_PROPERTIES properties = {};
    properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE;
    properties.rcDestination = {0, 0, 200, 40};
    properties.fVisible = TRUE;
    REPORT("DwmUpdateThumbnailProperties 0x%X", DwmUpdateThumbnailProperties(hThumbnail, &properties));
    REPORT("DwmFlush 0x%X", DwmFlush());
    REPORT("DwmUnregisterThumbnail 0x%X", DwmUnregisterThumbnail(hThumbnail));
    MARGINS margins = {-1, -1, -1, -1};
    REPORT("DwmExtendFrameIntoClientArea 0x%X", DwmExtendFrameIntoClientArea(hWnd, &margins));
    DestroyWindow(hWnd);
}

int main(int argc, char **argv)
{
    if (fopen_s(&s_pf, "C:\\dwm_test\\client.txt", "a") != 0)
        return 1;
    if (argc >= 2 && strcmp(argv[1], "api") == 0)
    {
        Api();
    }
    else if (argc == 3 && strcmp(argv[1], "theme") == 0)
    {
        REPORT("EnableTheming off 0x%X", EnableTheming(FALSE));
        Sleep(atoi(argv[2]));
        BOOL fEnabled = FALSE;
        DwmIsCompositionEnabled(&fEnabled);
        REPORT("composition with no theme %d", fEnabled);
        REPORT("EnableTheming on 0x%X", EnableTheming(TRUE));
    }
    else if (argc == 5 && strcmp(argv[1], "bpp") == 0)
    {
        DEVMODEW mode = {};
        mode.dmSize = sizeof(mode);
        mode.dmPelsWidth = atoi(argv[2]);
        mode.dmPelsHeight = atoi(argv[3]);
        mode.dmBitsPerPel = atoi(argv[4]);
        mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
        REPORT("ChangeDisplaySettings %s %ld", argv[4], ChangeDisplaySettingsW(&mode, 0));
    }
    else if (argc == 3 && strcmp(argv[1], "hold") == 0)
    {
        REPORT("DwmEnableComposition off 0x%X", DwmEnableComposition(DWM_EC_DISABLECOMPOSITION));
        Sleep(atoi(argv[2]));
    }
    fclose(s_pf);
    return 0;
}
