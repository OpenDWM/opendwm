// Drives the Windows 7 desktop for the layer 10 checks; runs in the VM's interactive session.
//   dwmdrive flip3d <ms>       holds Win+Tab
//   dwmdrive peek <ms>         holds Win+Space (Aero Peek)
//   dwmdrive mode <w> <h>      changes the display mode
//   dwmdrive basic <n> <ms>    turns composition off and on n times
//   dwmdrive restart           restarts the display adapter (needs elevation)
#include <windows.h>
#include <dwmapi.h>
#include <setupapi.h>
#include <devguid.h>
#include <cstdio>
#include <cstdlib>

#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "user32.lib")

static void Key(WORD vk, bool fDown)
{
    INPUT input = {};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = vk;
    input.ki.dwFlags = fDown ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(input));
    Sleep(50);
}

static void HoldWinPlus(WORD vk, int ms)
{
    Key(VK_LWIN, true);
    Key(vk, true);
    Key(vk, false);
    Sleep(ms);
    Key(VK_LWIN, false);
}

static int RestartAdapter()
{
    HDEVINFO hInfo = SetupDiGetClassDevsW(&GUID_DEVCLASS_DISPLAY, nullptr, nullptr, DIGCF_PRESENT);
    if (hInfo == INVALID_HANDLE_VALUE)
        return 1;
    SP_DEVINFO_DATA data = {};
    data.cbSize = sizeof(data);
    int result = 1;
    for (DWORD i = 0; SetupDiEnumDeviceInfo(hInfo, i, &data); i++)
    {
        SP_PROPCHANGE_PARAMS params = {};
        params.ClassInstallHeader.cbSize = sizeof(params.ClassInstallHeader);
        params.ClassInstallHeader.InstallFunction = DIF_PROPERTYCHANGE;
        params.StateChange = DICS_PROPCHANGE;
        params.Scope = DICS_FLAG_GLOBAL;
        if (SetupDiSetClassInstallParamsW(hInfo, &data, &params.ClassInstallHeader, sizeof(params)) &&
            SetupDiCallClassInstaller(DIF_PROPERTYCHANGE, hInfo, &data))
        {
            printf("adapter %lu restarted\n", i);
            result = 0;
        }
        else
        {
            printf("adapter %lu failed: %lu\n", i, GetLastError());
        }
    }
    SetupDiDestroyDeviceInfoList(hInfo);
    return result;
}

// vmrun quotes each argument into the command line, so numbers can arrive with quotes around them.
static int Number(const char *psz)
{
    while (*psz && (*psz < '0' || *psz > '9'))
        psz++;
    return atoi(psz);
}

static bool Is(const char *psz, const char *pszName)
{
    while (*psz == '"')
        psz++;
    size_t cch = strlen(pszName);
    return !_strnicmp(psz, pszName, cch);
}

int main(int argc, char **argv)
{
    if (argc < 2)
        return 2;
    if (Is(argv[1], "flip3d") && argc > 2)
    {
        HoldWinPlus(VK_TAB, Number(argv[2]));
    }
    else if (Is(argv[1], "peek") && argc > 2)
    {
        HoldWinPlus(VK_SPACE, Number(argv[2]));
    }
    else if (Is(argv[1], "mode") && argc > 3)
    {
        DEVMODEW mode = {};
        mode.dmSize = sizeof(mode);
        mode.dmPelsWidth = Number(argv[2]);
        mode.dmPelsHeight = Number(argv[3]);
        mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
        LONG result = ChangeDisplaySettingsW(&mode, 0);
        printf("ChangeDisplaySettings: %ld\n", result);
    }
    else if (Is(argv[1], "basic") && argc > 3)
    {
        int count = Number(argv[2]);
        int ms = Number(argv[3]);
        for (int i = 0; i < count; i++)
        {
            HRESULT hrOff = DwmEnableComposition(DWM_EC_DISABLECOMPOSITION);
            Sleep(ms);
            BOOL fOn = TRUE;
            DwmIsCompositionEnabled(&fOn);
            HRESULT hrOn = DwmEnableComposition(DWM_EC_ENABLECOMPOSITION);
            Sleep(ms);
            BOOL fOnAgain = FALSE;
            DwmIsCompositionEnabled(&fOnAgain);
            printf("%d: off %08lX enabled=%d, on %08lX enabled=%d\n", i, hrOff, fOn, hrOn, fOnAgain);
        }
    }
    else if (Is(argv[1], "restart"))
    {
        return RestartAdapter();
    }
    else
    {
        return 2;
    }
    return 0;
}
