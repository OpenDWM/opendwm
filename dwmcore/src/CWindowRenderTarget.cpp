// docs/CWindowRenderTarget.md

#include "CWindowRenderTarget.h"
#include "CComposition.h"
#include "CMilSlaveHandleTable.h"
#include "CMilCachedVisualImageDuce.h"
#include "CMilSlaveRenderData.h"
#include "CMilSolidColorBrushDuce.h"
#include "CMilVisual.h"
#include "CWindowManager.h"
#include "CWindowNode.h"

template <typename T>
static void ReleaseInterface(T *&p)
{
    if (p)
    {
        p->Release();
        p = nullptr;
    }
}

// 0x7FF4E148170 CWindowRenderTarget::CWindowRenderTarget
CWindowRenderTarget::CWindowRenderTarget(CComposition *pComposition) : CRenderTarget(pComposition)
{
    m_pCompositionRef = pComposition;
    pComposition->AddRef();
}

// 0x7FF4E1481E4 CWindowRenderTarget::~CWindowRenderTarget
CWindowRenderTarget::~CWindowRenderTarget()
{
    if (m_fAttached)
        Detach();
    ReleaseInterface(m_pRootVisual);
    ReleaseInterface(m_pContentVisual);
    ReleaseInterface(m_pClientRoot);
    ReleaseInterface(m_pCachedVisualImage);
    if (m_pCompositionRef)
    {
        m_pCompositionRef->Release();
        m_pCompositionRef = nullptr;
    }
}

// 0x7FF4E148284 CWindowRenderTarget::Initialize
HRESULT CWindowRenderTarget::Initialize()
{
    HRESULT hr;
    m_pRootVisual = HeapNewClear<CMilVisual>(m_pCompositionRef);
    if (!m_pRootVisual)
    {
        DoStackCapture(E_OUTOFMEMORY, 85);
        return E_OUTOFMEMORY;
    }
    m_pRootVisual->AddRef();
    hr = m_pRootVisual->Initialize();
    if (FAILED(hr))
        return TraceHR(hr, 88);

    m_pContentVisual = HeapNewClear<CMilVisual>(m_pCompositionRef);
    if (!m_pContentVisual)
    {
        DoStackCapture(E_OUTOFMEMORY, 91);
        return E_OUTOFMEMORY;
    }
    m_pContentVisual->AddRef();
    hr = m_pContentVisual->Initialize();
    if (FAILED(hr))
        return TraceHR(hr, 94);

    return TraceHR(m_pRootVisual->InsertChildAt(m_pContentVisual, 0), 96);
}

// 0x7FF4E148C24 CWindowRenderTarget::IsOfType
bool CWindowRenderTarget::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_WINDOWRENDERTARGET || type == TYPE_WINDOWRENDERTARGET_1B || type == TYPE_RENDERTARGET;
}

// 0x7FF4E148388 CWindowRenderTarget::SetClip
HRESULT CWindowRenderTarget::SetClip(CMilGeometryDuce *pClip)
{
    if (!m_pCachedVisualImage)
        return m_pRootVisual->SetClip(pClip);
    return S_OK;
}

// 0x7FF4E1483AC CWindowRenderTarget::SetOffset
void CWindowRenderTarget::SetOffset(float x, float y)
{
    m_offsetX = x;
    m_offsetY = y;
    m_pContentVisual->SetOffset(x, y);
    UpdateCachedVisualImageDimensions();
}

// 0x7FF4E1483E4 CWindowRenderTarget::Detach
HRESULT CWindowRenderTarget::Detach()
{
    HRESULT hr = S_OK;
    if (m_fAttached)
    {
        if (m_hwnd == 1 && m_pCompositionRef->m_pHostWindowManager)
        {
            m_pCompositionRef->m_pWindowManager->SetRootWindowTarget(nullptr);
            hr = m_pCompositionRef->m_pHostWindowManager->RemoveWindowTarget(this);
            if (FAILED(hr))
                return TraceHR(hr, 186);
        }
        else
        {
            hr = m_pCompositionRef->m_pWindowManager->RemoveWindowTarget(this);
            if (FAILED(hr))
                return TraceHR(hr, 164);
        }
        m_fAttached = false;
    }
    return hr;
}

// 0x7FF4E148480 CWindowRenderTarget::ProcessCreate
// In a hosted session, window 1 is the session's root: its target goes to the host's window manager.
HRESULT CWindowRenderTarget::ProcessCreate(CMilSlaveHandleTable *pTable, const MILCMD_HWNDTARGET_CREATE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    CComposition *pComposition = m_pCompositionRef;
    if (pComposition->GetMarshalType() == 1)
        return TraceHR(UCEERR_MALFORMEDPACKET, 213);

    m_hwnd = pCmd->hwnd;
    m_width = static_cast<UINT>(pCmd->reserved10);
    m_height = static_cast<UINT>(pCmd->reserved10 >> 32);
    m_clearColor = pCmd->clearColor;
    if (pCmd->hwnd == 1 && pComposition->m_pHostWindowManager)
    {
        pComposition->m_pWindowManager->SetRootWindowTarget(this);
        hr = pComposition->m_pHostWindowManager->AddWindowTarget(this);
        if (FAILED(hr))
            return TraceHR(hr, 255);
    }
    else
    {
        hr = pComposition->m_pWindowManager->AddWindowTarget(this);
        if (FAILED(hr))
            return TraceHR(hr, 232);
    }
    m_fAttached = true;
    return hr;
}

// 0x7FF4E148548 CWindowRenderTarget::ProcessSetRoot
HRESULT CWindowRenderTarget::ProcessSetRoot(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_SETROOT *pCmd)
{
    HRESULT hr = S_OK;
    if (m_pClientRoot)
    {
        hr = m_pContentVisual->RemoveChild(m_pClientRoot);
        if (FAILED(hr))
            return TraceHR(hr, 282);
        ReleaseInterface(m_pClientRoot);
    }
    if (pCmd->hRoot)
    {
        CMilVisual *pRoot = static_cast<CMilVisual *>(pTable->GetResource(pCmd->hRoot, TYPE_VISUAL));
        pRoot->AddRef();
        m_pClientRoot = pRoot;
        hr = m_pContentVisual->InsertChildAt(pRoot, 0);
        if (FAILED(hr))
            DoStackCapture(hr, 307);
    }
    return hr;
}

// 0x7FF4E148600 CWindowRenderTarget::ProcessSetClearColor
HRESULT CWindowRenderTarget::ProcessSetClearColor(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_SETCLEARCOLOR *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_clearColor = pCmd->clearColor;
    return TraceHR(RefreshBackground(), 331);
}

// 0x7FF4E148638 CWindowRenderTarget::ProcessUpdateWindowSettings
HRESULT CWindowRenderTarget::ProcessUpdateWindowSettings(CMilSlaveHandleTable *pTable,
                                                         const MILCMD_TARGET_UPDATEWINDOWSETTINGS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    int width = pCmd->windowRect.right - pCmd->windowRect.left;
    if (width < 0)
        width = 0;
    m_width = width;
    int height = pCmd->windowRect.bottom - pCmd->windowRect.top;
    if (height < 0)
        height = 0;
    m_height = height;
    HRESULT hr = RefreshBackground();
    if (SUCCEEDED(hr))
        UpdateCachedVisualImageDimensions();
    else
        DoStackCapture(hr, 356);
    return hr;
}

// 0x7FF4E1486A4 CWindowRenderTarget::CreateBackgroundRenderData
// Render data with one rectangle (MILCMD_DRAW_RECTANGLE) in a solid brush of the clear colour.
HRESULT CWindowRenderTarget::CreateBackgroundRenderData(D3DCOLORVALUE color, UINT uWidth, UINT uHeight,
                                                        CMilSlaveRenderData **ppRenderData)
{
    HRESULT hr;
    CMilSolidColorBrushDuce *pBrush = nullptr;
    CMilSlaveRenderData *pRenderData = nullptr;

#pragma pack(push, 4)
    struct
    {
        UINT cbSize;
        UINT opcode;
        MilPointAndSizeD rc;
        UINT hBrush;
        UINT reserved;
    } record = {};
#pragma pack(pop)
    static_assert(sizeof(record) == 48, "the instruction with its header");
    record.cbSize = 48;
    record.opcode = 109;
    record.rc.Width = (double)uWidth;
    record.rc.Height = (double)uHeight;
    record.hBrush = 1;

    IFC(CMilSolidColorBrushDuce::CreateFromColor(&pBrush, m_pCompositionRef, color), 398);

    pRenderData = HeapNew<CMilSlaveRenderData>(m_pCompositionRef);
    if (!pRenderData)
        IFCFAIL(E_OUTOFMEMORY, 414);
    pRenderData->AddRef();
    IFC(pRenderData->Initialize(), 417);

    IFC(pRenderData->m_stream.AddBlockData(&record, 48), 427);
    IFC(pRenderData->m_resources.Add(nullptr), 432);
    IFC(pRenderData->m_resources.Add(pBrush), 433);
    IFC(pRenderData->RegisterNotifier(pBrush), 435);

    pBrush->Release();
    pBrush = nullptr;
    *ppRenderData = pRenderData;
    pRenderData = nullptr;

Cleanup:
    if (pBrush)
        pBrush->Release();
    if (pRenderData)
        pRenderData->Release();
    return hr;
}

// 0x7FF4E1489D0 CWindowRenderTarget::RefreshBackground
HRESULT CWindowRenderTarget::RefreshBackground()
{
    HRESULT hr = S_OK;
    CMilSlaveRenderData *pRenderData = nullptr;
    if (m_pCachedVisualImage)
    {
        m_pCachedVisualImage->SetClearColor(m_clearColor);
    }
    else
    {
        hr = CreateBackgroundRenderData(m_clearColor, m_width, m_height, &pRenderData);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 474);
            goto Cleanup;
        }
        hr = m_pContentVisual->SetContent(pRenderData);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 479);
            goto Cleanup;
        }
    }

    if (m_pWindowNode)
    {
        m_pWindowNode->m_fDxClipDirty = true;
        CMilVisual::PropagateFlags(m_pWindowNode, TRUE, TRUE, FALSE);
    }

Cleanup:
    if (pRenderData)
        pRenderData->Release();
    return hr;
}

// 0x7FF4E148ABC CWindowRenderTarget::EnsureCachedVisualImage
HRESULT CWindowRenderTarget::EnsureCachedVisualImage()
{
    HRESULT hr = S_OK;
    if (m_pCachedVisualImage)
        return hr;

    CMilCachedVisualImageDuce *pImage = HeapNewClear<CMilCachedVisualImageDuce>(m_pCompositionRef);
    if (!pImage)
    {
        DoStackCapture(E_OUTOFMEMORY, 512);
        return E_OUTOFMEMORY;
    }
    pImage->AddRef();
    IFC(pImage->Initialize(), 515);
    pImage->SetClearColor(m_clearColor);
    IFC(pImage->SetRootVisual(m_pRootVisual), 519);
    IFC(m_pRootVisual->SetClip(nullptr), 521);
    IFC(m_pContentVisual->SetContent(nullptr), 522);
    m_pCachedVisualImage = pImage;
    pImage = nullptr;
    UpdateCachedVisualImageDimensions();

Cleanup:
    if (pImage)
        pImage->Release();
    return hr;
}

// 0x7FF4E148BD8 CWindowRenderTarget::UpdateCachedVisualImageDimensions
void CWindowRenderTarget::UpdateCachedVisualImageDimensions()
{
    if (m_pCachedVisualImage)
        m_pCachedVisualImage->SetWindowTargetDimensions((float)(int)m_width + m_offsetX,
                                                        (float)(int)m_height + m_offsetY);
}
