// docs/CRenderTarget.md

#include "CRenderTarget.h"
#include "CDrawingContext.h"
#include "CMilVisual.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E119400 CRenderTarget::~CRenderTarget
CRenderTarget::~CRenderTarget()
{
    UnRegisterNotifier(m_pRoot);
    ReleaseDrawingContext();
}

// 0x7FF4E146760 CRenderTarget::IsOfType
bool CRenderTarget::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_RENDERTARGET;
}

// 0x7FF4E0FE75C CRenderTarget::ProcessSetRoot
HRESULT CRenderTarget::ProcessSetRoot(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_SETROOT *pCmd)
{
    UnRegisterNotifier(m_pRoot);
    if (!pCmd->hRoot)
        return S_OK;

    CMilVisual *pRoot = static_cast<CMilVisual *>(pTable->GetResource(pCmd->hRoot, TYPE_VISUAL));
    if (!pRoot)
        return TraceHR(UCEERR_MALFORMEDPACKET, 138);
    HRESULT hr = RegisterNotifier(pRoot);
    if (FAILED(hr))
        return TraceHR(hr, 141);
    m_pRoot = pRoot;
    return hr;
}

// 0x7FF4E1054E0 CRenderTarget::Initialize
HRESULT CRenderTarget::Initialize(CComposition *pComposition)
{
    HRESULT hr = CDrawingContext::Create(pComposition, &m_pDrawingContext);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 58);
        ReleaseDrawingContext();
    }
    return hr;
}

// 0x7FF4E0C1F8C CRenderTarget::GetDrawingContext
HRESULT CRenderTarget::GetDrawingContext(CDrawingContext **ppContext, bool fUnused)
{
    UNREFERENCED_PARAMETER(fUnused);
    if (!m_pDrawingContext)
    {
        HRESULT hr = Initialize(m_pComposition);
        if (FAILED(hr))
            return TraceHR(hr, 95);
    }
    *ppContext = m_pDrawingContext;
    return S_OK;
}

// 0x7FF4E0FE06C CRenderTarget::ReleaseDrawingContext
void CRenderTarget::ReleaseDrawingContext()
{
    if (m_pDrawingContext)
    {
        m_pDrawingContext->Release();
        m_pDrawingContext = nullptr;
    }
}
