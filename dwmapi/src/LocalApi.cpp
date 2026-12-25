// docs/Globals.md section 7: composition state, window attributes and the assessment. The exports that answer from
// win32k or from this process alone (layer 4).

#include "Exports.h"

#include <sddl.h>
#include <winternl.h>

#include "ApiCommon.h"
#include "Assessor.h"
#include "CApiPortClient.h"
#include "LocalApi.h"
#include "Messages.h"
#include "Registry.h"
#include "Win32kPrivate.h"
#include "platform/Attributes.h"
#include "protocol/OpenDwmProtocol.h"

// 0x7FF70F61010 DwmIsCompositionEnabled
// #144: whether this thread's desktop is composed, from win32k. Null is E_INVALIDARG (line 0x12, flags 1, the default
// list). No ETW.
HRESULT WINAPI DwmIsCompositionEnabled(BOOL *pfEnabled)
{
    HRESULT hr = S_OK;
    if (pfEnabled)
    {
        *pfEnabled = IsThreadDesktopComposited();
    }
    else
    {
        hr = E_INVALIDARG;
        MilInstrumentationCheckHR(1, nullptr, 0, hr, 0x12);
    }
    return hr;
}

// 0x7FF70F67E3C DwmpDxgiIsThreadDesktopComposited
// #128 (the D3D runtimes'): the same as #144, with the other capture form (line 0x361).
HRESULT WINAPI DwmpDxgiIsThreadDesktopComposited(BOOL *pfComposited)
{
    HRESULT hr = S_OK;
    if (pfComposited)
    {
        *pfComposited = IsThreadDesktopComposited();
    }
    else
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x361);
    }
    return hr;
}

// 0x7FF70F61060 DWMWA_To_WCS
// docs/dwmapi.md section 8. FALSE for a value with no window composition attribute.
BOOL DWMWA_To_WCS(DWORD dwAttribute, WINDOWCOMPOSITIONATTRIB *pAttrib)
{
    switch (dwAttribute)
    {
    case 1: *pAttrib = WCA_NCRENDERING_ENABLED; return TRUE;
    case 2: *pAttrib = WCA_NCRENDERING_POLICY; return TRUE;
    case 3: *pAttrib = WCA_TRANSITIONS_FORCEDISABLED; return TRUE;
    case 4: *pAttrib = WCA_ALLOW_NCPAINT; return TRUE;
    case 5: *pAttrib = WCA_CAPTION_BUTTON_BOUNDS; return TRUE;
    case 6: *pAttrib = WCA_NONCLIENT_RTL_LAYOUT; return TRUE;
    case 7: *pAttrib = WCA_FORCE_ICONIC_REPRESENTATION; return TRUE;
    case 8: *pAttrib = WCA_FLIP3D_POLICY; return TRUE;
    case 9: *pAttrib = WCA_EXTENDED_FRAME_BOUNDS; return TRUE;
    case 10: *pAttrib = WCA_HAS_ICONIC_BITMAP; return TRUE;
    case 11: *pAttrib = WCA_DISALLOW_PEEK; return TRUE;
    case 12: *pAttrib = WCA_EXCLUDED_FROM_LIVEPREVIEW; return TRUE;
    case 0x10000: *pAttrib = WCA_THEME_ATTRIBUTES; return TRUE;
    case 0x10001: *pAttrib = WCA_NCRENDERING_EXILED; return TRUE;
    case 0x10002: *pAttrib = WCA_NCADORNMENTINFO; return TRUE;
    }
    return FALSE;
}

// 0x7FF70F610AC DwmGetWindowAttribute
// #142: win32k's GetWindowCompositionAttribute, which checks the size per attribute. An unmapped attribute, a null
// buffer or fewer than 4 bytes is E_INVALIDARG with no capture. A failure is the last error as an HRESULT, and S_OK
// when win32k left none. No ETW.
// PORT10: win32k numbers the attributes by build (platform/Attributes.h); on Windows 7 this is DWMWA_To_WCS.
// PROTOCOL 1.2: DWMWA_FLIP3D_POLICY's get stays win32k's, although its set no longer goes there: Windows 7's win32k
// answers it for no window (E_INVALIDARG), and later builds have no number for it (E_INVALIDARG before win32k).
HRESULT WINAPI DwmGetWindowAttribute(HWND hwnd, DWORD dwAttribute, PVOID pvAttribute, DWORD cbAttribute)
{
    WINDOWCOMPOSITIONATTRIBDATA data;
    DWORD dwKernelAttribute;
    if (!Platform::WindowAttributeToKernel(dwAttribute, &dwKernelAttribute) || !pvAttribute || cbAttribute < 4)
        return E_INVALIDARG;

    data.Attrib = static_cast<WINDOWCOMPOSITIONATTRIB>(dwKernelAttribute);
    data.pvData = pvAttribute;
    data.cbData = cbAttribute;
    if (!GetWindowCompositionAttribute(hwnd, &data))
        return HResultFromWin32((LONG)GetLastError());
    return S_OK;
}

namespace
{
// PROTOCOL 1.2 (docs/flip3d-policy-10240.md §8): DWMWA_FLIP3D_POLICY, the same on every build. Windows 7's win32k kept
// the policy (WCA_FLIP3D_POLICY) and told the DWM; Windows 8 and later have no such attribute. Here it is a property
// of the window, which the DWM reads when it learns of the window and again when told to. Windows 7's results stay:
// any value is taken, a window that is not top-level is ERROR_INVALID_HANDLE, and the DWM need not be running.
HRESULT SetFlip3DPolicy(HWND hwnd, DWORD dwPolicy)
{
    if (!IsTopLevelWindow(hwnd))
        return HRESULT_FROM_WIN32(ERROR_INVALID_HANDLE);

    LPCWSTR pszProperty = MAKEINTATOM(c_atomFlip3DPolicy);
    if (dwPolicy == DWMFLIP3D_DEFAULT)
        RemovePropW(hwnd, pszProperty);
    else if (!SetPropW(hwnd, pszProperty, reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(dwPolicy))))
        return HResultFromWin32((LONG)GetLastError());

    // The property is the state, so the send's result does not matter: a DWM that is not running reads it when it
    // starts. A DWM of 1.1 or earlier never reads it (docs/protocol.md section 5).
    DWM_FLIP3D_POLICY_CHANGE message = {DWMCMD_OPENDWM_FLIP3D_POLICY_CHANGE, hwnd};
    g_PortClient.SendNotification(&message, sizeof(message), OpenDwmProtocol::c_wMinorFlip3DPolicy);
    return S_OK;
}
}

// 0x7FF70F61248 DwmSetWindowAttribute
// #152: the same with SetWindowCompositionAttribute.
// PROTOCOL 1.2: except DWMWA_FLIP3D_POLICY, which never reaches win32k (SetFlip3DPolicy).
HRESULT WINAPI DwmSetWindowAttribute(HWND hwnd, DWORD dwAttribute, LPCVOID pvAttribute, DWORD cbAttribute)
{
    if (!pvAttribute || cbAttribute < 4)
        return E_INVALIDARG;
    if (dwAttribute == DWMWA_FLIP3D_POLICY)
        return SetFlip3DPolicy(hwnd, *static_cast<const DWORD *>(pvAttribute));

    WINDOWCOMPOSITIONATTRIBDATA data;
    DWORD dwKernelAttribute;
    if (!Platform::WindowAttributeToKernel(dwAttribute, &dwKernelAttribute))
        return E_INVALIDARG;

    data.Attrib = static_cast<WINDOWCOMPOSITIONATTRIB>(dwKernelAttribute);
    data.pvData = const_cast<PVOID>(pvAttribute);
    data.cbData = cbAttribute;
    if (!SetWindowCompositionAttribute(hwnd, &data))
        return HResultFromWin32((LONG)GetLastError());
    return S_OK;
}

// 0x7FF70F62984 DwmpGetAssessment
// #118 (dwm.exe's DoAssessment): docs/Assessor.md, between the ApipGetAssessment events.
HRESULT WINAPI DwmpGetAssessment(_DWM_ASSESSMENT_INPUT *pInput, BOOL *pfComposition)
{
    Assessor assessor;
    ApiEventStart(ApipGetAssessment_Start);
    HRESULT hr = assessor.GetAssessmentInternal(pInput, pfComposition);
    ApiEventStop(ApipGetAssessment_Stop, hr);
    return hr;
}

// 0x7FF70F62BFC DwmpGetAssessmentUsage
// #119: CompositionPolicy (HKCU, then HKLM), 0 when absent or above 2. Lines 0x14F (null), 0x153 (reserved not 0).
HRESULT WINAPI DwmpGetAssessmentUsage(DWORD dwReserved, DWORD *pdwUsage)
{
    HRESULT hr = S_OK;
    ApiEventStart(ApipGetAssessmentUsage_Start);
    if (!pdwUsage)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x14F);
    }
    else if (dwReserved)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x153);
    }
    else
    {
        *pdwUsage = 0;
        DWORD dwUsage;
        if (DwmRegGetPreferenceDword(c_szCompositionPolicy, &dwUsage) == ERROR_SUCCESS && dwUsage <= 2)
            *pdwUsage = dwUsage;
    }
    ApiEventStop(ApipGetAssessmentUsage_Stop, hr);
    return hr;
}

// 0x7FF70F66CAC DwmpSetAssessmentUsage
// #120: writes CompositionPolicy to HKCU. Reserved not 0: line 0x17D; usage above 2: E_INVALIDARG with no capture; a
// registry error: E_FAIL.
HRESULT WINAPI DwmpSetAssessmentUsage(DWORD dwReserved, DWORD dwUsage)
{
    HRESULT hr;
    ApiEventStart(ApipSetAssessmentUsage_Start);
    if (dwReserved)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 0x17D);
    }
    else if (dwUsage > 2)
    {
        hr = E_INVALIDARG;
    }
    else
    {
        hr = DwmRegSetDword(HKEY_CURRENT_USER, c_szDwmRegistryKey, c_szCompositionPolicy, dwUsage) != ERROR_SUCCESS
                 ? E_FAIL
                 : S_OK;
    }
    ApiEventStop(ApipSetAssessmentUsage_Stop, hr);
    return hr;
}

// 0x7FF70F6A1CC DwmGetIdealIconicThumbnailSize
// 200 x 200 at 96 DPI, scaled to the screen's DPI, then one side shrunk to the work area's aspect. FALSE when GetDC or
// SPI_GETWORKAREA fails (the size is then the scaled or unscaled square). DwmSetIconicThumbnail's limit (layer 6).
BOOL DwmGetIdealIconicThumbnailSize(SIZE *pSize)
{
    pSize->cy = 200;
    pSize->cx = 200;
    HDC hdc = GetDC(nullptr);
    if (!hdc)
        return FALSE;

    int dpiX = GetDeviceCaps(hdc, LOGPIXELSX);
    int dpiY = GetDeviceCaps(hdc, LOGPIXELSY);
    ReleaseDC(nullptr, hdc);
    pSize->cx = MulDiv(dpiX, pSize->cx, 96);
    pSize->cy = MulDiv(dpiY, pSize->cy, 96);

    RECT rcWork;
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &rcWork, 0))
        return FALSE;

    int cxWork = rcWork.right - rcWork.left;
    int cyWork = rcWork.bottom - rcWork.top;
    if (cxWork < 0)
        cxWork = 0;
    if (cyWork < 0)
        cyWork = 0;
    if (pSize->cx * cyWork >= pSize->cy * cxWork)
        pSize->cx = MulDiv(cxWork, pSize->cy, cyWork);
    else
        pSize->cy = MulDiv(cyWork, pSize->cx, cxWork);
    return TRUE;
}

// PORT10: 10240's security descriptor exports (#205, #206). ntdll's, as 10240's: their NTSTATUS comes back as an
// HRESULT with FACILITY_NT's bit.
extern "C" {
NTSTATUS NTAPI RtlAllocateAndInitializeSid(PSID_IDENTIFIER_AUTHORITY pAuthority, UCHAR cSubAuthorities, ULONG ul0,
                                           ULONG ul1, ULONG ul2, ULONG ul3, ULONG ul4, ULONG ul5, ULONG ul6, ULONG ul7,
                                           PSID *ppSid);
PVOID NTAPI RtlFreeSid(PSID pSid);
ULONG NTAPI RtlLengthSid(PSID pSid);
NTSTATUS NTAPI RtlCreateSecurityDescriptor(PSECURITY_DESCRIPTOR psd, ULONG ulRevision);
NTSTATUS NTAPI RtlCreateAcl(PACL pAcl, ULONG cbAcl, ULONG ulRevision);
NTSTATUS NTAPI RtlAddAccessAllowedAce(PACL pAcl, ULONG ulRevision, ACCESS_MASK dwAccess, PSID pSid);
NTSTATUS NTAPI RtlSetDaclSecurityDescriptor(PSECURITY_DESCRIPTOR psd, BOOLEAN fDaclPresent, PACL pDacl,
                                            BOOLEAN fDaclDefaulted);
NTSTATUS NTAPI NtCreateEvent(HANDLE *phEvent, ACCESS_MASK dwAccess, OBJECT_ATTRIBUTES *pAttributes, int iEventType,
                             BOOLEAN fSignaled);
}

namespace
{
    // The descriptor's block: the absolute descriptor, then its DACL, as 10240 lays them out.
    const ULONG c_cbAbsoluteSd = 40;    // sizeof(SECURITY_DESCRIPTOR) on x64
    const ULONG c_cbAclExtra = 20;      // the ACL header and the ACE's, and 4 bytes 10240 adds
    static_assert(sizeof(SECURITY_DESCRIPTOR) == c_cbAbsoluteSd, "SECURITY_DESCRIPTOR layout");

    HRESULT HResultFromNt(NTSTATUS status)
    {
        return (HRESULT)(status | 0x10000000);
    }
}

// PORT10: 10240's 0x180003B90 DwmpAllocateSecurityDescriptor (#205). A descriptor whose DACL allows dwAccess to the
// session's DWM account, Window Manager\DWM-<session> (S-1-5-90-0-<session id from the PEB>), in one block of the process
// heap: the absolute descriptor, then the DACL. *ppsd only on success; DwmpFreeSecurityDescriptor frees it. Failures:
// the SID (line 0x30), the block (E_OUTOFMEMORY, line 0x3A), the descriptor (0x3C), the ACL (0x40), the ACE (0x45), the
// DACL (0x47). No ETW.
HRESULT WINAPI DwmpAllocateSecurityDescriptor(PSECURITY_DESCRIPTOR *ppsd, ACCESS_MASK dwAccess)
{
    HRESULT hr = S_OK;
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
    PSID pSid = nullptr;
    NTSTATUS status = RtlAllocateAndInitializeSid(&authority, 3, SECURITY_WINDOW_MANAGER_BASE_RID, 0,
                                                  NtCurrentTeb()->ProcessEnvironmentBlock->SessionId, 0, 0, 0, 0, 0,
                                                  &pSid);
    if (status < 0)
    {
        hr = HResultFromNt(status);
        DoStackCapture(hr, 0x30);
        return hr;
    }

    ULONG cbSid = RtlLengthSid(pSid);
    BYTE *pBlock = static_cast<BYTE *>(HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, cbSid + c_cbAbsoluteSd + c_cbAclExtra));
    if (!pBlock)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 0x3A);
    }
    else
    {
        PACL pAcl = reinterpret_cast<PACL>(pBlock + c_cbAbsoluteSd);
        UINT line = 0;
        status = RtlCreateSecurityDescriptor(pBlock, SECURITY_DESCRIPTOR_REVISION);
        if (status < 0)
            line = 0x3C;
        else if ((status = RtlCreateAcl(pAcl, cbSid + c_cbAclExtra, ACL_REVISION)) < 0)
            line = 0x40;
        else if ((status = RtlAddAccessAllowedAce(pAcl, ACL_REVISION, dwAccess, pSid)) < 0)
            line = 0x45;
        else if ((status = RtlSetDaclSecurityDescriptor(pBlock, TRUE, pAcl, FALSE)) < 0)
            line = 0x47;

        if (line)
        {
            hr = HResultFromNt(status);
            DoStackCapture(hr, line);
            HeapFree(GetProcessHeap(), 0, pBlock);
        }
        else
        {
            *ppsd = pBlock;
        }
    }
    RtlFreeSid(pSid);
    return hr;
}

// PORT10: 10240's 0x180003E00 DwmpFreeSecurityDescriptor (#206): the block from the process heap; TRUE when freed (and
// for null, as RtlFreeHeap answers).
BOOLEAN WINAPI DwmpFreeSecurityDescriptor(PSECURITY_DESCRIPTOR psd)
{
    return HeapFree(GetProcessHeap(), 0, psd) != FALSE;
}

// PORT10: 19041's 0x180007A10 DwmpCreateSessionShutdownEvent (#170). The manual-reset event
// \Sessions\<id>\Windows\DwmCatastrophicShutdown, which only SYSTEM may set and wait for. lsm creates it for every
// session it starts, and gives up watching the session's winlogon and csrss if it cannot, so this is no stub. Setting it
// ends the session; OpenDWM never does. *phEvent only on success. Failures: the name (line 0x2A), the descriptor (0x37,
// 0x39), the event (0x45).
HRESULT WINAPI DwmpCreateSessionShutdownEvent(DWORD dwSessionId, HANDLE *phEvent)
{
    WCHAR szName[53];
    HRESULT hr = StringCchPrintfW(szName, ARRAYSIZE(szName), L"\\Sessions\\%d\\Windows\\DwmCatastrophicShutdown",
                                  dwSessionId);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 0x2A);
        return hr;
    }

    PSECURITY_DESCRIPTOR psd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:(A;;0x00100002;;;SY)", SDDL_REVISION_1, &psd, nullptr))
    {
        hr = HRESULT_FROM_WIN32(GetLastError());
        DoStackCapture(hr, 0x37);
        return hr;
    }
    if (!psd)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 0x39);
        return hr;
    }

    UNICODE_STRING strName;
    RtlInitUnicodeString(&strName, szName);
    OBJECT_ATTRIBUTES attributes;
    InitializeObjectAttributes(&attributes, &strName, 0, nullptr, psd);
    NTSTATUS status = NtCreateEvent(phEvent, SYNCHRONIZE | EVENT_MODIFY_STATE, &attributes, 0 /* NotificationEvent */, FALSE);
    if (status < 0)
    {
        hr = HResultFromNt(status);
        DoStackCapture(hr, 0x45);
    }
    LocalFree(psd);
    return hr;
}

// PORT10: 19041's 0x180011120 DwmGetUnmetTabRequirements. What keeps hwndApp from having tabs in its title bar: always
// that the system has none (DWMTWR_IMPLEMENTED_BY_SYSTEM), and S_OK. The window is not read.
HRESULT WINAPI DwmGetUnmetTabRequirements(HWND, DWORD *pdwRequirements)
{
    *pdwRequirements = 1;
    return S_OK;
}
