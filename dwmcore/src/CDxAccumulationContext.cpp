// docs/CDxAccumulationContext.md.

#include "CDxAccumulationContext.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "CWindowNode.h"
#include "PrivateImports.h"

// 0x7FF4E1144D8 CDxAccumulationContext::Create
HRESULT CDxAccumulationContext::Create(CWindowNode *pWindow, CDxAccumulationContext **ppContext)
{
    HRESULT hr = S_OK;
    if (!pWindow)
        IFCFAIL(E_INVALIDARG, 47);
    if (!ppContext)
        IFCFAIL(E_INVALIDARG, 48);
    *ppContext = HeapNewClear<CDxAccumulationContext>(pWindow);
    if (!*ppContext)
        IFCFAIL(E_OUTOFMEMORY, 51);
Cleanup:
    return hr;
}

// 0x7FF4E114550 CDxAccumulationContext::CDxAccumulationContext
CDxAccumulationContext::CDxAccumulationContext(CWindowNode *pWindow) : m_pWindow(pWindow)
{
}

// 0x7FF4E11461C CDxAccumulationContext::~CDxAccumulationContext
CDxAccumulationContext::~CDxAccumulationContext()
{
    if (m_pPathData)
        GpFree(m_pPathData);
}

// 0x7FF4E0B53B0 CDxAccumulationContext::ProcessGdiUpdate
// The window's own clip, then those of the window nodes under it.
HRESULT CDxAccumulationContext::ProcessGdiUpdate(CWindowNode *pWindow, bool fSecondary)
{
    HRESULT hr = S_OK;
    if (pWindow->m_pDxAccum)
        IFC(pWindow->m_pDxAccum->UpdateDxClipShape(fSecondary), 319);

    for (UINT i = 0; i < pWindow->m_children.GetCount(); i++)
    {
        CMilVisual *pChild = pWindow->m_children[i];
        if (pChild->IsOfType(TYPE_WINDOWNODE))
        {
            CDxAccumulationContext *pContext = static_cast<CWindowNode *>(pChild)->m_pDxAccum;
            if (pContext)
                IFC(pContext->UpdateDxClipShape(fSecondary), 341);
        }
    }
Cleanup:
    return hr;
}

// 0x7FF4E112FC0 CDxAccumulationContext::UpdateDxClipShape
HRESULT CDxAccumulationContext::UpdateDxClipShape(bool fSecondary)
{
    HRESULT hr = S_OK;
    void *pPath = nullptr;
    UINT cbPath = 0;
    HRGN hrgn = nullptr;
    RGNDATA *pRgnData = nullptr;

    if (!m_pWindow->m_hostKey)
        return hr;

    UINT index = fSecondary ? GetWindowDirtyIndex() + 32 : GetWindowDirtyIndex();
    if (DwmGetDxRgn(m_pWindow->m_hostKey, index, &hrgn))
    {
        if (!hrgn)
            return hr;

        SetLastError(0);
        if (!OffsetRgn(hrgn, m_pWindow->m_rcWindow.left - m_pWindow->m_rcContent.left,
                       m_pWindow->m_rcWindow.top - m_pWindow->m_rcContent.top))
            IFCFAIL(HrFromLastError(), 119);

        IFC(HrgnToRgnData(hrgn, &pRgnData), 124);
        IFC(CWindowNode::PathGeometryDataFromRegionData(pRgnData, &pPath, &cbPath), 133);
    }

    if (hrgn)
    {
        if (pPath != m_pPathData)
        {
            m_clipPath.SetPathData(static_cast<MilPathGeometry *>(pPath), cbPath, MilFillMode::Alternate, nullptr,
                                   nullptr);
            if (m_pPathData)
                GpFree(m_pPathData);
            m_pPathData = pPath;
            pPath = nullptr;
            m_cbPathData = cbPath;
            if (!m_pPathData || m_clipPath.IsEmpty())
                m_fContentValid = false;
            m_pWindow->m_fDxClipDirty = true;
            CMilVisual::PropagateFlags(m_pWindow, TRUE, TRUE, FALSE);
        }
    }

Cleanup:
    if (hrgn)
        DeleteObject(hrgn);
    if (pPath)
        GpFree(pPath);
    if (pRgnData)
        WPF::g_pProcessHeap->Free(pRgnData);
    return hr;
}

// 0x7FF4E113050 CDxAccumulationContext::GetWindowDirtyIndex
// win32k keeps a region per (window, index). The window nodes under one parent share a window, so each takes its own
// index: the lowest above 0 no sibling has, 64 when all are taken. 0 for a window not under a window node.
UINT CDxAccumulationContext::GetWindowDirtyIndex()
{
    CMilVisual *pParent = m_pWindow->GetParent();
    if (m_pParent != pParent || m_dirtyIndex >= 32)
    {
        UINT index = 0;
        if (pParent && pParent->IsOfType(TYPE_WINDOWNODE))
        {
            UINT used = 0;
            for (UINT i = 0; i < pParent->m_children.GetCount(); i++)
            {
                CMilVisual *pChild = pParent->m_children[i];
                if (pChild->IsOfType(TYPE_WINDOWNODE) && pChild != m_pWindow)
                {
                    CDxAccumulationContext *pContext = static_cast<CWindowNode *>(pChild)->m_pDxAccum;
                    if (pContext && pContext->m_dirtyIndex < 32)
                        used |= 1u << pContext->m_dirtyIndex;
                }
            }
            UINT j;
            for (j = 1; j < 32; j++)
            {
                used >>= 1;
                if (!(used & 1))
                    break;
            }
            index = j == 32 ? 64 : j;
        }
        m_dirtyIndex = index;
        m_pParent = pParent;
    }
    return m_dirtyIndex;
}

// 0x7FF4E113E80 CDxAccumulationContext::ValidateContent
void CDxAccumulationContext::ValidateContent()
{
    if (!m_fContentValid)
    {
        m_fContentValid = true;
        m_pWindow->m_fDxClipDirty = true;
        CMilVisual::PropagateFlags(m_pWindow, TRUE, TRUE, FALSE);
    }
}

// 0x7FF4E116D10 CDxAccumulationContext::CopyDxClipShape
HRESULT CDxAccumulationContext::CopyDxClipShape(CDxAccumulationContext *pSource)
{
    HRESULT hr = S_OK;
    void *pPath = nullptr;
    if (pSource->m_pPathData)
    {
        hr = WPF::HrAlloc(0, pSource->m_cbPathData, &pPath);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 227);
            return hr;
        }
        memcpy(pPath, pSource->m_pPathData, pSource->m_cbPathData);
    }
    m_clipPath.SetPathData(static_cast<MilPathGeometry *>(pPath), pSource->m_cbPathData, MilFillMode::Alternate, nullptr,
                           nullptr);
    if (m_pPathData)
        GpFree(m_pPathData);
    m_pPathData = pPath;
    m_cbPathData = pSource->m_cbPathData;
    m_fContentValid = pSource->m_fContentValid;
    m_pWindow->m_fDxClipDirty = true;
    CMilVisual::PropagateFlags(m_pWindow, TRUE, TRUE, FALSE);
    return hr;
}
