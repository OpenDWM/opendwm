// docs/CDeviceDependentResource.md

#include "CDeviceDependentResource.h"
#include "CComposition.h"
#include "CSlaveHWndRenderTarget.h"
#include "Instrumentation.h"

// The expected failure of GetRenderInterface (MILINSTRUMENTATIONHRESULTLIST 0x7FF4E182CE4).
static const HRESULT s_rgRenderInterfaceIgnore[] = { WINCODEC_ERR_NOTINITIALIZED };

// 0x7FF4E0DC628 CDeviceDependentResource::ReleaseDeviceResources
void CDeviceDependentResource::ReleaseDeviceResources()
{
    UnRegisterDeviceDependentResource();
}

// 0x7FF4E0DC630 CDeviceDependentResource::UnRegisterDeviceDependentResource
void CDeviceDependentResource::UnRegisterDeviceDependentResource()
{
    if (m_pRenderTarget)
    {
        m_pRenderTarget->UnRegisterDeviceDependentResource(this);
        m_pRenderTarget = nullptr;
    }
}

// 0x7FF4E0F5270 CDeviceDependentResource::RegisterDeviceDependentResource
HRESULT CDeviceDependentResource::RegisterDeviceDependentResource()
{
    HRESULT hr = S_OK;
    CSlaveHWndRenderTarget *pTarget = m_pComposition->GetDesktopTargetNoAddRef();
    if (!m_pRenderTarget && pTarget)
    {
        hr = pTarget->RegisterDeviceDependentResource(this);
        if (FAILED(hr))
            DoStackCapture(hr, 28);
        else
            m_pRenderTarget = pTarget;
    }
    return hr;
}

// 0x7FF4E0F51FC CDeviceDependentResource::GetRenderInterface
// The desktop target's render interface (registering first). No desktop target: WINCODEC_ERR_NOTINITIALIZED.
HRESULT CDeviceDependentResource::GetRenderInterface(bool fFlag, IRenderTargetInternal **ppRenderTarget)
{
    HRESULT hr;
    if (!m_pRenderTarget)
    {
        hr = RegisterDeviceDependentResource();
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(4, s_rgRenderInterfaceIgnore, ARRAYSIZE(s_rgRenderInterfaceIgnore), hr, 75);
            return hr;
        }
    }
    if (!m_pRenderTarget)
        return WINCODEC_ERR_NOTINITIALIZED;
    hr = m_pRenderTarget->GetRenderInterface(fFlag, ppRenderTarget);
    if (FAILED(hr))
        MilInstrumentationCheckHR(4, s_rgRenderInterfaceIgnore, ARRAYSIZE(s_rgRenderInterfaceIgnore), hr, 80);
    return hr;
}
