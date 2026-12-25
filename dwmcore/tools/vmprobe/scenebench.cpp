// Plays the layer 9 scenes through a dwmcore.dll's exports into a window, and saves what the screen shows, so that the original
// and our build can be compared on the Windows 7 VM.
//
//   scenebench [--original] <dwmcore.dll> <output directory> [scene index] [target flags]
//
// --original: the DLL is Windows 7's own, which takes Windows 7's forms of the commands OpenDWM extended (VISUAL_SETOFFSET
// without its z; docs/dcomp-plan.md §5.7). The scenes leave the added fields at their neutral values.
//
// With no scene index it runs every scene, with and without occlusion, each in a process of its own: a crash loses one
// scene. Build with cmake (target scenebench): static CRT, no dependency but the DLL it is given.

#include "SceneScript.h"
#include <stdio.h>
#include <stdlib.h>

namespace
{
#define API(name) decltype(&name) p##name
struct Api
{
    API(MilCompositionEngine_InitializePartitionManager);
    API(MilTransport_InitializeConnectionManager);
    API(MilTransport_Create);
    API(MilConnection_CreateChannel);
    API(MilResource_CreateOrAddRefOnChannel);
    API(MilResource_SendCommand);
    API(MilChannel_BeginCommand);
    API(MilChannel_AppendCommandData);
    API(MilChannel_EndCommand);
    API(MilChannel_CommitChannel);
    API(MilComposition_SyncFlush);
    API(MilComposition_PeekNextMessage);
    API(MilVersionCheck);
};
#undef API

Api g_api;
HRESULT g_hrFirst = S_OK;
bool g_fOriginal = false;

// The size of a command in the DLL's language: Windows 7's form of an extended command for the original.
UINT CommandSize(const void *pvCommand, UINT cbCommand)
{
    UINT opcode = *static_cast<const UINT *>(pvCommand);
    if (g_fOriginal && opcode == MilCmdVisualSetOffset && cbCommand == sizeof(MILCMD_VISUAL_SETOFFSET))
        return offsetof(MILCMD_VISUAL_SETOFFSET, offsetZ);
    return cbCommand;
}

void Note(const char *pszWhat, HRESULT hr)
{
    if (FAILED(hr))
    {
        printf("%s failed: 0x%08X\n", pszWhat, (UINT)hr);
        if (SUCCEEDED(g_hrFirst))
            g_hrFirst = hr;
    }
}

class ExportSink : public Scene::ISink
{
public:
    explicit ExportSink(MIL_CHANNEL__ *pChannel) : m_pChannel(pChannel) {}

    HMIL_RESOURCE Create(MIL_RESOURCE_TYPE type) override
    {
        HMIL_RESOURCE h = 0;
        Note("create", g_api.pMilResource_CreateOrAddRefOnChannel(m_pChannel, type, &h));
        return h;
    }
    void Send(const void *pvCommand, UINT cbCommand, const void *pvData, UINT cbData) override
    {
        cbCommand = CommandSize(pvCommand, cbCommand);
        if (!cbData)
        {
            Note("command", g_api.pMilResource_SendCommand(const_cast<void *>(pvCommand), cbCommand, m_pChannel));
            return;
        }
        Note("begin", g_api.pMilChannel_BeginCommand(m_pChannel, const_cast<void *>(pvCommand), cbCommand, cbData));
        Note("append", g_api.pMilChannel_AppendCommandData(m_pChannel, const_cast<void *>(pvData), cbData));
        Note("end", g_api.pMilChannel_EndCommand(m_pChannel));
    }
    void Commit()
    {
        Note("commit", g_api.pMilChannel_CommitChannel(m_pChannel));
        Note("flush", g_api.pMilComposition_SyncFlush(m_pChannel));
    }

private:
    MIL_CHANNEL__ *m_pChannel;
};

template <typename T>
bool Load(HMODULE hModule, T *ppfn, const char *pszName)
{
    *ppfn = reinterpret_cast<T>(GetProcAddress(hModule, pszName));
    if (!*ppfn)
        printf("no export %s\n", pszName);
    return *ppfn != nullptr;
}

void PumpFor(DWORD dwMs)
{
    DWORD dwStart = GetTickCount();
    while (GetTickCount() - dwStart < dwMs)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(5);
    }
}

void SaveScreen(HWND hwnd, const char *pszPath)
{
    RECT rc;
    GetWindowRect(hwnd, &rc);
    int cx = rc.right - rc.left, cy = rc.bottom - rc.top;

    HDC hdcScreen = GetDC(nullptr);
    HDC hdc = CreateCompatibleDC(hdcScreen);
    BITMAPINFOHEADER header = {};
    header.biSize = sizeof(header);
    header.biWidth = cx;
    header.biHeight = -cy;
    header.biPlanes = 1;
    header.biBitCount = 32;
    void *pvBits = nullptr;
    HBITMAP hbm = CreateDIBSection(hdcScreen, reinterpret_cast<BITMAPINFO *>(&header), DIB_RGB_COLORS, &pvBits, nullptr, 0);
    HGDIOBJ hOld = SelectObject(hdc, hbm);
    BitBlt(hdc, 0, 0, cx, cy, hdcScreen, rc.left, rc.top, SRCCOPY | CAPTUREBLT);
    GdiFlush();

    FILE *pFile = nullptr;
    fopen_s(&pFile, pszPath, "wb");
    if (pFile)
    {
        BITMAPFILEHEADER file = {};
        file.bfType = 0x4D42;
        file.bfOffBits = sizeof(file) + sizeof(header);
        file.bfSize = file.bfOffBits + cx * cy * 4;
        fwrite(&file, sizeof(file), 1, pFile);
        fwrite(&header, sizeof(header), 1, pFile);
        fwrite(pvBits, cx * cy * 4, 1, pFile);
        fclose(pFile);
    }

    SelectObject(hdc, hOld);
    DeleteObject(hbm);
    DeleteDC(hdc);
    ReleaseDC(nullptr, hdcScreen);
}

int RunScene(const char *pszDll, const char *pszOut, UINT iScript, UINT flags)
{
    const Scene::Script &script = Scene::c_rgScripts[iScript];
    HMODULE hModule = LoadLibraryExA(pszDll, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!hModule)
    {
        printf("LoadLibrary failed: %u\n", GetLastError());
        return 2;
    }

#define LOAD(name) if (!Load(hModule, &g_api.p##name, #name)) return 2
    LOAD(MilCompositionEngine_InitializePartitionManager);
    LOAD(MilTransport_InitializeConnectionManager);
    LOAD(MilTransport_Create);
    LOAD(MilConnection_CreateChannel);
    LOAD(MilResource_CreateOrAddRefOnChannel);
    LOAD(MilResource_SendCommand);
    LOAD(MilChannel_BeginCommand);
    LOAD(MilChannel_AppendCommandData);
    LOAD(MilChannel_EndCommand);
    LOAD(MilChannel_CommitChannel);
    LOAD(MilComposition_SyncFlush);
    LOAD(MilComposition_PeekNextMessage);
    LOAD(MilVersionCheck);
#undef LOAD

    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"scenebench";
    wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, L"scenebench", WS_POPUP | WS_VISIBLE, 100, 100,
                                Scene::c_width, Scene::c_height, nullptr, nullptr, wc.hInstance, nullptr);
    PumpFor(100);

    Note("version", g_api.pMilVersionCheck(MIL_SDK_VERSION));
    Note("partitions", g_api.pMilCompositionEngine_InitializePartitionManager(0, nullptr, MilScheduleType::Thread));
    HMIL_CONNECTIONMANAGER__ *pManager = nullptr;
    Note("manager", g_api.pMilTransport_InitializeConnectionManager(nullptr, &pManager));
    MIL_TRANSPORT_PARAMETERS parameters = {};
    parameters.type = 1;
    parameters.fConnected = TRUE;
    HMIL_CONNECTION__ *pConnection = nullptr;
    Note("transport", g_api.pMilTransport_Create(pManager, &parameters, sizeof(parameters), &pConnection));
    MIL_CHANNEL__ *pChannel = nullptr;
    Note("channel", g_api.pMilConnection_CreateChannel(pConnection, nullptr, &pChannel));
    if (FAILED(g_hrFirst))
        return 3;

    ExportSink sink(pChannel);
    Scene::Builder builder(&sink);
    HMIL_RESOURCE hRoot = builder.Visual(0);
    Scene::MakeTarget(&sink, hwnd, script.clearColor, flags, hRoot);
    script.pfnBuild(builder, hRoot);
    sink.Commit();
    PumpFor(400);

    char szPath[MAX_PATH];
    sprintf_s(szPath, "%s\\%s_%X_0.bmp", pszOut, script.pszName, flags);
    SaveScreen(hwnd, szPath);

    if (script.pfnUpdate)
    {
        script.pfnUpdate(builder);
        sink.Commit();
        PumpFor(400);
        sprintf_s(szPath, "%s\\%s_%X_1.bmp", pszOut, script.pszName, flags);
        SaveScreen(hwnd, szPath);
    }

    MIL_MESSAGE message;
    int fRetrieved = 0;
    while (SUCCEEDED(g_api.pMilComposition_PeekNextMessage(pChannel, &message, sizeof(message), &fRetrieved)) && fRetrieved)
        printf("message %u\n", (UINT)message.type);

    printf("%s %X: 0x%08X\n", script.pszName, flags, (UINT)g_hrFirst);
    fflush(stdout);
    // The process ends here; nothing is torn down.
    ExitProcess(0);
}
}

int main(int argc, char **argv)
{
    const char *pszExe = argv[0];
    if (argc >= 2 && !strcmp(argv[1], "--original"))
    {
        g_fOriginal = true;
        --argc;
        ++argv;
    }
    if (argc < 3)
    {
        puts("scenebench [--original] <dwmcore.dll> <output directory> [scene] [flags]");
        return 1;
    }

    if (argc >= 5)
        return RunScene(argv[1], argv[2], (UINT)atoi(argv[3]), (UINT)strtoul(argv[4], nullptr, 16));

    const UINT rgFlags[] = {0x08, 0x08 | 0x10000};
    for (UINT flags : rgFlags)
    {
        for (UINT i = 0; i < ARRAYSIZE(Scene::c_rgScripts); i++)
        {
            char szCommand[1024];
            sprintf_s(szCommand, "\"%s\" %s\"%s\" \"%s\" %u %X", pszExe, g_fOriginal ? "--original " : "", argv[1],
                      argv[2], i, flags);
            STARTUPINFOA startup = {};
            startup.cb = sizeof(startup);
            PROCESS_INFORMATION process = {};
            if (CreateProcessA(nullptr, szCommand, nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup, &process))
            {
                if (WaitForSingleObject(process.hProcess, 20000) == WAIT_TIMEOUT)
                {
                    printf("%s %X: timed out\n", Scene::c_rgScripts[i].pszName, flags);
                    TerminateProcess(process.hProcess, 4);
                }
                DWORD dwExit = 0;
                GetExitCodeProcess(process.hProcess, &dwExit);
                if (dwExit)
                    printf("%s %X: exit 0x%08X\n", Scene::c_rgScripts[i].pszName, flags, dwExit);
                CloseHandle(process.hProcess);
                CloseHandle(process.hThread);
            }
            fflush(stdout);
        }
    }
    return 0;
}
