// docs/CTransportHelpers.md

#include "CTransportHelpers.h"
#include "DWMAPI.h"
#include "Instrumentation.h"

// 0x7FF4E182160 MILINSTRUMENTATIONHRESULTLIST (shared with CGradientTextureGenerator::GenerateGradientTexture): an
// E_INVALIDARG is expected (no dwmapi.dll, or an OS without the export).
static const HRESULT s_rgGetTransportParametersIgnore[] = { E_INVALIDARG };

// 0x7FF4E0FFE2C CTransportHelpers::GetDefaultTransportTypes
// Type 0 means cross-thread.
HRESULT CTransportHelpers::GetDefaultTransportTypes(MIL_TRANSPORT_PARAMETERS *pParameters)
{
    if (!pParameters->type)
        pParameters->type = 1;
    return S_OK;
}

// 0x7FF4E141580 CTransportHelpers::GetTransportParameters
// DwmGetTransportAttributes(pfIsRemoting, pfIsConnected, pDwGeneration) from dwmapi.dll; E_INVALIDARG before Vista.
HRESULT CTransportHelpers::GetTransportParameters(int *pfIsRemoting, int *pfIsConnected, ULONG *pGeneration)
{
    HRESULT hr;
    UINT line;

    if (!DWMAPI::CheckOS())
        return E_INVALIDARG;

    hr = DWMAPI::Load();
    if (FAILED(hr))
    {
        line = 485;
        goto Cleanup;
    }

    {
        SetLastError(0);
        typedef HRESULT(WINAPI * PFNDWMGETTRANSPORTATTRIBUTES)(BOOL *, BOOL *, DWORD *);
        PFNDWMGETTRANSPORTATTRIBUTES pfn =
            reinterpret_cast<PFNDWMGETTRANSPORTATTRIBUTES>(DWMAPI::GetProcAddress("DwmGetTransportAttributes"));
        if (!pfn)
        {
            hr = HrFromLastError();
            line = 493;
            goto Cleanup;
        }

        hr = pfn(pfIsRemoting, pfIsConnected, pGeneration);
        line = 499;
    }

Cleanup:
    if (FAILED(hr))
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgGetTransportParametersIgnore,
                                  ARRAYSIZE(s_rgGetTransportParametersIgnore), hr, line);
    return hr;
}
