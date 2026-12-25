// The dialogs and balloons against the original. The imports are one set of fakes, and a dialog's thread
// procedure runs on the test's thread: the fake TaskDialogIndirect records the configuration and drives the callback. The one
// test with real threads is the handshake of CDwmAppHost's wait list, which only means something with real threads.

#include <windows.h>
#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>
#include <stdio.h>
#include <string.h>
#include <initializer_list>

#include "CDwmAppHost.h"
#include "DwmImports.h"
#include "FakeDwm.h"
#include "Fakes.h"
#include "Globals.h"
#include "Instrumentation.h"
#include "OrigDwm.h"
#include "Test.h"

using Fakes::Scoped;

namespace
{
    const HINSTANCE c_hInstance = (HINSTANCE)0x6001;
    const HWND c_hWndNotify = (HWND)0x6002;
    const HWND c_hWndDialog = (HWND)0x6003;
    const HANDLE c_hThread = (HANDLE)0x6004;

    template <typename T>
    void *Member(T pfn)
    {
        void *pv;
        memcpy(&pv, &pfn, sizeof(pv));
        return pv;
    }

    struct Side
    {
        CTaskDialog *pShutdown, *pSysmem, *pDisabled;
        void *pDisqualifiedN, *pDisabledN, *pSysmemN;
        HINSTANCE *phInstance, *phTrayInstance;
        HWND *phTrayParent;
        void (*pfnDisqualifiedShow)(void *, bool);
        void (*pfnDisqualifiedRemove)(void *);
        void (*pfnDisabledShow)(void *);
        void (*pfnDisabledRemove)(void *);
        void (*pfnMemoryLimit)(void *, int);
        bool (*pfnProcessAction)(void *, UINT, UINT);
        void (*pfnSetInfo)(void *, HINSTANCE, int, WCHAR *, WCHAR *, WCHAR *);
        void (*pfnTaskbar)(WPARAM, LPARAM);
        void (*pfnAppDisabled)(WPARAM, LPARAM);
        void (*pfnRemoveDisabled)();
        void (*pfnSettingsDisabled)();
        void (*pfnDeactivate)(void *);
        bool (*pfnIsActive)(void *);
        HRESULT (*pfnActivate)(void *, HINSTANCE);
        HRESULT (*pfnGetExitCode)(void *, DWORD *);
        void (*pfnHelp)(const WCHAR *, const WCHAR *);
    };

    Side MakeOrig()
    {
        Side s = {};
        s.pShutdown = static_cast<CTaskDialog *>(OrigDwm::Address(0x10001A270));
        s.pSysmem = static_cast<CTaskDialog *>(OrigDwm::Address(0x10001A250));
        s.pDisabled = static_cast<CTaskDialog *>(OrigDwm::Address(0x10001A580));
        s.pDisqualifiedN = OrigDwm::Address(0x10001B520);
        s.pDisabledN = OrigDwm::Address(0x10001B658);
        s.pSysmemN = OrigDwm::Address(0x10001B660);
        s.phInstance = static_cast<HINSTANCE *>(OrigDwm::Address(0x10001A1F0));
        s.phTrayInstance = static_cast<HINSTANCE *>(OrigDwm::Address(0x10001A218));
        s.phTrayParent = static_cast<HWND *>(OrigDwm::Address(0x10001A220));
        s.pfnDisqualifiedShow = OrigDwm::Function<decltype(s.pfnDisqualifiedShow)>(0x10000784C);
        s.pfnDisqualifiedRemove = OrigDwm::Function<decltype(s.pfnDisqualifiedRemove)>(0x10000F45C);
        s.pfnDisabledShow = OrigDwm::Function<decltype(s.pfnDisabledShow)>(0x10000F3D4);
        s.pfnDisabledRemove = OrigDwm::Function<decltype(s.pfnDisabledRemove)>(0x10000F434);
        s.pfnMemoryLimit = OrigDwm::Function<decltype(s.pfnMemoryLimit)>(0x10000F2E0);
        s.pfnProcessAction = OrigDwm::Function<decltype(s.pfnProcessAction)>(0x10000F34C);
        s.pfnSetInfo = OrigDwm::Function<decltype(s.pfnSetInfo)>(0x10000F7EC);
        s.pfnTaskbar = OrigDwm::Function<decltype(s.pfnTaskbar)>(0x10000EAB0);
        s.pfnAppDisabled = OrigDwm::Function<decltype(s.pfnAppDisabled)>(0x10000EC2C);
        s.pfnRemoveDisabled = OrigDwm::Function<decltype(s.pfnRemoveDisabled)>(0x10000EE94);
        s.pfnSettingsDisabled = OrigDwm::Function<decltype(s.pfnSettingsDisabled)>(0x10000EED0);
        s.pfnDeactivate = OrigDwm::Function<decltype(s.pfnDeactivate)>(0x100003A94);
        s.pfnIsActive = OrigDwm::Function<decltype(s.pfnIsActive)>(0x100003AC0);
        s.pfnActivate = OrigDwm::Function<decltype(s.pfnActivate)>(0x10000F6EC);
        s.pfnGetExitCode = OrigDwm::Function<decltype(s.pfnGetExitCode)>(0x10000F760);
        s.pfnHelp = OrigDwm::Function<decltype(s.pfnHelp)>(0x10000F484);
        return s;
    }

    Side MakeOurs()
    {
        using H = CDwmAppHost;
        Side s = {};
        s.pShutdown = &H::s_resourceBasedShutdownUI;
        s.pSysmem = &H::s_sysmemLimitChoicesUI;
        s.pDisabled = &H::s_disabledCompositionUI;
        s.pDisqualifiedN = &H::s_disqualifiedNotification;
        s.pDisabledN = &H::s_disabledCompositionNotification;
        s.pSysmemN = &H::s_sysmemLimitNotification;
        s.phInstance = &H::s_hInstance;
        s.phTrayInstance = &CSystrayNotification::s_hInstance;
        s.phTrayParent = &CSystrayNotification::s_hwndParent;
        s.pfnDisqualifiedShow = reinterpret_cast<decltype(s.pfnDisqualifiedShow)>(Member(&CDisqualifiedNotification::Show));
        s.pfnDisqualifiedRemove = reinterpret_cast<decltype(s.pfnDisqualifiedRemove)>(Member(&CDisqualifiedNotification::Remove));
        s.pfnDisabledShow = reinterpret_cast<decltype(s.pfnDisabledShow)>(Member(&CDisabledCompositionNotification::Show));
        s.pfnDisabledRemove = reinterpret_cast<decltype(s.pfnDisabledRemove)>(Member(&CDisabledCompositionNotification::Remove));
        s.pfnMemoryLimit = reinterpret_cast<decltype(s.pfnMemoryLimit)>(Member(&CSysmemLimitNotification::ShowMemoryLimitNotification));
        s.pfnProcessAction = reinterpret_cast<decltype(s.pfnProcessAction)>(Member(&CSysmemLimitNotification::ProcessNotificationAction));
        s.pfnSetInfo = reinterpret_cast<decltype(s.pfnSetInfo)>(Member(&CDisabledCompositionUI::SetInfo));
        s.pfnTaskbar = H::OnTaskbarNotify;
        s.pfnAppDisabled = H::OnNotifyAppDisabledComposition;
        s.pfnRemoveDisabled = H::OnRemoveDisabledNotification;
        s.pfnSettingsDisabled = H::OnNotifySettingsChangeDisabled;
        s.pfnDeactivate = reinterpret_cast<decltype(s.pfnDeactivate)>(Member(&CTaskDialog::Deactivate));
        s.pfnIsActive = reinterpret_cast<decltype(s.pfnIsActive)>(Member(&CTaskDialog::IsActive));
        s.pfnActivate = reinterpret_cast<decltype(s.pfnActivate)>(Member(&CTaskDialog::Activate));
        s.pfnGetExitCode = reinterpret_cast<decltype(s.pfnGetExitCode)>(Member(&CTaskDialog::GetExitCode));
        s.pfnHelp = InvokeHelpTopic;
        return s;
    }

    Side s_orig, s_ours;
    const Side *s_pSide;

    // ---- the script --------------------------------------------------------------------------------------------------

    int s_iCall, s_iFail = -1;
    DWORD s_dwLastError;
    DWORD s_dwExitCode;
    ULONGLONG s_ullTick;
    bool s_fTickStarted;
    HRESULT s_hrDialog;
    int s_nButton;
    BOOL s_fVerify;
    bool s_fBackOnSchedule;
    bool s_fPreferenceSet;
    DWORD s_dwPreference;
    DWORD s_dwSignatureFlags;
    HRESULT s_hrSignature;
    const UINT *s_prgNotifications;
    int s_cNotifications;
    HRESULT s_hrDisplay;

    bool Fail()
    {
        return s_iFail >= 0 && s_iCall++ == s_iFail;
    }

    const char *Name(const void *pv)
    {
        const Side *rg[2] = {&s_orig, &s_ours};
        for (const Side *p : rg)
        {
            if (pv == p->pShutdown)
                return "shutdown";
            if (pv == p->pSysmem)
                return "sysmem";
            if (pv == p->pDisabled)
                return "disabled";
        }
        return "?";
    }

    void WINAPI FakeSetLastError(DWORD dw) { s_dwLastError = dw; }
    DWORD WINAPI FakeGetLastError() { return s_dwLastError; }

    HANDLE WINAPI FakeCreateThread(SECURITY_ATTRIBUTES *pa, SIZE_T cb, LPTHREAD_START_ROUTINE, void *pv, DWORD dw, DWORD *pdw)
    {
        Fakes::Add("CreateThread %p %Iu %s %u %p", pa, cb, Name(pv), dw, pdw);
        if (Fail())
        {
            s_dwLastError = ERROR_NOT_ENOUGH_MEMORY;
            return nullptr;
        }
        return c_hThread;
    }

    BOOL WINAPI FakeExitCode(HANDLE h, DWORD *pdw)
    {
        Fakes::Add("GetExitCodeThread %p", h);
        if (Fail())
        {
            s_dwLastError = ERROR_INVALID_HANDLE;
            return FALSE;
        }
        *pdw = s_dwExitCode;
        return TRUE;
    }

    // Closing c_hThread in Activate is the intended difference of Diff_ActivateClosesTheOldThread, so it leaves no trace here.
    BOOL WINAPI FakeCloseHandle(HANDLE h)
    {
        if (h != c_hThread)
            Fakes::Add("CloseHandle %p", h);
        return TRUE;
    }
    // The dialog's thread reads the clock at its start, and the timer after that: the first read is 0.
    ULONGLONG WINAPI FakeTick()
    {
        Fakes::Add("GetTickCount64");
        ULONGLONG ull = s_fTickStarted ? s_ullTick : 0;
        s_fTickStarted = true;
        return ull;
    }
    void WINAPI FakeSleep(DWORD dw) { Fakes::Add("Sleep %u", dw); }

    BOOL WINAPI FakePostMessage(HWND h, UINT u, WPARAM w, LPARAM l)
    {
        Fakes::Add("PostMessageW %p 0x%X %Iu %Id", h, u, w, l);
        return TRUE;
    }

    BOOL WINAPI FakeSetWindowPos(HWND h, HWND hAfter, int x, int y, int cx, int cy, UINT u)
    {
        Fakes::Add("SetWindowPos %p %p %d %d %d %d 0x%X", h, hAfter, x, y, cx, cy, u);
        return TRUE;
    }

    int WINAPI FakeLoadString(HINSTANCE h, UINT u, WCHAR *psz, int cch)
    {
        Fakes::Add("LoadStringW %p %u %d", h, u, cch);
        if (Fail())
            return 0;
        return swprintf_s(psz, cch, L"str%u %%1 %%2 %%3", u);
    }

    HICON WINAPI FakeLoadIcon(HINSTANCE h, LPCWSTR psz)
    {
        Fakes::Add("LoadIconW %p %p", h, psz);
        return (HICON)0x77;
    }

    BOOL WINAPI FakeNotify(DWORD dw, NOTIFYICONDATAW *p)
    {
        Fakes::Add("Shell_NotifyIconW %u cb=%u %p id=%u flags=0x%X msg=0x%X icon=%p timeout=%u info=0x%X [%ls][%ls][%ls]", dw, p->cbSize, p->hWnd, p->uID,
                   p->uFlags, p->uCallbackMessage, p->hIcon, p->uTimeout, p->dwInfoFlags, p->szTip, p->szInfoTitle, p->szInfo);
        return TRUE;
    }

    LANGID WINAPI FakeLang() { Fakes::Add("GetUserDefaultLangID"); return 0x409; }

    typedef DWORD(WINAPI *PFN_FORMAT)(DWORD, LPCVOID, DWORD, DWORD, LPWSTR, DWORD, va_list *);
    PFN_FORMAT s_pfnFormat;

    DWORD WINAPI FakeFormat(DWORD dwFlags, LPCVOID pv, DWORD dwId, DWORD dwLang, LPWSTR psz, DWORD cch, va_list *pArgs)
    {
        Fakes::Add("FormatMessageW 0x%X [%ls] %u 0x%X %u", dwFlags, static_cast<const WCHAR *>(pv), dwId, dwLang, cch);
        if (Fail())
            return 0;
        return s_pfnFormat(dwFlags, pv, dwId, dwLang, psz, cch, pArgs);
    }

    HANDLE WINAPI FakeOpenProcess(DWORD dwAccess, BOOL f, DWORD dwPid)
    {
        Fakes::Add("OpenProcess 0x%X %d %u", dwAccess, f, dwPid);
        if (Fail())
        {
            s_dwLastError = ERROR_ACCESS_DENIED;
            return nullptr;
        }
        return (HANDLE)0x88;
    }

    BOOL WINAPI FakeQueryImage(HANDLE h, DWORD dw, WCHAR *psz, DWORD *pcch)
    {
        Fakes::Add("QueryFullProcessImageNameW %p %u %u", h, dw, *pcch);
        if (Fail())
            return FALSE;
        wcscpy_s(psz, *pcch, L"C:\\App.exe");
        return TRUE;
    }

    HRESULT WINAPI FakeSignature(const WCHAR *psz, DWORD dw, SIGNATURE_INFO *p)
    {
        Fakes::Add("SHGetSignatureInfo %ls 0x%X cb=%u %u %u", psz, dw, p->cbSize, p->cchProgram, p->cchPublisher);
        wcscpy_s(p->pszProgram, p->cchProgram, L"Program");
        wcscpy_s(p->pszPublisher, p->cchPublisher, L"Publisher");
        p->dwFlags = s_dwSignatureFlags;
        return s_hrSignature;
    }

    // ---- the help pane -------------------------------------------------------------------------------------------------

    HRESULT STDMETHODCALLTYPE PaneDisplay(void *, BSTR bstr)
    {
        Fakes::Add("DisplayTask %ls", bstr);
        return s_hrDisplay;
    }

    ULONG STDMETHODCALLTYPE PaneRelease(void *)
    {
        Fakes::Add("Release pane");
        return 0;
    }

    void *const c_rgPaneVtable[] = {nullptr, nullptr, (void *)&PaneRelease, (void *)&PaneDisplay};
    void *const *s_pPane = c_rgPaneVtable;

    HRESULT WINAPI FakeCoInitialize(void *pv)
    {
        Fakes::Add("CoInitialize %p", pv);
        return Fail() ? E_FAIL : S_OK;
    }

    HRESULT WINAPI FakeCoCreate(REFCLSID clsid, IUnknown *pUnk, DWORD dw, REFIID iid, void **ppv)
    {
        Fakes::Add("CoCreateInstance %08X-%04X %p %u %08X-%04X", clsid.Data1, clsid.Data2, pUnk, dw, iid.Data1, iid.Data2);
        if (Fail())
            return REGDB_E_CLASSNOTREG;
        *ppv = &s_pPane;
        return S_OK;
    }

    void WINAPI FakeCoUninitialize() { Fakes::Add("CoUninitialize"); }

    WCHAR s_szBstr[260];

    BSTR WINAPI FakeSysAlloc(const OLECHAR *psz)
    {
        Fakes::Add("SysAllocString %ls", psz);
        if (Fail())
            return nullptr;
        wcscpy_s(s_szBstr, psz);
        return s_szBstr;
    }

    void WINAPI FakeSysFree(BSTR bstr) { Fakes::Add("SysFreeString %ls", bstr); }

    void WINAPI FakeSqmAdd(void *h, DWORD dw, DWORD c, const SQM_STREAM_ENTRY *p)
    {
        Fakes::Add("WinSqmAddToStream %p 0x%X %u %u %ls", h, dw, c, p->dwType, p->pszValue);
    }

    // ---- the dialog ------------------------------------------------------------------------------------------------------

    void AddText(const char *pszName, const WCHAR *psz)
    {
        if (IS_INTRESOURCE(psz))
            Fakes::Add("  %s #%u", pszName, (UINT)(ULONG_PTR)psz);
        else
            Fakes::Add("  %s [%ls]", pszName, psz);
    }

    HRESULT WINAPI FakeTaskDialog(const TASKDIALOGCONFIG *p, int *pnButton, int *pnRadio, BOOL *pfVerify)
    {
        Fakes::Add("TaskDialogIndirect cb=%u parent=%p %p flags=0x%X common=0x%X buttons=%u default=%d radio=%u,%p,%d width=%u data=%s out=%d,%p,%d", p->cbSize,
                   p->hwndParent, p->hInstance, p->dwFlags, p->dwCommonButtons, p->cButtons, p->nDefaultButton, p->cRadioButtons, p->pRadioButtons,
                   p->nDefaultRadioButton, p->cxWidth, Name((void *)p->lpCallbackData), pnButton != nullptr, pnRadio, pfVerify != nullptr);
        AddText("title", p->pszWindowTitle);
        AddText("main", p->pszMainInstruction);
        AddText("content", p->pszContent);
        AddText("verification", p->pszVerificationText);
        AddText("expanded", p->pszExpandedInformation);
        AddText("footer", p->pszFooter);
        Fakes::Add("  icons %p %p", p->pszMainIcon, p->pszFooterIcon);
        for (UINT i = 0; i < p->cButtons; ++i)
        {
            Fakes::Add("  button %d", p->pButtons[i].nButtonID);
            AddText("button text", p->pButtons[i].pszButtonText);
        }

        for (int i = 0; i < s_cNotifications; ++i)
            Fakes::Add("  callback %u: 0x%X", s_prgNotifications[i], p->pfCallback(c_hWndDialog, s_prgNotifications[i], 0, 0, p->lpCallbackData));

        if (pnButton)
            *pnButton = s_nButton;
        if (pfVerify)
            *pfVerify = s_fVerify;
        return s_hrDialog;
    }

    // ---- what is compared elsewhere ------------------------------------------------------------------------------------

    void FakeCheckHR(ULONG flags, const LONG *const rgList, UINT cList, LONG hr, UINT line)
    {
        Fakes::Add("CheckHR %u %p %u 0x%08X line=0x%X", flags, rgList ? (void *)1 : nullptr, cList, hr, line);
    }

    LSTATUS FakePreference(const WCHAR *psz, DWORD *pdw)
    {
        Fakes::Add("DwmRegGetPreferenceDword %ls", psz);
        if (!s_fPreferenceSet)
            return ERROR_FILE_NOT_FOUND;
        *pdw = s_dwPreference;
        return ERROR_SUCCESS;
    }

    LSTATUS FakeSetDword(HKEY h, const WCHAR *pszKey, const WCHAR *pszValue, DWORD dw)
    {
        Fakes::Add("DwmRegSetDword %p %ls %ls %u", h, pszKey, pszValue, dw);
        return ERROR_SUCCESS;
    }

    void FakeReportEvent(WORD w, DWORD dw, const WCHAR *psz1, const WCHAR *psz2)
    {
        Fakes::Add("ReportEventW %u 0x%X %ls %p", w, dw, psz1, psz2);
    }

    bool FakeBackOnSchedule()
    {
        Fakes::Add("IsCompositionBackOnSchedule");
        return s_fBackOnSchedule;
    }

    HRESULT FakeAddWaitHandle(CSynchronizableHandle &h)
    {
        Fakes::Add("AddWaitHandle %p", h.Get());
        return Fail() ? E_OUTOFMEMORY : S_OK;
    }

    template <typename T>
    void *FunctionAddress(T pfn)
    {
        return reinterpret_cast<void *>(pfn);
    }

    struct Fixture
    {
        FakeDwm::RealUi real;

        Scoped setError{"KERNEL32.dll", "SetLastError", (void *)&FakeSetLastError};
        Scoped getError{"KERNEL32.dll", "GetLastError", (void *)&FakeGetLastError};
        Scoped createThread{"KERNEL32.dll", "CreateThread", (void *)&FakeCreateThread};
        Scoped exitCode{"KERNEL32.dll", "GetExitCodeThread", (void *)&FakeExitCode};
        Scoped closeHandle{"KERNEL32.dll", "CloseHandle", (void *)&FakeCloseHandle};
        Scoped tick{"KERNEL32.dll", "GetTickCount64", (void *)&FakeTick};
        Scoped sleep{"KERNEL32.dll", "Sleep", (void *)&FakeSleep};
        Scoped lang{"KERNEL32.dll", "GetUserDefaultLangID", (void *)&FakeLang};
        Scoped format{"KERNEL32.dll", "FormatMessageW", (void *)&FakeFormat};
        Scoped openProcess{"KERNEL32.dll", "OpenProcess", (void *)&FakeOpenProcess};
        Scoped queryImage{"KERNEL32.dll", "QueryFullProcessImageNameW", (void *)&FakeQueryImage};
        Scoped post{"USER32.dll", "PostMessageW", (void *)&FakePostMessage};
        Scoped setPos{"USER32.dll", "SetWindowPos", (void *)&FakeSetWindowPos};
        Scoped loadString{"USER32.dll", "LoadStringW", (void *)&FakeLoadString};
        Scoped loadIcon{"USER32.dll", "LoadIconW", (void *)&FakeLoadIcon};
        Scoped notify{"SHELL32.dll", "Shell_NotifyIconW", (void *)&FakeNotify};
        Scoped dialog{"COMCTL32.dll", "#345", (void *)&FakeTaskDialog};
        Scoped signature{"SHLWAPI.dll", "#559", (void *)&FakeSignature};
        Scoped coInitialize{"ole32.dll", "CoInitialize", (void *)&FakeCoInitialize};
        Scoped coCreate{"ole32.dll", "CoCreateInstance", (void *)&FakeCoCreate};
        Scoped coUninitialize{"ole32.dll", "CoUninitialize", (void *)&FakeCoUninitialize};
        Scoped sysAlloc{"OLEAUT32.dll", "#2", (void *)&FakeSysAlloc};
        Scoped sysFree{"OLEAUT32.dll", "#6", (void *)&FakeSysFree};
        Scoped sqmAdd{"ntdll.dll", "WinSqmAddToStream", (void *)&FakeSqmAdd};

        struct Detour
        {
            ULONGLONG ea;
            void *pOurs;
            void *pfn;
            BYTE rgbOrig[OrigDwm::c_cbDetour];
            BYTE rgbOurs[OrigDwm::c_cbDetour];
        } rgDetours[6] = {
            {0x100001E9C, FunctionAddress(&MilInstrumentationCheckHR), (void *)&FakeCheckHR, {}, {}},
            {0x100002314, FunctionAddress(&DwmRegGetPreferenceDword), (void *)&FakePreference, {}, {}},
            {0x1000079E4, FunctionAddress(&DwmRegSetDword), (void *)&FakeSetDword, {}, {}},
            {0x100007D14, FunctionAddress(&CDwmAppHost::ReportEventW), (void *)&FakeReportEvent, {}, {}},
            {0x10000E428, FunctionAddress(&CDwmAppHost::IsCompositionBackOnSchedule), (void *)&FakeBackOnSchedule, {}, {}},
            {0x10000E5E4, FunctionAddress(&CDwmAppHost::AddWaitHandle), (void *)&FakeAddWaitHandle, {}, {}},
        };

        Fixture()
        {
            s_pfnFormat = reinterpret_cast<PFN_FORMAT>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "FormatMessageW"));
            s_orig = MakeOrig();
            s_ours = MakeOurs();
            for (Detour &detour : rgDetours)
            {
                OrigDwm::SetDetour(detour.ea, detour.pfn, detour.rgbOrig);
                OrigDwm::SetDetourAt(detour.pOurs, detour.pfn, detour.rgbOurs);
            }
            Prepare(s_orig);
            Prepare(s_ours);
            s_iFail = -1;
        }

        ~Fixture()
        {
            Prepare(s_orig);
            Prepare(s_ours);
            for (Detour &detour : rgDetours)
            {
                OrigDwm::RemoveDetour(detour.ea, detour.rgbOrig);
                OrigDwm::RemoveDetourAt(detour.pOurs, detour.rgbOurs);
            }
        }

        static void Prepare(const Side &side)
        {
            *side.phInstance = c_hInstance;
            *side.phTrayInstance = c_hInstance;
            *side.phTrayParent = c_hWndNotify;
            for (CTaskDialog *p : {side.pShutdown, side.pSysmem, side.pDisabled})
            {
                p->m_hWnd = nullptr;
                p->m_hThread.Detach();
            }
            *reinterpret_cast<UINT *>(static_cast<BYTE *>(side.pSysmemN) + 8) = 0;
        }
    };

    template <typename TFn>
    bool Run(const char *pszName, TFn fn, int iFail = -1)
    {
        auto one = [&](const Side &side) {
            Fixture::Prepare(side);
            s_pSide = &side;
            s_iCall = 0;
            s_iFail = iFail;
            fn(side);
            Fixture::Prepare(side);
        };
        bool fResult = Fakes::CompareTraces(pszName, [&]() { one(s_orig); }, [&]() { one(s_ours); });
        s_iFail = -1;
        return fResult;
    }

    // Runs fn with no failure, then with a failure at each position it reaches.
    template <typename TFn>
    bool RunEveryFault(const char *pszName, TFn fn)
    {
        bool fResult = Run(pszName, fn);
        for (int iFail = 0; iFail < 16; ++iFail)
        {
            s_iCall = 0;
            fResult = Run(pszName, fn, iFail) && fResult;
        }
        return fResult;
    }

    void *Slot(void *pObject, int i)
    {
        return (*static_cast<void ***>(pObject))[i];
    }

    DWORD CallThreadProc(CTaskDialog *p) { return reinterpret_cast<DWORD (*)(void *)>(Slot(p, 1))(p); }
}

TEST(Diff_NotificationsShowAndRemove)
{
    Fixture fixture;
    CHECK(RunEveryFault("disqualified", [](const Side &side) {
        side.pfnDisqualifiedShow(side.pDisqualifiedN, true);
        side.pfnDisqualifiedShow(side.pDisqualifiedN, false);
        side.pfnDisqualifiedRemove(side.pDisqualifiedN);
    }));

    for (int i = 0; i < 3; ++i)
    {
        s_fPreferenceSet = i != 0;
        s_dwPreference = i == 2;
        CHECK(RunEveryFault("disabled", [](const Side &side) {
            side.pfnDisabledShow(side.pDisabledN);
            side.pfnDisabledRemove(side.pDisabledN);
        }));
    }
    s_fPreferenceSet = false;

    CHECK(RunEveryFault("memory limit", [](const Side &side) {
        side.pfnMemoryLimit(side.pSysmemN, 0);
        side.pfnMemoryLimit(side.pSysmemN, 1);
        side.pfnMemoryLimit(side.pSysmemN, 1);
        side.pfnMemoryLimit(side.pSysmemN, 0);
    }));

    CHECK(Run("remove from the host", [](const Side &side) { side.pfnRemoveDisabled(); }));
}

TEST(Diff_TaskbarNotify)
{
    Fixture fixture;
    const UINT rgIds[] = {1, 9899, 9900, 9901, 9902, 9905, 9906};
    const UINT rgMessages[] = {WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP, WM_LBUTTONDBLCLK, WM_RBUTTONDOWN, 1024, 1025, 1026, 1027, 1028, 1029, 1030};
    for (UINT uId : rgIds)
    {
        for (UINT uMessage : rgMessages)
        {
            for (int fActive = 0; fActive < 2; ++fActive)
            {
                s_dwExitCode = fActive ? STILL_ACTIVE : 0;
                CHECK(RunEveryFault("taskbar", [&](const Side &side) {
                    if (fActive)
                    {
                        side.pSysmem->m_hThread = CThreadHandle();
                        *reinterpret_cast<HANDLE *>(&side.pSysmem->m_hThread) = c_hThread;
                    }
                    side.pfnTaskbar(uId, uMessage);
                    Fakes::Add("handles %p %p", side.pSysmem->m_hThread.Get(), side.pDisabled->m_hThread.Get());
                    Fakes::Add("instance %p %p", side.pSysmem->m_hInstance, side.pDisabled->m_hInstance);
                }));
            }
        }
    }
}

TEST(Diff_ProcessNotificationAction)
{
    Fixture fixture;
    for (UINT uId = 9900; uId < 9902; ++uId)
    {
        for (UINT uMessage = WM_LBUTTONDOWN; uMessage < 1040; uMessage = uMessage == 516 ? 1024 : uMessage + 1)
        {
            CHECK(Run("action", [&](const Side &side) { Fakes::Add("result %d", side.pfnProcessAction(side.pSysmemN, uId, uMessage)); }));
        }
    }
}

TEST(Diff_DisabledDialogText)
{
    Fixture fixture;
    for (DWORD dwFlags = 0; dwFlags < 4; ++dwFlags)
    {
        s_dwSignatureFlags = dwFlags;
        for (HRESULT hr : {S_OK, E_FAIL})
        {
            s_hrSignature = hr;
            for (int fShow = 0; fShow < 2; ++fShow)
            {
                CHECK(RunEveryFault("app disabled", [&](const Side &side) {
                    side.pfnAppDisabled(fShow, 1234);
                    CallThreadProc(side.pDisabled);
                }));
            }
        }
    }
    s_hrSignature = S_OK;
}

TEST(Diff_HelpTopic)
{
    Fixture fixture;
    for (HRESULT hr : {S_OK, E_FAIL})
    {
        s_hrDisplay = hr;
        CHECK(RunEveryFault("help", [](const Side &side) {
            side.pfnHelp(L"link", L"topic");
            side.pfnHelp(L"link", L"");
            side.pfnHelp(L"link", nullptr);
        }));
    }
    s_hrDisplay = S_OK;
}

// The intended differences of dwm.md sections 10.5 and 10.6: the same steps, showing the original's bug and ours fixed.
TEST(Diff_MirrorDriverReasonBugIsFixed)
{
    Fixture fixture;
    const WCHAR *rgpszContent[2] = {};
    int i = 0;
    for (const Side *pSide : {&s_orig, &s_ours})
    {
        Fakes::Reset();
        Fixture::Prepare(*pSide);
        pSide->pfnSettingsDisabled();
        CallThreadProc(pSide->pDisabled);
        rgpszContent[i++] = strstr(Fakes::Text(), "content #1303") ? L"1303" : L"1302";
        pSide->pfnSetInfo(pSide->pDisabled, c_hInstance, 0, nullptr, nullptr, nullptr);     // leaves the reason at 0 again
    }
    CHECK(wcscmp(rgpszContent[0], L"1302") == 0);
    CHECK(wcscmp(rgpszContent[1], L"1303") == 0);
}

// ---- real threads ---------------------------------------------------------------------------------------------------------

namespace
{
    volatile LONG s_cDialogs;

    HRESULT WINAPI QuickDialog(const TASKDIALOGCONFIG *, int *pnButton, int *, BOOL *)
    {
        InterlockedIncrement(&s_cDialogs);
        *pnButton = 1203;
        return S_OK;
    }

    void WINAPI NoSleep(DWORD) {}

    volatile LONG s_fStopLoop;

    DWORD WINAPI WaitLoop(void *)
    {
        while (!s_fStopLoop)
            CDwmAppHost::WaitForAndProcessEvent();
        return 0;
    }
}

// The main thread parks in MsgWaitForMultipleObjectsEx with the list's mutex held. Dialog threads come and go, a mode change takes the
// same list from a third thread, and at the end only the two events are left.
TEST(Host_DialogsRaceTheWaitList)
{
    FakeDwm::RealUi real;
    FakeDwm::RealHost realHost;
    Scoped dialog{"COMCTL32.dll", "#345", (void *)&QuickDialog};
    Scoped sleep{"KERNEL32.dll", "Sleep", (void *)&NoSleep};

    using H = CDwmAppHost;
    BYTE rgbSaved[sizeof(H::s_rgWaitHandles)];
    memcpy(rgbSaved, &H::s_rgWaitHandles, sizeof(rgbSaved));
    H::s_rgWaitHandles.m_pData = nullptr;
    H::s_rgWaitHandles.m_cCount = 0;
    H::s_rgWaitHandles.m_cCapacity = 0;

    HANDLE rgEvents[2] = {CreateEventW(nullptr, FALSE, FALSE, nullptr), CreateEventW(nullptr, FALSE, FALSE, nullptr)};
    HANDLE hMutex = CreateMutexW(nullptr, FALSE, nullptr);
    *reinterpret_cast<HANDLE *>(&H::s_hMutexWait) = hMutex;
    CHECK(SUCCEEDED(H::s_rgWaitHandles.Add(rgEvents[0])));
    CHECK(SUCCEEDED(H::s_rgWaitHandles.Add(rgEvents[1])));

    s_fStopLoop = 0;
    s_cDialogs = 0;
    HANDLE hLoop = CreateThread(nullptr, 0, WaitLoop, nullptr, 0, nullptr);

    const int c_cRounds = 300;
    for (int i = 0; i < c_cRounds; ++i)
    {
        // WaitForAndProcessEvent has taken the shutdown dialog's handle off and closed it when the thread ended.
        while (H::s_resourceBasedShutdownUI.m_hThread.IsValid())
            Sleep(0);
        CHECK(SUCCEEDED(H::s_resourceBasedShutdownUI.Activate(H::s_hInstance)));
        CHECK(SUCCEEDED(H::AddWaitHandle(H::s_resourceBasedShutdownUI.m_hThread)));
    }
    while (H::s_resourceBasedShutdownUI.m_hThread.IsValid())
        Sleep(0);

    s_fStopLoop = 1;
    SetEvent(rgEvents[0]);
    WaitForSingleObject(hLoop, INFINITE);
    CloseHandle(hLoop);

    CHECK(s_cDialogs == c_cRounds);
    CHECK(H::s_rgWaitHandles.GetCount() == 2);
    CHECK(H::s_rgWaitHandles[0] == rgEvents[0]);
    CHECK(H::s_rgWaitHandles[1] == rgEvents[1]);

    *reinterpret_cast<HANDLE *>(&H::s_hMutexWait) = nullptr;
    CloseHandle(hMutex);
    CloseHandle(rgEvents[0]);
    CloseHandle(rgEvents[1]);
    memcpy(&H::s_rgWaitHandles, rgbSaved, sizeof(rgbSaved));
}
