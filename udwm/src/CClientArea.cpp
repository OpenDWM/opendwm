#include "CClientArea.h"
#include "CResource.h"
#include "CWindowData.h"
#include "Globals.h"

#pragma pack(push, 4)
struct MILCMD_WINDOWNODE_SETMAXIMIZEDCLIPMARGINS    // 59
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MARGINS Margins;
};
#pragma pack(pop)

const UINT MilCmdWindowNodeSetMaximizedClipMargins = 59;

// 0x7FF72FB0DFC CClientArea::CClientArea
CClientArea::CClientArea()
{
}

// 0x7FF72FBB100 CClientArea::~CClientArea
CClientArea::~CClientArea()
{
}

// 0x7FF72FB0D5C CClientArea::Create
HRESULT CClientArea::Create(MIL_CHANNEL__ *const pChannel, UINT hClientNode, CClientArea **ppClientArea)
{
    if (!ppClientArea)
    {
        MilTrace(E_INVALIDARG, 0x2C);
        return E_INVALIDARG;
    }

    CClientArea *pClientArea = HeapNew<CClientArea>();
    if (!pClientArea)
    {
        MilTrace(E_OUTOFMEMORY, 0x30);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pClientArea->Initialize(pChannel, hClientNode);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x32);
        pClientArea->Release();
        return hr;
    }

    *ppClientArea = pClientArea;
    return hr;
}

// 0x7FF72FB1138 CClientArea::Create(CWindowData)
HRESULT CClientArea::Create(MIL_CHANNEL__ *const pChannel, CWindowData *pWindowData, CClientArea **ppClientArea)
{
    HRESULT hr = Create(pChannel, pWindowData->m_hClientNode, ppClientArea);
    if (FAILED(hr))
        MilTrace(hr, 0x4C);
    else
        (*ppClientArea)->m_pWindowData = pWindowData;
    return hr;
}

// 0x7FF72FB0A1C CClientArea::Initialize
// Wraps the client node handle (adding a reference), or creates an empty window node without one.
HRESULT CClientArea::Initialize(MIL_CHANNEL__ *const pChannel, UINT hClientNode)
{
    HRESULT hr;
    if (hClientNode)
    {
        hr = CResource::WrapExistingResource(pChannel, hClientNode, &m_pVisualRes);
        if (FAILED(hr))
            MilTrace(hr, 0x62);
    }
    else
    {
        hr = CResource::Create(TYPE_WINDOWNODE, pChannel, &m_pVisualRes);
        if (FAILED(hr))
            MilTrace(hr, 0x66);
    }
    return hr;
}

// 0x7FF72FAFBA4 (CVisual::OnGlobalTimeUpdated, folded): the client node takes no render data.
HRESULT CClientArea::UpdateRenderData()
{
    return S_OK;
}

// 0x7FF72FBE690 CClientArea::SetMaximizedClipMargins
// NULL sends zero margins.
HRESULT CClientArea::SetMaximizedClipMargins(const MARGINS *pMargins)
{
    MILCMD_WINDOWNODE_SETMAXIMIZEDCLIPMARGINS cmd = {};
    cmd.Type = MilCmdWindowNodeSetMaximizedClipMargins;
    if (pMargins)
        cmd.Margins = *pMargins;
    HRESULT hr = m_pVisualRes->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0xBB);
    return hr;
}

// 0x7FF72FBE9A0 CClientArea::CloneVisualTree
// Clones onto a fresh copy of the window's client node (IDwmWindow::GetClientNodeClone). Nothing is cloned when
// the window is gone. The clone handle's own reference is released at the end; the clone visual holds another.
HRESULT CClientArea::CloneVisualTree(CVisual **ppClone)
{
    HRESULT hr = S_OK;
    UINT hClone = 0;

    if (m_pWindowData && m_pWindowData->m_pWindow)
    {
        hr = m_pWindowData->m_pWindow->GetClientNodeClone(m_pVisualRes->GetChannel(), &hClone);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x82);
        }
        else
        {
            CClientArea *pClone = nullptr;
            hr = Create(m_pVisualRes->GetChannel(), hClone, &pClone);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x86);
            }
            else
            {
                *ppClone = pClone;
                hr = CVisual::CloneVisualTree(ppClone);
                if (FAILED(hr))
                    MilTrace(hr, 0x8D);
            }
        }
    }

    // The original releases even handle 0, which dwmcore rejects.
    if (hClone)
        MilResource_ReleaseOnChannel(m_pVisualRes->GetChannel(), hClone, nullptr);
    return hr;
}
