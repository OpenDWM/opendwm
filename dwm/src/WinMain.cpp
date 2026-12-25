// The process entry. Not part of dwm_core: the host tests have their own main.

#include <windows.h>

#include "CDwmAppHost.h"
#include "Etw.h"
#include "Instrumentation.h"
#include "WPF.h"
#include "platform/DisplayBroker.h"
#include "platform/Hosted.h"
#include "platform/Probe.h"
#include "platform/Takeover.h"

extern "C" int WinMainCRTStartup();

// 0x100004E80 WinMain
// Does not return: Exit ends in ExitProcess. CGhostMgr::Initialize's result is ignored, and a failed Initialize still runs
// the cleanup. s_fDeliberateTermination is never set, so 0xD00002FE does not occur.
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR pszCmdLine, int)
{
    // PORT10: dwm.exe --probe checks the loader and the platform layer and exits (docs/win10-plan.md, Phase 2).
    if (Platform::IsProbeCommandLine(pszCmdLine))
        ExitProcess(Platform::RunProbe(pszCmdLine));
    // PORT10: dwm.exe --hosted composes into a window on top of the running DWM (docs/win10-plan.md, Phase 3).
    if (Hosted::IsHostedCommandLine(pszCmdLine) && FAILED(Hosted::Start()))
        ExitProcess((UINT)E_FAIL);
    // PORT10: the session DWM on 10240 waits for the previous one to be gone before it creates anything it would share
    // a name with (Takeover::WaitForPreviousDwm).
    if (Takeover::IsTakeover())
        Takeover::WaitForPreviousDwm();
    static const LONG c_rgList[] = {(LONG)0xD00002FE, (LONG)0xD0000022, (LONG)0xD0000034, (LONG)0x80070224};   // 0x10001B278

    HRESULT hrRun = S_OK;
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    McGenEventRegister(&Microsoft_Windows_Dwm_Dwm_Provider, McGenControlCallbackV2, &Microsoft_Windows_Dwm_Dwm_Provider_Context,
                       &Microsoft_Windows_Dwm_DwmHandle);

    HRESULT hrInitialize = CDwmAppHost::Initialize(hInstance);
    Hosted::Log(L"Initialize 0x%08X", hrInitialize);
    // PORT10: 19041-19045's session DWM hosts the session's display broker (platform/DisplayBroker.h).
    if (SUCCEEDED(hrInitialize))
        Platform::StartDisplayBroker();
    CGhostMgr::Initialize();
    if (SUCCEEDED(hrInitialize))
    {
        hrRun = CDwmAppHost::Run();
        if (FAILED(hrRun))
            MilInstrumentationCheckHR(5, c_rgList, ARRAYSIZE(c_rgList), hrRun, 0x452);
    }

    CGhostMgr::SetInShutdown();
    CDwmAppHost::Cleanup();
    CGhostMgr::Cleanup();

    HRESULT hr = FAILED(hrInitialize) ? hrInitialize : hrRun;
    CDwmAppHost::Exit(CDwmAppHost::s_fDeliberateTermination ? 0xD00002FE : hr);
}

// 0x1000049D4 _WinMainStartup
// The real entry point: the process heap exists before the CRT's first allocation and outlives the CRT. Normally
// WinMainCRTStartup does not return, because it ends in exit(), and WinMain itself in ExitProcess.
extern "C" int _WinMainStartup()
{
    int iExitCode = 0;
    if (SUCCEEDED(AvCreateProcessHeap()))
    {
        int iResult = WinMainCRTStartup();
        if (SUCCEEDED(AvDestroyProcessHeap()))
        {
            iExitCode = iResult;
        }
    }
    return iExitCode;
}
