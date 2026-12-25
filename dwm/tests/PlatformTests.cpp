// PORT10: the platform layer (src/platform/, docs/win10-plan.md). Not part of the original dwm.exe, so these tests
// have no differential counterpart. The File theme backend tests use the repository's Windows 7 theme, ported by
// tools/win10/port_msstyles.py, and are skipped where the running uxtheme is not audited.

#include <windows.h>
#include <uxtheme.h>

#include "Test.h"
#include "platform/ThemeSource.h"

namespace
{
struct FileThemeScope
{
    FileThemeScope(LPCWSTR pszPath)
    {
        ThemeSource::SetBackend(ThemeSource::BackendFile);
        ThemeSource::SetFilePath(pszPath);
    }
    ~FileThemeScope()
    {
        ThemeSource::SetFilePath(nullptr);
        ThemeSource::SetBackend(ThemeSource::BackendSystem);
    }
};
}

// What OnThemeChanged asks: does the file load and have DWMWindow. After a load, the same file is not a change of
// our theme; another path is.
TEST(ThemeSource_FileComposited)
{
    if (!ThemeSource::IsFileBackendSupported())
    {
        printf("  uxtheme not audited for the file loader, skipped\n");
        return;
    }
    FileThemeScope scope(DWM_TEST_THEME_FILE);
    CHECK(ThemeSource::IsThemeChangeOurs());     // nothing loaded yet
    HTHEME hTheme = ThemeSource::OpenTheme(L"DWMWindow");
    CHECK(hTheme != nullptr);
    if (!hTheme)
    {
        printf("  OpenTheme: last error 0x%08lX\n", GetLastError());
        return;
    }
    int value = 0;
    CHECK_EQ(GetThemeInt(hTheme, 0, 0, 2431, &value), S_OK);
    CHECK_EQ(ThemeSource::CloseTheme(hTheme), S_OK);

    CHECK(!ThemeSource::IsThemeChangeOurs());
    ThemeSource::SetFilePath(L"C:\\opendwm-no-such-dir\\aero.msstyles");
    CHECK(ThemeSource::IsThemeChangeOurs());
}

TEST(ThemeSource_FileMissing)
{
    if (!ThemeSource::IsFileBackendSupported())
    {
        printf("  uxtheme not audited for the file loader, skipped\n");
        return;
    }
    FileThemeScope scope(L"C:\\opendwm-no-such-dir\\aero.msstyles");
    SetLastError(0);
    CHECK(ThemeSource::OpenTheme(L"DWMWindow") == nullptr);
    CHECK(GetLastError() != 0);
}

// The System backend is the original's call and never looks at the file settings.
TEST(ThemeSource_SystemAlwaysOurs)
{
    ThemeSource::SetBackend(ThemeSource::BackendSystem);
    CHECK(ThemeSource::GetBackend() == ThemeSource::BackendSystem);
    CHECK(ThemeSource::IsThemeChangeOurs());
}

// ---- the import shim's 10240 path (src/platform/Imports.cpp) ---------------------------------------------------------

#include "DwmImports.h"
#include "FakeDwm.h"
#include "platform/Platform.h"

extern "C" BOOL WINAPI CheckDesktopByThreadId(DWORD dwThreadId);
extern "C" BOOL WINAPI RegisterSessionPort(HANDLE hPort, HANDLE hEvent);

namespace
{
int s_cKernelStartup, s_cKernelShutdown;
HANDLE s_hRegisteredPort;

BOOL WINAPI FakeKernelStartup()
{
    ++s_cKernelStartup;
    return TRUE;
}

BOOL WINAPI FakeKernelShutdown()
{
    ++s_cKernelShutdown;
    return TRUE;
}

BOOL WINAPI FakeRegisterSessionPort10240(HANDLE hPort)
{
    s_hRegisteredPort = hPort;
    return TRUE;
}

// The 10240 backend with the session-changing calls replaced; BindPlatformFakes restores the Windows 7 one.
struct Os10240Scope
{
    Os10240Scope()
    {
        Platform::SetOsBuildForTests(Platform::c_build10240);
        *Platform::SlotForTests("DwmKernelStartup") = (void *)&FakeKernelStartup;
        *Platform::SlotForTests("DwmKernelShutdown") = (void *)&FakeKernelShutdown;
        *Platform::SlotForTests("RegisterSessionPort") = (void *)&FakeRegisterSessionPort10240;
    }
    ~Os10240Scope() { FakeDwm::BindPlatformFakes(); }
};
}

TEST(Platform_10240_RedirectionMapsToKernelStartupAndShutdown)
{
    Os10240Scope scope;
    s_cKernelStartup = s_cKernelShutdown = 0;
    CHECK(DwmStartRedirection(TRUE));
    CHECK(DwmStopRedirection());
    CHECK_EQ(s_cKernelStartup, 1);
    CHECK_EQ(s_cKernelShutdown, 1);
}

TEST(Platform_10240_RegisterSessionPortDropsTheEvent)
{
    Os10240Scope scope;
    s_hRegisteredPort = nullptr;
    CHECK(RegisterSessionPort((HANDLE)0x1234, (HANDLE)0x5678));
    CHECK(s_hRegisteredPort == (HANDLE)0x1234);
}

// 10240's admission rule (CheckProcessSession(pid), DWM only): the fake admits only this process.
static DWORD s_dwCheckedProcessId;
static BOOL WINAPI FakeCheckProcessSession(DWORD dwProcessId)
{
    s_dwCheckedProcessId = dwProcessId;
    if (dwProcessId == GetCurrentProcessId())
        return TRUE;
    SetLastError(ERROR_ACCESS_DENIED);
    return FALSE;
}

TEST(Platform_10240_CheckDesktopByThreadIdIsCheckProcessSession)
{
    Os10240Scope scope;
    *Platform::SlotForTests("CheckProcessSession") = (void *)&FakeCheckProcessSession;
    // No connection request seen: the process comes from the thread.
    s_dwCheckedProcessId = 0;
    CHECK(CheckDesktopByThreadId(GetCurrentThreadId()));
    CHECK_EQ(s_dwCheckedProcessId, GetCurrentProcessId());
    SetLastError(0);
    CHECK(!CheckDesktopByThreadId(0xFFFFFFF0));     // no such thread: no process to ask about
    CHECK_EQ(GetLastError(), (DWORD)ERROR_ACCESS_DENIED);
}

TEST(Platform_10240_AssessmentAndSignatureStubs)
{
    Os10240Scope scope;
    DWORD dwPolicy = 0, dwScore = 7;
    CHECK_EQ(DwmpGetAssessmentUsage(nullptr, &dwPolicy), S_OK);
    CHECK_EQ(dwPolicy, 2u);
    CHECK_EQ(DwmpGetAssessment(nullptr, &dwScore), E_NOTIMPL);
    CHECK_EQ(dwScore, 0u);
    SIGNATURE_INFO info = {};
    CHECK_EQ(SHGetSignatureInfo(L"x", 0, &info), E_NOTIMPL);
}

// A Windows 7 binding that does not resolve fails like the original's failed delay load.
TEST(Platform_Win7_MissingBindingFailsWithProcNotFound)
{
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    *Platform::SlotForTests("DwmStopRedirection") = nullptr;
    SetLastError(0);
    CHECK(!DwmStopRedirection());
    CHECK_EQ(GetLastError(), (DWORD)ERROR_PROC_NOT_FOUND);
    FakeDwm::BindPlatformFakes();
}

#include "CRedirectionInfo.h"
#include "Globals.h"

TEST(BesideExe_PathInTheExesFolder)
{
    WCHAR szExe[MAX_PATH], szPath[MAX_PATH];
    CHECK(GetModuleFileNameW(nullptr, szExe, ARRAYSIZE(szExe)) != 0);
    CHECK_EQ(BesideExe(L"x.dll", szPath, ARRAYSIZE(szPath)), S_OK);
    *wcsrchr(szExe, L'\\') = 0;
    CHECK(wcsncmp(szPath, szExe, wcslen(szExe)) == 0);
    CHECK(wcscmp(szPath + wcslen(szExe), L"\\x.dll") == 0);

    WCHAR szShort[4];
    CHECK(FAILED(BesideExe(L"x.dll", szShort, ARRAYSIZE(szShort))));
}

struct CRedirectionInfoTestAccess
{
    CRedirectionInfo info;
    HRESULT EnsurexDWM() { return info.EnsurexDWM(); }
    bool IsLoaded() const { return info.m_hUdwm != nullptr; }
};

// A uDWM.dll without its exports is refused each time (the original accepts it the second time).
TEST(RedirectionInfo_UdwmWithoutItsExports)
{
    WCHAR szSource[MAX_PATH], szUdwm[MAX_PATH];
    CHECK(GetSystemDirectoryW(szSource, ARRAYSIZE(szSource)) != 0);
    CHECK_EQ(StringCchCatW(szSource, ARRAYSIZE(szSource), L"\\version.dll"), S_OK);
    CHECK_EQ(BesideExe(L"uDWM.dll", szUdwm, ARRAYSIZE(szUdwm)), S_OK);
    CHECK(CopyFileW(szSource, szUdwm, TRUE));
    {
        CRedirectionInfoTestAccess access;
        CHECK(FAILED(access.EnsurexDWM()));
        CHECK(!access.IsLoaded());
        CHECK(FAILED(access.EnsurexDWM()));
    }
    CHECK(DeleteFileW(szUdwm));     // not loaded any more
}

#include "platform/Platform.h"
#include "platform/UserKeys.h"
#define USERKEYS_TEST_BUILD(build) Platform::SetOsBuildForTests(build)
#define USERKEYS_TEST_RESTORE() Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1)

// PORT10: the user's settings keys (src/platform/UserKeys.h). A key winlogon handed over is read and written in
// HKEY_CURRENT_USER's place, through a duplicate, without being opened by name; with none, the original's call on
// HKEY_CURRENT_USER is made (always on Windows 7, where the source is not even asked).
namespace
{
HKEY s_hkeyHandedOver;
int s_cSourceAsked;

BOOL FakeOpenUserKey(BOOL fPolicy, HKEY *phKey)
{
    ++s_cSourceAsked;
    *phKey = nullptr;
    if (fPolicy || !s_hkeyHandedOver)
        return FALSE;
    return DuplicateHandle(GetCurrentProcess(), s_hkeyHandedOver, GetCurrentProcess(), reinterpret_cast<HANDLE *>(phKey), 0,
                           FALSE, DUPLICATE_SAME_ACCESS);
}
}

TEST(UserKeys_HandedOverKeyWins)
{
    const WCHAR c_szUser[] = L"Software\\OpenDWM-test\\user", c_szOwn[] = L"Software\\OpenDWM-test\\own";
    HKEY hkeyUser = nullptr, hkeyOwn = nullptr;
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szUser, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyUser, nullptr), 0);
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szOwn, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyOwn, nullptr), 0);
    DWORD dwUser = 0x1111, dwOwn = 0x2222, dw = 0;
    RegSetValueExW(hkeyUser, L"Value", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwUser), sizeof(dwUser));
    RegSetValueExW(hkeyOwn, L"Value", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwOwn), sizeof(dwOwn));
    const DWORD c_dwFlags = RRF_RT_REG_DWORD | RRF_ZEROONFAILURE;

    USERKEYS_TEST_BUILD(10240);
    UserKeys::SetSourceForTests(FakeOpenUserKey);

    // Nothing handed over: this process's own key.
    s_hkeyHandedOver = nullptr;
    CHECK_EQ(UserKeys::GetDword(false, c_szOwn, L"Value", c_dwFlags, &dw), 0);
    CHECK_EQ(dw, 0x2222u);

    // Handed over: the user's key, whatever the name says, for every kind of call.
    s_hkeyHandedOver = hkeyUser;
    CHECK_EQ(UserKeys::GetDword(false, c_szOwn, L"Value", c_dwFlags, &dw), 0);
    CHECK_EQ(dw, 0x1111u);
    CHECK_EQ(UserKeys::SetDword(c_szOwn, L"Written", 7), 0);
    HKEY hKey = nullptr;
    CHECK_EQ(UserKeys::Open(false, c_szOwn, KEY_QUERY_VALUE, &hKey), 0);
    CHECK(hKey && hKey != hkeyUser);
    DWORD cb = sizeof(dw);
    CHECK_EQ(RegQueryValueExW(hKey, L"Written", nullptr, nullptr, reinterpret_cast<BYTE *>(&dw), &cb), 0);
    CHECK_EQ(dw, 7u);
    RegCloseKey(hKey);
    CHECK_EQ(UserKeys::Create(c_szOwn, KEY_SET_VALUE, &hKey), 0);
    CHECK_EQ(RegSetValueExW(hKey, L"Created", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwOwn), sizeof(dwOwn)), 0);
    RegCloseKey(hKey);
    cb = sizeof(dw);
    CHECK_EQ(RegQueryValueExW(hkeyUser, L"Created", nullptr, nullptr, reinterpret_cast<BYTE *>(&dw), &cb), 0);
    CHECK(RegQueryValueExW(hkeyOwn, L"Written", nullptr, nullptr, nullptr, nullptr) != 0);
    CHECK(RegQueryValueExW(hkeyOwn, L"Created", nullptr, nullptr, nullptr, nullptr) != 0);
    // The policy key was not handed over: HKEY_CURRENT_USER's.
    CHECK_EQ(UserKeys::GetDword(true, c_szOwn, L"Value", c_dwFlags, &dw), 0);
    CHECK_EQ(dw, 0x2222u);

    // Windows 7: the source is not asked.
    USERKEYS_TEST_BUILD(7601);
    s_cSourceAsked = 0;
    CHECK_EQ(UserKeys::GetDword(false, c_szOwn, L"Value", c_dwFlags, &dw), 0);
    CHECK_EQ(dw, 0x2222u);
    CHECK_EQ(s_cSourceAsked, 0);

    USERKEYS_TEST_RESTORE();
    UserKeys::SetSourceForTests(nullptr);
    s_hkeyHandedOver = nullptr;
    RegCloseKey(hkeyUser);
    RegCloseKey(hkeyOwn);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szUser);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szOwn);
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\OpenDWM-test");
}

#include "CDwmAppHost.h"

// PORT10: ThemeBackend and ThemeFile are the user's: when the keys change to those of a user with other values, the next
// theme check finds a change of our theme, and with the same values it finds none.
TEST(ThemeSource_PerUser)
{
    if (!ThemeSource::IsFileBackendSupported())
    {
        printf("  uxtheme not audited for the file loader, skipped\n");
        return;
    }
    const WCHAR c_szA[] = L"Software\\OpenDWM-test\\userA", c_szB[] = L"Software\\OpenDWM-test\\userB";
    const WCHAR c_szFile[] = DWM_TEST_THEME_FILE, c_szOther[] = L"C:\\opendwm-no-such-dir\\aero.msstyles";
    const DWORD dwFile = 2, dwSystem = 1;
    HKEY hkeyA = nullptr, hkeyB = nullptr;
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szA, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyA, nullptr), 0);
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szB, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyB, nullptr), 0);
    const HKEY rghkeys[] = {hkeyA, hkeyB};
    for (HKEY hKey : rghkeys)
    {
        RegSetValueExW(hKey, L"ThemeBackend", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwFile), sizeof(dwFile));
        RegSetValueExW(hKey, L"ThemeFile", 0, REG_SZ, reinterpret_cast<const BYTE *>(c_szFile), sizeof(c_szFile));
    }

    USERKEYS_TEST_BUILD(10240);
    UserKeys::SetSourceForTests(FakeOpenUserKey);
    ThemeSource::SetBackend(ThemeSource::BackendAuto);

    s_hkeyHandedOver = hkeyA;
    CHECK(ThemeSource::GetBackend() == ThemeSource::BackendFile);
    HTHEME hTheme = ThemeSource::OpenTheme(L"DWMWindow");
    CHECK(hTheme != nullptr);
    if (hTheme)
        ThemeSource::CloseTheme(hTheme);
    CHECK(!ThemeSource::IsThemeChangeOurs());
    s_hkeyHandedOver = hkeyB;       // another user, the same values
    CHECK(!ThemeSource::IsThemeChangeOurs());
    RegSetValueExW(hkeyB, L"ThemeFile", 0, REG_SZ, reinterpret_cast<const BYTE *>(c_szOther), sizeof(c_szOther));
    CHECK(ThemeSource::IsThemeChangeOurs());
    RegSetValueExW(hkeyB, L"ThemeBackend", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwSystem), sizeof(dwSystem));
    CHECK(ThemeSource::GetBackend() == ThemeSource::BackendSystem);
    CHECK(ThemeSource::IsThemeChangeOurs());

    // From the system theme back to the file that was loaded before it: a change too.
    hTheme = ThemeSource::OpenTheme(L"DWMWindow");
    if (hTheme)
        ThemeSource::CloseTheme(hTheme);
    s_hkeyHandedOver = hkeyA;
    CHECK(ThemeSource::IsThemeChangeOurs());

    ThemeSource::SetBackend(ThemeSource::BackendSystem);
    USERKEYS_TEST_RESTORE();
    UserKeys::SetSourceForTests(nullptr);
    s_hkeyHandedOver = nullptr;
    RegCloseKey(hkeyA);
    RegCloseKey(hkeyB);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szA);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szB);
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\OpenDWM-test");
}

// PORT10: when the keys change, the receive shim has CDwmAppHost read its preference bits again, from the user's key
// first; a value the user's key lacks comes from HKLM or the table's default, as in ProcessModeChange.
TEST(UserKeys_RereadRegistrySettings)
{
    const WCHAR c_szUser[] = L"Software\\OpenDWM-test\\user";
    HKEY hkeyUser = nullptr;
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szUser, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hkeyUser, nullptr), 0);
    const DWORD dwOn = 1, dwOff = 0;
    const DWORD dwPreferencesBefore = CDwmAppHost::s_dwPreferences, dwPoliciesBefore = CDwmAppHost::s_dwPolicies;

    USERKEYS_TEST_BUILD(10240);
    UserKeys::SetSourceForTests(FakeOpenUserKey);
    s_hkeyHandedOver = hkeyUser;
    RegSetValueExW(hkeyUser, L"AnimationsShiftKey", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwOn), sizeof(dwOn));
    RegSetValueExW(hkeyUser, L"DisableLockingMemory", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwOn), sizeof(dwOn));
    CDwmAppHost::s_dwPreferences = 0;
    CDwmAppHost::RereadRegistrySettings();
    CHECK_EQ(CDwmAppHost::s_dwPreferences & 0x44, 0x44u);
    RegSetValueExW(hkeyUser, L"AnimationsShiftKey", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwOff), sizeof(dwOff));
    RegSetValueExW(hkeyUser, L"DisableLockingMemory", 0, REG_DWORD, reinterpret_cast<const BYTE *>(&dwOff), sizeof(dwOff));
    CDwmAppHost::RereadRegistrySettings();
    CHECK_EQ(CDwmAppHost::s_dwPreferences & 0x44, 0u);

    USERKEYS_TEST_RESTORE();
    UserKeys::SetSourceForTests(nullptr);
    s_hkeyHandedOver = nullptr;
    CDwmAppHost::s_dwPreferences = dwPreferencesBefore;
    CDwmAppHost::s_dwPolicies = dwPoliciesBefore;
    RegCloseKey(hkeyUser);
    RegDeleteKeyW(HKEY_CURRENT_USER, c_szUser);
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\OpenDWM-test");
}

#include "platform/CompositionRetry.h"

// PORT10: after a render-thread failure, Windows 10 tries composition again (src/platform/CompositionRetry.h): the
// failure is cleared after 0.5 s, later attempts wait longer, and a display change starts them again. Windows 7 never
// clears it. (The attempt's NotifyPolicyChange fails here: the tests have no session port.)
namespace
{
bool FailureClearedWithin(DWORD ms)
{
    for (DWORD t = 0; t < ms && CDwmAppHost::s_fRenderThreadFailure; t += 50)
        Sleep(50);
    return !CDwmAppHost::s_fRenderThreadFailure;
}
}

TEST(CompositionRetry_10240_TriesAgain)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    CompositionRetry::ResetForTests();
    CDwmAppHost::s_fRenderThreadFailure = true;
    CompositionRetry::RenderThreadFailed();
    CHECK(CDwmAppHost::s_fRenderThreadFailure);
    CHECK(FailureClearedWithin(3000));

    for (int i = 0; i < 5; ++i)
        CompositionRetry::RenderThreadFailed();     // the sixth attempt is 16 s away
    CDwmAppHost::s_fRenderThreadFailure = true;
    Sleep(1500);
    CHECK(CDwmAppHost::s_fRenderThreadFailure);
    CompositionRetry::DisplayChanged();
    CompositionRetry::RenderThreadFailed();         // the first again
    CHECK(FailureClearedWithin(3000));

    CompositionRetry::ResetForTests();
    CDwmAppHost::s_fRenderThreadFailure = false;
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}

TEST(CompositionRetry_Win7_DoesNotRetry)
{
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CompositionRetry::ResetForTests();
    CDwmAppHost::s_fRenderThreadFailure = true;
    CompositionRetry::RenderThreadFailed();
    Sleep(1200);
    CHECK(CDwmAppHost::s_fRenderThreadFailure);
    CompositionRetry::ResetForTests();
    CDwmAppHost::s_fRenderThreadFailure = false;
}

#include "platform/StartupGate.h"

// PORT10: Run's wait for the first composition decision (src/platform/StartupGate.h). Windows 10 waits for it, Windows 7
// never does, and once a decision was made the gate stays open.
namespace
{
DWORD WINAPI DecideLater(void *)
{
    Sleep(200);
    StartupGate::ModeDecided();
    return 0;
}
}

TEST(StartupGate_Win7_DoesNotWait)
{
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    StartupGate::ResetForTests();
    ULONGLONG ullStart = GetTickCount64();
    StartupGate::WaitForFirstModeDecision();
    CHECK(GetTickCount64() - ullStart < 1000);
}

TEST(StartupGate_10240_WaitsForFirstDecision)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    StartupGate::ResetForTests();
    HANDLE hThread = CreateThread(nullptr, 0, DecideLater, nullptr, 0, nullptr);
    CHECK(hThread != nullptr);
    ULONGLONG ullStart = GetTickCount64();
    StartupGate::WaitForFirstModeDecision();
    ULONGLONG ullWaited = GetTickCount64() - ullStart;
    CHECK(ullWaited >= 150);
    CHECK(ullWaited < 5000);
    if (hThread)
    {
        WaitForSingleObject(hThread, INFINITE);
        CloseHandle(hThread);
    }

    ullStart = GetTickCount64();
    StartupGate::WaitForFirstModeDecision();
    CHECK(GetTickCount64() - ullStart < 1000);

    StartupGate::ResetForTests();
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}

#include <stdio.h>
#include <string.h>

#include "Fakes.h"
#include "Globals.h"

// OpenDWM: the session's remote display (src/platform/RemoteDisplay.h, docs/rdp-plan.md step 4). On 10240 a remote
// session is on the console protocol, and its display has no WDDM flag; the GDI check takes it as it takes a WDDM
// display, and keeps every other rule.
namespace
{
struct GdiDisplay
{
    const WCHAR *pszString;
    DWORD dwStateFlags;
    DWORD cBits;
};
const GdiDisplay *s_rgGdiDisplays;
DWORD s_cGdiDisplays;

BOOL WINAPI FakeEnumDisplayDevices(LPCWSTR, DWORD i, DISPLAY_DEVICEW *p, DWORD)
{
    if (i >= s_cGdiDisplays)
        return FALSE;
    swprintf_s(p->DeviceName, L"\\\\.\\DISPLAY%u", i + 1);
    wcscpy_s(p->DeviceString, s_rgGdiDisplays[i].pszString);
    p->StateFlags = s_rgGdiDisplays[i].dwStateFlags;
    return TRUE;
}

// Step 1's session: the client's size, 32 Hz.
BOOL WINAPI FakeEnumDisplaySettings(LPCWSTR pszDevice, DWORD, DEVMODEW *p)
{
    p->dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
    p->dmBitsPerPel = s_rgGdiDisplays[pszDevice[11] - L'1'].cBits;
    p->dmPelsWidth = 1280;
    p->dmPelsHeight = 800;
    p->dmDisplayFrequency = 32;
    return TRUE;
}

// VerifyDisplayModesViaGDI on the console protocol, SQM off: the reason, 0 when it passes.
DWORD GdiReason(const GdiDisplay *rgDisplays, DWORD cDisplays, bool *pfOk)
{
    s_rgGdiDisplays = rgDisplays;
    s_cGdiDisplays = cDisplays;
    void *pfnDevices = Fakes::SetOwnImport("EnumDisplayDevicesW", (void *)&FakeEnumDisplayDevices);
    void *pfnSettings = Fakes::SetOwnImport("EnumDisplaySettingsW", (void *)&FakeEnumDisplaySettings);
    bool fCached = g_fSqmOptInCached, fOptedIn = g_fSqmOptedIn;
    g_fSqmOptInCached = true;
    g_fSqmOptedIn = false;
    UINT uProtocol = CDwmAppHost::s_protocolType;
    CDwmAppHost::s_protocolType = 0;

    GraphicsCapabilities capabilities;
    memset(&capabilities, 0, sizeof(capabilities));
    *pfOk = CDwmAppHost::VerifyDisplayModesViaGDI(&capabilities);

    CDwmAppHost::s_protocolType = uProtocol;
    g_fSqmOptInCached = fCached;
    g_fSqmOptedIn = fOptedIn;
    Fakes::SetOwnImport("EnumDisplaySettingsW", pfnSettings);
    Fakes::SetOwnImport("EnumDisplayDevicesW", pfnDevices);
    return capabilities.dwReason;
}
}

TEST(RemoteDisplay_GdiCheck)
{
    // Step 1, 10240: \\.\DISPLAY1 attached, primary, remote; \\.\DISPLAY2-16 the same driver, not attached.
    const DWORD c_dwSession = DISPLAY_DEVICE_ATTACHED_TO_DESKTOP | DISPLAY_DEVICE_PRIMARY_DEVICE | DISPLAY_DEVICE_REMOTE;
    const GdiDisplay rgSession[] = {
        {L"RDPUDD Chained DD", c_dwSession, 32},
        {L"RDPUDD Chained DD", DISPLAY_DEVICE_REMOTE, 32},
    };
    const GdiDisplay rgSession16[] = {{L"RDPUDD Chained DD", c_dwSession, 16}};
    const GdiDisplay rgMirror[] = {{L"RDPUDD Chained DD", c_dwSession | DISPLAY_DEVICE_MIRRORING_DRIVER, 32}};
    const GdiDisplay rgOther[] = {{L"VMware SVGA 3D", DISPLAY_DEVICE_ATTACHED_TO_DESKTOP | DISPLAY_DEVICE_PRIMARY_DEVICE, 32}};
    bool fOk = false;

    Platform::SetOsBuildForTests(Platform::c_build10240);
    CHECK_EQ(GdiReason(rgSession, ARRAYSIZE(rgSession), &fOk), 0);
    CHECK(fOk);
    CHECK_EQ(GdiReason(rgSession16, ARRAYSIZE(rgSession16), &fOk), 0x4000232C);
    CHECK(!fOk);
    CHECK_EQ(GdiReason(rgMirror, ARRAYSIZE(rgMirror), &fOk), 0x40002333);
    CHECK(!fOk);
    CHECK_EQ(GdiReason(rgOther, ARRAYSIZE(rgOther), &fOk), 0x4000232F);
    CHECK(!fOk);

    // Windows 7's remote display is RDPDD's, not 10240's driver (and a Windows 7 remote session is on the remote protocol,
    // where the WDDM rule does not apply).
    FakeDwm::BindPlatformFakes();
    CHECK_EQ(GdiReason(rgSession, ARRAYSIZE(rgSession), &fOk), 0x4000232F);
    CHECK(!fOk);
}

// OpenDWM (docs/rdp-plan.md Q7, I4): a session with no display attached passes the GDI check on every build. 19041's
// RdpIdd session lists its 16 devices unattached until the session's DWM has started; Windows 7 waited for a display.
// An attached display still decides.
TEST(NoDisplay_GdiCheck)
{
    // The 19041 VM's IDD session before its monitor arrives: RdpIdd's devices, not attached.
    const GdiDisplay rgIdd[] = {
        {L"Microsoft Remote Display Adapter", 0x04000000, 32},
        {L"Microsoft Remote Display Adapter", 0x04000000, 32},
    };
    const GdiDisplay rgIdd16[] = {
        {L"Microsoft Remote Display Adapter", 0x04000000, 32},
        {L"Microsoft Remote Display Adapter", 0x04000000 | DISPLAY_DEVICE_ATTACHED_TO_DESKTOP | 0x800000, 16},
    };
    const DWORD rgBuilds[] = {Platform::c_buildWin7Sp1, Platform::c_build10240, Platform::c_build19041};
    bool fOk = false;
    for (DWORD build : rgBuilds)
    {
        Platform::SetOsBuildForTests(build);
        CHECK_EQ(GdiReason(nullptr, 0, &fOk), 0);
        CHECK(fOk);
        CHECK_EQ(GdiReason(rgIdd, ARRAYSIZE(rgIdd), &fOk), 0);
        CHECK(fOk);
        CHECK_EQ(GdiReason(rgIdd16, ARRAYSIZE(rgIdd16), &fOk), 0x4000232C);
        CHECK(!fOk);
    }
    FakeDwm::BindPlatformFakes();
}

#include "platform/DisplayBroker.h"
#include "platform/WerHang.h"

// PORT10 (docs/rdp-plan.md §8.5 I5): the session's DWM hosts the display broker on 19041-19045 only. Windows 7 and
// 10240 have none, and a build after 19045 is not audited.
TEST(DisplayBroker_HostedOn19041Only)
{
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CHECK(!Platform::HostsDisplayBroker());
    Platform::SetOsBuildForTests(Platform::c_build10240);
    CHECK(!Platform::HostsDisplayBroker());
    Platform::SetOsBuildForTests(Platform::c_build19041);
    CHECK(Platform::HostsDisplayBroker());
    Platform::SetOsBuildForTests(Platform::c_build19045);
    CHECK(Platform::HostsDisplayBroker());
    Platform::SetOsBuildForTests(22000);
    CHECK(!Platform::HostsDisplayBroker());
    FakeDwm::BindPlatformFakes();
}

// PORT10: the performance dialog, whose answer turns composition off, is Windows 7's only: on later builds the notification
// of a slow composition (MIL_MESSAGE 7) does nothing. The fake dialog is already open, so that none is started.
TEST(CompositionExceeded_DialogOnWin7Only)
{
    FakeDwm::RealHost realHost;
    const FakeDwm::UiFakes uiBefore = FakeDwm::g_ui;
    const DWORD dwPreferencesBefore = CDwmAppHost::s_dwPreferences;
    const bool fIgnoreBefore = CDwmAppHost::s_fIgnoreCompositionTimeExceeded;
    const bool fDisabledBefore = CDwmAppHost::s_fCompositionDisabledDueToPoorPerformance;
    CDwmAppHost::s_dwPreferences = 0;
    CDwmAppHost::s_fIgnoreCompositionTimeExceeded = false;
    CDwmAppHost::s_fCompositionDisabledDueToPoorPerformance = false;

    static int s_cAsked;
    FakeDwm::g_ui.pfnIsActive = [](CTaskDialog *) { ++s_cAsked; return true; };
    MIL_MESSAGE message = {};
    message.type = 7;

    const DWORD rgBuilds[] = {Platform::c_buildWin7Rtm, Platform::c_buildWin7Sp1, 9200, Platform::c_build10240,
                              Platform::c_build19041};
    for (DWORD build : rgBuilds)
    {
        Platform::SetOsBuildForTests(build);
        s_cAsked = 0;
        CHECK_EQ(CDwmAppHost::OnTriggeredInfoNotification(&message), S_OK);
        CHECK_EQ(s_cAsked, Platform::IsWin7() ? 1 : 0);
        CHECK(!CDwmAppHost::s_fCompositionDisabledDueToPoorPerformance);
    }

    FakeDwm::g_ui = uiBefore;
    CDwmAppHost::s_dwPreferences = dwPreferencesBefore;
    CDwmAppHost::s_fIgnoreCompositionTimeExceeded = fIgnoreBefore;
    CDwmAppHost::s_fCompositionDisabledDueToPoorPerformance = fDisabledBefore;
    FakeDwm::BindPlatformFakes();
}

// WER's hang message in 19041's form, at the offsets its dwmghost.dll writes and reads (ReportHangInternal 0x180009468,
// CGhostProcess::CancelHangReporting 0x180007CA0).
TEST(WerHang_MessageWin10)
{
    static BYTE win7[WerHang::c_cbMessageWin7], msg[WerHang::c_cbMessageWin10];
    *(DWORD *)(win7 + 0x28) = 0x10000000;
    *(DWORD *)(win7 + 0x30) = 0x1234;
    *(DWORD *)(win7 + 0x34) = 0x5678;
    *(ULONGLONG *)(win7 + 0x38) = 0x9ABCD;
    wcscpy_s((WCHAR *)(win7 + 0x40), 260, L"Default");
    *(DWORD *)(win7 + 0x454) = 0x777;
    WerHang::ToMessageWin10(win7, msg);
    CHECK_EQ(*(DWORD *)msg, 0x05780550u);
    CHECK_EQ(*(DWORD *)(msg + 0x28), 0x10000000u);
    CHECK_EQ(*(DWORD *)(msg + 0x30), 0x1234u);
    CHECK_EQ(*(DWORD *)(msg + 0x34), 0u);
    CHECK_EQ(*(DWORD *)(msg + 0x70), 0x5678u);
    CHECK_EQ(*(DWORD *)(msg + 0x108), 0xC0000017u);
    CHECK_EQ(*(DWORD *)(msg + 0x144), 0xFFFFFFFFu);
    CHECK_EQ(*(ULONGLONG *)(msg + 0x148), 0x9ABCDull);
    CHECK(wcscmp((const WCHAR *)(msg + 0x150), L"Default") == 0);
    CHECK_EQ(*(DWORD *)(msg + 0x560), 0x1000u);
    CHECK_EQ(*(DWORD *)(msg + 0x564), 0x777u);

    // A cancellation names the process only.
    *(DWORD *)(win7 + 0x28) = 0x10000006;
    WerHang::ToMessageWin10(win7, msg);
    CHECK_EQ(*(DWORD *)(msg + 0x30), 0x1234u);
    CHECK_EQ(*(DWORD *)(msg + 0x70), 0u);
    CHECK_EQ(*(DWORD *)(msg + 0x108), 0u);

    // A reply: its type, the dialog's window at +0x30, two handles at the end.
    HANDLE hFirst, hSecond;
    memset(msg, 0, sizeof(msg));
    *(DWORD *)(msg + 0x28) = 0x10000005;
    *(ULONGLONG *)(msg + 0x30) = 0x40506;
    *(ULONGLONG *)(msg + 0x568) = 0x44;
    *(ULONGLONG *)(msg + 0x570) = 0x48;
    WerHang::FromReplyWin10(msg, win7, &hFirst, &hSecond);
    CHECK_EQ(*(DWORD *)(win7 + 0x28), 0x10000005u);
    CHECK_EQ(*(ULONGLONG *)(win7 + 0x30), 0x40506ull);
    CHECK_EQ((ULONGLONG)hFirst, 0x44ull);
    CHECK_EQ((ULONGLONG)hSecond, 0x48ull);
}
