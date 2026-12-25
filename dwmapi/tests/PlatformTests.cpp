// PORT10: the platform layer's 10240 path (src/platform/, docs/win10-plan.md Phase 2). The
// Windows 7 path is what every other test runs, with the fakes patched into its slots (Fakes.cpp).

#include "Test.h"

#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>

#include "DxRedirection.h"
#include "Exports.h"
#include "Fakes.h"
#include "Win32kPrivate.h"
#include "platform/Attributes.h"
#include "platform/Platform.h"

extern "C" {
HRESULT WINAPI DwmpStub_DwmShowContact();
HRESULT WINAPI DwmpStub_DwmpRenderFlick();
HRESULT WINAPI DwmpStub_DllCanUnloadNow();
HRESULT WINAPI DwmpStub_DllGetClassObject(REFCLSID, REFIID, void **ppv);
}

// Whether the DACL of a present's event (CreateDxBltEvent) lets this session's DWM account signal it.
static bool DwmMaySignalBltEvent(DWORD build)
{
    Platform::SetOsBuildForTests(build);
    HWND hwnd = CreateWindowExW(0, L"Static", nullptr, WS_POPUP, 0, 0, 64, 48, nullptr, nullptr, nullptr, nullptr);
    HANDLE hEvent = nullptr;
    ULONGLONG ullId = 0;
    CHECK_EQ(CreateDxBltEvent(hwnd, &hEvent, &ullId), S_OK);
    CHECK(hEvent != nullptr);

    DWORD dwSession = 0;
    CHECK(ProcessIdToSessionId(GetCurrentProcessId(), &dwSession));
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
    PSID pDwm = nullptr;
    CHECK(AllocateAndInitializeSid(&authority, 3, 90, 0, dwSession, 0, 0, 0, 0, 0, &pDwm));

    bool fAllowed = false;
    BYTE rgb[1024];
    DWORD cb = 0;
    BOOL fPresent = FALSE, fDefaulted = FALSE;
    PACL pDacl = nullptr;
    CHECK(GetKernelObjectSecurity(hEvent, DACL_SECURITY_INFORMATION, rgb, sizeof(rgb), &cb));
    CHECK(GetSecurityDescriptorDacl(rgb, &fPresent, &pDacl, &fDefaulted));
    for (WORD i = 0; pDacl && i < pDacl->AceCount; ++i)
    {
        ACCESS_ALLOWED_ACE *pAce = nullptr;
        if (GetAce(pDacl, i, reinterpret_cast<void **>(&pAce)) && pAce->Header.AceType == ACCESS_ALLOWED_ACE_TYPE &&
            (pAce->Mask & EVENT_MODIFY_STATE) && EqualSid(&pAce->SidStart, pDwm))
        {
            fAllowed = true;
        }
    }

    FreeSid(pDwm);
    CloseHandle(hEvent);
    DestroyWindow(hwnd);
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    return fAllowed;
}

TEST(Platform_DwmMaySignalBltEvent)
{
    CHECK(!DwmMaySignalBltEvent(Platform::c_buildWin7Sp1));     // the default security, as Windows 7's
    CHECK(DwmMaySignalBltEvent(Platform::c_build10240));
    CHECK(DwmMaySignalBltEvent(Platform::c_build19041));
}

TEST(Platform_10240_SwapChainsAreNotRedirected)
{
    Platform::SetOsBuildForTests(Platform::c_build10240);
    BYTE rgbBinding[0x218] = {};
    ULONGLONG hSwapChain = 0;
    SetLastError(0);
    CHECK(!SfmDxBindSwapChain(nullptr, rgbBinding, &hSwapChain));
    CHECK_EQ(GetLastError(), (DWORD)ERROR_NOT_SUPPORTED);
    SetLastError(0);
    CHECK(!SfmDxReleaseSwapChain(&hSwapChain, nullptr));
    CHECK_EQ(GetLastError(), (DWORD)ERROR_NOT_SUPPORTED);
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}

// The window attributes' kernel numbers (platform/Attributes.h): Windows 7's are DWMWA_To_WCS's, 10240's and
// 19041-19045's their own dwmapi's (10240's DwmSetWindowAttribute 0x1800017D0, 19041's 0x180003530), and a build without
// a table maps none.
TEST(Platform_WindowAttributeNumbers)
{
    struct Case { DWORD dwAttribute; int win7; int build10240; int build19041; } rg[] = {    // -1: E_INVALIDARG
        { 0, -1, -1, -1 },  { 1, 1, 1, 1 },     { 2, 2, 2, 2 },     { 7, 7, 7, 7 },
        { 8, 8, -1, -1 },   // Flip3D policy: Windows 7 only; its get alone comes here (LocalApi.cpp, PROTOCOL 1.2)
        { 9, 9, 8, 8 },     // extended frame bounds
        { 10, 10, 9, 9 },   // has iconic bitmap
        { 11, 17, 16, 16 }, // disallow peek (Windows 7's 17 is 10240's cloak)
        { 12, 14, 13, 13 }, // excluded from peek
        { 13, -1, 17, 17 }, // cloak
        { 14, -1, 18, 18 }, // cloaked
        { 15, -1, 20, 20 }, // freeze representation
        { 16, -1, -1, 25 }, // passive update mode
        { 17, -1, -1, -1 }, { 18, -1, -1, -1 }, { 19, -1, -1, -1 },     // 19041: the tab shell's
        { 20, -1, -1, 26 }, // immersive dark mode
        { 21, -1, -1, -1 },
        { 0x10000, 11, 10, 10 }, { 0x10001, 12, 11, 11 }, { 0x10002, 13, 12, 12 }, { 0x10003, -1, -1, -1 },
    };
    const DWORD rgBuilds[] = {Platform::c_buildWin7Sp1, Platform::c_build10240, 10586, 19040, Platform::c_build19041,
                              19044, Platform::c_build19045, 19046};
    for (DWORD build : rgBuilds)
    {
        Platform::SetOsBuildForTests(build);
        const bool f19041 = build >= Platform::c_build19041 && build <= Platform::c_build19045;
        for (const Case &c : rg)
        {
            int expected = build == Platform::c_buildWin7Sp1 ? c.win7 : build == Platform::c_build10240 ? c.build10240 :
                           f19041 ? c.build19041 : -1;
            DWORD dwKernel = 0x5555;
            bool fMapped = Platform::WindowAttributeToKernel(c.dwAttribute, &dwKernel);
            CHECK_EQ(fMapped ? (int)dwKernel : -1, expected);
        }
    }
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}

TEST(Platform_10240_StubsFailPromptly)
{
    CHECK_EQ(DwmpStub_DwmShowContact(), E_NOTIMPL);
    CHECK_EQ(DwmpStub_DwmpRenderFlick(), E_NOTIMPL);
    CHECK_EQ(DwmpStub_DllCanUnloadNow(), S_FALSE);
    void *pv = &pv;
    const GUID guidNull = {};
    CHECK_EQ(DwmpStub_DllGetClassObject(guidNull, guidNull, &pv), CLASS_E_CLASSNOTAVAILABLE);
    CHECK(pv == nullptr);
}

// 10240's DwmpAllocateSecurityDescriptor (#205) and DwmpFreeSecurityDescriptor (#206), on any build: a valid descriptor
// whose DACL has one ACE, allowing the mask to this session's DWM account (S-1-5-90-0-<session>), freed from the
// process heap.
TEST(Platform_10240_SecurityDescriptor)
{
    DWORD dwSession = 0;
    CHECK(ProcessIdToSessionId(GetCurrentProcessId(), &dwSession));
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
    PSID pExpected = nullptr;
    CHECK(AllocateAndInitializeSid(&authority, 3, 90, 0, dwSession, 0, 0, 0, 0, 0, &pExpected));

    PSECURITY_DESCRIPTOR psd = nullptr;
    const ACCESS_MASK dwAccess = SYNCHRONIZE | EVENT_MODIFY_STATE;
    CHECK_EQ(DwmpAllocateSecurityDescriptor(&psd, dwAccess), S_OK);
    CHECK(psd != nullptr);
    if (psd && pExpected)
    {
        CHECK(IsValidSecurityDescriptor(psd));
        BOOL fPresent = FALSE, fDefaulted = TRUE;
        PACL pDacl = nullptr;
        CHECK(GetSecurityDescriptorDacl(psd, &fPresent, &pDacl, &fDefaulted));
        CHECK(fPresent && !fDefaulted && pDacl != nullptr);
        if (pDacl)
        {
            CHECK_EQ(pDacl->AceCount, (WORD)1);
            ACCESS_ALLOWED_ACE *pAce = nullptr;
            CHECK(GetAce(pDacl, 0, reinterpret_cast<void **>(&pAce)));
            if (pAce)
            {
                CHECK_EQ(pAce->Header.AceType, (BYTE)ACCESS_ALLOWED_ACE_TYPE);
                CHECK_EQ(pAce->Mask, dwAccess);
                CHECK(EqualSid(&pAce->SidStart, pExpected));
            }
        }
        // It works as a descriptor: an event made with it opens for the mask in this process.
        SECURITY_ATTRIBUTES sa = {sizeof(sa), psd, FALSE};
        HANDLE hEvent = CreateEventW(&sa, TRUE, FALSE, nullptr);
        CHECK(hEvent != nullptr);
        if (hEvent)
            CloseHandle(hEvent);
    }
    CHECK(DwmpFreeSecurityDescriptor(psd));
    CHECK(DwmpFreeSecurityDescriptor(nullptr));
    if (pExpected)
        FreeSid(pExpected);
}

// 10240's transitions (#139, #141, #180) and desktop thumbnail (#142), with fakes of user32's system call stubs:
// the arguments pass through, a failure is HRESULT_FROM_WIN32 of the last error (none: S_OK, as 10240's), and an owned
// window's transition sets 0x80000000 and keeps the target's low 12 bits. Windows 7 has neither call: E_NOTIMPL.
namespace
{
struct TransitionCall
{
    int cCalls;
    HWND hwnd;
    DWORD dwTarget;
    const RECT *rgpRect[5];
} s_transition;
BOOL s_fCallResult;
DWORD s_dwCallError;

BOOL WINAPI FakeSetWindowCompositionTransition(HWND hwnd, DWORD dwTarget, const RECT *prc1, const RECT *prc2,
                                               const RECT *prc3, const RECT *prc4, const RECT *prc5)
{
    s_transition = {s_transition.cCalls + 1, hwnd, dwTarget, {prc1, prc2, prc3, prc4, prc5}};
    SetLastError(s_dwCallError);
    return s_fCallResult;
}

struct DesktopThumbnailCall
{
    int cCalls;
    HWND hwnd;
    const RECT *prc1;
    const RECT *prc2;
    BOOLEAN fFlag;
    DWORD dwValue;
} s_desktopThumbnail;

BOOL WINAPI FakeUpdateDefaultDesktopThumbnail(HWND hwnd, const RECT *prc1, const RECT *prc2, BOOLEAN fFlag,
                                              DWORD dwValue)
{
    s_desktopThumbnail = {s_desktopThumbnail.cCalls + 1, hwnd, prc1, prc2, fFlag, dwValue};
    SetLastError(s_dwCallError);
    return s_fCallResult;
}
}

TEST(Platform_10240_TransitionWindow)
{
    HWND hwndOwner = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    HWND hwndOwned = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, 10, 10, hwndOwner, nullptr, nullptr, nullptr);
    CHECK(hwndOwner && hwndOwned);
    RECT rgrc[5] = {};

    // Windows 7: no call. An owned window of this process still reaches it; the others are refused first.
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CHECK_EQ(DwmpTransitionWindow(hwndOwner, 1), E_NOTIMPL);
    CHECK_EQ(DwmpTransitionWindowWithRects(hwndOwner, 1, rgrc, rgrc + 1, nullptr, nullptr, nullptr), E_NOTIMPL);
    CHECK_EQ(DwmTransitionOwnedWindow(hwndOwned, DWMTRANSITION_OWNEDWINDOW_REPOSITION), E_NOTIMPL);
    CHECK_EQ(DwmTransitionOwnedWindow(hwndOwner, DWMTRANSITION_OWNEDWINDOW_REPOSITION), E_INVALIDARG);

    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppSet = Platform::SlotForTests("SetWindowCompositionTransition");
    CHECK(ppSet != nullptr);
    if (!ppSet || !hwndOwner || !hwndOwned)
    {
        Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
        return;
    }
    *ppSet = reinterpret_cast<void *>(&FakeSetWindowCompositionTransition);
    s_transition = {};
    s_fCallResult = TRUE;
    s_dwCallError = 0;

    CHECK_EQ(DwmpTransitionWindow(hwndOwner, 7), S_OK);
    CHECK_EQ(s_transition.cCalls, 1);
    CHECK(s_transition.hwnd == hwndOwner);
    CHECK_EQ(s_transition.dwTarget, 7u);
    for (int i = 0; i < 5; ++i)
        CHECK(s_transition.rgpRect[i] == nullptr);

    CHECK_EQ(DwmpTransitionWindowWithRects(hwndOwner, 3, rgrc, rgrc + 1, rgrc + 2, rgrc + 3, rgrc + 4), S_OK);
    for (int i = 0; i < 5; ++i)
        CHECK(s_transition.rgpRect[i] == rgrc + i);

    // Refused by win32k: the last error as an HRESULT; a refusal without one is S_OK, as 10240's.
    s_fCallResult = FALSE;
    s_dwCallError = ERROR_INVALID_HANDLE;
    CHECK_EQ(DwmpTransitionWindow(hwndOwner, 7), HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE));
    s_dwCallError = 0;
    CHECK_EQ(DwmpTransitionWindow(hwndOwner, 7), S_OK);
    s_fCallResult = TRUE;

    // Owned windows: the target's low 12 bits and 0x80000000 (DWMTRANSITION_OWNEDWINDOW_NULL is -1).
    CHECK_EQ(DwmTransitionOwnedWindow(hwndOwned, DWMTRANSITION_OWNEDWINDOW_REPOSITION), S_OK);
    CHECK(s_transition.hwnd == hwndOwned);
    CHECK_EQ(s_transition.dwTarget, 0x80000000u);
    CHECK_EQ(DwmTransitionOwnedWindow(hwndOwned, DWMTRANSITION_OWNEDWINDOW_NULL), S_OK);
    CHECK_EQ(s_transition.dwTarget, 0x80000FFFu);
    CHECK_EQ(DwmTransitionOwnedWindow(hwndOwned, (DWMTRANSITION_OWNEDWINDOW_TARGET)0x1234), S_OK);
    CHECK_EQ(s_transition.dwTarget, 0x80000234u);

    // Not an owned top-level window of this process: refused before the call.
    const int cCalls = s_transition.cCalls;
    CHECK_EQ(DwmTransitionOwnedWindow(hwndOwner, DWMTRANSITION_OWNEDWINDOW_REPOSITION), E_INVALIDARG);
    CHECK_EQ(DwmTransitionOwnedWindow(GetDesktopWindow(), DWMTRANSITION_OWNEDWINDOW_REPOSITION), E_INVALIDARG);
    CHECK_EQ(DwmTransitionOwnedWindow(nullptr, DWMTRANSITION_OWNEDWINDOW_REPOSITION), E_INVALIDARG);
    CHECK_EQ(s_transition.cCalls, cCalls);

    DestroyWindow(hwndOwned);
    DestroyWindow(hwndOwner);
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}

TEST(Platform_10240_UpdateDesktopThumbnail)
{
    RECT rc1 = {0, 0, 1, 1}, rc2 = {0, 0, 2, 2};
    HWND hwnd = reinterpret_cast<HWND>(0x1234);

    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CHECK_EQ(DwmpUpdateDesktopThumbnail(hwnd, &rc1, &rc2, TRUE, 5), E_NOTIMPL);

    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppUpdate = Platform::SlotForTests("UpdateDefaultDesktopThumbnail");
    CHECK(ppUpdate != nullptr);
    if (!ppUpdate)
    {
        Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
        return;
    }
    *ppUpdate = reinterpret_cast<void *>(&FakeUpdateDefaultDesktopThumbnail);
    s_desktopThumbnail = {};
    s_fCallResult = TRUE;
    s_dwCallError = 0;

    CHECK_EQ(DwmpUpdateDesktopThumbnail(hwnd, &rc1, &rc2, TRUE, 5), S_OK);
    CHECK_EQ(s_desktopThumbnail.cCalls, 1);
    CHECK(s_desktopThumbnail.hwnd == hwnd && s_desktopThumbnail.prc1 == &rc1 && s_desktopThumbnail.prc2 == &rc2);
    CHECK(s_desktopThumbnail.fFlag == TRUE);
    CHECK_EQ(s_desktopThumbnail.dwValue, 5u);

    s_fCallResult = FALSE;
    s_dwCallError = ERROR_ACCESS_DENIED;
    CHECK_EQ(DwmpUpdateDesktopThumbnail(nullptr, &rc1, &rc2, FALSE, 0), HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED));
    s_fCallResult = TRUE;
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}

// 19041-19045: the same two win32k calls, with 10240's arguments (Bindings.inl's _ALSO lines; docs/win10-19041-plan.md
// §7 Q7).
TEST(Platform_19041_TransitionAndDesktopThumbnail)
{
    Platform::SetOsBuildForTests(Platform::c_build19041);
    void **ppSet = Platform::SlotForTests("SetWindowCompositionTransition");
    void **ppUpdate = Platform::SlotForTests("UpdateDefaultDesktopThumbnail");
    CHECK(ppSet != nullptr && ppUpdate != nullptr);
    if (ppSet && ppUpdate)
    {
        *ppSet = reinterpret_cast<void *>(&FakeSetWindowCompositionTransition);
        *ppUpdate = reinterpret_cast<void *>(&FakeUpdateDefaultDesktopThumbnail);
        s_transition = {};
        s_desktopThumbnail = {};
        s_fCallResult = TRUE;
        s_dwCallError = 0;
        HWND hwnd = reinterpret_cast<HWND>(0x1234);
        RECT rc1 = {0, 0, 1, 1}, rc2 = {0, 0, 2, 2};
        CHECK_EQ(DwmpTransitionWindow(hwnd, 7), S_OK);
        CHECK_EQ(s_transition.cCalls, 1);
        CHECK_EQ(s_transition.dwTarget, 7u);
        CHECK_EQ(DwmpUpdateDesktopThumbnail(hwnd, &rc1, &rc2, TRUE, 5), S_OK);
        CHECK_EQ(s_desktopThumbnail.cCalls, 1);
    }
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}

// The DX redirection's update hint (user32 #1554, src/platform/Imports.cpp) is a binding of Windows 7 and 10240. 19041's
// #1554 is another function (dummyImmUnlockIMC), and 19041 has no hint: none goes out there, and the callers ignore
// the result.
namespace
{
int s_cHints;
BOOL WINAPI FakeHintDxUpdate(HWND, const RECT *)
{
    ++s_cHints;
    return TRUE;
}
}

TEST(Platform_19041_NoDxUpdateHint)
{
    RECT rc = {0, 0, 1, 1};
    s_cHints = 0;
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppHint = Platform::SlotForTests("DwmHintDxUpdate");
    CHECK(ppHint != nullptr);
    if (ppHint)
    {
        *ppHint = reinterpret_cast<void *>(&FakeHintDxUpdate);
        CHECK(DwmHintDxUpdate(nullptr, &rc));
        CHECK_EQ(s_cHints, 1);
    }
    Platform::SetOsBuildForTests(Platform::c_build19041);
    CHECK(!Platform::IsBindingForBuild(Platform::Bind_DwmHintDxUpdate));
    CHECK(Platform::SlotForTests("DwmHintDxUpdate") == nullptr);
    SetLastError(0);
    CHECK(!DwmHintDxUpdate(nullptr, &rc));
    CHECK_EQ(GetLastError(), (DWORD)ERROR_NOT_SUPPORTED);
    CHECK_EQ(s_cHints, ppHint ? 1 : 0);
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}

// 19041's DwmpResetColorizationParameters (#168), on a key that stands in for HKEY_CURRENT_USER: the six values go, the
// others stay, and a user without the key gets S_OK too.
TEST(Platform_19041_ResetColorizationParameters)
{
    const WCHAR c_szTestKey[] = L"Software\\OpenDwmTests_ResetColorization";
    const WCHAR c_szDwm[] = L"Software\\Microsoft\\Windows\\DWM";
    const WCHAR *const rgpszGone[] = {L"ColorizationColor", L"ColorizationColorBalance", L"ColorizationAfterglow",
                                      L"ColorizationAfterglowBalance", L"ColorizationBlurBalance",
                                      L"EnableWindowColorization"};
    const WCHAR *const rgpszKept[] = {L"ColorizationGlassAttribute", L"ColorizationOpaqueBlend",
                                      L"ColorizationGlassReflectionIntensity", L"AccentColor"};
    RegDeleteTreeW(HKEY_CURRENT_USER, c_szTestKey);
    HKEY hUser = nullptr;
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szTestKey, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hUser, nullptr),
             (LSTATUS)ERROR_SUCCESS);
    if (!hUser)
        return;
    const DWORD dw = 7;
    for (const WCHAR *psz : rgpszGone)
        CHECK_EQ(RegSetKeyValueW(hUser, c_szDwm, psz, REG_DWORD, &dw, sizeof(dw)), (LSTATUS)ERROR_SUCCESS);
    for (const WCHAR *psz : rgpszKept)
        CHECK_EQ(RegSetKeyValueW(hUser, c_szDwm, psz, REG_DWORD, &dw, sizeof(dw)), (LSTATUS)ERROR_SUCCESS);

    LSTATUS status = RegOverridePredefKey(HKEY_CURRENT_USER, hUser);
    CHECK_EQ(status, (LSTATUS)ERROR_SUCCESS);
    if (status == ERROR_SUCCESS)    // else the reset would reach the real user's values
    {
        CHECK_EQ(DwmpResetColorizationParameters(), S_OK);
        for (const WCHAR *psz : rgpszGone)
            CHECK_EQ(RegGetValueW(hUser, c_szDwm, psz, RRF_RT_ANY, nullptr, nullptr, nullptr), (LSTATUS)ERROR_FILE_NOT_FOUND);
        for (const WCHAR *psz : rgpszKept)
            CHECK_EQ(RegGetValueW(hUser, c_szDwm, psz, RRF_RT_ANY, nullptr, nullptr, nullptr), (LSTATUS)ERROR_SUCCESS);
        RegDeleteTreeW(hUser, L"Software");
        CHECK_EQ(DwmpResetColorizationParameters(), S_OK);
        RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
    }
    RegCloseKey(hUser);
    RegDeleteTreeW(HKEY_CURRENT_USER, c_szTestKey);
}

// Windows 10's DwmpGet/SetColorizationParameters (#127, #131), on a key that stands in for HKEY_CURRENT_USER: the seven
// values under Windows 10's names; Windows 7's transparency and reflections stay as they are. No DWM is needed.
TEST(Platform_Windows10_CallerColorization)
{
    const WCHAR c_szTestKey[] = L"Software\\OpenDwmTests_CallerColorization";
    const WCHAR c_szDwm[] = L"Software\\Microsoft\\Windows\\DWM";
    RegDeleteTreeW(HKEY_CURRENT_USER, c_szTestKey);
    HKEY hUser = nullptr;
    CHECK_EQ(RegCreateKeyExW(HKEY_CURRENT_USER, c_szTestKey, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &hUser, nullptr),
             (LSTATUS)ERROR_SUCCESS);
    if (!hUser)
        return;
    const auto Get = [&](const WCHAR *psz) {
        DWORD dw = 0xDDDD, cb = sizeof(dw);
        RegGetValueW(hUser, c_szDwm, psz, RRF_RT_REG_DWORD, nullptr, &dw, &cb);
        return dw;
    };
    LSTATUS status = RegOverridePredefKey(HKEY_CURRENT_USER, hUser);
    CHECK_EQ(status, (LSTATUS)ERROR_SUCCESS);
    if (status == ERROR_SUCCESS)    // else the set would reach the real user's values
    {
        DWORD rgdw[7] = {};
        Platform::SetOsBuildForTests(Platform::c_build19041);
        CHECK_EQ(DwmpGetColorizationParameters(rgdw), HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
        Platform::SetOsBuildForTests(Platform::c_build10240);
        CHECK_EQ(DwmpGetColorizationParameters(rgdw), S_OK);        // 10240's DWM's defaults
        CHECK_EQ(rgdw[0], 0xFF409EFEu);
        CHECK_EQ(rgdw[5], 1u);

        Platform::SetOsBuildForTests(Platform::c_build19041);
        const DWORD dwOpaque = 0;
        RegSetKeyValueW(hUser, c_szDwm, L"ColorizationOpaqueBlend", REG_DWORD, &dwOpaque, sizeof(dwOpaque));
        const DWORD c_rgdwSet[7] = {0xC44E0091, 0xC44E0092, 89, 10, 101, 1, 1};
        DwmpSetColorizationParameters(c_rgdwSet, 1);                // not saved
        CHECK_EQ(Get(L"ColorizationColor"), 0xDDDDu);
        DwmpSetColorizationParameters(c_rgdwSet, 0);
        CHECK_EQ(Get(L"ColorizationColor"), 0xC44E0091u);
        CHECK_EQ(Get(L"ColorizationAfterglow"), 0xC44E0092u);
        CHECK_EQ(Get(L"ColorizationColorBalance"), 89u);
        CHECK_EQ(Get(L"EnableWindowColorization"), 1u);
        CHECK_EQ(Get(L"ColorizationGlassAttribute"), 1u);
        CHECK_EQ(Get(L"ColorizationOpaqueBlend"), 0u);
        CHECK_EQ(Get(L"ColorizationGlassReflectionIntensity"), 0xDDDDu);
        CHECK_EQ(DwmpGetColorizationParameters(rgdw), S_OK);
        CHECK_EQ(rgdw[1], 0xC44E0092u);
        CHECK_EQ(rgdw[4], 73u);                                     // a balance over 100: the default
        CHECK_EQ(rgdw[6], 1u);
        Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
        RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
    }
    RegCloseKey(hUser);
    RegDeleteTreeW(HKEY_CURRENT_USER, c_szTestKey);
}

// 19041's DwmpCreateSessionShutdownEvent (#170): a session that does not exist has no \\Sessions\\<id>\\Windows
// (STATUS_OBJECT_PATH_NOT_FOUND as an HRESULT), and the caller's handle is left alone. Only SYSTEM can create the event of
// a real session: dwmapi/tools/vmprobe/dwmapinames.cpp does it on a VM.
TEST(Platform_19041_SessionShutdownEvent)
{
    HANDLE hEvent = nullptr;
    CHECK_EQ(DwmpCreateSessionShutdownEvent(0x7FFFFFFF, &hEvent), (HRESULT)0xD000003A);
    CHECK(hEvent == nullptr);
}

// 19041's DwmGetUnmetTabRequirements succeeds, and says that the system has no tabs (DWMTWR_IMPLEMENTED_BY_SYSTEM), for
// any window or none.
TEST(Platform_19041_UnmetTabRequirements)
{
    DWORD dwRequirements = 0xCCCCCCCC;
    CHECK_EQ(DwmGetUnmetTabRequirements(nullptr, &dwRequirements), S_OK);
    CHECK_EQ(dwRequirements, 1u);
}

// 19041's #100 (platform/DxSurface19041.cpp) answers without the DWM: win32k's surface for every format, 0x00263008 when
// it is on another adapter, and a shared texture for a caller that cannot present to win32k's.
namespace
{
ULONGLONG s_luidSurface19041;

BOOL WINAPI FakeGetDxSharedSurface19041(HWND, ULONGLONG *phSurface, ULONGLONG *pluid, DWORD *pdwFormat, DWORD *,
                                        ULONGLONG *pullHandle)
{
    *phSurface = 0x1234;
    *pluid = s_luidSurface19041;
    *pdwFormat = 87;
    *pullHandle = 0x5678;
    return TRUE;
}

BOOL WINAPI FakeNoDxSharedSurface19041(HWND, ULONGLONG *, ULONGLONG *, DWORD *, DWORD *, ULONGLONG *)
{
    SetLastError(ERROR_INVALID_FUNCTION);
    return FALSE;
}

UINT WINAPI FakeCompositionId19041() { return 0; }
BOOL WINAPI FakeComposited19041() { return TRUE; }
}

TEST(Platform_19041_SharedSurface)
{
    Platform::SetOsBuildForTests(Platform::c_build19041);
    HWND hwnd = CreateWindowExW(0, L"Static", nullptr, WS_POPUP, 0, 0, 64, 48, nullptr, nullptr, nullptr, nullptr);
    CHECK(hwnd != nullptr);
    {
        Fakes::Scoped id("GDI32.dll", "#1005", reinterpret_cast<void *>(&FakeCompositionId19041));
        Fakes::Scoped composited("USER32.dll", "IsThreadDesktopComposited", reinterpret_cast<void *>(&FakeComposited19041));
        ULONGLONG ullSurface, ullHandle;
        {
            Fakes::Scoped surface("USER32.dll", "DwmGetDxSharedSurface", reinterpret_cast<void *>(&FakeGetDxSharedSurface19041));
            s_luidSurface19041 = 7;
            const DWORD rgFormats[] = {87, 24, 10, 2};
            for (DWORD dwIn : rgFormats)
            {
                DWORD dwFormat = dwIn;
                CHECK_EQ(DwmpDxGetWindowSharedSurface(hwnd, 7, 0, 0x10, &dwFormat, &ullSurface, &ullHandle), (HRESULT)0x00263005);
                CHECK(ullSurface == 0x1234 && ullHandle == 0x5678 && dwFormat == 87);
            }
            DWORD dwFormat = 87;
            CHECK_EQ(DwmpDxGetWindowSharedSurface(hwnd, 8, 0, 0x10, &dwFormat, &ullSurface, &ullHandle), (HRESULT)0x00263008);
            CHECK_EQ(DwmpDxGetWindowSharedSurface(hwnd, 8, 0, 0x90, &dwFormat, &ullSurface, &ullHandle), (HRESULT)0x00263005);
            // Restricted content: no surface.
            CHECK_EQ(DwmpDxGetWindowSharedSurface(hwnd, 7, 0, 0x18, &dwFormat, &ullSurface, &ullHandle), S_OK);
            CHECK(ullSurface == 0);
        }
        {
            Fakes::Scoped surface("USER32.dll", "DwmGetDxSharedSurface", reinterpret_cast<void *>(&FakeNoDxSharedSurface19041));
            DWORD dwFormat = 87;
            CHECK_EQ(DwmpDxGetWindowSharedSurface(hwnd, 7, 0, 0x10, &dwFormat, &ullSurface, &ullHandle), (HRESULT)0x00263008);
            CHECK(ullSurface == 0);
        }

        // Flags 0: the proxy texture, here on the first adapter. The same one until the window's size changes.
        typedef HRESULT(WINAPI * PFN_CreateDXGIFactory)(REFIID, void **);
        PFN_CreateDXGIFactory pfnFactory = reinterpret_cast<PFN_CreateDXGIFactory>(
            GetProcAddress(LoadLibraryW(L"dxgi.dll"), "CreateDXGIFactory"));
        PFN_D3D11_CREATE_DEVICE pfnDevice = reinterpret_cast<PFN_D3D11_CREATE_DEVICE>(
            GetProcAddress(LoadLibraryW(L"d3d11.dll"), "D3D11CreateDevice"));
        IDXGIFactory *pFactory = nullptr;
        IDXGIAdapter *pAdapter = nullptr;
        ID3D11Device *pDevice = nullptr;
        if (SUCCEEDED(pfnFactory(__uuidof(IDXGIFactory), (void **)&pFactory)) && SUCCEEDED(pFactory->EnumAdapters(0, &pAdapter)) &&
            SUCCEEDED(pfnDevice(pAdapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &pDevice, nullptr, nullptr)))
        {
            DXGI_ADAPTER_DESC adapter;
            pAdapter->GetDesc(&adapter);
            ULONGLONG luid = ((ULONGLONG)(DWORD)adapter.AdapterLuid.HighPart << 32) | adapter.AdapterLuid.LowPart;
            ULONGLONG ullFirst = 0;
            for (int i = 0; i < 3; ++i)
            {
                if (i == 2)
                    SetWindowPos(hwnd, nullptr, 0, 0, 80, 50, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                DWORD dwFormat = 88;
                CHECK_EQ(DwmpDxGetWindowSharedSurface(hwnd, luid, 0, 0, &dwFormat, &ullSurface, &ullHandle), S_OK);
                CHECK(ullSurface != 0 && dwFormat == 87);
                CHECK(ullHandle == (ullSurface | ((ULONGLONG)(ULONG_PTR)hwnd << 32) | 0x8000000000000000ull));
                if (i == 1)
                    CHECK(ullSurface == ullFirst);
                ullFirst = ullSurface;
                ID3D11Texture2D *pTexture = nullptr;
                CHECK(SUCCEEDED(pDevice->OpenSharedResource((HANDLE)(ULONG_PTR)ullSurface, __uuidof(ID3D11Texture2D), (void **)&pTexture)));
                if (pTexture)
                {
                    D3D11_TEXTURE2D_DESC desc;
                    pTexture->GetDesc(&desc);
                    CHECK(desc.Width == (i == 2 ? 80u : 64u) && desc.Height == (i == 2 ? 50u : 48u));
                    pTexture->Release();
                }
            }
        }
        if (pDevice)
            pDevice->Release();
        if (pAdapter)
            pAdapter->Release();
        if (pFactory)
            pFactory->Release();
    }
    DestroyWindow(hwnd);
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}

// The built DLL: a 10240 NONAME ordinal and a 10240 name reach the stubs.
TEST(Platform_BuiltDllExportsTheStubs)
{
    HMODULE hDll = LoadLibraryW(_CRT_WIDE(DWMAPI_BUILT_DLL_PATH));
    CHECK(hDll != nullptr);
    if (!hDll)
        return;
    typedef HRESULT(WINAPI * PFN_VOID)();
    PFN_VOID pfn146 = reinterpret_cast<PFN_VOID>(GetProcAddress(hDll, MAKEINTRESOURCEA(146)));
    PFN_VOID pfnShowContact = reinterpret_cast<PFN_VOID>(GetProcAddress(hDll, "DwmShowContact"));
    CHECK(pfn146 != nullptr && pfnShowContact != nullptr);
    if (pfn146 && pfnShowContact)
    {
        CHECK_EQ(pfn146(), E_NOTIMPL);
        CHECK_EQ(pfnShowContact(), E_NOTIMPL);
    }
    // 19041's NONAME #169 (no caller) is a stub; #168 and #170 are not (Platform_19041_*). #136 and #137 are the security descriptor calls, which 10240's
    // and 19041's d3d9 import by ordinal although both export them by name (gen_portable_exports.py, rule 3).
    PFN_VOID pfn169 = reinterpret_cast<PFN_VOID>(GetProcAddress(hDll, MAKEINTRESOURCEA(169)));
    CHECK(pfn169 != nullptr);
    if (pfn169)
        CHECK_EQ(pfn169(), E_NOTIMPL);
    CHECK(GetProcAddress(hDll, MAKEINTRESOURCEA(168)) != nullptr);
    CHECK(GetProcAddress(hDll, MAKEINTRESOURCEA(170)) != nullptr);
    FARPROC pfnAllocate = GetProcAddress(hDll, "DwmpAllocateSecurityDescriptor");
    FARPROC pfnFree = GetProcAddress(hDll, "DwmpFreeSecurityDescriptor");
    CHECK(pfnAllocate != nullptr && pfnAllocate == GetProcAddress(hDll, MAKEINTRESOURCEA(136)));
    CHECK(pfnFree != nullptr && pfnFree == GetProcAddress(hDll, MAKEINTRESOURCEA(137)));
    CHECK(FreeLibrary(hDll));
}

// D5a (docs/dcomp-plan.md): 10240's DwmpCreateSharedThumbnailVisual. A fake DirectComposition device (its internal
// interface's CreateSharedResource and OpenSharedResourceHandle, at 10240's slots) and a fake kernel registration (dcomp
// #1018) see what our dwmapi asks: the properties' checks, the kernel's flags, the id, the visual's handle (closed after),
// and the visual the caller gets only when the registration succeeds. Windows 7 has no DirectComposition: E_NOTIMPL.
namespace
{
const IID c_iidDeviceInternal = {0xd14b6158, 0xc3fa, 0x4bce, {0x9c, 0x1f, 0xb6, 0x1d, 0x86, 0x65, 0xea, 0xb0}};
const IID c_iidVisual2 = {0xe8de1639, 0x4331, 0x4b26, {0xbc, 0x5f, 0x6a, 0x32, 0x1d, 0x34, 0x7a, 0x85}};

// A COM object of one interface: a vtable of 29 slots, QueryInterface, AddRef and Release first.
struct FakeObject
{
    void **pVtbl;
    LONG cRef;
};

HRESULT STDMETHODCALLTYPE FakeQueryInterface(FakeObject *pThis, REFIID riid, void **ppv);
ULONG STDMETHODCALLTYPE FakeAddRef(FakeObject *pThis) { return ++pThis->cRef; }
ULONG STDMETHODCALLTYPE FakeRelease(FakeObject *pThis) { return --pThis->cRef; }

FakeObject s_device, s_visual;
HANDLE s_hVisual;
HRESULT s_hrRegister;
struct Registered
{
    HWND hwndDestination, hwndSource;
    DWORD dwFlags, dwPropertyFlags;
    RECT rcDestination, rcSource;
    BYTE opacity;
    LARGE_INTEGER id;
    HANDLE hVisual;
    bool fHandleOpen;
} s_registered;

HRESULT STDMETHODCALLTYPE FakeCreateSharedResource(FakeObject *pThis, REFIID riid, void **ppv)
{
    CHECK(pThis == &s_device);
    if (riid != c_iidVisual2)
        return E_NOINTERFACE;
    ++s_visual.cRef;
    *ppv = &s_visual;
    return S_OK;
}

HRESULT STDMETHODCALLTYPE FakeOpenSharedResourceHandle(FakeObject *pThis, IUnknown *pResource, HANDLE *phResource)
{
    CHECK(pThis == &s_device);
    CHECK(pResource == reinterpret_cast<IUnknown *>(&s_visual));
    s_hVisual = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    *phResource = s_hVisual;
    return S_OK;
}

HRESULT STDMETHODCALLTYPE FakeQueryInterface(FakeObject *pThis, REFIID riid, void **ppv)
{
    if (pThis == &s_device && riid == c_iidDeviceInternal)
    {
        ++pThis->cRef;
        *ppv = pThis;
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

HRESULT WINAPI FakeRegisterThumbnailVisual(HWND hwndDestination, HWND hwndSource, DWORD dwFlags, DWORD dwPropertyFlags,
                                           const RECT *prcDestination, const RECT *prcSource, BYTE opacity,
                                           const LARGE_INTEGER *pId, HANDLE hVisual)
{
    DWORD dwHandleFlags = 0;
    s_registered = {hwndDestination, hwndSource, dwFlags, dwPropertyFlags, *prcDestination, *prcSource, opacity, *pId,
                    hVisual, GetHandleInformation(hVisual, &dwHandleFlags) != FALSE};
    return s_hrRegister;
}

void *s_rgVtbl[29];

bool IsOpen(HANDLE h)
{
    DWORD dwFlags;
    return GetHandleInformation(h, &dwFlags) != FALSE;
}
}

TEST(Platform_10240_SharedThumbnailVisual)
{
    s_rgVtbl[0] = reinterpret_cast<void *>(&FakeQueryInterface);
    s_rgVtbl[1] = reinterpret_cast<void *>(&FakeAddRef);
    s_rgVtbl[2] = reinterpret_cast<void *>(&FakeRelease);
    s_rgVtbl[0xD8 / sizeof(void *)] = reinterpret_cast<void *>(&FakeCreateSharedResource);
    s_rgVtbl[0xE0 / sizeof(void *)] = reinterpret_cast<void *>(&FakeOpenSharedResourceHandle);
    s_device = {s_rgVtbl, 1};
    s_visual = {s_rgVtbl, 1};
    IUnknown *pDevice = reinterpret_cast<IUnknown *>(&s_device);

    HWND hwndDestination = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    HWND hwndSource = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    CHECK(hwndDestination && hwndSource);
    DWM_THUMBNAIL_PROPERTIES properties = {};
    properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_SOURCECLIENTAREAONLY | 0x40000000;
    properties.rcDestination = {0, 0, 482, 192};
    properties.fVisible = TRUE;
    properties.fSourceClientAreaOnly = TRUE;
    void *pVisual = &pVisual;
    HTHUMBNAIL hThumbnail = nullptr;

    // Windows 7: no DirectComposition.
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CHECK_EQ(DwmpCreateSharedThumbnailVisual(hwndDestination, hwndSource, 2, &properties, pDevice, &pVisual, &hThumbnail),
             E_NOTIMPL);

    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppRegister = Platform::SlotForTests("DCompositionRegisterThumbnailVisual");
    CHECK(ppRegister != nullptr);
    if (!ppRegister || !hwndDestination || !hwndSource)
    {
        Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
        return;
    }
    *ppRegister = reinterpret_cast<void *>(&FakeRegisterThumbnailVisual);

    // Refused: the destination not at (0, 0), not visible, the source the destination, no device.
    DWM_THUMBNAIL_PROPERTIES moved = properties;
    moved.rcDestination = {1, 0, 482, 192};
    DWM_THUMBNAIL_PROPERTIES hidden = properties;
    hidden.dwFlags &= ~DWM_TNP_VISIBLE;
    CHECK_EQ(DwmpCreateSharedThumbnailVisual(hwndDestination, hwndSource, 2, &moved, pDevice, &pVisual, &hThumbnail),
             E_INVALIDARG);
    CHECK_EQ(DwmpCreateSharedThumbnailVisual(hwndDestination, hwndSource, 2, &hidden, pDevice, &pVisual, &hThumbnail),
             E_INVALIDARG);
    CHECK_EQ(DwmpCreateSharedThumbnailVisual(hwndDestination, hwndDestination, 2, &properties, pDevice, &pVisual,
                                             &hThumbnail), E_INVALIDARG);
    CHECK_EQ(DwmpCreateSharedThumbnailVisual(hwndDestination, hwndSource, 2, &properties, nullptr, &pVisual, &hThumbnail),
             E_INVALIDARG);
    CHECK_EQ(s_visual.cRef, 1);

    // Registered: the kernel gets the windows, flags 2 | 4 (visible) | 8 (client area), the properties, a new id of this
    // process and the visual's handle; the caller gets the visual and the id; the handle is closed after.
    s_hrRegister = S_OK;
    CHECK_EQ(DwmpCreateSharedThumbnailVisual(hwndDestination, hwndSource, 2, &properties, pDevice, &pVisual, &hThumbnail),
             S_OK);
    CHECK(s_registered.hwndDestination == hwndDestination && s_registered.hwndSource == hwndSource);
    CHECK_EQ(s_registered.dwFlags, 0xEu);
    CHECK_EQ(s_registered.dwPropertyFlags, properties.dwFlags);
    CHECK_EQ(s_registered.rcDestination.right, 482);
    CHECK_EQ(s_registered.rcDestination.bottom, 192);
    CHECK_EQ((DWORD)s_registered.id.HighPart, GetCurrentProcessId());
    CHECK_EQ((ULONG_PTR)hThumbnail, (ULONG_PTR)s_registered.id.LowPart);
    CHECK(s_registered.hVisual == s_hVisual && s_registered.fHandleOpen);
    CHECK(!IsOpen(s_hVisual));
    CHECK(pVisual == &s_visual);
    CHECK_EQ(s_visual.cRef, 2);
    CHECK_EQ(s_device.cRef, 1);
    s_visual.cRef = 1;

    // The next one has the next id; one the kernel refuses leaves the caller nothing.
    const ULONG_PTR ulFirst = (ULONG_PTR)hThumbnail;
    s_hrRegister = E_INVALIDARG;
    pVisual = &pVisual;
    CHECK_EQ(DwmpCreateSharedThumbnailVisual(hwndDestination, hwndSource, 2, &properties, pDevice, &pVisual, &hThumbnail),
             E_INVALIDARG);
    CHECK_EQ((ULONG_PTR)s_registered.id.LowPart, ulFirst + 1);
    CHECK(pVisual == nullptr);
    CHECK_EQ(s_visual.cRef, 1);
    CHECK_EQ(s_device.cRef, 1);
    CHECK(!IsOpen(s_hVisual));

    DestroyWindow(hwndDestination);
    DestroyWindow(hwndSource);
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}

// D5b (docs/dcomp-plan.md): 10240's DwmpCreateSharedVirtualDesktopVisual, with the fakes above and a fake of dcomp #1027:
// a window of this process, the same device steps as #147, a new id of the thumbnail counter, and the kernel's
// registration with the visual's handle (closed after). A refusal comes back with FACILITY_NT's bit, as 10240's, and
// leaves the caller nothing. Windows 7 has no DirectComposition: E_NOTIMPL.
namespace
{
struct RegisteredDesktop
{
    HWND hwndDestination;
    LARGE_INTEGER id;
    HANDLE hVisual;
    bool fHandleOpen;
} s_registeredDesktop;

HRESULT WINAPI FakeRegisterVirtualDesktopVisual(HWND hwndDestination, const LARGE_INTEGER *pId, HANDLE hVisual)
{
    s_registeredDesktop = {hwndDestination, *pId, hVisual, IsOpen(hVisual)};
    return s_hrRegister;
}
}

TEST(Platform_10240_SharedVirtualDesktopVisual)
{
    s_rgVtbl[0] = reinterpret_cast<void *>(&FakeQueryInterface);
    s_rgVtbl[1] = reinterpret_cast<void *>(&FakeAddRef);
    s_rgVtbl[2] = reinterpret_cast<void *>(&FakeRelease);
    s_rgVtbl[0xD8 / sizeof(void *)] = reinterpret_cast<void *>(&FakeCreateSharedResource);
    s_rgVtbl[0xE0 / sizeof(void *)] = reinterpret_cast<void *>(&FakeOpenSharedResourceHandle);
    s_device = {s_rgVtbl, 1};
    s_visual = {s_rgVtbl, 1};
    IUnknown *pDevice = reinterpret_cast<IUnknown *>(&s_device);
    HWND hwndDestination = CreateWindowExW(0, L"STATIC", L"", WS_OVERLAPPED, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    CHECK(hwndDestination != nullptr);
    void *pVisual = &pVisual;
    HTHUMBNAIL hThumbnail = nullptr;

    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CHECK_EQ(DwmpCreateSharedVirtualDesktopVisual(hwndDestination, pDevice, &pVisual, &hThumbnail), E_NOTIMPL);

    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppRegister = Platform::SlotForTests("DCompositionRegisterVirtualDesktopVisual");
    CHECK(ppRegister != nullptr);
    if (!ppRegister || !hwndDestination)
    {
        Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
        return;
    }
    *ppRegister = reinterpret_cast<void *>(&FakeRegisterVirtualDesktopVisual);

    // Refused: no device, no window of this process.
    CHECK_EQ(DwmpCreateSharedVirtualDesktopVisual(hwndDestination, nullptr, &pVisual, &hThumbnail), E_INVALIDARG);
    CHECK_EQ(DwmpCreateSharedVirtualDesktopVisual(GetDesktopWindow(), pDevice, &pVisual, &hThumbnail), E_INVALIDARG);
    CHECK_EQ(s_visual.cRef, 1);

    s_hrRegister = S_OK;
    CHECK_EQ(DwmpCreateSharedVirtualDesktopVisual(hwndDestination, pDevice, &pVisual, &hThumbnail), S_OK);
    CHECK(s_registeredDesktop.hwndDestination == hwndDestination);
    CHECK_EQ((DWORD)s_registeredDesktop.id.HighPart, GetCurrentProcessId());
    CHECK_EQ((ULONG_PTR)hThumbnail, (ULONG_PTR)s_registeredDesktop.id.LowPart);
    CHECK(s_registeredDesktop.hVisual == s_hVisual && s_registeredDesktop.fHandleOpen);
    CHECK(!IsOpen(s_hVisual));
    CHECK(pVisual == &s_visual);
    CHECK_EQ(s_visual.cRef, 2);
    CHECK_EQ(s_device.cRef, 1);
    s_visual.cRef = 1;

    s_hrRegister = E_FAIL;
    pVisual = &pVisual;
    CHECK_EQ(DwmpCreateSharedVirtualDesktopVisual(hwndDestination, pDevice, &pVisual, &hThumbnail), (HRESULT)0x90004005);
    CHECK(pVisual == nullptr);
    CHECK_EQ(s_visual.cRef, 1);
    CHECK(!IsOpen(s_hVisual));

    DestroyWindow(hwndDestination);
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
}
