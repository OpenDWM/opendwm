#pragma once

// The stand-ins of the tests: the layers above the port, and the entry points this machine lacks
// (CheckDesktopByThreadId, dwmredir) or that must not run here (RegisterSessionPort). Each is a pointer to a behaviour, so a
// test decides what it does. A differential test points the original at the same functions (OrigDwm::SetDetour).

#include <windows.h>

#include "CDwmAppHost.h"
#include "CPortMessage.h"

namespace FakeDwm
{
    typedef HRESULT (*PFN_PROCESS_COMMAND)(IPortMessage *pMessage, const PORT_CONTEXT *pContext);
    typedef HRESULT (*PFN_CLIENT_DISCONNECT)(DWORD dwProcessId);
    typedef HRESULT (*PFN_PROCESS_INPUT)(int input);
    typedef void (*PFN_GHOST)(PORT_MESSAGE *pMsg, BOOL fSync);
    typedef void (*PFN_EXIT)(const char *pszHow, UINT uCode);    // must not return

    extern PFN_PROCESS_COMMAND g_pfnProcessCommand;
    extern PFN_CLIENT_DISCONNECT g_pfnClientDisconnect;
    extern PFN_PROCESS_INPUT g_pfnProcessInput;
    extern PFN_GHOST g_pfnGhost;
    extern PFN_EXIT g_pfnExit;

    // CDwmAppHost and the UI classes above the lifecycle. The defaults record the call and succeed.
    struct HostFakes
    {
        bool (*pfnIsCompositionCapable)();
        void (*pfnRestart)();
        HRESULT (*pfnProcessModeChange)();
        HRESULT (*pfnOnDisplayChange)(bool fKernel);
        HRESULT (*pfnOnTriggeredInfoNotification)(const MIL_MESSAGE *pMessage);
        HRESULT (*pfnProcessPotentialOpacityChange)(DWORD dwChanges);
        void (*pfnReportEventAsync)(WORD wType, DWORD dwEventId, DWORD *pdwData);
        void (*pfnNotifySettingsChangeDisabledAsync)();
        void (*pfnNotifyAppDisabledCompositionAsync)(DWORD dwProcessId, int fShowNotification);
        void (*pfnRemoveDisabledNotificationAsync)();
        bool (*pfnIsRemotingEnabled)();
        bool (*pfnVerifyGraphicsCapabilities)(MIL_CHANNEL__ *pChannel, GraphicsCapabilities *pCapabilities);
        void (*pfnDeactivate)();
        void (*pfnShow)(bool fTransparency);
    };
    extern HostFakes g_host;

    // The UI, ghost and WMI classes as the layers below see them (InstallUiDetours).
    struct UiFakes
    {
        bool (*pfnIsActive)(CTaskDialog *pDialog);
        HRESULT (*pfnActivate)(CTaskDialog *pDialog, HINSTANCE hInstance);
        HRESULT (*pfnGetExitCode)(CTaskDialog *pDialog, DWORD *pdwExitCode);
        void (*pfnCleanup)(CTaskDialog *pDialog);
        void (*pfnShowMemoryLimit)(int action);
        void (*pfnTaskbarNotify)(WPARAM wParam, LPARAM lParam);
        void (*pfnAppDisabled)(WPARAM wParam, LPARAM lParam);
        void (*pfnRemoveDisabled)();
        void (*pfnSettingsDisabled)();
        HRESULT (*pfnRecordEdid)(WCHAR *pszDevice, DWORD dwWidth, DWORD dwHeight, DWORD dwLogPixels);
    };
    extern UiFakes g_ui;

    // The port's tests stand in for the state machine, which is real from layer 4 on: main() makes CRedirectionState's
    // four entry points jump to the behaviours above, and a lifecycle test takes them away for its scope.
    void InstallStateDetours();
    void RemoveStateDetours();

    // The same for CDwmAppHost, whose functions the layers below see as g_host and g_pfnExit.
    void InstallHostDetours();
    void RemoveHostDetours();

    // The same for the classes of layers 6 and 7.
    void InstallUiDetours();
    void RemoveUiDetours();

    struct RealUi
    {
        RealUi() { RemoveUiDetours(); }
        ~RealUi() { InstallUiDetours(); }
    };

    struct RealHost
    {
        RealHost() { RemoveHostDetours(); }
        ~RealHost() { InstallHostDetours(); }
    };

    struct RealStateMachine
    {
        RealStateMachine() { RemoveStateDetours(); }
        ~RealStateMachine() { InstallStateDetours(); }
    };

    // The exception the default g_pfnExit raises, because nothing here may return.
    const DWORD c_dwExitException = 0xE0D3E001;

    // PORT10: the tests run the platform layer's Windows 7 path with the fakes above in its
    // binding slots (src/platform/Platform.h). main calls it first; a test that changes the OS calls it again.
    void BindPlatformFakes();
}
