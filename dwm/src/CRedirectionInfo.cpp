#include "CRedirectionInfo.h"

#include "CDwmAppHost.h"
#include "CPortClient.h"
#include "Etw.h"
#include "Globals.h"
#include "Instrumentation.h"

namespace
{
    const HRESULT c_hrArithmeticOverflow = (HRESULT)0x80070216;     // ULongSub, ULongAdd

    struct COUNTELEMENT
    {
        DWORD dwProcessId;
        DWORD cRefs;
    };

    // EnableMMCSS and PlayingVideo differ only in what they tell dwmredir and the lines they check. dwmredir's result is
    // dropped in both.
    HRESULT ChangeCount(RTL_GENERIC_TABLE *pTable, DWORD dwProcessId, bool fAdd, bool fRemoveAll,
                        HRESULT(WINAPI *pfnNotify)(bool), UINT uLineUnderflow, UINT uLineInsert)
    {
        COUNTELEMENT key = {dwProcessId, 0};
        HRESULT hr = S_OK;
        COUNTELEMENT *pElement = static_cast<COUNTELEMENT *>(RtlLookupElementGenericTable(pTable, &key));
        if (fAdd)
        {
            if (pElement)
            {
                ++pElement->cRefs;
                return hr;
            }

            COUNTELEMENT element = {dwProcessId, 1};
            bool fWasEmpty = RtlIsGenericTableEmpty(pTable) != FALSE;
            if (!RtlInsertElementGenericTable(pTable, &element, sizeof(element), nullptr))
            {
                hr = E_OUTOFMEMORY;
                MilInstrumentationCheckHR(5, nullptr, 0, hr, uLineInsert);
                return hr;
            }
            if (fWasEmpty)
                pfnNotify(true);
        }
        else if (pElement)
        {
            if (pElement->cRefs)
            {
                --pElement->cRefs;
            }
            else
            {
                pElement->cRefs = (DWORD)-1;
                hr = c_hrArithmeticOverflow;
                MilInstrumentationCheckHR(5, nullptr, 0, hr, uLineUnderflow);
                return hr;
            }

            if (!pElement->cRefs || fRemoveAll)
            {
                RtlDeleteElementGenericTable(pTable, pElement);
                if (RtlIsGenericTableEmpty(pTable))
                    pfnNotify(false);
            }
        }
        return hr;
    }

    void ClearTable(RTL_GENERIC_TABLE *pTable)
    {
        for (;;)
        {
            void *pvRestart = nullptr;
            void *pElement = RtlEnumerateGenericTableWithoutSplaying(pTable, &pvRestart);
            if (!pElement)
                break;
            RtlDeleteElementGenericTable(pTable, pElement);
        }
    }
}

void CRedirectionInfo::LayoutCheck()
{
    static_assert(offsetof(CRedirectionInfo, m_overrides) == 0x40, "CRedirectionInfo layout");
    static_assert(offsetof(CRedirectionInfo, m_mmcss) == 0x88, "CRedirectionInfo layout");
    static_assert(offsetof(CRedirectionInfo, m_video) == 0xD0, "CRedirectionInfo layout");
    static_assert(offsetof(CRedirectionInfo, m_hUdwm) == 0x118, "CRedirectionInfo layout");
    static_assert(offsetof(CRedirectionInfo, m_fReserved) == 0x120, "CRedirectionInfo layout");
}

// 0x100005B0C CRedirectionInfo::CRedirectionInfo
// CompositionInfo and m_hUdwm are not written in the original: its only instance is in zeroed static storage.
CRedirectionInfo::CRedirectionInfo() : CompositionInfo(), m_hUdwm(nullptr), m_fReserved(false)
{
    typedef CGenericTableMap<ULONG, PROCESSMAPELEMENT> ProcessMap;
    ProcessMap::Initialize(&m_overrides);
    ProcessMap::Initialize(&m_mmcss);
    ProcessMap::Initialize(&m_video);
}

// 0x10000F02C CRedirectionInfo::~CRedirectionInfo
CRedirectionInfo::~CRedirectionInfo()
{
    ClearTable(&m_video);
    ClearTable(&m_mmcss);
    ClearTable(&m_overrides);
}

// 0x1000026DC CRedirectionInfo::IsDesktopCompositionOverridden
bool CRedirectionInfo::IsDesktopCompositionOverridden()
{
    bool fOverridden = !RtlIsGenericTableEmpty(&m_overrides);
    if (EtwEnabled(Microsoft_Windows_Dwm_Dwm_Provider_Context, CompositionOverriden))
        Template_q(Microsoft_Windows_Dwm_DwmHandle, &CompositionOverriden, fOverridden);
    return fOverridden;
}

// An export of hModule by ordinal, or the error and null.
template <typename PFN>
static HRESULT GetExport(HMODULE hModule, WORD wOrdinal, PFN *ppfn)
{
    SetLastError(0);
    *ppfn = reinterpret_cast<PFN>(GetProcAddress(hModule, MAKEINTRESOURCEA(wOrdinal)));
    return *ppfn ? S_OK : HrFromLastError();
}

// 0x1000036D0 CRedirectionInfo::EnsurexDWM
// The original loads uDWM.dll by name; ours takes the one beside dwm.exe, as only our own works with it.
// BUG FIX: when an export is missing the original keeps m_hUdwm, so the next call succeeds, and composition starts through a
// null pointer. Ours unloads the library.
HRESULT CRedirectionInfo::EnsurexDWM()
{
    static const LONG s_rgExpected[] = {(LONG)0x80028029, (LONG)0x8007007E};    // 0x10001B250

    if (m_hUdwm)
        return S_OK;

    UINT uLine = 0x38;
    WCHAR szPath[MAX_PATH];
    HRESULT hr = BesideExe(L"uDWM.dll", szPath, ARRAYSIZE(szPath));
    if (SUCCEEDED(hr))
    {
        SetLastError(0);
        m_hUdwm = LoadLibraryW(szPath);
        if (!m_hUdwm)
            hr = HrFromLastError();
    }
    if (SUCCEEDED(hr))
    {
        uLine = 0x3C;
        hr = GetExport(m_hUdwm, 101, &pfnStartup);
    }
    if (SUCCEEDED(hr))
    {
        uLine = 0x40;
        hr = GetExport(m_hUdwm, 102, &pfnStopRedirection);
    }
    if (SUCCEEDED(hr))
    {
        uLine = 0x44;
        hr = GetExport(m_hUdwm, 103, &pfnShutdown);
    }

    if (FAILED(hr))
    {
        if (m_hUdwm)
            FreeLibrary(m_hUdwm);
        m_hUdwm = nullptr;
        pfnStartup = nullptr;
        pfnStopRedirection = nullptr;
        pfnShutdown = nullptr;
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, uLine);
    }
    return hr;
}

// 0x1000039DC CRedirectionInfo::KernelRedirectionStartup
// Both messages queue behind the one being handled, so udwm sees them after the state has reached 3.
// BUG FIX: when the second message cannot be sent, the original leaves the kernel's redirection on: the caller, which
// unwinds the rest, takes it for not started. Ours ends it here.
HRESULT CRedirectionInfo::KernelRedirectionStartup(CPortClient *pClient)
{
    static const LONG s_rgExpected[] = {(LONG)0x8007001F};  // 0x10001A184

    if (EtwEnabled(Microsoft_Windows_Dwm_Udwm_Provider_Context, UdwmEstablishKernelRedirection_Start))
        TemplateEventDescriptor(Microsoft_Windows_Dwm_UdwmHandle, &UdwmEstablishKernelRedirection_Start);

    HRESULT hr = pClient->SendSimpleAsyncRequest(0x40000022);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x66);
        return hr;
    }

    SetLastError(0);
    if (!DwmStartRedirection(TRUE))
    {
        hr = HrFromLastError();
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x68);
        return hr;
    }

    hr = pClient->SendSimpleAsyncRequest(0x40000023);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x6A);
        KernelRedirectionShutdown();
    }
    return hr;
}

// 0x100006CA4 CRedirectionInfo::KernelRedirectionShutdown
HRESULT CRedirectionInfo::KernelRedirectionShutdown()
{
    HRESULT hr = S_OK;
    if (EtwEnabled(Microsoft_Windows_Dwm_Udwm_Provider_Context, UdwmEstablishKernelRedirection_Stop))
        TemplateEventDescriptor(Microsoft_Windows_Dwm_UdwmHandle, &UdwmEstablishKernelRedirection_Stop);

    SetLastError(0);
    if (!DwmStopRedirection())
    {
        hr = HrFromLastError();
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x86);
    }
    return hr;
}

// 0x1000061A8 CRedirectionInfo::EnableMMCSS
HRESULT CRedirectionInfo::EnableMMCSS(DWORD dwProcessId, bool fEnable, bool fRemoveAll)
{
    return ChangeCount(&m_mmcss, dwProcessId, fEnable, fRemoveAll, DwmRedirectionManagerEnableMMCSS, 0xDD, 0xFD);
}

// 0x10000620C CRedirectionInfo::PlayingVideo
HRESULT CRedirectionInfo::PlayingVideo(DWORD dwProcessId, bool fPlaying, bool fRemoveAll)
{
    return ChangeCount(&m_video, dwProcessId, fPlaying, fRemoveAll, DwmRedirectionManagerPlayingVideo, 0x18F, 0x1AF);
}

// 0x1000064B0 CRedirectionInfo::ProcessRequestEnableChange
// uAction 1 gives up one count; any other value takes one, and 0 also asks for the notification. *pfNotify asks the caller
// for input 5. The lookup comes before the lock: only the port thread writes this table.
HRESULT CRedirectionInfo::ProcessRequestEnableChange(DWORD dwProcessId, UINT uAction, bool fRemoveAll, bool *pfNotify)
{
    PROCESSMAPELEMENT key = {dwProcessId, 0};
    HRESULT hr = S_OK;
    PROCESSMAPELEMENT *pElement = static_cast<PROCESSMAPELEMENT *>(RtlLookupElementGenericTable(&m_overrides, &key));

    EnterCriticalSection(&CDwmAppHost::s_csRun);
    *pfNotify = false;
    if (uAction == 1)
    {
        if (pElement)
        {
            if (pElement->cRefs)
            {
                --pElement->cRefs;
            }
            else
            {
                pElement->cRefs = (DWORD)-1;
                hr = c_hrArithmeticOverflow;
            }

            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x12F);
            }
            else if (!pElement->cRefs || fRemoveAll)
            {
                RtlDeleteElementGenericTable(&m_overrides, pElement);
                if (RtlIsGenericTableEmpty(&m_overrides))
                {
                    *pfNotify = true;
                    CDwmAppHost::RemoveDisabledNotificationAsync();
                }
            }
        }
    }
    else if (pElement)
    {
        if (pElement->cRefs + 1 < pElement->cRefs)
        {
            pElement->cRefs = (DWORD)-1;
            hr = c_hrArithmeticOverflow;
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x149);
        }
        else
        {
            ++pElement->cRefs;
        }
    }
    else
    {
        PROCESSMAPELEMENT element = {dwProcessId, 1};
        bool fWasEmpty = RtlIsGenericTableEmpty(&m_overrides) != FALSE;
        if (RtlInsertElementGenericTable(&m_overrides, &element, sizeof(element), nullptr))
        {
            *pfNotify = fHasComposition;
            CDwmAppHost::NotifyAppDisabledCompositionAsync(dwProcessId, fHasComposition && fWasEmpty && uAction == 0);
        }
        else
        {
            hr = E_OUTOFMEMORY;
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x157);
        }
    }
    LeaveCriticalSection(&CDwmAppHost::s_csRun);
    return hr;
}

// 0x10000F0DC CRedirectionInfo::ProcessRedirectionGetTransportAttributes
// MilChannel_GetMarshalType's result is not checked.
HRESULT CRedirectionInfo::ProcessRedirectionGetTransportAttributes(MILCMD_DWM_REDIRECTION_GETTRANSPORTATTRIBUTESREPLY *pReply)
{
    bool fRemoting = false;
    pReply->uCommand = 0x4000000F;
    if (pChannel)
    {
        int nMarshalType = 0;
        MilChannel_GetMarshalType(pChannel, &nMarshalType);
        fRemoting = nMarshalType == c_nMilMarshalTypeCrossMachine;
    }
    pReply->fIsConnected = TRUE;
    pReply->fIsRemoting = fRemoting;
    return S_OK;
}
