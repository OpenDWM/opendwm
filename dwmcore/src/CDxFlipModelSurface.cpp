// docs/CDxFlipModelSurface.md.

#include "CDxFlipModelSurface.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "CComposition.h"
#include "CDisplaySet.h"
#include "CMetaRenderTarget.h"
#include "CSurfaceManager.h"
#include "CWindowNode.h"
#include "FRAME_TIME_INFO.h"
#include "IMILRenderTarget.h"
#include "PixelFormat.h"
#include "EtwEvents.h"

#include <strsafe.h>

static const HRESULT s_rgIgnoredTextures[] = {(HRESULT)0x88982F0C, (HRESULT)0x8898008D, (HRESULT)0x88980006};
                                                                                            // 0x7FF4E182AD8

static IMILBitmap *AsBitmap(CBitmapOfDeviceBitmaps *pBitmap)
{
    return pBitmap ? static_cast<IMILBitmap *>(pBitmap) : nullptr;
}

// 0x7FF4E111B40 CDxFlipModelSurface::CDxFlipModelSurface
CDxFlipModelSurface::CDxFlipModelSurface(CComposition *pComposition)
    : CMilSlaveBitmap(pComposition), CDeviceDependentResource(pComposition)
{
    m_idDisplay = DisplayId::Invalid;
    m_pCompositionRef = pComposition;
    if (pComposition)
        pComposition->AddRef();
    m_token.kind = 0;
    m_token.link.Blink = &m_token.link;
    m_token.link.Flink = &m_token.link;
}

// 0x7FF4E111130 CDxFlipModelSurface::~CDxFlipModelSurface
CDxFlipModelSurface::~CDxFlipModelSurface()
{
    Reset(false);
    if (m_pCompositionRef)
        m_pCompositionRef->Release();
}

// 0x7FF4E110024 CDxFlipModelSurface::IsOfType
bool CDxFlipModelSurface::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_DXFLIPMODELSURFACE || type == TYPE_BITMAPSOURCE || type == TYPE_IMAGESOURCE;
}

// 0x7FF4E110260 CDxFlipModelSurface::GetBounds
HRESULT CDxFlipModelSurface::GetBounds(CContentBounder *pBounder, CMilRectF *prcBounds)
{
    UNREFERENCED_PARAMETER(pBounder);
    if (m_pBitmap)
        return CMilSlaveBitmap::GetBounds(nullptr, prcBounds);
    prcBounds->left = prcBounds->top = prcBounds->right = prcBounds->bottom = 0.0f;
    return S_OK;
}

HRESULT CDxFlipModelSurface::AddWindowNode(CWindowNode *pNode)
{
    HRESULT hr = S_OK;
    if (m_windowNodes.Find(pNode) == m_windowNodes.GetCount())
    {
        hr = m_windowNodes.Add(pNode);
        if (FAILED(hr))
            DoStackCapture(hr, 85);
    }
    return hr;
}

// 0x7FF4E10FD20 CDxFlipModelSurface::ApplyUpdates
// One step per frame: a buffer stays up for its flip interval, then the next token comes off the queue.
void CDxFlipModelSurface::ApplyUpdates()
{
    m_cApplies++;
    if (!m_buffers.GetCount() || !m_fBitmapsCreated || !m_fTexturesEnsured)
        return;

    bool fApplied = false;
    ETW_EVENT(Template_xqqqq, EVTDESC_SCHEDULE_SWAPCHAIN_APPLYUPDATES_Start, m_hSwapChain, m_fHasContent, m_iCurrent, m_buffers[m_iCurrent].cFlipsDone,
              m_buffers[m_iCurrent].cFlips);
    if (m_fHasContent && m_buffers[m_iCurrent].cFlipsDone < m_buffers[m_iCurrent].cFlips)
    {
        m_buffers[m_iCurrent].cFlipsDone++;
        goto Done;
    }

    do
    {
        if (!m_tokens.GetCount())
            break;
        DWM_FLIPMODEL_TOKEN *pToken = m_tokens[0];
        if (m_tokens.GetCount() == 1 || m_tokens[1]->flipInterval)
        {
            bool fChanged = false;
            m_buffers[pToken->bufferIndex].fEventPending = false;
            if (m_fHasContent && m_iCurrent != pToken->bufferIndex)
                SetEvent(m_buffers[m_iCurrent].hEvent);
            for (UINT i = 0; i < m_buffers.GetCount(); i++)
            {
                if (m_buffers[i].fEventPending)
                {
                    SetEvent(m_buffers[i].hEvent);
                    m_buffers[i].fEventPending = false;
                }
            }
            if (!m_fHasContent || m_iCurrent != pToken->bufferIndex)
            {
                m_iCurrent = pToken->bufferIndex;
                m_pBitmap = AsBitmap(m_buffers[m_iCurrent].pBitmap);
                fChanged = true;
            }
            if (((pToken->flags >> 1) ^ (m_buffers[m_iCurrent].flags >> 1)) & 1)
            {
                SetDisplayRestriction(m_iCurrent, (pToken->flags & 2) != 0);
                fChanged = true;
            }
            if (fChanged)
                PropagateVisualTreeUpdates(pToken);
            m_fHasContent = true;
            Buffer &buffer = m_buffers[m_iCurrent];
            buffer.flags = pToken->flags;
            buffer.cFlipsDone = 1;
            buffer.cFlips = pToken->flipInterval;
            *reinterpret_cast<UINT *>(&m_token.value) = pToken->presentId;
            m_token.handle = pToken->hSwapChain;
            *(reinterpret_cast<UINT *>(&m_token.value) + 1) = pToken->bufferIndex;
            if (m_token.link.Flink == &m_token.link)
                m_pCompositionRef->GetSfmSurfaceManager()->AddTokensForFrame(&m_token.link);
            fApplied = true;
        }
        else
        {
            m_buffers[pToken->bufferIndex].fEventPending = true;
        }

        if (m_hPresentLimit)
            ReleaseSemaphore(m_hPresentLimit, 1, nullptr);
        GpFree(pToken);
        m_tokens.Remove(pToken);
        m_pCompositionRef->GetSfmSurfaceManager()->m_cPollingSurfaces--;
    } while (!fApplied);
Done:
    ETW_EVENT(Template_xqqqq, EVTDESC_SCHEDULE_SWAPCHAIN_APPLYUPDATES_Stop, m_hSwapChain, m_fHasContent, m_iCurrent, m_buffers[m_iCurrent].cFlipsDone,
              m_buffers[m_iCurrent].cFlips);
}

// 0x7FF4E1103B0 CDxFlipModelSurface::AddTokenForRenderContent
HRESULT CDxFlipModelSurface::AddTokenForRenderContent()
{
    HRESULT hr = S_OK;
    LIST_ENTRY *pLink = &m_token.link;
    if (pLink->Flink != pLink)
    {
        LIST_ENTRY *pNext = pLink->Flink;
        LIST_ENTRY *pPrev = pLink->Blink;
        pPrev->Flink = pNext;
        pNext->Blink = pPrev;
        pLink->Blink = pLink;
        pLink->Flink = pLink;
        hr = m_pCompositionRef->m_pFrame->AddTokenForRenderContent(&m_token);
        if (FAILED(hr))
            DoStackCapture(hr, 1012);
        ETW_EVENT(Template_qqx, EVTDESC_RENDER_SWAPCHAIN_BUFFER, static_cast<UINT>(m_token.value), static_cast<UINT>(m_token.value >> 32), m_token.handle);
    }
    return hr;
}

// 0x7FF4E110498 CDxFlipModelSurface::ProcessPresentHistoryToken
HRESULT CDxFlipModelSurface::ProcessPresentHistoryToken(const DWM_FLIPMODEL_TOKEN *pToken, UINT cbToken)
{
    HRESULT hr = S_OK;
    void *pCopy = nullptr;
    if (m_buffers.GetCount())
    {
        if (!m_hPresentLimit)
            OpenPresentLimitSemaphore(pToken->presentLimitId, &m_hPresentLimit);

        hr = WPF::HrAlloc(0, cbToken, &pCopy);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 396);
        }
        else
        {
            memcpy(pCopy, pToken, cbToken);
            hr = m_tokens.Add(static_cast<DWM_FLIPMODEL_TOKEN *>(pCopy));
            if (FAILED(hr))
            {
                DoStackCapture(hr, 400);
            }
            else
            {
                pCopy = nullptr;
                m_pCompositionRef->GetSfmSurfaceManager()->m_cPollingSurfaces++;
            }
        }
        if (pCopy)
            GpFree(pCopy);
    }
    return hr;
}

// 0x7FF4E1105B8 CDxFlipModelSurface::PropagateVisualTreeUpdates
void CDxFlipModelSurface::PropagateVisualTreeUpdates(const DWM_FLIPMODEL_TOKEN *pToken)
{
    if (!m_width || !m_height || !m_windowNodes.GetCount())
        return;

    for (UINT i = 0; i < m_windowNodes.GetCount(); i++)
    {
        CWindowNode *pNode = m_windowNodes[i];
        bool fFailed = false;
        int width = pNode->m_rcClient.right - pNode->m_rcClient.left;
        if (width < 0)
            width = 0;
        int height = pNode->m_rcClient.bottom - pNode->m_rcClient.top;
        if (height < 0)
            height = 0;
        float rScaleX = (float)width / (float)(int)m_width;
        float rScaleY = (float)height / (float)(int)m_height;

        for (UINT j = 0; j < pToken->cDirtyRects; j++)
        {
            const RECT &rc = pToken->rgDirtyRects[j];
            float left = (float)rc.left;
            float top = (float)rc.top;
            float right = (float)rc.right;
            float bottom = (float)rc.bottom;
            if (!i)
            {
                CMilRectF rcDirty;
                rcDirty.left = left;
                rcDirty.top = top;
                rcDirty.right = right;
                rcDirty.bottom = bottom;
                m_buffers[m_iCurrent].pBitmap->AddUpdateRect(m_buffers[m_iCurrent].hShared, rcDirty);
            }
            float dx = (float)(pNode->m_rcClient.left - pNode->m_rcWindow.left);
            float dy = (float)(pNode->m_rcClient.top - pNode->m_rcWindow.top);
            CMilRectF rcNode;
            rcNode.left = left * rScaleX + dx;
            rcNode.top = top * rScaleY + dy;
            rcNode.right = right * rScaleX + dx;
            rcNode.bottom = bottom * rScaleY + dy;
            HRESULT hr = pNode->AddLocalDirtyRect(rcNode);
            fFailed = FAILED(hr);
            if (fFailed)
                break;
        }
        CMilVisual::PropagateFlags(pNode, !m_fHasContent, m_fHasContent ? fFailed : TRUE, TRUE);
    }
}

// 0x7FF4E110E04 CDxFlipModelSurface::Reset
void CDxFlipModelSurface::Reset(bool fNotifyDwm)
{
    static_cast<CDeviceDependentResource *>(this)->ReleaseDeviceResources();
    ReleaseBinding(fNotifyDwm);
}

// 0x7FF4E110E34 CDxFlipModelSurface::ReleaseBinding
void CDxFlipModelSurface::ReleaseBinding(bool fNotifyDwm)
{
    if (m_hSwapChain)
    {
        m_pCompositionRef->GetSfmSurfaceManager()->DxReleaseSwapChain(m_hSwapChain, fNotifyDwm);
        m_hSwapChain = 0;
    }
    for (UINT i = 0; i < m_buffers.GetCount(); i++)
    {
        SetEvent(m_buffers[i].hEvent);
        CloseHandle(m_buffers[i].hEvent);
    }
    m_buffers.Reset();

    for (UINT i = 0; i < m_tokens.GetCount(); i++)
    {
        GpFree(m_tokens[i]);
        m_pCompositionRef->GetSfmSurfaceManager()->m_cPollingSurfaces--;
    }
    if (m_hPresentLimit)
    {
        ReleaseSemaphore(m_hPresentLimit, m_tokens.GetCount(), nullptr);
        CloseHandle(m_hPresentLimit);
        m_hPresentLimit = nullptr;
    }
    m_tokens.Reset();

    m_token.kind = 0;
    m_token.value = 0;
    m_token.handle = 0;
    LIST_ENTRY *pPrev = m_token.link.Blink;
    LIST_ENTRY *pNext = m_token.link.Flink;
    pPrev->Flink = pNext;
    pNext->Blink = pPrev;
    m_token.link.Blink = &m_token.link;
    m_token.link.Flink = &m_token.link;
    m_iCurrent = 0;
    m_fHasContent = false;
    if (m_fInSurfaceManager)
    {
        m_pCompositionRef->GetSfmSurfaceManager()->RemoveDxFlipModelSurface(this);
        m_fInSurfaceManager = false;
    }
}

// 0x7FF4E110F70 CDxFlipModelSurface::ReleaseDeviceResources
void CDxFlipModelSurface::ReleaseDeviceResources()
{
    for (UINT i = 0; i < m_buffers.GetCount(); i++)
    {
        if (m_buffers[i].pBitmap)
        {
            m_buffers[i].pBitmap->Release();
            m_buffers[i].pBitmap = nullptr;
        }
    }
    m_fBitmapsCreated = false;
    m_fTexturesEnsured = false;
    m_pCompositionRef->GetSfmSurfaceManager()->DxSetSwapChainBindingStatus(m_hSwapChain, false);
    m_pBitmap = nullptr;
    m_idDisplay = DisplayId::Invalid;
    CDeviceDependentResource::ReleaseDeviceResources();
}

// 0x7FF4E111704 CDxFlipModelSurface::EnsureBitmapObjects
HRESULT CDxFlipModelSurface::EnsureBitmapObjects()
{
    HRESULT hr = S_OK;
    if (!m_fBitmapsCreated && m_buffers.GetCount())
    {
        for (UINT i = 0; i < m_buffers.GetCount(); i++)
        {
            CBitmapOfDeviceBitmaps *pBitmap = nullptr;
            hr = CBitmapOfDeviceBitmaps::Create(m_width, m_height, m_format, m_fPremultiplied, m_colorSpace, &pBitmap);
            if (FAILED(hr))
            {
                if (hr == E_INVALIDARG)
                {
                    Reset(true);
                    return S_OK;
                }
                DoStackCapture(hr, 138);
                return hr;
            }
            m_buffers[i].pBitmap = pBitmap;
        }
        m_fBitmapsCreated = true;
    }
    return hr;
}

// 0x7FF4E111830 CDxFlipModelSurface::ProcessUpdate
HRESULT CDxFlipModelSurface::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_DXFLIPMODELSURFACE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    DWM_SWAPCHAIN_INFO info;
    memset(&info, 0, sizeof(info));

    Reset(false);
    m_hSwapChain = pCmd->hSwapChain;
    CSurfaceManager *pManager = m_pCompositionRef->GetSfmSurfaceManager();
    hr = pManager->DxOpenSwapChain(pCmd->hSwapChain, &info, &m_sharedAccess);
    if (FAILED(hr))
    {
        if (hr == (HRESULT)0x88980090 || hr == HRESULT_FROM_WIN32(ERROR_DEVICE_REMOVED) || hr == E_ACCESSDENIED ||
            hr == E_HANDLE || hr == HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND))
        {
            Reset(true);
            return S_OK;
        }
        return TraceHR(hr, 843);
    }

    m_width = info.width;
    m_height = info.height;
    m_format = info.format;
    m_fPremultiplied = HasAlphaChannel(info.format);
    switch (info.format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        m_colorSpace = static_cast<ColorSpace>(2);
        break;
    case DXGI_FORMAT_R16G16B16A16_UNORM:
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        m_colorSpace = static_cast<ColorSpace>(1);
        break;
    default:
        return TraceHR((HRESULT)0x88982F48, 865);
    }

    m_luidAdapter = info.luidAdapter;
    m_hMonitor = info.hMonitor;
    for (UINT i = 0; i < info.cBuffers; i++)
    {
        Buffer buffer = {};
        buffer.hShared = info.rgShared[i];
        buffer.hEvent = info.rgEvents[i];
        hr = m_buffers.Add(buffer);
        if (FAILED(hr))
            return TraceHR(hr, 880);
    }

    hr = pManager->AddDxFlipModelSurface(this);
    if (FAILED(hr))
        return TraceHR(hr, 886);
    m_fInSurfaceManager = true;

    hr = EnsureBitmapObjects();
    if (FAILED(hr))
        return TraceHR(hr, 892);
    return TraceHR(EnsureTextures(), 897);
}

// 0x7FF4E111C20 CDxFlipModelSurface::EnsureTextures
HRESULT CDxFlipModelSurface::EnsureTextures()
{
    HRESULT hr = S_OK;
    HRESULT hrOut = S_OK;
    IRenderTargetInternal *pTarget = nullptr;
    IMILRenderTargetHWND *pHwndTarget = nullptr;

    if (m_fTexturesEnsured || !m_fBitmapsCreated || !m_buffers.GetCount())
        return hr;

    hr = GetRenderInterface(true, &pTarget);
    hrOut = hr;
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredTextures, 3, hr, 178);
        goto Translate;
    }

    hr = pTarget->QueryInterface(IID_IMILRenderTargetHWND, reinterpret_cast<void **>(&pHwndTarget));
    hrOut = hr;
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredTextures, 3, hr, 180);
        goto Translate;
    }

    EnsureAssociatedDisplayId(pTarget->GetMetaRenderTarget()->m_pDisplaySet);

    for (UINT i = 0; i < m_buffers.GetCount(); i++)
    {
        MilRectU rc = {0, 0, m_width, m_height};
        DXGI_FORMAT format = m_format;
        hrOut = pHwndTarget->GetBitmapSharedHandle(AsBitmap(m_buffers[i].pBitmap), m_luidAdapter, 0, nullptr, nullptr, rc,
                                                   false, &format, &m_buffers[i].hShared);
        if (SUCCEEDED(hrOut))
            hrOut = m_buffers[i].pBitmap->CheckSharedResourceAccess(m_sharedAccess);
        if (FAILED(hrOut))
        {
            bool fTranslated = TranslateDXGIorD3DErrorInContext(hrOut, static_cast<DXGIFunctionContext::Enum>(8), &hrOut);
            hr = hrOut;
            if (fTranslated)
            {
                bool fNotify = true;
                if (hrOut == (HRESULT)0x8898009E)
                {
                    hr = S_OK;
                    fNotify = false;
                    hrOut = S_OK;
                }
                Reset(fNotify);
                goto Translate;
            }
            if (FAILED(hrOut))
                MilInstrumentationCheckHR(4, s_rgIgnoredTextures, 3, hrOut, 244);
            goto Translate;
        }

        TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> rcAll;
        rcAll.left = 0;
        rcAll.top = 0;
        rcAll.right = m_width;
        rcAll.bottom = m_height;
        m_buffers[i].pBitmap->AddUpdateRect(m_buffers[i].hShared, rcAll);
        for (UINT j = 0; j < m_windowNodes.GetCount(); j++)
            CMilVisual::PropagateFlags(m_windowNodes[j], TRUE, TRUE, FALSE);
    }

    m_fTexturesEnsured = true;
    hr = m_pCompositionRef->GetSfmSurfaceManager()->DxSetSwapChainBindingStatus(m_hSwapChain, true);
    hrOut = hr;
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredTextures, 3, hr, 280);
        goto Translate;
    }

    if (m_fHasContent)
    {
        m_pBitmap = AsBitmap(m_buffers[m_iCurrent].pBitmap);
        for (UINT i = 0; i < m_buffers.GetCount(); i++)
            SetDisplayRestriction(i, (m_buffers[i].flags & 2) != 0);
    }

Translate:
    if (FAILED(hr))
    {
        if (hr == (HRESULT)0x88982F0C || hr == (HRESULT)0x8898008D || hr == (HRESULT)0x88980006)
        {
            hr = S_OK;
        }
        else
        {
            BOOL fTranslated = TranslateDXGIorD3DErrorInContext(hr, static_cast<DXGIFunctionContext::Enum>(9), &hrOut);
            hr = hrOut;
            if (fTranslated)
                hr = S_OK;
        }
    }
    if (pHwndTarget)
        pHwndTarget->Release();
    if (pTarget)
        pTarget->Release();
    return hr;
}

// 0x7FF4E111F6C CDxFlipModelSurface::EnsureAssociatedDisplayId
void CDxFlipModelSurface::EnsureAssociatedDisplayId(const CDisplaySet *pDisplaySet)
{
    UINT uIndex = 0;
    m_idDisplay = DisplayId::Invalid;
    HRESULT hr = pDisplaySet->GetDisplayIndexFromMonitor(m_hMonitor, &uIndex);
    if (FAILED(hr))
        DoStackCapture(hr, 789);
    else
        m_idDisplay.m_value = pDisplaySet->Display(uIndex)->GetIndex();
}

// 0x7FF4E112054 CDxFlipModelSurface::OpenPresentLimitSemaphore
HRESULT CDxFlipModelSurface::OpenPresentLimitSemaphore(UINT64 id, HANDLE *phSemaphore)
{
    WCHAR szName[MAX_PATH];
    HRESULT hr = StringCchPrintfW(szName, ARRAYSIZE(szName), L"FlipEx_PresentLimit_%I64x", id);
    if (FAILED(hr))
        return TraceHR(hr, 1038);
    SetLastError(0);
    *phSemaphore = OpenSemaphoreW(SEMAPHORE_MODIFY_STATE, FALSE, szName);
    if (!*phSemaphore)
        return TraceHR(HrFromLastError(), 1044);
    return hr;
}

// 0x7FF4E112230 CDxFlipModelSurface::CheckForNoPendingUpdates
// A surface that never showed anything: true once the chain is unbound, has no presents, or 10 frames have gone by.
bool CDxFlipModelSurface::CheckForNoPendingUpdates()
{
    if (!m_fHasContent)
    {
        bool fBound = false;
        ULONG cPending = 0;
        CSurfaceManager *pManager = m_pCompositionRef->GetSfmSurfaceManager();
        if (FAILED(pManager->DxQuerySwapChainBindingStatus(m_hSwapChain, &fBound, &cPending)) || !cPending ||
            m_cApplies - m_cAppliesWhenOutdated > 10)
            return true;
    }
    return false;
}

// 0x7FF4E14B710 CDxFlipModelSurface::RecreateTextures
HRESULT CDxFlipModelSurface::RecreateTextures()
{
    HRESULT hr = EnsureBitmapObjects();
    if (FAILED(hr))
        return TraceHR(hr, 334);
    hr = EnsureTextures();
    if (FAILED(hr))
        return TraceHR(hr, 335);
    if (m_fHasContent)
        m_pBitmap = AsBitmap(m_buffers[m_iCurrent].pBitmap);
    return hr;
}

// 0x7FF4E14B7A0 CDxFlipModelSurface::SetDisplayRestriction
void CDxFlipModelSurface::SetDisplayRestriction(UINT index, bool fRestrict)
{
    m_buffers[index].pBitmap->SetDisplayRestriction(m_buffers[index].hShared,
                                                    fRestrict ? m_idDisplay : DisplayId::None);
}
