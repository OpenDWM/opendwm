// docs/CWindowNode.md.

#include "CWindowNode.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "CComposition.h"
#include "CMilCachedVisualImageDuce.h"
#include "CMilCompositionSurfaceBitmapDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CDirtyRegion2.h"
#include "CDrawingContext.h"
#include "platform/DCompDecoder.h"
#include "platform/DCompTargets.h"
#include "platform/Log.h"
#include "platform/Platform.h"
#include "CDxAccumulationContext.h"
#include "CDxFlipModelSurface.h"
#include "CFlipChain.h"
#include "CMilGdiSpriteBitmap.h"
#include "CMilGeometryDuce.h"
#include "CMilPathGeometryDuce.h"
#include "CMilSlaveRenderData.h"
#include "CMilSolidColorBrushDuce.h"
#include "COcclusionContext.h"
#include "CPresentHistory.h"
#include "CRectangle.h"
#include "CResourceFactory.h"
#include "CShape.h"
#include "CSlaveHWndRenderTarget.h"
#include "CWindowManager.h"
#include "CWindowRenderTarget.h"
#include "FRAME_TIME_INFO.h"
#include "PixelConvert.h"
#include "ResponseItem.h"
#include "EtwEvents.h"

extern float g_fTranslucent_Draw_Scale;

static const double c_rTolerance = 0.25;

typedef TMILFlagsEnum<MilSourceModification::FlagsEnum> SourceFlags;

// Drops the first cRemove elements (the memmove the binary inlines; the check's line is 0x214).
template <typename T>
static void RemoveFromStart(DynArray<T, 0> &array, UINT cRemove)
{
    if (!cRemove)
        return;
    UINT cCount = array.GetCount();
    if (cRemove > cCount)
    {
        DoStackCapture(E_INVALIDARG, 532);
        return;
    }
    UINT cLeft = cCount - cRemove;
    if (cLeft)
        memmove(array.GetDataBuffer(), array.GetDataBuffer() + cRemove, sizeof(T) * cLeft);
    array.SetCount(cLeft);
}

// ---------------------------------------------------------------------------------------------------------------------
// PendingDxUpdate, TokenToUpdateListRecord

// 0x7FF4E113480 CWindowNode::PendingDxUpdate::PendingDxUpdate
CWindowNode::PendingDxUpdate::PendingDxUpdate(ULARGE_INTEGER token, LUID luidAdapter, void *hSurface, const CMilRectF &rc,
                                              ULONG processToken)
    : m_fComplete(false), m_token(token), m_luidAdapter(luidAdapter), m_hSurface(hSurface), m_rc(rc),
      m_processToken(processToken)
{
}

// 0x7FF4E113B4C CWindowNode::PendingDxUpdate::~PendingDxUpdate
CWindowNode::PendingDxUpdate::~PendingDxUpdate()
{
    ReleaseResponses();
}

// 0x7FF4E113B70 CWindowNode::PendingDxUpdate::ReleaseResponses
void CWindowNode::PendingDxUpdate::ReleaseResponses()
{
    UINT cResponses = m_responses.GetCount();
    if (cResponses)
    {
        for (UINT i = 0; i < cResponses; i++)
        {
            ResponseItem *pResponse = m_responses[i];
            if (pResponse)
            {
                pResponse->ReleaseDxSurfaceReference();
                pResponse->Release();
                m_responses[i] = nullptr;
            }
        }
        m_responses.Reset();
    }
}

// 0x7FF4E1146E0 CWindowNode::TokenToUpdateListRecord::ClearUpdates
void CWindowNode::TokenToUpdateListRecord::ClearUpdates()
{
    for (UINT i = 0; i < m_updates.GetCount(); i++)
        m_updates[i].ReleaseResponses();
}

// ---------------------------------------------------------------------------------------------------------------------
// Life cycle

// 0x7FF4E0E1C60 CWindowNode::CWindowNode
CWindowNode::CWindowNode(CComposition *pComposition) : CMilVisual(pComposition)
{
    RtlInitializeGenericTable(&m_tokenTable, CGenericTableMap<ULONG, TokenToUpdateListRecord>::CompareTableData,
                              CGenericTableMap<ULONG, TokenToUpdateListRecord>::AllocTableData,
                              CGenericTableMap<ULONG, TokenToUpdateListRecord>::FreeTableData, nullptr);
    m_pCompositionRef = pComposition;
    pComposition->AddRef();
}

// 0x7FF4E0F1020 CWindowNode::~CWindowNode
CWindowNode::~CWindowNode()
{
    DetachDCompTarget(0);       // PORT10: OpenDWM's targets, with their clips
    DetachDCompTarget(1);
    UnRegisterNotifier(m_pFlipExSurface);           // PORT10: OpenDWM's FlipEx content
    UnRegisterNotifier(m_pPendingFlipExSurface);
    ReleaseFlipExRecent();
    Detach();

    if (m_pSpriteImage)
        m_pSpriteImage->RemoveWindowNode(this);
    UnRegisterNotifier(m_pSpriteImage);
    for (UINT i = 0; i < m_spriteImages.GetCount(); i++)
        ReleaseSprite(m_spriteImages[i]);
    m_spriteImages.Reset();

    UnRegisterNotifier(m_pDxImage);
    UnRegisterNotifier(m_pLastKnownGoodDxImage);

    if (m_pDxFlipSurface)
        m_pDxFlipSurface->RemoveWindowNode(this);
    UnRegisterNotifier(m_pDxFlipSurface);
    for (UINT i = 0; i < m_dxFlipSurfaces.GetCount(); i++)
        ReleaseFlipSurface(m_dxFlipSurfaces[i]);
    m_dxFlipSurfaces.Reset();

    if (m_pLogicalSurface)
        m_pLogicalSurface->RemoveWindowNode(this);
    UnRegisterNotifier(m_pLogicalSurface);
    if (m_pPendingLogicalSurface)
        m_pPendingLogicalSurface->RemoveWindowNode(this);
    UnRegisterNotifier(m_pPendingLogicalSurface);

    UnRegisterNotifier(m_pSpriteImage);
    UnRegisterNotifier(m_pSpriteClip);
    UnRegisterNotifier(m_pDxClip);

    m_lastDxTokenId = 0;
    CleanUpPendingUpdates(true);

    delete m_pSpriteClipShape;
    if (m_pDxAccum)
    {
        m_pDxAccum->~CDxAccumulationContext();
        WPF::g_pProcessHeap->Free(m_pDxAccum);
    }
    if (m_pCompositionRef)
    {
        m_pCompositionRef->Release();
        m_pCompositionRef = nullptr;
    }

    for (;;)
    {
        void *pRestart = nullptr;
        TokenToUpdateListRecord *pRecord =
            static_cast<TokenToUpdateListRecord *>(RtlEnumerateGenericTableWithoutSplaying(&m_tokenTable, &pRestart));
        if (!pRecord)
            break;
        pRecord->m_updates.~DynArray();
        RtlDeleteElementGenericTable(&m_tokenTable, pRecord);
    }
}

// 0x7FF4E0D7248 CWindowNode::IsOfType
bool CWindowNode::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_WINDOWNODE || type == TYPE_VISUAL;
}

// 0x7FF4E0B7900 CWindowNode::SetZ
void CWindowNode::SetZ(int z)
{
    m_z = z;
    m_zLogicalSurface = z;
    m_zSprite = z;
    m_zDxImage = z;
    m_zWindowTarget = z;
    m_zFlipSurface = z;
}

// 0x7FF4E0DB3D0 CWindowNode::WindowManagerAddRemove
HRESULT CWindowNode::WindowManagerAddRemove(bool fAdd)
{
    HRESULT hr = S_OK;
    CWindowManager *pManager = m_pCompositionRef->m_pWindowManager;
    if (m_hostKey)
    {
        if (fAdd)
        {
            hr = pManager->AddWindowNode(this);
            if (FAILED(hr))
                return TraceHR(hr, 1489);
            if (m_hostKey == 1)
                pManager->SetHostingWindowNode(this);
        }
        else
        {
            pManager->RemoveWindowNode(this);
            if (m_hostKey == 1)
                pManager->SetHostingWindowNode(nullptr);
        }
    }
    if (m_spriteKey)
    {
        hr = pManager->UpdateSpriteNode(m_pCompositionRef, m_spriteKey, fAdd ? this : nullptr);
        if (FAILED(hr))
            DoStackCapture(hr, 1531);
    }
    return hr;
}

// 0x7FF4E0E1BD4 CWindowNode::ProcessCreate
HRESULT CWindowNode::ProcessCreate(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_CREATE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (m_pCompositionRef->GetMarshalType() == 1)
        return TraceHR(UCEERR_MALFORMEDPACKET, 126);
    m_hostKey = pCmd->hHost;
    m_spriteKey = pCmd->hSprite;
    m_createFlags = pCmd->flags;
    return TraceHR(WindowManagerAddRemove(true), 133);
}

// 0x7FF4E0F0E88 CWindowNode::Detach
HRESULT CWindowNode::Detach()
{
    HRESULT hr = WindowManagerAddRemove(false);
    if (FAILED(hr))
        DoStackCapture(hr, 4043);
    else
        m_hostKey = 0;
    return hr;
}

// 0x7FF4E0F0F10 CWindowNode::ProcessDetach
HRESULT CWindowNode::ProcessDetach(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_DETACH *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    return Detach();
}

// 0x7FF4E0F0E2C CWindowNode::CleanUpPendingUpdates
// Without fAll, the records of the current flip chain and of the last token stay.
void CWindowNode::CleanUpPendingUpdates(bool fAll)
{
    void *pRestart = nullptr;
    for (;;)
    {
        TokenToUpdateListRecord *pRecord =
            static_cast<TokenToUpdateListRecord *>(RtlEnumerateGenericTableWithoutSplaying(&m_tokenTable, &pRestart));
        if (!pRecord)
            break;
        if (!fAll)
        {
            if (m_lastDxTokenId && pRecord->m_tokenId == m_lastDxTokenId)
                continue;
            if (m_pDxImage && pRecord->m_tokenId == m_pDxImage->m_tokenId)
                continue;
        }
        m_pCompositionRef->m_presentHistory.UnregisterForDxUpdates(pRecord->m_tokenId);
        pRecord->m_pFlipChain->Release();
        pRecord->ClearUpdates();
        pRecord->m_updates.~DynArray();
        RtlDeleteElementGenericTable(&m_tokenTable, pRecord);
        pRestart = nullptr;
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// Dirty rectangles

// 0x7FF4E0B4B00 CWindowNode::OffsetToClient
void CWindowNode::OffsetToClient(const CMilRectF &rcIn, CMilRectF &rcOut) const
{
    rcOut = rcIn;
    float dx = (float)(m_rcWindow.left - m_rcContent.left);
    float dy = (float)(m_rcWindow.top - m_rcContent.top);
    rcOut.left += dx;
    rcOut.top += dy;
    rcOut.right += dx;
    rcOut.bottom += dy;
}

// 0x7FF4E0B4CA0 CWindowNode::ClipToNode
bool CWindowNode::ClipToNode(const RECT &rc, CMilRectF &rcOut) const
{
    RECT rcNode;
    CopyRect(&rcNode, &m_rcWindow);
    OffsetRect(&rcNode, -rcNode.left, -rcNode.top);
    IntersectRect(&rcNode, &rc, &rcNode);
    float left = (float)rcNode.left;
    float top = (float)rcNode.top;
    float right = (float)rcNode.right;
    float bottom = (float)rcNode.bottom;
    rcOut.left = left;
    rcOut.top = top;
    rcOut.right = right;
    rcOut.bottom = bottom;
    return !(left >= right || top >= bottom);
}

// 0x7FF4E0B4A00 CWindowNode::AddLocalDirtyRect
// At most 8 rectangles; the ninth folds all into one.
HRESULT CWindowNode::AddLocalDirtyRect(const MilRectF &rc)
{
    HRESULT hr = S_OK;
    CMilRectF rcIn;
    rcIn = *reinterpret_cast<const CMilRectF *>(&rc);
    CMilRectF rcClient;
    OffsetToClient(rcIn, rcClient);

    if (m_fDirtyRectsConsumed)
    {
        m_localDirtyRects.SetCount(0);
        m_fDirtyRectsConsumed = FALSE;
        m_fDirtyRectsUnited = false;
    }

    if (rcClient.left < rcClient.right && rcClient.top < rcClient.bottom)
    {
        if (m_fDirtyRectsUnited)
        {
            CMilRectF rcUnion = *reinterpret_cast<const CMilRectF *>(&m_localDirtyRects[0]);
            rcClient.Union(rcUnion);
            m_localDirtyRects[0] = rcClient;
            return hr;
        }

        if (m_localDirtyRects.GetCount() < 8)
        {
            hr = m_localDirtyRects.Add(rcClient);
            if (FAILED(hr))
                DoStackCapture(hr, 1034);
            return hr;
        }

        for (UINT i = 0; i < m_localDirtyRects.GetCount(); i++)
        {
            CMilRectF rcOld = *reinterpret_cast<const CMilRectF *>(&m_localDirtyRects[i]);
            rcClient.Union(rcOld);
        }
        m_localDirtyRects.SetCount(0);
        hr = m_localDirtyRects.Add(rcClient);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1024);
            return hr;
        }
        m_fDirtyRectsUnited = true;
    }
    return hr;
}

// 0x7FF4E0B52B8 CWindowNode::NotifyDirtySurface
HRESULT CWindowNode::NotifyDirtySurface(const RECT *prgRects, int cRects, UINT uResult, BOOL fSubtree)
{
    UNREFERENCED_PARAMETER(uResult);
    HRESULT hr;
    if (m_fDirtyRectsConsumed)
    {
        m_localDirtyRects.SetCount(0);
        m_fDirtyRectsConsumed = FALSE;
        m_fDirtyRectsUnited = false;
    }
    if (m_fComposeOnce)
        m_fComposeTopSubmitted = false;

    IFC(CDxAccumulationContext::ProcessGdiUpdate(this, false), 209);

    for (int i = 0; i < cRects; i++)
    {
        ETW_EVENT(Template_xnn, EVTDESC_ETWGUID_DWMUPDATEWINDOW, m_hostKey, &prgRects[i], &m_rcContent);
        CMilRectF rc;
        if (!m_fComposeOnce && ClipToNode(prgRects[i], rc))
            IFC(AddLocalDirtyRect(rc), 234);
    }
    PropagateFlags(this, fSubtree, FALSE, TRUE);
Cleanup:
    return hr;
}

// 0x7FF4E14C99C CWindowNode::NotifyDirtySurface2
HRESULT CWindowNode::NotifyDirtySurface2(const RECT *prgRects, UINT cRects, bool fFirst, bool *pfFailed)
{
    bool fFailed = false;
    for (UINT i = 0; i < cRects; i++)
    {
        ETW_EVENT(Template_xnn, EVTDESC_ETWGUID_DWMUPDATEWINDOW, m_hostKey, &prgRects[i], &m_rcContent);
        CMilRectF rc;
        rc.left = (float)prgRects[i].left;
        rc.top = (float)prgRects[i].top;
        rc.right = (float)prgRects[i].right;
        rc.bottom = (float)prgRects[i].bottom;
        if (FAILED(AddLocalDirtyRect(rc)))
        {
            *pfFailed = true;
            fFailed = true;
        }
    }
    HRESULT hr = CDxAccumulationContext::ProcessGdiUpdate(this, false);
    if (FAILED(hr))
        DoStackCapture(hr, 304);
    else
        PropagateFlags(this, fFirst, fFirst ? TRUE : fFailed, TRUE);
    return hr;
}

// 0x7FF4E14CD60 CWindowNode::ProcessAddDirtyRegion
HRESULT CWindowNode::ProcessAddDirtyRegion(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_ADDDIRTYREGION *pCmd,
                                           const void *pvData, UINT cbData)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    if ((UINT64)pCmd->cRects * 16 != cbData)
        IFCFAIL(UCEERR_MALFORMEDPACKET, 911);

    IFC(CDxAccumulationContext::ProcessGdiUpdate(this, false), 917);

    if (pvData)
    {
        const RECT *prc = static_cast<const RECT *>(pvData);
        for (UINT i = 0; i < pCmd->cRects; i++, prc++)
        {
            if (m_pSpriteImage)
                IFC(m_pSpriteImage->AddDirtyRect(*prc), 929);
            CMilRectF rc;
            if (ClipToNode(*prc, rc))
                IFC(AddLocalDirtyRect(rc), 936);
        }
    }
    PropagateFlags(this, FALSE, FALSE, TRUE);
    if (m_fComposeOnce)
        m_fComposeTopSubmitted = false;
Cleanup:
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// Bounds and the simple commands

// 0x7FF4E0E0E00 CWindowNode::ProcessSetBounds
HRESULT CWindowNode::ProcessSetBounds(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETBOUNDS *pCmd)
{
    HRESULT hr = S_OK;
    int oldWidth = m_rcContent.right - m_rcContent.left;
    int newWidth = pCmd->rcContent.right - pCmd->rcContent.left;
    if (newWidth < 0)
        newWidth = 0;
    if (oldWidth < 0)
        oldWidth = 0;
    bool fGdiUpdate = false;
    bool fSecondary = false;
    bool fOriginMoved = false;

    int oldHeight = m_rcContent.bottom - m_rcContent.top;
    int newHeight = pCmd->rcContent.bottom - pCmd->rcContent.top;
    if (newHeight < 0)
        newHeight = 0;
    if (oldHeight < 0)
        oldHeight = 0;
    if (oldWidth != newWidth || oldHeight != newHeight)
    {
        m_fDxClipDirty = true;
        PropagateFlags(this, TRUE, TRUE, FALSE);
        fGdiUpdate = m_pSpriteImage != nullptr;
    }

    if (m_rcContent.left - m_rcWindow.left != pCmd->rcContent.left - pCmd->rcWindow.left ||
        m_rcContent.top - m_rcWindow.top != pCmd->rcContent.top - pCmd->rcWindow.top)
    {
        fGdiUpdate = true;
        fSecondary = true;
        fOriginMoved = true;
    }

    if (m_pWindowTarget)
        m_pWindowTarget->SetOffset((float)(pCmd->rcClient.left - pCmd->rcContent.left),
                                   (float)(pCmd->rcClient.top - pCmd->rcContent.top));

    m_rcWindow = pCmd->rcWindow;
    m_rcClient = pCmd->rcClient;
    m_rcContent = pCmd->rcContent;
    PlaceDCompTargets();        // PORT10: OpenDWM's targets follow the client area

    if (fOriginMoved && m_pSpriteClip && m_pSpriteImage)
    {
        hr = m_pSpriteImage->NotifyDirty(pTable, 2, 0);
        if (FAILED(hr))
            return TraceHR(hr, 1122);
    }

    if (fGdiUpdate)
    {
        if (m_pSpriteImage)
        {
            hr = CDxAccumulationContext::ProcessGdiUpdate(this, fSecondary);
            if (FAILED(hr))
                return TraceHR(hr, 1133);
        }
        else if (m_pDxAccum)
        {
            hr = m_pDxAccum->UpdateDxClipShape(fSecondary);
            if (FAILED(hr))
                return TraceHR(hr, 1139);
        }
    }
    return hr;
}

// 0x7FF4E0F0F68 CWindowNode::ProcessUpdateSpriteHandle
HRESULT CWindowNode::ProcessUpdateSpriteHandle(CMilSlaveHandleTable *pTable,
                                               const MILCMD_WINDOWNODE_UPDATESPRITEHANDLE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr = S_OK;
    if (m_spriteKey != pCmd->hSprite)
    {
        CWindowManager *pManager = m_pCompositionRef->m_pWindowManager;
        if (m_spriteKey)
        {
            hr = pManager->UpdateSpriteNode(m_pCompositionRef, m_spriteKey, nullptr);
            if (FAILED(hr))
                return TraceHR(hr, 157);
        }
        m_spriteKey = pCmd->hSprite;
        if (m_spriteKey)
        {
            hr = pManager->UpdateSpriteNode(m_pCompositionRef, m_spriteKey, this);
            if (FAILED(hr))
                return TraceHR(hr, 166);
        }
    }
    return hr;
}

// 0x7FF4E0E0980 CWindowNode::ProcessSetSourceModifications
HRESULT CWindowNode::ProcessSetSourceModifications(CMilSlaveHandleTable *pTable,
                                                   const MILCMD_WINDOWNODE_SETSOURCEMODIFICATIONS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    CColorKey oldKey;
    memcpy(&oldKey, &m_colorKey, sizeof(CColorKey));
    if (pCmd->flags & 2)
    {
        Convert_MilColorB_sRGB_To_MilColorF_scRGB(pCmd->colorKeyMin, m_colorKey.m_min);
        Convert_MilColorB_sRGB_To_MilColorF_scRGB(pCmd->colorKeyMax, m_colorKey.m_max);
    }
    else
    {
        CColorKey empty;
        memcpy(&m_colorKey, &empty, sizeof(CColorKey));
    }
    if (!(m_colorKey == oldKey) || m_sourceModifications != pCmd->flags)
    {
        m_sourceModifications = pCmd->flags;
        m_colorKeyMin = pCmd->colorKeyMin;
        m_colorKeyMax = pCmd->colorKeyMax;
        PropagateFlags(this, FALSE, TRUE, FALSE);
    }
    return S_OK;
}

// 0x7FF4E0E0AAC CWindowNode::ProcessSetAlphaMargins
HRESULT CWindowNode::ProcessSetAlphaMargins(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETALPHAMARGINS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    const MARGINS &margins = pCmd->margins;
    if (margins.cxLeftWidth < 0 || margins.cxRightWidth < 0 || margins.cyTopHeight < 0 || margins.cyBottomHeight < 0)
        return TraceHR(E_INVALIDARG, 2062);
    if (m_alphaMargins.cxLeftWidth != margins.cxLeftWidth || m_alphaMargins.cxRightWidth != margins.cxRightWidth ||
        m_alphaMargins.cyTopHeight != margins.cyTopHeight || m_alphaMargins.cyBottomHeight != margins.cyBottomHeight)
    {
        m_alphaMargins = margins;
        PropagateFlags(this, FALSE, TRUE, FALSE);
    }
    return S_OK;
}

// 0x7FF4E116FDC CWindowNode::ProcessSetMaximizedClipMargins
HRESULT CWindowNode::ProcessSetMaximizedClipMargins(CMilSlaveHandleTable *pTable,
                                                    const MILCMD_WINDOWNODE_SETMAXIMIZEDCLIPMARGINS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    const MARGINS &margins = pCmd->margins;
    if (m_maximizedClipMargins.cxLeftWidth != margins.cxLeftWidth ||
        m_maximizedClipMargins.cxRightWidth != margins.cxRightWidth ||
        m_maximizedClipMargins.cyTopHeight != margins.cyTopHeight ||
        m_maximizedClipMargins.cyBottomHeight != margins.cyBottomHeight)
    {
        m_maximizedClipMargins = margins;
        PropagateFlags(this, TRUE, TRUE, FALSE);
    }
    return S_OK;
}

// 0x7FF4E10230C CWindowNode::ProcessSetComposeOnce
HRESULT CWindowNode::ProcessSetComposeOnce(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETCOMPOSEONCE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_fComposeOnce = pCmd->fComposeOnce != 0;
    return S_OK;
}

// 0x7FF4E14D388 CWindowNode::ProcessProtectContent
HRESULT CWindowNode::ProcessProtectContent(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_PROTECTCONTENT *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_fProtectContent = pCmd->fProtect != 0;
    return S_OK;
}

// 0x7FF4E11519C CWindowNode::ProcessSetDxAlpha
HRESULT CWindowNode::ProcessSetDxAlpha(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETDXALPHA *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    bool fAlpha = pCmd->fAlpha != 0;
    if (m_fDxAlpha != fAlpha)
    {
        m_fDxAlpha = fAlpha;
        m_fDxClipDirty = true;
        PropagateFlags(this, TRUE, TRUE, FALSE);
    }
    return S_OK;
}

// 0x7FF4E10F0F4 CWindowNode::ProcessNotifyVisRgnUpdate
HRESULT CWindowNode::ProcessNotifyVisRgnUpdate(CMilSlaveHandleTable *pTable,
                                               const MILCMD_WINDOWNODE_NOTIFYVISRGNUPDATE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    HRESULT hr = S_OK;
    if (m_pDxAccum)
    {
        hr = m_pDxAccum->UpdateDxClipShape(true);
        if (FAILED(hr))
            DoStackCapture(hr, 2260);
    }
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// Sprites

void CWindowNode::ReleaseSprite(CMilGdiSpriteBitmap *pSprite)
{
    pSprite->RemoveWindowNode(this);
    UnRegisterNotifierInternal(pSprite);
}

void CWindowNode::ReleaseFlipSurface(CDxFlipModelSurface *pSurface)
{
    pSurface->RemoveWindowNode(this);
    UnRegisterNotifierInternal(pSurface);
}

// 0x7FF4E0E0D00 CWindowNode::SetSpriteImage
// A new sprite only joins the list; GetContentBounds shows it once it has content. NULL drops them all.
HRESULT CWindowNode::SetSpriteImage(CMilGdiSpriteBitmap *pSprite)
{
    HRESULT hr = S_OK;
    if (!pSprite)
    {
        if (m_pSpriteImage)
        {
            m_pSpriteImage->RemoveWindowNode(this);
            UnRegisterNotifier(m_pSpriteImage);
        }
        else if (!m_spriteImages.GetCount())
        {
            return hr;
        }
        for (UINT i = 0; i < m_spriteImages.GetCount(); i++)
        {
            ReleaseSprite(m_spriteImages[i]);
            m_spriteImages[i] = nullptr;
        }
        m_spriteImages.Reset();
        m_fDxClipDirty = true;
        PropagateFlags(this, TRUE, TRUE, FALSE);
        return hr;
    }

    hr = pSprite->RegisterForSignaling();
    if (FAILED(hr))
        return TraceHR(hr, 1595);
    ETW_EVENT(Template_xxx, EVTDESC_WINDOWNODE_GDISPRITE_ASSOCIATION, m_hostKey, m_spriteKey, reinterpret_cast<UINT64>(pSprite));

    if (pSprite != m_pSpriteImage && m_spriteImages.Find(pSprite) >= m_spriteImages.GetCount())
    {
        while (m_spriteImages.GetCount() > 16)
        {
            ReleaseSprite(m_spriteImages[0]);
            m_spriteImages[0] = nullptr;
            m_spriteImages.RemoveAt(0);
        }

        hr = RegisterNotifier(pSprite);
        if (FAILED(hr))
            return TraceHR(hr, 1624);
        hr = m_spriteImages.Add(pSprite);
        if (FAILED(hr))
            return TraceHR(hr, 1625);

        pSprite->AddWindowNode(this);
        if (!(pSprite->m_spriteFlags & CMilGdiSpriteBitmap::FlagHasToken) || !m_fSpriteClipFollowsWindow)
            pSprite->m_accumMode = 2 - (m_fSpriteClipFollowsWindow != 0);
        UINT cSprites = m_spriteImages.GetCount();
        if (cSprites > 1)
            m_spriteImages[cSprites - 2]->m_spriteFlags |= CMilGdiSpriteBitmap::FlagSuperseded;
        m_fDxClipDirty = true;
        PropagateFlags(this, TRUE, TRUE, FALSE);

        // PORT10: what a system-memory surface already holds shows in the next frame, as 19041's RegisterForSignaling
        // (0x180033848) has it. Its token comes a frame later: the pointer was gone for two frames when a drag began, one
        // under Windows' own DWM (docs/win10-19041-plan.md §6, 2026-12-25). NotifyDirty traces its failures.
        if (!Platform::IsWin7() && pSprite->m_surfaceType == 1)
            pSprite->NotifyDirty(nullptr, 1, 0);
    }
    return hr;
}

// 0x7FF4E0E0DC0 CWindowNode::ProcessSetSpriteImage
HRESULT CWindowNode::ProcessSetSpriteImage(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETSPRITEIMAGE *pCmd)
{
    CMilGdiSpriteBitmap *pSprite = nullptr;
    if (pCmd->hSprite)
    {
        pSprite = static_cast<CMilGdiSpriteBitmap *>(pTable->GetResource(pCmd->hSprite, TYPE_GDISPRITEBITMAP));
        if (!pSprite)
            return TraceHR(UCEERR_MALFORMEDPACKET, 1560);
    }
    return TraceHR(SetSpriteImage(pSprite), 1564);
}

// 0x7FF4E14D15C CWindowNode::SetLogicalSurfaceImage
// Like the sprites: the new image waits at m_pPendingLogicalSurface for content.
HRESULT CWindowNode::SetLogicalSurfaceImage(CMilGdiSpriteBitmap *pSprite)
{
    HRESULT hr = S_OK;
    if (pSprite == m_pPendingLogicalSurface || pSprite == m_pLogicalSurface)
        return hr;

    hr = RegisterNotifier(pSprite);
    if (FAILED(hr))
        return TraceHR(hr, 1827);

    if (pSprite)
    {
        pSprite->AddWindowNode(this);
        pSprite->m_accumMode = 2;
        hr = pSprite->RegisterForSignaling();
        if (FAILED(hr))
            return TraceHR(hr, 1833);
        ETW_EVENT(Template_xxx, EVTDESC_WINDOWNODE_GDISPRITE_ASSOCIATION, m_hostKey, m_spriteKey, reinterpret_cast<UINT64>(pSprite));
        if (m_pPendingLogicalSurface)
            m_pPendingLogicalSurface->RemoveWindowNode(this);
        UnRegisterNotifier(m_pPendingLogicalSurface);
        m_pPendingLogicalSurface = pSprite;
        m_fDxClipDirty = true;
        PropagateFlags(this, TRUE, TRUE, FALSE);
    }
    else if (m_pPendingLogicalSurface)
    {
        m_pPendingLogicalSurface->RemoveWindowNode(this);
        UnRegisterNotifier(m_pPendingLogicalSurface);
    }
    return hr;
}

// 0x7FF4E14D04C CWindowNode::ProcessSetLogicalSurfaceImage
HRESULT CWindowNode::ProcessSetLogicalSurfaceImage(CMilSlaveHandleTable *pTable,
                                                   const MILCMD_WINDOWNODE_SETLOGICALSURFACEIMAGE *pCmd)
{
    CMilGdiSpriteBitmap *pSprite = nullptr;
    if (pCmd->hSprite)
    {
        pSprite = static_cast<CMilGdiSpriteBitmap *>(pTable->GetResource(pCmd->hSprite, TYPE_GDISPRITEBITMAP));
        if (!pSprite)
            return TraceHR(UCEERR_MALFORMEDPACKET, 1790);
    }
    ETW_EVENT(Template_xxxxxxx, EVTDESC_BIND_SET_LS_IMAGE_ON_WINDOWNODE_TO_NEW, pSprite ? pSprite->m_hSurface : 0, pCmd->handle, reinterpret_cast<UINT64>(this),
              pCmd->hSprite, reinterpret_cast<UINT64>(pSprite), reinterpret_cast<UINT64>(m_pLogicalSurface), reinterpret_cast<UINT64>(m_pPendingLogicalSurface));
    return TraceHR(SetLogicalSurfaceImage(pSprite), 1804);
}

// 0x7FF4E0E08D0 CWindowNode::ProcessSetSpriteClip
HRESULT CWindowNode::ProcessSetSpriteClip(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETSPRITECLIP *pCmd)
{
    HRESULT hr = S_OK;
    CMilPathGeometryDuce *pClip = nullptr;
    if (pCmd->hClip)
    {
        CMilSlaveResource *pResource = pTable->GetResource(pCmd->hClip, TYPE_GEOMETRY);
        if (!pResource)
            return TraceHR(UCEERR_MALFORMEDPACKET, 1900);
        if (!pResource->IsOfType(TYPE_PATHGEOMETRY))
            return TraceHR(E_INVALIDARG, 1911);
        pClip = static_cast<CMilPathGeometryDuce *>(pResource);
    }

    if (pClip == m_pSpriteClip)
        return hr;

    bool fFirstClip = pClip && !m_pSpriteClip;
    hr = RegisterNotifier(pClip);
    if (FAILED(hr))
        return TraceHR(hr, 1918);
    UnRegisterNotifier(m_pSpriteClip);
    m_pSpriteClip = pClip;
    m_fSpriteClipFollowsWindow = pCmd->fUpdateFromWindow;

    if (m_pSpriteImage)
    {
        bool fFollows = m_fSpriteClipFollowsWindow != 0;
        if (!(m_pSpriteImage->m_spriteFlags & CMilGdiSpriteBitmap::FlagHasToken) || !fFollows)
            m_pSpriteImage->m_accumMode = 2 - fFollows;
        if (fFirstClip && pCmd->fUpdateFromWindow)
        {
            hr = m_pSpriteImage->NotifyDirty(pTable, 2, 0);
            if (FAILED(hr))
                return TraceHR(hr, 1933);
        }
    }
    for (UINT i = 0; i < m_spriteImages.GetCount(); i++)
    {
        CMilGdiSpriteBitmap *pSprite = m_spriteImages[i];
        if (!(pSprite->m_spriteFlags & CMilGdiSpriteBitmap::FlagHasToken) || !m_fSpriteClipFollowsWindow)
            pSprite->m_accumMode = 2 - (m_fSpriteClipFollowsWindow != 0);
        // BUG FIX (dwmcore.md §16.42): the original asks for the shown image only. A new window's first image waits here
        // until the next frame, and when its token came before the clip, the clip stayed empty and the window invisible.
        if (fFirstClip && pCmd->fUpdateFromWindow && (pSprite->m_spriteFlags & CMilGdiSpriteBitmap::FlagHasToken))
        {
            hr = pSprite->NotifyDirty(pTable, 2, 0);
            if (FAILED(hr))
                return TraceHR(hr, 1933);
        }
    }
    m_fDxClipDirty = true;
    PropagateFlags(this, TRUE, TRUE, FALSE);
    return hr;
}

// 0x7FF4E0F5E5C CWindowNode::GetLatestValidSpriteImage
CMilGdiSpriteBitmap *CWindowNode::GetLatestValidSpriteImage()
{
    for (int i = (int)m_spriteImages.GetCount() - 1; i >= 0; i--)
    {
        CMilGdiSpriteBitmap *pSprite = m_spriteImages[i];
        if (!(pSprite->m_spriteFlags & CMilGdiSpriteBitmap::FlagTexturesLost) && pSprite->HasContent2())
            return pSprite ? pSprite : m_pSpriteImage;
    }
    return m_pSpriteImage;
}

// 0x7FF4E0F5BE4 CWindowNode::PathGeometryDataFromRegionData
// One closed square figure per rectangle of the region.
HRESULT CWindowNode::PathGeometryDataFromRegionData(const RGNDATA *pRgnData, void **ppvData, UINT *pcbData)
{
    HRESULT hr;
    void *pvPath = nullptr;
    UINT64 cbFigures = 104ull * pRgnData->rdh.nCount;
    if (cbFigures > 0xFFFFFFFF)
        return TraceHR(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 771);
    UINT cbPath = (UINT)cbFigures + 48;
    if (cbPath < (UINT)cbFigures)
        return TraceHR(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 772);

    hr = WPF::HrAlloc(0, cbPath, &pvPath);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 774);
        if (pvPath)
            GpFree(pvPath);
        return hr;
    }

    MilPathGeometry header = {};
    header.Size = cbPath;
    header.Flags = 18;
    header.Bounds[0] = (double)pRgnData->rdh.rcBound.left;
    header.Bounds[1] = (double)pRgnData->rdh.rcBound.top;
    header.Bounds[2] = (double)pRgnData->rdh.rcBound.right;
    header.Bounds[3] = (double)pRgnData->rdh.rcBound.bottom;
    header.FigureCount = pRgnData->rdh.nCount;
    memcpy(pvPath, &header, sizeof(header));

    {
        BYTE *pb = static_cast<BYTE *>(pvPath) + sizeof(MilPathGeometry);
        const RECT *prc = reinterpret_cast<const RECT *>(pRgnData->Buffer);
        UINT cbBack = 0;
        for (DWORD i = 0; i < pRgnData->rdh.nCount; i++)
        {
            double left = (double)prc[i].left;
            double top = (double)prc[i].top;
            double right = (double)prc[i].right;
            double bottom = (double)prc[i].bottom;

            MilPathFigure figure = {};
            figure.BackSize = cbBack;
            figure.Flags = 28;
            figure.Count = 1;
            figure.Size = 104;
            figure.StartPoint.X = left;
            figure.StartPoint.Y = top;
            figure.OffsetToLastSegment = 40;
            memcpy(pb, &figure, sizeof(figure));

            UINT64 *pSegment = reinterpret_cast<UINT64 *>(pb + sizeof(figure));
            pSegment[0] = 5;
            pSegment[1] = 0x300000000ull;
            double rgPoints[6] = {right, top, right, bottom, left, bottom};
            memcpy(pb + 56, rgPoints, sizeof(rgPoints));

            pb += 104;
            cbBack = 104;
        }
    }
    *ppvData = pvPath;
    *pcbData = cbPath;
    return hr;
}

// 0x7FF4E0F60CC CWindowNode::UpdateGeometryFromRegionData
HRESULT CWindowNode::UpdateGeometryFromRegionData(CMilSlaveHandleTable *pTable, const RGNDATA *pRgnData,
                                                  CMilPathGeometryDuce *pGeometry)
{
    HRESULT hr;
    void *pvData = nullptr;
    UINT cbData = 0;
    hr = PathGeometryDataFromRegionData(pRgnData, &pvData, &cbData);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 864);
    }
    else if (!pGeometry->m_pPathData || pGeometry->m_cbPathData != cbData ||
             memcmp(pGeometry->m_pPathData, pvData, cbData) != 0)
    {
        MILCMD_PATHGEOMETRY cmd = {};
        cmd.type = MilCmdPathGeometry;
        cmd.cbPathData = cbData;
        hr = pGeometry->ProcessUpdate(pTable, &cmd, pvData, cbData);
        if (FAILED(hr))
            DoStackCapture(hr, 871);
    }
    if (pvData)
        GpFree(pvData);
    return hr;
}

// One event per rectangle of the region, or the bounds of an empty one (both loops of NotifyDirtyClip).
static void TraceRegion(const EVENT_DESCRIPTOR &descriptor, const RGNDATA *pRgnData)
{
    if (pRgnData->rdh.nCount)
    {
        const RECT *prc = reinterpret_cast<const RECT *>(pRgnData->Buffer);
        for (DWORD i = 0; i < pRgnData->rdh.nCount; i++)
            ETW_EVENT(Template_n, descriptor, &prc[i]);
    }
    else
    {
        ETW_EVENT(Template_n, descriptor, &pRgnData->rdh.rcBound);
    }
}

// 0x7FF4E0F5EE4 CWindowNode::NotifyDirtyClip
// The window's region is the sprite clip's new geometry. hrgn is left as it came.
HRESULT CWindowNode::NotifyDirtyClip(CMilSlaveHandleTable *pTable, HRGN hrgn)
{
    HRESULT hr = S_OK;
    RGNDATA *pRgnData = nullptr;
    RGNDATA *pRgnTraced = nullptr;
    if (m_fClipCopied)
        return hr;

    ETW_EVENT(Template_xdd, EVTDESC_ETWGUID_DWMCLIPWINDOW_Start, m_hostKey, m_fSpriteClipFollowsWindow != 0, m_pSpriteClip != nullptr);
    if (m_fSpriteClipFollowsWindow && m_pSpriteClip)
    {
        CMilGdiSpriteBitmap *pLatest = GetLatestValidSpriteImage();
        if (pLatest)
        {
            if (EventEnabled(Microsoft_Windows_Dwm_CoreHandle, &EVTDESC_ETWGUID_PRE_DWMCLIPWINDOW))
            {
                IFC(HrgnToRgnData(hrgn, &pRgnTraced), 360);
                TraceRegion(EVTDESC_ETWGUID_PRE_DWMCLIPWINDOW, pRgnTraced);
            }
            IFC(pLatest->ClipWithDeviceBitmapAccumRgn(hrgn), 383);
        }

        {
            int dx = m_rcWindow.left - m_rcContent.left;
            int dy = m_rcWindow.top - m_rcContent.top;
            SetLastError(0);
            if (!OffsetRgn(hrgn, dx, dy))
                IFCFAIL(HrFromLastError(), 391);

            IFC(HrgnToRgnData(hrgn, &pRgnData), 393);
            if (EventEnabled(Microsoft_Windows_Dwm_CoreHandle, &EVTDESC_ETWGUID_DWMCLIPWINDOW))
                TraceRegion(EVTDESC_ETWGUID_DWMCLIPWINDOW, pRgnData);
            IFC(UpdateGeometryFromRegionData(pTable, pRgnData, m_pSpriteClip), 417);

            if (pLatest && pLatest->m_pDeviceBitmap)
            {
                CShapeBase *pShape = nullptr;
                m_pSpriteClip->GetShapeData(&pShape);
            }
            m_fDxClipDirty = true;

            SetLastError(0);
            if (!OffsetRgn(hrgn, -dx, -dy))
                IFCFAIL(HrFromLastError(), 432);
        }
    }
    ETW_EVENT(Template_x, EVTDESC_ETWGUID_DWMCLIPWINDOW_Stop, m_hostKey);

Cleanup:
    if (pRgnData)
        WPF::g_pProcessHeap->Free(pRgnData);
    if (pRgnTraced)
        WPF::g_pProcessHeap->Free(pRgnTraced);
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// DX content

// 0x7FF4E0E0C70 CWindowNode::ProcessSetDxImage
HRESULT CWindowNode::ProcessSetDxImage(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETDXIMAGE *pCmd)
{
    CFlipChain *pFlipChain = nullptr;
    if (pCmd->hFlipChain)
    {
        pFlipChain = static_cast<CFlipChain *>(pTable->GetResource(pCmd->hFlipChain, TYPE_FLIPCHAIN));
        if (!pFlipChain)
            return TraceHR(UCEERR_MALFORMEDPACKET, 1706);
    }
    return TraceHR(SetDxImage(pFlipChain), 1710);
}

// 0x7FF4E0E0CC0 CWindowNode::SetDxImage
// The old chain stays as the last known good image while it can still be drawn.
HRESULT CWindowNode::SetDxImage(CFlipChain *pFlipChain)
{
    HRESULT hr = S_OK;
    if (pFlipChain != m_pDxImage)
    {
        if (m_pDxImage && m_pDxImage->DisplayBufferReady() && !m_pDxImage->IsAnimate(nullptr))
        {
            UnRegisterNotifier(m_pLastKnownGoodDxImage);
            m_pLastKnownGoodDxImage = m_pDxImage;
        }
        else
        {
            UnRegisterNotifierInternal(m_pDxImage);
        }
        m_pDxImage = nullptr;
        hr = RegisterNotifier(pFlipChain);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1761);
        }
        else
        {
            m_pDxImage = pFlipChain;
            m_fDxClipDirty = true;
            PropagateFlags(this, TRUE, TRUE, FALSE);
            CleanUpPendingUpdates(false);
        }
    }
    return hr;
}

// 0x7FF4E0E0B90 CWindowNode::ProcessSetDxClip
HRESULT CWindowNode::ProcessSetDxClip(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_SETDXCLIP *pCmd)
{
    HRESULT hr = S_OK;
    CMilGeometryDuce *pClip = nullptr;
    if (pCmd->hClip)
    {
        pClip = static_cast<CMilGeometryDuce *>(pTable->GetResource(pCmd->hClip, TYPE_GEOMETRY));
        if (!pClip)
            return TraceHR(UCEERR_MALFORMEDPACKET, 1972);
    }

    if (pClip != m_pDxClip)
    {
        hr = RegisterNotifier(pClip);
        if (FAILED(hr))
            return TraceHR(hr, 1978);
        UnRegisterNotifier(m_pDxClip);
        m_pDxClip = pClip;
        m_fDxClipDirty = true;
        PropagateFlags(this, TRUE, TRUE, FALSE);
    }

    if (m_pWindowTarget)
    {
        hr = m_pWindowTarget->SetClip(pClip);
        if (FAILED(hr))
            DoStackCapture(hr, 1997);
    }
    return hr;
}

// 0x7FF4E111ABC CWindowNode::ProcessSetDxFlipModelSurface
HRESULT CWindowNode::ProcessSetDxFlipModelSurface(CMilSlaveHandleTable *pTable,
                                                  const MILCMD_WINDOWNODE_SETDXFLIPMODELSURFACE *pCmd)
{
    CDxFlipModelSurface *pSurface = nullptr;
    if (pCmd->hSurface)
    {
        pSurface = static_cast<CDxFlipModelSurface *>(pTable->GetResource(pCmd->hSurface, TYPE_DXFLIPMODELSURFACE));
        if (!pSurface)
            return TraceHR(UCEERR_MALFORMEDPACKET, 2316);
    }
    return TraceHR(SetDxFlipModelSurface(pSurface), 2320);
}

// 0x7FF4E111220 CWindowNode::SetDxFlipModelSurface
HRESULT CWindowNode::SetDxFlipModelSurface(CDxFlipModelSurface *pSurface)
{
    HRESULT hr = S_OK;
    if (pSurface && pSurface != m_pDxFlipSurface && m_dxFlipSurfaces.Find(pSurface) >= m_dxFlipSurfaces.GetCount())
    {
        DiscardOutdatedDxFlipModelSurfaces();
        hr = RegisterNotifier(pSurface);
        if (FAILED(hr))
            return TraceHR(hr, 2357);
        hr = m_dxFlipSurfaces.Add(pSurface);
        if (FAILED(hr))
            return TraceHR(hr, 2358);
        hr = pSurface->AddWindowNode(this);
        if (FAILED(hr))
            DoStackCapture(hr, 2359);
    }
    return hr;
}

// 0x7FF4E0D9B3C CWindowNode::ProcessReadyDxFlipModelSurfaces
// Finds the newest surface that can be shown and drops the ones before it. With ppSurface it leaves the list as well (the
// caller makes it current).
void CWindowNode::ProcessReadyDxFlipModelSurfaces(CDxFlipModelSurface **ppSurface)
{
    if (ppSurface)
        *ppSurface = nullptr;

    int iReady;
    for (iReady = (int)m_dxFlipSurfaces.GetCount() - 1; iReady >= 0; iReady--)
    {
        if (m_dxFlipSurfaces[iReady]->IsReady())
            break;
    }
    if (iReady < 0)
        return;

    if (ppSurface)
        *ppSurface = m_dxFlipSurfaces[iReady];
    for (int i = 0; i < iReady; i++)
    {
        ReleaseFlipSurface(m_dxFlipSurfaces[i]);
        m_dxFlipSurfaces[i] = nullptr;
    }
    RemoveFromStart(m_dxFlipSurfaces, ppSurface ? iReady + 1 : iReady);
}

// 0x7FF4E111360 CWindowNode::DiscardOutdatedDxFlipModelSurfaces
void CWindowNode::DiscardOutdatedDxFlipModelSurfaces()
{
    ProcessReadyDxFlipModelSurfaces(nullptr);

    UINT cSurfaces = m_dxFlipSurfaces.GetCount();
    if (cSurfaces)
        m_dxFlipSurfaces[cSurfaces - 1]->MarkOutdated();

    for (int i = (int)m_dxFlipSurfaces.GetCount() - 1; i >= 0; i--)
    {
        if (m_dxFlipSurfaces[i]->CheckForNoPendingUpdates())
        {
            ReleaseFlipSurface(m_dxFlipSurfaces[i]);
            m_dxFlipSurfaces[i] = nullptr;
            if ((UINT)i >= m_dxFlipSurfaces.GetCount())
            {
                DoStackCapture(E_INVALIDARG, 381);
            }
            else
            {
                for (UINT j = i; j + 1 < m_dxFlipSurfaces.GetCount(); j++)
                    m_dxFlipSurfaces[j] = m_dxFlipSurfaces[j + 1];
                m_dxFlipSurfaces.SetCount(m_dxFlipSurfaces.GetCount() - 1);
            }
        }
    }
}

// 0x7FF4E113930 CWindowNode::ProcessNotifyDxUpdate
HRESULT CWindowNode::ProcessNotifyDxUpdate(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_NOTIFYDXUPDATE *pCmd)
{
    HRESULT hr = S_OK;
    CMilRectF rc;
    ClipToNode(pCmd->rcDirty, rc);
    if (!pCmd->hFlipChain)
        return TraceHR(E_INVALIDARG, 480);

    CFlipChain *pFlipChain = static_cast<CFlipChain *>(pTable->GetResource(pCmd->hFlipChain, TYPE_FLIPCHAIN));
    bool fCreated = false;
    if (!m_pDxAccum && (!pFlipChain || !pFlipChain->UsesPresentParameters()))
    {
        hr = CDxAccumulationContext::Create(this, &m_pDxAccum);
        if (FAILED(hr))
            return TraceHR(hr, 499);
        fCreated = true;
    }
    if (m_pDxAccum)
    {
        hr = m_pDxAccum->UpdateDxClipShape(fCreated);
        if (FAILED(hr))
            return TraceHR(hr, 508);
    }

    if (pFlipChain)
    {
        bool fNewRecord = false;
        PendingDxUpdate update(pCmd->token, pCmd->luidAdapter, reinterpret_cast<void *>(pCmd->hSurface), rc,
                               pCmd->processToken);
        pFlipChain->UpdatePending(pCmd->token, pCmd->bufferState);

        ULONG tokenId = pCmd->token.HighPart;
        ULONG key = tokenId;
        TokenToUpdateListRecord *pRecord =
            static_cast<TokenToUpdateListRecord *>(RtlLookupElementGenericTable(&m_tokenTable, &key));
        if (!pRecord)
        {
            BYTE rgbRecord[sizeof(TokenToUpdateListRecord)] = {};
            TokenToUpdateListRecord *pNew = reinterpret_cast<TokenToUpdateListRecord *>(rgbRecord);
            pFlipChain->AddRef();
            pNew->m_tokenId = tokenId;
            pNew->m_pFlipChain = pFlipChain;
            pRecord = static_cast<TokenToUpdateListRecord *>(
                RtlInsertElementGenericTable(&m_tokenTable, pNew, sizeof(TokenToUpdateListRecord), nullptr));
            if (!pRecord)
            {
                hr = E_OUTOFMEMORY;
                DoStackCapture(hr, 538);
                return hr;
            }
            fNewRecord = true;
        }

        hr = pRecord->m_updates.AddMultipleAndSet(&update, 1);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 542);
            return hr;
        }

        m_lastDxTokenId = tokenId;
        if (fNewRecord && FAILED(m_pCompositionRef->m_presentHistory.RegisterForDxUpdates(this, tokenId)))
            FlushPresentHistoryTokens();
        UINT cUpdates = pRecord->m_updates.GetCount();
        if (cUpdates)
        {
            const PendingDxUpdate &last = pRecord->m_updates[cUpdates - 1];
            int rgDirty[4] = {(int)last.m_rc.left, (int)last.m_rc.top, (int)last.m_rc.right, (int)last.m_rc.bottom};
            ETW_EVENT(Template_xxxn, EVTDESC_ETWGUID_FLIPCHAIN_Pending, last.m_token.HighPart, m_hostKey, last.m_token.LowPart, rgDirty);
        }
    }
    return hr;
}

// 0x7FF4E113C78 CWindowNode::ProcessPresentHistoryToken
// The DX presents are confirmed in order: a token completes its update, an earlier update on the same surface was
// overwritten, and updates leave the list from the front as long as they are complete.
bool CWindowNode::ProcessPresentHistoryToken(ULARGE_INTEGER token, bool *pfChanged, bool *pfProcessed)
{
    *pfChanged = false;
    *pfProcessed = false;

    ULONG key = token.HighPart;
    TokenToUpdateListRecord *pRecord =
        static_cast<TokenToUpdateListRecord *>(RtlLookupElementGenericTable(&m_tokenTable, &key));
    if (!pRecord)
        return false;

    bool fFailed = false;
    UINT cUpdates = pRecord->m_updates.GetCount();
    UINT iUpdate;
    for (iUpdate = 0; iUpdate < cUpdates; iUpdate++)
    {
        if (pRecord->m_updates[iUpdate].m_token.LowPart >= token.LowPart)
            break;
    }

    if (iUpdate < cUpdates && pRecord->m_updates[iUpdate].m_token.LowPart == token.LowPart)
    {
        PendingDxUpdate &update = pRecord->m_updates[iUpdate];
        update.m_fComplete = true;
        *pfProcessed = true;

        UINT iFirst = iUpdate;
        for (UINT i = 0; i < iUpdate; i++)
        {
            PendingDxUpdate &earlier = pRecord->m_updates[i];
            if (earlier.m_luidAdapter.LowPart == update.m_luidAdapter.LowPart &&
                earlier.m_luidAdapter.HighPart == update.m_luidAdapter.HighPart)
            {
                ETW_EVENT(Template_q, EVTDESC_ETWGUID_FLUSHPENDINGDXUPDATES, iUpdate);
                earlier.m_fComplete = true;
                if (iFirst > i)
                    iFirst = i;
            }
        }

        if (!iFirst)
        {
            UINT cDone = 0;
            while (cDone < pRecord->m_updates.GetCount() && pRecord->m_updates[cDone].m_fComplete)
            {
                PendingDxUpdate &done = pRecord->m_updates[cDone];
                pRecord->m_pFlipChain->ProcessPresentHistoryToken(done.m_token, done.m_hSurface, &done.m_rc);
                HRESULT hr = AddLocalDirtyRect(done.m_rc);
                fFailed = FAILED(hr);
                if (m_pDxAccum)
                    m_pDxAccum->ValidateContent();
                if (EventEnabled(Microsoft_Windows_Dwm_CoreHandle, &EVTDESC_ETWGUID_FLIPCHAIN_Complete))
                {
                    int rgDirty[4] = {(int)done.m_rc.left, (int)done.m_rc.top, (int)done.m_rc.right, (int)done.m_rc.bottom};
                    ETW_EVENT(Template_xxxn, EVTDESC_ETWGUID_FLIPCHAIN_Complete, done.m_token.HighPart, m_hostKey, done.m_token.LowPart, rgDirty);
                }
                *pfChanged = true;
                pRecord->m_updates[cDone].ReleaseResponses();
                cDone++;
            }
            RemoveFromStart(pRecord->m_updates, cDone);
        }
    }

    bool fPropagate = fFailed || *pfChanged;
    *pfChanged |= fFailed;
    if (fPropagate)
        PropagateFlags(this, FALSE, fFailed, TRUE);
    return true;
}

// 0x7FF4E14CE9C CWindowNode::FlushPresentHistoryTokens
void CWindowNode::FlushPresentHistoryTokens()
{
    ETW_EVENT0(EVTDESC_ETWGUID_FLUSHPENDINGDXUPDATES_Start);
    void *pRestart = nullptr;
    for (;;)
    {
        TokenToUpdateListRecord *pRecord =
            static_cast<TokenToUpdateListRecord *>(RtlEnumerateGenericTableWithoutSplaying(&m_tokenTable, &pRestart));
        if (!pRecord)
            break;
        for (UINT i = 0; i < pRecord->m_updates.GetCount(); i++)
        {
            PendingDxUpdate &update = pRecord->m_updates[i];
            pRecord->m_pFlipChain->ProcessPresentHistoryToken(update.m_token, update.m_hSurface, &update.m_rc);
            update.ReleaseResponses();
        }
        pRecord->m_updates.Reset();
        pRecord->m_pFlipChain->Release();
        m_pCompositionRef->m_presentHistory.UnregisterForDxUpdates(pRecord->m_tokenId);
        pRecord->m_updates.~DynArray();
        RtlDeleteElementGenericTable(&m_tokenTable, pRecord);
        pRestart = nullptr;
    }
    if (m_pDxAccum)
        m_pDxAccum->ValidateContent();
    ETW_EVENT0(EVTDESC_ETWGUID_FLUSHPENDINGDXUPDATES_Stop);
}

// 0x7FF4E14CD48 CWindowNode::ProcessFlushDxUpdates
HRESULT CWindowNode::ProcessFlushDxUpdates(CMilSlaveHandleTable *pTable, const MILCMD_WINDOWNODE_FLUSHDXUPDATES *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    FlushPresentHistoryTokens();
    return S_OK;
}

// 0x7FF4E14CB30 CWindowNode::ProcessNotifyDxImmediateUpdate
HRESULT CWindowNode::ProcessNotifyDxImmediateUpdate(CMilSlaveHandleTable *pTable,
                                                    const MILCMD_WINDOWNODE_NOTIFYDXIMMEDIATEUPDATE *pCmd)
{
    HRESULT hr = S_OK;
    bool fValidate = (pCmd->flags & 0x20) != 0;
    bool fNoContext = (pCmd->flags & 0x40) != 0;
    CMilRectF rc;
    ClipToNode(pCmd->rcDirty, rc);
    if (!pCmd->hFlipChain)
        return TraceHR(E_INVALIDARG, 612);

    CFlipChain *pFlipChain = static_cast<CFlipChain *>(pTable->GetResource(pCmd->hFlipChain, TYPE_FLIPCHAIN));
    bool fCreated = false;
    if (!m_pDxAccum && (!pFlipChain || !pFlipChain->UsesPresentParameters()) && !fNoContext)
    {
        hr = CDxAccumulationContext::Create(this, &m_pDxAccum);
        if (FAILED(hr))
            return TraceHR(hr, 631);
        fCreated = true;
    }
    if (m_pDxAccum)
    {
        hr = m_pDxAccum->UpdateDxClipShape(fValidate || fCreated);
        if (FAILED(hr))
            return TraceHR(hr, 640);
    }

    if (fValidate)
    {
        if (m_pDxAccum)
        {
            m_pDxAccum->ValidateContent();
        }
        else
        {
            if (!pFlipChain)
                return hr;
            m_fDxClipDirty = true;
            PropagateFlags(this, TRUE, TRUE, FALSE);
        }
        if (pFlipChain)
        {
            pFlipChain->UpdatePending(pCmd->token, 0);
            pFlipChain->ProcessPresentHistoryToken(pCmd->token, reinterpret_cast<void *>(pCmd->hSurface), &rc);
            int rgDirty[4] = {(int)rc.left, (int)rc.top, (int)rc.right, (int)rc.bottom};
            ETW_EVENT(Template_xxxn, EVTDESC_ETWGUID_FLIPCHAIN_Dirty, pCmd->token.HighPart, m_hostKey, pCmd->token.LowPart, rgDirty);
        }
    }
    return hr;
}

// 0x7FF4E116C40 CWindowNode::AddResponseToOutstandingDxSurfaces<AnyMatchPolicy>
static bool MatchesPolicy(const AnyMatchPolicy &, const CWindowNode::PendingDxUpdate &)
{
    return true;
}

// 0x7FF4E1443A0 CWindowNode::AddResponseToOutstandingDxSurfaces<ProcessTokenMatchPolicy>
static bool MatchesPolicy(const ProcessTokenMatchPolicy &policy, const CWindowNode::PendingDxUpdate &update)
{
    return policy.tokenId == update.m_processToken;
}

template <typename Policy>
HRESULT CWindowNode::AddResponseToOutstandingDxSurfaces(const Policy &policy, ResponseItem *pResponse)
{
    HRESULT hr = S_OK;
    void *pRestart = nullptr;
    for (;;)
    {
        TokenToUpdateListRecord *pRecord =
            static_cast<TokenToUpdateListRecord *>(RtlEnumerateGenericTableWithoutSplaying(&m_tokenTable, &pRestart));
        if (!pRecord)
            return hr;
        UINT cUpdates = pRecord->m_updates.GetCount();
        for (UINT i = 0; i < cUpdates; i++)
        {
            PendingDxUpdate &update = pRecord->m_updates[i];
            if (MatchesPolicy(policy, update))
            {
                hr = update.m_responses.Add(pResponse);
                if (FAILED(hr))
                    return TraceHR(hr, 46);
                pResponse->AddRef();
                pResponse->AddDxSurfaceReference();
            }
        }
    }
}

template HRESULT CWindowNode::AddResponseToOutstandingDxSurfaces<AnyMatchPolicy>(const AnyMatchPolicy &,
                                                                                 ResponseItem *);
template HRESULT CWindowNode::AddResponseToOutstandingDxSurfaces<ProcessTokenMatchPolicy>(
    const ProcessTokenMatchPolicy &, ResponseItem *);

// Inlined in CPresentHistory::AreDxUpdatesOutstanding.
bool CWindowNode::HasPendingDxUpdates() const
{
    return !RtlIsGenericTableEmpty(const_cast<RTL_GENERIC_TABLE *>(&m_tokenTable));
}

// 0x7FF4E116354 CWindowNode::ProcessCopyCompositorOwnedResources
// udwm clones a node (for an animation): the clone shows what the source shows.
HRESULT CWindowNode::ProcessCopyCompositorOwnedResources(CMilSlaveHandleTable *pTable,
                                                         const MILCMD_WINDOWNODE_COPYCOMPOSITOROWNEDRESOURCES *pCmd)
{
    HRESULT hr = S_OK;
    if (!pCmd->hSource)
        return hr;

    CWindowNode *pSource = static_cast<CWindowNode *>(pTable->GetResource(pCmd->hSource, TYPE_WINDOWNODE));
    if (!pSource)
        return TraceHR(UCEERR_MALFORMEDPACKET, 2120);

    m_fClipCopied = true;
    if (pSource->m_pSpriteClip)
    {
        if (!m_pSpriteClip)
            return TraceHR(E_UNEXPECTED, 2136);
        MILCMD_PATHGEOMETRY cmd = {};
        cmd.type = MilCmdPathGeometry;
        cmd.fillRule = m_pSpriteClip->m_fillRule;
        cmd.cbPathData = m_pSpriteClip->m_cbPathData;
        hr = pSource->m_pSpriteClip->ProcessUpdate(pTable, &cmd, m_pSpriteClip->m_pPathData, cmd.cbPathData);
        if (FAILED(hr))
            return TraceHR(hr, 2146);
    }

    if (pSource->m_pDxAccum)
    {
        if (!m_pDxAccum)
        {
            hr = CDxAccumulationContext::Create(this, &m_pDxAccum);
            if (FAILED(hr))
                return TraceHR(hr, 2159);
        }
        hr = m_pDxAccum->CopyDxClipShape(pSource->m_pDxAccum);
        if (FAILED(hr))
            return TraceHR(hr, 2165);
    }

    hr = SetSpriteImage(pSource->m_pSpriteImage);
    if (FAILED(hr))
        return TraceHR(hr, 2173);
    for (UINT i = 0; i < pSource->m_spriteImages.GetCount(); i++)
    {
        hr = SetSpriteImage(pSource->m_spriteImages[i]);
        if (FAILED(hr))
            return TraceHR(hr, 2177);
    }
    if (pSource->m_pLogicalSurface)
    {
        hr = SetLogicalSurfaceImage(pSource->m_pLogicalSurface);
        if (FAILED(hr))
            return TraceHR(hr, 2182);
    }
    if (pSource->m_pPendingLogicalSurface)
    {
        hr = SetLogicalSurfaceImage(pSource->m_pPendingLogicalSurface);
        if (FAILED(hr))
            return TraceHR(hr, 2187);
    }
    if (pSource->m_pLastKnownGoodDxImage)
    {
        hr = SetDxImage(pSource->m_pLastKnownGoodDxImage);
        if (FAILED(hr))
            return TraceHR(hr, 2192);
    }
    if (pSource->m_pDxImage)
    {
        hr = SetDxImage(pSource->m_pDxImage);
        if (FAILED(hr))
            return TraceHR(hr, 2197);
    }
    if (pSource->m_pDxFlipSurface)
    {
        hr = SetDxFlipModelSurface(pSource->m_pDxFlipSurface);
        if (FAILED(hr))
            return TraceHR(hr, 2202);
    }
    for (UINT i = 0; i < pSource->m_dxFlipSurfaces.GetCount(); i++)
    {
        hr = SetDxFlipModelSurface(pSource->m_dxFlipSurfaces[i]);
        if (FAILED(hr))
            return TraceHR(hr, 2207);
    }

    // PORT10: OpenDWM's FlipEx content (nothing on Windows 7): the clone shows the source's surfaces.
    if (pSource->m_pFlipExSurface && pSource->m_pFlipExSurface != m_pFlipExSurface)
    {
        hr = RegisterNotifier(pSource->m_pFlipExSurface);
        if (FAILED(hr))
            return TraceHR(hr, 43001);
        UnRegisterNotifier(m_pFlipExSurface);
        m_pFlipExSurface = pSource->m_pFlipExSurface;
    }
    if (pSource->m_pPendingFlipExSurface)
        SetFlipExSurface(pSource->m_pPendingFlipExSurface);

    m_fDxAlpha = pSource->m_fDxAlpha;
    m_fProtectContent = pSource->m_fProtectContent;
    hr = CopyDCompTargets(pTable, pSource);     // PORT10: OpenDWM's targets (nothing on Windows 7)
    if (FAILED(hr))
        return TraceHR(hr, 40217);
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// Rendering

// 0x7FF4E0B7760 CWindowNode::GetRenderBounds
// The content's rectangle in the node (the node's content area; empty without the content), cut by the clip. *pfRect: the
// clip does not change it from a rectangle; *pfClipped: the clip reaches outside the node. The original takes an image
// source; ours any content source, as OpenDWM's FlipEx surface is none (it is only tested for null).
HRESULT CWindowNode::GetRenderBounds(CMilSlaveResource *pContent, CShapeBase *pClip, bool fUnused, CMilRectF *prcBounds,
                                     bool *pfRect, bool *pfClipped) const
{
    UNREFERENCED_PARAMETER(fUnused);
    HRESULT hr = S_OK;
    bool fRect = false;
    bool fClipped = false;

    prcBounds->left = 0.0f;
    prcBounds->top = 0.0f;
    if (pContent)
    {
        int width = m_rcContent.right - m_rcContent.left;
        if (width < 0)
            width = 0;
        prcBounds->right = (float)width;
        int height = m_rcContent.bottom - m_rcContent.top;
        if (height < 0)
            height = 0;
        prcBounds->bottom = (float)height;
    }
    else
    {
        prcBounds->bottom = 0.0f;
        prcBounds->right = 0.0f;
    }

    if (!pClip)
    {
        fRect = true;
    }
    else
    {
        CMilRectF rcClip;
        hr = pClip->GetTightBounds(rcClip);
        if (FAILED(hr))
            return TraceHR(hr, 2430);
        if (prcBounds->left > rcClip.left || rcClip.right > prcBounds->right || prcBounds->top > rcClip.top ||
            rcClip.bottom > prcBounds->bottom)
            fClipped = true;
        prcBounds->Intersect(rcClip);
        if (pClip->GetFigureCount() == 1 && pClip->GetFigure(0).IsAxisAlignedRectangle())
            fRect = true;
    }

    if (pfRect)
        *pfRect = fRect;
    if (pfClipped)
        *pfClipped = fClipped;
    return hr;
}

// 0x7FF4E14D720 CWindowNode::GetShapeBounds
HRESULT CWindowNode::GetShapeBounds(CShapeBase *pShape, CMilRectF *prcBounds, bool *pfRect) const
{
    HRESULT hr = S_OK;
    bool fRect = false;
    if (!pShape)
    {
        prcBounds->left = prcBounds->top = prcBounds->right = prcBounds->bottom = 0.0f;
        fRect = true;
    }
    else
    {
        hr = pShape->GetTightBounds(*prcBounds);
        if (FAILED(hr))
            return TraceHR(hr, 4067);
        if (pShape->GetFigureCount() == 1 && pShape->GetFigure(0).IsAxisAlignedRectangle())
            fRect = true;
    }
    if (pfRect)
        *pfRect = fRect;
    return hr;
}

// 0x7FF4E0B7830 CWindowNode::GetSpriteClipShape
HRESULT CWindowNode::GetSpriteClipShape(CShapeBase **ppShape)
{
    HRESULT hr = S_OK;
    CShapeBase *pShape = nullptr;
    if (m_fDxClipDirty)
    {
        hr = UpdateSpriteClipShape();
        if (FAILED(hr))
            return TraceHR(hr, 4232);
        m_fDxClipDirty = false;
    }
    if (m_pSpriteClipShape)
        pShape = m_pSpriteClipShape;
    else if (m_pSpriteClip)
        m_pSpriteClip->GetShapeData(&pShape);
    *ppShape = pShape;
    return hr;
}

// 0x7FF4E0D9BB0 CWindowNode::UpdateSpriteClipShape
// When DX content shows through, the sprite is drawn around it: m_pSpriteClipShape is the sprite clip minus the DX clip,
// or empty when the DX shape covers the sprite.
HRESULT CWindowNode::UpdateSpriteClipShape()
{
    HRESULT hr = S_OK;
    CShape *pNew = nullptr;

    if (IsDxShapeExclusionNeeded())
    {
        CShapeBase *pDxClip = GetDxClipShape();
        CShapeBase *pClip = nullptr;
        CParallelogram parallelogram;
        if (m_pSpriteClip)
            m_pSpriteClip->GetShapeData(&pClip);

        CMilRectF rcSprite;
        bool fRect = false;
        hr = GetRenderBounds(m_pSpriteImage, pClip, false, &rcSprite, &fRect, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 4155);

        CMilRectF rcDx;
        bool fDxRect = false;
        hr = GetShapeBounds(pDxClip, &rcDx, &fDxRect);
        if (FAILED(hr))
            return TraceHR(hr, 4156);

        bool fEmpty = rcSprite.left >= rcSprite.right || rcSprite.top >= rcSprite.bottom ||
                      (fRect && fDxRect &&
                       (rcSprite.left >= rcSprite.right || rcSprite.top >= rcSprite.bottom ||
                        (rcSprite.left >= rcDx.left && rcSprite.top >= rcDx.top && rcDx.right >= rcSprite.right &&
                         rcDx.bottom >= rcSprite.bottom)));

        if (!fEmpty && !pClip)
        {
            if (!m_pSpriteImage)
            {
                fEmpty = true;
            }
            else
            {
                parallelogram.m_figure.Set(rcSprite);
                pClip = &parallelogram;
            }
        }

        if (fEmpty || !pDxClip)
        {
            pNew = HeapNew<CShape>();
            if (!pNew)
                return TraceHR(E_OUTOFMEMORY, 4201);
        }
        else
        {
            pNew = HeapNew<CShape>();
            if (!pNew)
                return TraceHR(E_OUTOFMEMORY, 4188);
            hr = CShapeBase::Combine(pClip, pDxClip, MilCombineMode::Exclude, pNew, nullptr, nullptr, c_rTolerance, false);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 4194);
                delete pNew;
                return hr;
            }
        }
    }

    delete m_pSpriteClipShape;
    m_pSpriteClipShape = pNew;
    return hr;
}

// 0x7FF4E10EE10 CWindowNode::GetDxClipShape
CShapeBase *CWindowNode::GetDxClipShape()
{
    CShapeBase *pShape = nullptr;
    if (m_pDxClip)
    {
        m_pDxClip->GetShapeData(&pShape);
        return pShape;
    }
    if (m_pDxAccum && m_pDxAccum->m_pPathData && m_pDxAccum->m_fContentValid)
        return &m_pDxAccum->m_clipPath;
    return const_cast<CShape *>(&CShape::s_emptyShape);
}

// 0x7FF4E14D3A0 CWindowNode::GetLastKnownGoodDxClipShape
HRESULT CWindowNode::GetLastKnownGoodDxClipShape(CShape *pShape)
{
    CMILMatrix matrix;
    matrix.SetToIdentity();
    CMilRectF rcImage;
    HRESULT hr = m_pLastKnownGoodDxImage->GetBounds(nullptr, &rcImage);
    if (FAILED(hr))
        return TraceHR(hr, 3263);
    CMilRectF rc = rcImage;
    matrix.SetTranslation(-rcImage.left, -rcImage.top);
    CMilRectF rcClip;
    matrix.Transform2DBounds(rc, rcClip);
    hr = CShapeBase::ClipWithRect(GetDxClipShape(), reinterpret_cast<const CRectF<CoordinateSpace::DeviceHPC> *>(&rcClip),
                                  pShape, nullptr, c_rTolerance, false);
    if (FAILED(hr))
        DoStackCapture(hr, 3278);
    return hr;
}

// 0x7FF4E0B78A0 CWindowNode::IntersectWithMaximizedClip
void CWindowNode::IntersectWithMaximizedClip(CMilRectF &rc) const
{
    if (m_maximizedClipMargins.cxLeftWidth || m_maximizedClipMargins.cyTopHeight || m_maximizedClipMargins.cxRightWidth ||
        m_maximizedClipMargins.cyBottomHeight)
    {
        RECT rcClip = m_rcWindow;
        rcClip.left += m_maximizedClipMargins.cxLeftWidth;
        rcClip.right -= m_maximizedClipMargins.cxRightWidth;
        rcClip.top += m_maximizedClipMargins.cyTopHeight;
        rcClip.bottom -= m_maximizedClipMargins.cyBottomHeight;
        IntersectRect(&rcClip, &rcClip, &m_rcContent);
        if (!EqualRect(&rcClip, &m_rcContent))
        {
            OffsetRect(&rcClip, -m_rcContent.left, -m_rcContent.top);
            CMilRectF rcFloat;
            rcFloat.left = (float)rcClip.left;
            rcFloat.top = (float)rcClip.top;
            rcFloat.right = (float)rcClip.right;
            rcFloat.bottom = (float)rcClip.bottom;
            rc.Intersect(rcFloat);
        }
    }
}

// 0x7FF4E0BB0D0 CWindowNode::IsDxShapeExclusionNeeded
bool CWindowNode::IsDxShapeExclusionNeeded()
{
    if (m_fDxAlpha || (m_pWindowTarget && m_pWindowTarget->m_clearColor.a < 1.0f))
    {
        CShapeBase *pShape = GetDxClipShape();
        if (pShape)
            return !pShape->IsEmpty();
    }
    return false;
}

// 0x7FF4E0BAFC8 CWindowNode::HasProtectedContent
bool CWindowNode::HasProtectedContent()
{
    if (m_fProtectContent)
        return true;
    CMilVisual *pParent = GetParent();
    if (pParent && pParent->IsOfType(TYPE_WINDOWNODE))
        return static_cast<CWindowNode *>(pParent)->m_fProtectContent;
    return false;
}

// 0x7FF4E0BB014 CWindowNode::GetAlphaMarginsRects
// rcOuter is the area to draw, rcInner the part of it inside the alpha margins, which alone keeps the source's alpha.
bool CWindowNode::GetAlphaMarginsRects(bool fExclude, const MARGINS *pMargins, const CMilRectF &rcBounds,
                                       CMilRectF &rcOuter, CMilRectF &rcInner) const
{
    rcOuter = rcBounds;
    rcInner = rcBounds;
    IntersectWithMaximizedClip(rcOuter);

    bool fHasMargins = false;
    if (pMargins && (pMargins->cxLeftWidth || pMargins->cyTopHeight || pMargins->cxRightWidth || pMargins->cyBottomHeight))
    {
        fHasMargins = true;
        float left = (float)pMargins->cxLeftWidth + rcInner.left;
        float right = rcInner.right - (float)pMargins->cxRightWidth;
        float top = (float)pMargins->cyTopHeight + rcInner.top;
        float bottom = rcInner.bottom - (float)pMargins->cyBottomHeight;
        rcInner.left = left;
        rcInner.right = right;
        rcInner.top = top;
        rcInner.bottom = bottom;
        if (fExclude)
        {
            rcInner.left = left - rcBounds.left;
            rcInner.top = top - rcBounds.top;
            rcInner.right = ((float)(m_rcContent.right - m_rcContent.left) - rcBounds.right) + right;
            rcInner.bottom = ((float)(m_rcContent.bottom - m_rcContent.top) - rcBounds.bottom) + bottom;
        }
        if (rcInner.right <= rcInner.left)
            rcInner.right = rcInner.left;
        if (rcInner.bottom <= rcInner.top)
            rcInner.bottom = rcInner.top;
    }
    rcInner.Intersect(rcOuter);
    return fHasMargins && !rcInner.IsEquivalentTo(rcOuter);
}

// pA and pB in a new shape, the caller's to delete, also on failure.
static HRESULT IntersectShapes(const CShapeBase *pA, CShapeBase *pB, CShape **ppResult, UINT lineAlloc, UINT lineCombine)
{
    *ppResult = HeapNew<CShape>();
    if (!*ppResult)
    {
        DoStackCapture(E_OUTOFMEMORY, lineAlloc);
        return E_OUTOFMEMORY;
    }
    HRESULT hr = CShapeBase::Combine(pA, pB, MilCombineMode::Intersect, *ppResult, nullptr, nullptr, c_rTolerance, false);
    if (FAILED(hr))
        DoStackCapture(hr, lineCombine);
    return hr;
}

// rcOuter without rcInner.
static void MakeRing(const CMilRectF &rcOuter, const CMilRectF &rcInner, CShape *pShape)
{
    pShape->m_fillMode = MilFillMode::Alternate;
    pShape->AddRect(rcOuter, nullptr);
    if (rcInner.left < rcInner.right && rcInner.top < rcInner.bottom)
        pShape->AddRect(rcInner, nullptr);
}

// Fills rc with the bitmap. matBitmap maps the bitmap into the rectangle, from the rectangle's own origin.
static HRESULT FillBand(CDrawingContext *pContext, IMILBitmapSource *pBitmap, const CMilRectF &rc, CMILMatrix *pmatBitmap,
                        SourceFlags flags, UINT linePush, UINT lineFill)
{
    CMILMatrix matOffset;
    matOffset.SetToIdentity();
    matOffset.SetTranslation(rc.left, rc.top);
    HRESULT hr = pContext->PushTransform(&matOffset, true);
    if (FAILED(hr))
    {
        DoStackCapture(hr, linePush);
        return hr;
    }
    pContext->ApplyRenderState();
    CParallelogram parallelogram;
    parallelogram.m_figure.Set(CMilRectF(0.0f, 0.0f, rc.right - rc.left, rc.bottom - rc.top));
    hr = pContext->FillShapeWithBitmap(pBitmap, pmatBitmap, &parallelogram, nullptr, flags, nullptr,
                                       static_cast<MilBitmapWrapMode::Enum>(0));
    if (FAILED(hr))
        DoStackCapture(hr, lineFill);
    pContext->PopTransform();
    return hr;
}

// Where rc is larger than the image, the image's last column stretches to the right of it and its last row below it.
static HRESULT RenderStretchedEdges(CDrawingContext *pContext, IMILBitmapSource *pBitmap, const CMilRectF &rcImage,
                                    const CMilRectF &rc, SourceFlags flags, int order)
{
    const float imageWidth = rcImage.right - rcImage.left;
    const float imageHeight = rcImage.bottom - rcImage.top;
    const float width = rc.right - rc.left;
    const float height = rc.bottom - rc.top;
    CMilRectF rcRight(imageWidth, rc.top, rc.right, rc.bottom);
    CMilRectF rcBottom(rc.left, imageHeight, rc.right, rc.bottom);
    const bool fRight = width > imageWidth && !pContext->IsOccluded(&rcRight, order);
    const bool fBottom = height > imageHeight && !pContext->IsOccluded(&rcBottom, order);
    if (!fRight && !fBottom)
        return S_OK;

    MilRenderOptions options = {};
    options.fields = 16;
    HRESULT hr = pContext->PushRenderOptions(&options);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3671);
        return hr;
    }
    CMILMatrix matrix;
    if (fRight)
    {
        matrix.SetToIdentity();
        matrix.SetTranslation(1.0f - (imageWidth + rcImage.left), -rcImage.top);
        matrix.Scale(rcRight.right - rcRight.left, height / imageHeight);
        hr = FillBand(pContext, pBitmap, rcRight, &matrix, flags, 3686, 3715);
    }
    if (SUCCEEDED(hr) && fBottom)
    {
        matrix.SetToIdentity();
        matrix.SetTranslation(-rcImage.left, 1.0f - (imageHeight + rcImage.top));
        matrix.Scale(width / imageWidth, rcBottom.bottom - rcBottom.top);
        hr = FillBand(pContext, pBitmap, rcBottom, &matrix, flags, 3733, 3762);
    }
    pContext->PopRenderOptions();
    return hr;
}

// RenderImage's plain rectangle: the opaque middle through the occlusion test, the rest around it through a shape. When
// the node is larger than the image, the image's last row and column stretch over the rest.
HRESULT CWindowNode::RenderImageRect(CDrawingContext *pContext, IMILBitmapSource *pBitmap, const CMilRectF &rcImage,
                                     const CMilRectF &rcBounds, SourceFlags flags, const MARGINS *pMargins, int order,
                                     bool fExclude)
{
    HRESULT hr;
    CMilRectF rcOuter;
    CMilRectF rcInner;
    if (GetAlphaMarginsRects(fExclude, pMargins, rcBounds, rcOuter, rcInner))
    {
        CShape ring;
        MakeRing(rcOuter, rcInner, &ring);
        CMILMatrix matrix;
        matrix.SetToIdentity();
        matrix.SetTranslation(-rcImage.left, -rcImage.top);
        hr = pContext->FillShapeWithBitmap(pBitmap, &matrix, &ring, nullptr, SourceFlags(), nullptr,
                                           static_cast<MilBitmapWrapMode::Enum>(0));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 3580);
            return hr;
        }
    }

    if (rcInner.left >= rcInner.right || rcInner.top >= rcInner.bottom || pContext->IsOccluded(&rcInner, order))
    {
        m_cOccludedImages++;
        return S_OK;
    }

    CMilRectF rcSource(rcInner.left + rcImage.left, rcInner.top + rcImage.top, rcInner.right + rcImage.left,
                       rcInner.bottom + rcImage.top);
    hr = pContext->DrawBitmap(pBitmap, &rcSource, &rcInner, order, flags);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3605);
        return hr;
    }
    return RenderStretchedEdges(pContext, pBitmap, rcImage, rcInner, flags, order);
}

// One pass of RenderImageShapes: the part of pShape (null: everything) in rcBounds.
HRESULT CWindowNode::RenderImageShape(CDrawingContext *pContext, IMILBitmapSource *pBitmap, const CMilRectF &rcImage,
                                      const CMilRectF &rcBounds, CShapeBase *pShape, bool fClipped, SourceFlags flags,
                                      CColorKey *pColorKey, bool fScale)
{
    HRESULT hr = S_OK;
    CShape *pCombined = nullptr;
    CParallelogram bounds;
    if (!pShape)
    {
        bounds.m_figure.Set(rcBounds);
        pShape = &bounds;
    }
    else if (fClipped)
    {
        bounds.m_figure.Set(rcBounds);
        hr = IntersectShapes(&bounds, pShape, &pCombined, 3496, 3502);
        pShape = pCombined;
    }

    if (SUCCEEDED(hr))
    {
        CMILMatrix matrix;
        matrix.SetToIdentity();
        matrix.SetTranslation(-rcImage.left, -rcImage.top);
        if (fScale)
        {
            float imageWidth = rcImage.right - rcImage.left;
            float imageHeight = rcImage.bottom - rcImage.top;
            if (imageWidth > 0.0f && imageHeight > 0.0f)
            {
                int width = m_rcClient.right - m_rcClient.left;
                int height = m_rcClient.bottom - m_rcClient.top;
                if (height < 0)
                    height = 0;
                if (width < 0)
                    width = 0;
                matrix.Scale((float)width / imageWidth, (float)height / imageHeight);
            }
            static_cast<CBaseMatrix &>(matrix).Translate((float)(m_rcClient.left - m_rcContent.left),
                                                         (float)(m_rcClient.top - m_rcContent.top));
        }
        hr = pContext->FillShapeWithBitmap(pBitmap, &matrix, pShape, nullptr, flags, pColorKey,
                                           static_cast<MilBitmapWrapMode::Enum>(0));
        if (FAILED(hr))
            DoStackCapture(hr, 3541);
    }
    delete pCombined;
    return hr;
}

// RenderImage through shapes. With an excluded shape and a non-rectangular clip, the margins' ring is drawn apart, without
// the colour key and the source modifications.
HRESULT CWindowNode::RenderImageShapes(CDrawingContext *pContext, IMILBitmapSource *pBitmap, const CMilRectF &rcImage,
                                       const CMilRectF &rcBounds, CShapeBase *pClip, bool fRect, bool fClipped,
                                       SourceFlags flags, CColorKey *pColorKey, const MARGINS *pMargins, bool fExclude,
                                       bool fScale)
{
    CMilRectF rcOuter;
    CMilRectF rcInner;
    if (!fExclude || fRect || !GetAlphaMarginsRects(fExclude, pMargins, rcBounds, rcOuter, rcInner))
        return RenderImageShape(pContext, pBitmap, rcImage, rcBounds, pClip, fClipped, flags, pColorKey, fScale);

    CShape *pInner = nullptr;
    CShape *pRing = nullptr;
    CParallelogram inner;
    inner.m_figure.Set(rcInner);
    HRESULT hr = IntersectShapes(&inner, pClip, &pInner, 3410, 3416);
    if (SUCCEEDED(hr))
    {
        CShape ring;
        MakeRing(rcOuter, rcInner, &ring);
        hr = IntersectShapes(&ring, pClip, &pRing, 3435, 3441);
    }
    if (SUCCEEDED(hr))
        hr = RenderImageShape(pContext, pBitmap, rcImage, rcBounds, pInner, fClipped, flags, pColorKey, fScale);
    if (SUCCEEDED(hr))
        hr = RenderImageShape(pContext, pBitmap, rcImage, rcBounds, pRing, fClipped, SourceFlags(), nullptr, fScale);
    delete pInner;
    delete pRing;
    return hr;
}

// 0x7FF4E0BDF2C CWindowNode::RenderImage
HRESULT CWindowNode::RenderImage(CDrawingContext *pContext, CMilImageSource *pImage, CShapeBase *pClip, SourceFlags flags,
                                 CColorKey *pColorKey, const MARGINS *pMargins, int order, bool fExclude, bool fScale)
{
    CMilRectF rcBounds;
    CMilRectF rcImage;
    bool fRect = false;
    bool fClipped = false;
    IMILBitmapSource *pBitmap = nullptr;

    pContext->ApplyRenderState();
    HRESULT hr = GetRenderBounds(pImage, pClip, false, &rcBounds, &fRect, &fClipped);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 3323);
    }
    else if (FAILED(hr = pContext->GetBitmapSource(pImage, &rcImage, &pBitmap)))
    {
        DoStackCapture(hr, 3325);
    }
    else if (!pBitmap)
    {
        m_cMissingImages++;
    }
    else
    {
        m_pCurrentBitmap = pBitmap;
        if (!(static_cast<DWORD>(flags) & 2) && fRect && !fScale)
            hr = RenderImageRect(pContext, pBitmap, rcImage, rcBounds, flags, pMargins, order, fExclude);
        else
            hr = RenderImageShapes(pContext, pBitmap, rcImage, rcBounds, pClip, fRect, fClipped, flags, pColorKey,
                                   pMargins, fExclude, fScale);
    }
    m_pCurrentBitmap = nullptr;
    if (pBitmap)
        pBitmap->Release();
    return hr;
}

// 0x7FF4E14D484 CWindowNode::RenderBlackImage
HRESULT CWindowNode::RenderBlackImage(CDrawingContext *pContext)
{
    HRESULT hr;
    CMilSolidColorBrushDuce *pBrush = nullptr;
    D3DCOLORVALUE color = {0.0f, 0.0f, 0.0f, 1.0f};
    CShape shape;

    pContext->ApplyRenderState();
    hr = CMilSolidColorBrushDuce::CreateFromColor(&pBrush, m_pCompositionRef, color);
    IFC(hr, 3827);

    if (m_pSpriteImage)
    {
        CParallelogram parallelogram;
        CShapeBase *pClip = nullptr;
        IFC(GetSpriteClipShape(&pClip), 3840);
        CMilRectF rc;
        bool fRect = false;
        bool fClipped = false;
        IFC(GetRenderBounds(m_pSpriteImage, pClip, false, &rc, &fRect, &fClipped), 3847);
        parallelogram.m_figure.Set(rc);
        if (!fRect || fClipped)
            IFC(CShapeBase::Combine(&parallelogram, pClip, MilCombineMode::Intersect, &shape, nullptr, nullptr,
                                    c_rTolerance, false), 3857);
        else
            IFC(shape.AddShapeData(parallelogram, nullptr), 3861);
    }

    if (m_pDxFlipSurface || (m_pWindowTarget && m_pWindowTarget->m_pCachedVisualImage) || m_pDxImage ||
        IsFlipExShown())        // PORT10: OpenDWM's FlipEx content
        IFC(CShapeBase::Combine(&shape, GetDxClipShape(), MilCombineMode::Union, &shape, nullptr, nullptr, c_rTolerance,
                                false), 3877);

    IFC(pContext->DrawShape(&shape, pBrush), 3881);

Cleanup:
    if (pBrush)
        pBrush->Release();
    return hr;
}

// 0x7FF4E0BED74 CWindowNode::RenderContent
HRESULT CWindowNode::RenderContent(CDrawingContext *pContext)
{
    HRESULT hr = S_OK;
    bool fProtected = HasProtectedContent();
    MilVisualRenderParameter *pParameter = nullptr;

    if (fProtected || !IsRenderForCapture())
    {
        if (SUCCEEDED(m_pCompositionRef->m_renderParameterStacks[1].Top(&pParameter)) && pParameter->uValue10)
        {
            if (fProtected)
            {
                hr = RenderBlackImage(pContext);
                if (FAILED(hr))
                    return TraceHR(hr, 3028);
            }
            if (IsRenderForCapture() || FAILED(m_pCompositionRef->m_renderParameterStacks[3].Top(&pParameter)) ||
                pParameter->uValue20)
                return hr;
        }
        if (fProtected)
            pContext->m_flags2 |= 8;
    }

    if (m_pSpriteImage && !m_fComposeOnce)
    {
        CShapeBase *pClip = nullptr;
        hr = GetSpriteClipShape(&pClip);
        if (FAILED(hr))
            return TraceHR(hr, 3070);
        bool fExclude = IsDxShapeExclusionNeeded();
        hr = RenderImage(pContext, m_pSpriteImage, pClip, SourceFlags(m_sourceModifications), &m_colorKey, &m_alphaMargins,
                         m_zSprite, fExclude, false);
        if (FAILED(hr))
            return TraceHR(hr, 3080);
        if (m_pSpriteImage->m_spriteFlags & CMilGdiSpriteBitmap::FlagTokenPending)
        {
            m_pSpriteImage->m_spriteFlags &= ~CMilGdiSpriteBitmap::FlagTokenPending;
            hr = m_pCompositionRef->m_pFrame->AddTokenForRenderContent(&m_pSpriteImage->m_token);
            if (FAILED(hr))
                return TraceHR(hr, 3084);
        }
    }

    if (m_pDxFlipSurface)
    {
        CMilRectF rcImage;
        hr = m_pDxFlipSurface->GetBounds(nullptr, &rcImage);
        if (FAILED(hr))
            return TraceHR(hr, 3111);

        bool fPushed = false;
        if ((float)(m_rcClient.right - m_rcClient.left) != rcImage.right - rcImage.left ||
            (float)(m_rcClient.bottom - m_rcClient.top) != rcImage.bottom - rcImage.top)
        {
            fPushed = true;
            MilRenderOptions options = {};
            options.fields = 16;
            options.interpolationMode = static_cast<MilBitmapInterpolationMode::Enum>(1);
            hr = pContext->PushRenderOptions(&options);
            if (FAILED(hr))
                return TraceHR(hr, 3122);
        }
        bool fExclude = IsDxShapeExclusionNeeded();
        hr = RenderImage(pContext, m_pDxFlipSurface, GetDxClipShape(), SourceFlags(m_sourceModifications), nullptr, nullptr,
                         m_zFlipSurface, fExclude, true);
        if (fPushed)
            pContext->PopRenderOptions();
        if (FAILED(hr))
            return TraceHR(hr, 3143);
        hr = m_pDxFlipSurface->AddTokenForRenderContent();
        if (FAILED(hr))
            return TraceHR(hr, 3145);
    }
    else if (IsFlipExShown())   // PORT10: OpenDWM's FlipEx content, where the flip-model surface goes
    {
        hr = RenderFlipExSurface(pContext);
        if (FAILED(hr))
            return TraceHR(hr, 43002);
    }
    else if (m_pLogicalSurface)
    {
        bool fExclude = IsDxShapeExclusionNeeded();
        hr = RenderImage(pContext, m_pLogicalSurface, GetDxClipShape(), SourceFlags(m_sourceModifications), nullptr,
                         &m_alphaMargins, m_zLogicalSurface, fExclude, false);
        if (FAILED(hr))
            return TraceHR(hr, 3157);
    }
    else if (m_pWindowTarget)
    {
        CMilImageSource *pImage = m_pWindowTarget->m_pCachedVisualImage;
        if (pImage)
        {
            bool fExclude = IsDxShapeExclusionNeeded();
            hr = RenderImage(pContext, pImage, GetDxClipShape(), SourceFlags(m_sourceModifications), nullptr,
                             &m_alphaMargins, m_zWindowTarget, fExclude, false);
            if (FAILED(hr))
                return TraceHR(hr, 3171);
        }
    }
    else if (m_pDxImage)
    {
        if (!m_pDxImage->DisplayBufferReady() && m_pLastKnownGoodDxImage)
        {
            CShape shape;
            hr = GetLastKnownGoodDxClipShape(&shape);
            if (FAILED(hr))
                return TraceHR(hr, 3223);
            bool fExclude = IsDxShapeExclusionNeeded();
            hr = RenderImage(pContext, m_pLastKnownGoodDxImage, &shape, SourceFlags(m_sourceModifications), nullptr,
                             &m_alphaMargins, m_zDxImage, fExclude, false);
            if (FAILED(hr))
                return TraceHR(hr, 3233);
        }
        else
        {
            UnRegisterNotifier(m_pLastKnownGoodDxImage);
            bool fExclude = IsDxShapeExclusionNeeded();
            hr = RenderImage(pContext, m_pDxImage, GetDxClipShape(), SourceFlags(m_sourceModifications), nullptr,
                             &m_alphaMargins, m_zDxImage, fExclude, false);
            if (FAILED(hr))
                return TraceHR(hr, 3206);
        }
    }

    hr = CMilVisual::RenderContent(pContext);
    if (FAILED(hr))
        DoStackCapture(hr, 3237);
    return hr;
}

// 0x7FF4E0D99DC CWindowNode::GetContentBounds
// The render pass's first look at the node each frame, so the pending content sources change over here.
HRESULT CWindowNode::GetContentBounds(CContentBounder *pBounder, CMilRectF *prcBounds, bool *pfFlag)
{
    HRESULT hr = CMilVisual::GetContentBounds(pBounder, prcBounds, pfFlag);
    if (FAILED(hr))
        return TraceHR(hr, 2500);

    // The newest sprite with content replaces the current one and the older ones.
    for (int i = (int)m_spriteImages.GetCount() - 1; i >= 0; i--)
    {
        if (m_spriteImages[i]->HasContent2() || m_fComposeOnce)
        {
            if (m_pSpriteImage)
                m_pSpriteImage->RemoveWindowNode(this);
            UnRegisterNotifier(m_pSpriteImage);
            m_pSpriteImage = m_spriteImages[i];
            for (int j = 0; j < i; j++)
            {
                ReleaseSprite(m_spriteImages[j]);
                m_spriteImages[j] = nullptr;
            }
            RemoveFromStart(m_spriteImages, i + 1);
            break;
        }
    }

    CDxFlipModelSurface *pReady = nullptr;
    ProcessReadyDxFlipModelSurfaces(&pReady);
    if (pReady)
    {
        if (m_pDxFlipSurface)
            m_pDxFlipSurface->RemoveWindowNode(this);
        UnRegisterNotifierInternal(m_pDxFlipSurface);
        m_pDxFlipSurface = pReady;
    }

    if (m_pDxFlipSurface && m_pDxAccum)
    {
        m_pDxAccum->~CDxAccumulationContext();
        WPF::g_pProcessHeap->Free(m_pDxAccum);
        m_pDxAccum = nullptr;
    }

    // PORT10: OpenDWM's FlipEx content: a newer surface replaces the shown one once it shows a buffer (10240's
    // ProcessReadyFlipExImages 0x180058DD0).
    if (m_pPendingFlipExSurface && m_pPendingFlipExSurface->GetBitmapNoRef())
    {
        UnRegisterNotifier(m_pFlipExSurface);
        m_pFlipExSurface = m_pPendingFlipExSurface;
        m_pPendingFlipExSurface = nullptr;
    }

    if (m_pPendingLogicalSurface && m_pPendingLogicalSurface->HasContent2())
    {
        ETW_EVENT(Template_xxxxx, EVTDESC_BIND_SET_LS_IMAGE_ON_WINDOWNODE_FOR_BOUNDS, reinterpret_cast<UINT64>(this), m_pLogicalSurface ? m_pLogicalSurface->m_hSurface : 0,
                  reinterpret_cast<UINT64>(m_pLogicalSurface), m_pPendingLogicalSurface->m_hSurface, reinterpret_cast<UINT64>(m_pPendingLogicalSurface));
        if (m_pLogicalSurface)
            m_pLogicalSurface->RemoveWindowNode(this);
        UnRegisterNotifier(m_pLogicalSurface);
        m_pLogicalSurface = m_pPendingLogicalSurface;
        m_pPendingLogicalSurface = nullptr;
    }

    if (m_pDxImage && m_pDxAccum && m_pDxImage->UsesPresentParameters())
    {
        m_pDxAccum->~CDxAccumulationContext();
        WPF::g_pProcessHeap->Free(m_pDxAccum);
        m_pDxAccum = nullptr;
    }

    CMilRectF rc;
    if (!m_fComposeOnce && m_pSpriteImage)
    {
        CShapeBase *pClip = nullptr;
        hr = GetSpriteClipShape(&pClip);
        if (FAILED(hr))
            return TraceHR(hr, 2623);
        hr = GetRenderBounds(m_pSpriteImage, pClip, false, &rc, nullptr, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 2625);
        prcBounds->Union(rc);
    }

    if (m_pDxFlipSurface && m_pDxFlipSurface->IsReady())
    {
        hr = GetRenderBounds(m_pDxFlipSurface, GetDxClipShape(), true, &rc, nullptr, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 2632);
        prcBounds->Union(rc);
    }
    else if (IsFlipExShown())   // PORT10: OpenDWM's FlipEx content
    {
        hr = GetRenderBounds(m_pFlipExSurface, GetDxClipShape(), true, &rc, nullptr, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 43003);
        prcBounds->Union(rc);
    }
    else if (m_pWindowTarget)
    {
        CMilImageSource *pImage = m_pWindowTarget->m_pCachedVisualImage;
        if (pImage)
        {
            hr = GetRenderBounds(pImage, GetDxClipShape(), false, &rc, nullptr, nullptr);
            if (FAILED(hr))
                return TraceHR(hr, 2640);
            prcBounds->Union(rc);
        }
    }
    else if (m_pDxImage)
    {
        hr = GetRenderBounds(m_pDxImage, GetDxClipShape(), false, &rc, nullptr, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 2647);
        prcBounds->Union(rc);
    }
    else if (m_pLogicalSurface)
    {
        hr = GetRenderBounds(m_pLogicalSurface, GetDxClipShape(), false, &rc, nullptr, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 2653);
        prcBounds->Union(rc);
    }
    return hr;
}

// 0x7FF4E0B7F70 CWindowNode::CollectOcclusionHelperEx
HRESULT CWindowNode::CollectOcclusionHelperEx(CMilImageSource *pImage, const CMilRectF &rc, COcclusionContext *pContext,
                                              CShapeBase *pClip, bool fRect, int *pOrder)
{
    pContext->m_fFoundOccluder = FALSE;
    HRESULT hr = CollectOcclusionHelper(pImage, rc, pContext, pClip, fRect);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2877);
    }
    else
    {
        if (pContext->m_fFoundOccluder)
        {
            *pOrder = pContext->m_uReserved170;
            pContext->m_uReserved170 += 2;
        }
        pContext->m_fFoundOccluder = FALSE;
    }
    return hr;
}

// 0x7FF4E0B7FF0 CWindowNode::CollectOcclusionHelper
HRESULT CWindowNode::CollectOcclusionHelper(CMilImageSource *pImage, CMilRectF rc, COcclusionContext *pContext,
                                            CShapeBase *pClip, bool fRect)
{
    HRESULT hr = S_OK;
    float left = (float)m_alphaMargins.cxLeftWidth + rc.left;
    float right = rc.right - (float)m_alphaMargins.cxRightWidth;
    rc.left = left;
    rc.right = right;
    rc.top = (float)m_alphaMargins.cyTopHeight + rc.top;
    float bottom = rc.bottom - (float)m_alphaMargins.cyBottomHeight;
    rc.bottom = bottom;
    if (right <= left)
        right = left;
    rc.right = right;
    if (bottom <= rc.top)
        bottom = rc.top;
    rc.bottom = bottom;
    IntersectWithMaximizedClip(rc);

    if (fRect)
    {
        MilPointAndSizeD rcD;
        rcD.X = rc.left;
        rcD.Y = rc.top;
        rcD.Width = (double)rc.right - (double)rc.left;
        rcD.Height = (double)rc.bottom - (double)rc.top;
        hr = pContext->DrawImage(pImage, &rcD, SourceFlags(m_sourceModifications));
        if (FAILED(hr))
            DoStackCapture(hr, 2935);
    }
    else if (pClip)
    {
        hr = pContext->DrawClippedImage(pImage, &rc, pClip, SourceFlags(m_sourceModifications));
        if (FAILED(hr))
            DoStackCapture(hr, 2942);
    }
    return hr;
}

// 0x7FF4E0B7D98 CWindowNode::CollectOcclusion
HRESULT CWindowNode::CollectOcclusion(COcclusionContext *pContext)
{
    HRESULT hr;
    CMilRectF rc;
    bool fRect = false;

    m_zLogicalSurface = (int)0x80000000;
    m_zSprite = (int)0x80000000;
    m_zDxImage = (int)0x80000000;
    m_zWindowTarget = (int)0x80000000;
    m_zFlipSurface = (int)0x80000000;
    pContext->m_uReserved170 = pContext->m_order;

    hr = CMilVisual::CollectOcclusion(pContext);
    if (FAILED(hr))
        return TraceHR(hr, 2694);

    m_zFlipSurface = pContext->m_order;
    m_zDxImage = pContext->m_order;
    m_zWindowTarget = pContext->m_order;

    if (m_pDxFlipSurface && m_pDxFlipSurface->IsReady())
    {
        m_sourceModifications |= 1;
        hr = GetRenderBounds(m_pDxFlipSurface, GetDxClipShape(), true, &rc, &fRect, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 2737);
        hr = CollectOcclusionHelperEx(m_pDxFlipSurface, rc, pContext, GetDxClipShape(), fRect, &m_zFlipSurface);
        if (FAILED(hr))
            return TraceHR(hr, 2744);
    }
    else if (m_pLogicalSurface)
    {
        hr = GetRenderBounds(m_pLogicalSurface, GetDxClipShape(), false, &rc, &fRect, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 2752);
        hr = CollectOcclusionHelperEx(m_pLogicalSurface, rc, pContext, GetDxClipShape(), fRect, &m_zLogicalSurface);
        if (FAILED(hr))
            return TraceHR(hr, 2759);
    }
    else if (m_pDxImage)
    {
        CShape shape;
        CShapeBase *pClip;
        if (m_pDxImage->DisplayBufferReady() || !m_pLastKnownGoodDxImage)
        {
            pClip = GetDxClipShape();
        }
        else
        {
            hr = GetLastKnownGoodDxClipShape(&shape);
            if (FAILED(hr))
                return TraceHR(hr, 2776);
            pClip = &shape;
        }
        hr = GetRenderBounds(m_pDxImage, pClip, false, &rc, &fRect, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 2785);
        hr = CollectOcclusionHelperEx(m_pDxImage, rc, pContext, pClip, fRect, &m_zDxImage);
        if (FAILED(hr))
            return TraceHR(hr, 2792);
    }
    else if (m_pWindowTarget && m_pWindowTarget->m_pCachedVisualImage)
    {
        CMilImageSource *pImage = m_pWindowTarget->m_pCachedVisualImage;
        hr = GetRenderBounds(pImage, GetDxClipShape(), false, &rc, &fRect, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 2802);
        hr = CollectOcclusionHelperEx(m_pWindowTarget->m_pCachedVisualImage, rc, pContext, GetDxClipShape(), fRect,
                                      &m_zWindowTarget);
        if (FAILED(hr))
            return TraceHR(hr, 2809);
    }

    m_zSprite = pContext->m_order;
    if (m_pSpriteImage && !m_fComposeOnce && !(m_sourceModifications & 2))
    {
        CShapeBase *pClip = nullptr;
        hr = GetSpriteClipShape(&pClip);
        if (FAILED(hr))
            return TraceHR(hr, 2828);
        hr = GetRenderBounds(m_pSpriteImage, pClip, false, &rc, &fRect, nullptr);
        if (FAILED(hr))
            return TraceHR(hr, 2834);
        hr = CollectOcclusionHelperEx(m_pSpriteImage, rc, pContext, pClip, fRect, &m_zSprite);
        if (FAILED(hr))
            return TraceHR(hr, 2841);
    }
    return hr;
}

// 0x7FF4E0B97D0 CWindowNode::CollectAdditionalDirtyRegion
HRESULT CWindowNode::CollectAdditionalDirtyRegion(
    CDirtyRegion2 *pRegion, const CMatrix<CoordinateSpace::LocalRenderingHPC, CoordinateSpace::PageInPixels> *pMatrix,
    MilBitmapInterpolationMode::Enum interpolationMode, const CRectF<CoordinateSpace::PageInPixels> *prcClip)
{
    HRESULT hr = CMilVisual::CollectAdditionalDirtyRegion(pRegion, pMatrix, interpolationMode, prcClip);
    if (FAILED(hr))
        return TraceHR(hr, 1184);

    UINT cRects = m_localDirtyRects.GetCount();
    for (UINT i = 0; i < cRects; i++)
    {
        MilRectF rc = m_localDirtyRects[i];
        if (interpolationMode == 1)
        {
            rc.left += 0.0f - g_fTranslucent_Draw_Scale;
            rc.top += 0.0f - g_fTranslucent_Draw_Scale;
            rc.right += g_fTranslucent_Draw_Scale;
            rc.bottom += g_fTranslucent_Draw_Scale;
        }
        else if (interpolationMode == 6)
        {
            return TraceHR(E_UNEXPECTED, 1217);
        }
        MilRectF rcOut;
        pMatrix->Transform2DBounds(rc, rcOut);
        hr = pRegion->Add(this, &rcOut);
        if (FAILED(hr))
            return TraceHR(hr, 1230);
    }

    m_fDirtyRectsConsumed = TRUE;
    if (m_fComposeOnce)
    {
        CMILMatrix matrix;
        memcpy(&matrix, pMatrix, sizeof(matrix));
        hr = SubmitComposeTopContent(matrix);
        if (FAILED(hr))
            DoStackCapture(hr, 1240);
    }
    return hr;
}

// 0x7FF4E11C480 CWindowNode::SubmitComposeTopContent
HRESULT CWindowNode::SubmitComposeTopContent(const CMILMatrix &matrix)
{
    HRESULT hr = S_OK;
    CSlaveHWndRenderTarget *pTarget = m_pCompositionRef->GetDesktopTargetNoAddRef();
    if (!m_fComposeTopSubmitted && m_pSpriteImage && m_pSpriteClip && pTarget)
    {
        hr = pTarget->AddNewComposeTopContent(m_pSpriteImage, m_pSpriteClip, matrix);
        if (FAILED(hr))
            DoStackCapture(hr, 3988);
        else
            m_fComposeTopSubmitted = true;
    }
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// PORT10: OpenDWM's DirectComposition hwnd targets (docs/dcomp-plan.md §5.4 item 2, D2f). 10240's dwmredir does this on
// its own channel (CWindowContext::CreateDCompositionHwndTarget 0x180006938, DestroyDCompositionHwndTarget 0x180006760,
// RefreshHwndTargetOffset 0x18000A3A8, WindowNode_SetBounds 0x18000B8F0); ours does it here, where the decoder's
// resources are: the targets' clip (D2g), the child windows' places among the node's children, which dwmredir counts
// without the targets (GetChildIndex, D2h), and a clone's view of its source's targets (CopyDCompTargets, D2h).

namespace
{
CWindowNode **s_rgpPendingTargets;      // the nodes with a target the decoder has not made yet; no references
UINT s_cPendingTargets, s_cPendingTargetSlots;

void AddPendingTarget(CWindowNode *pNode)
{
    for (UINT i = 0; i < s_cPendingTargets; ++i)
    {
        if (*(s_rgpPendingTargets + i) == pNode)
            return;
    }
    if (s_cPendingTargets == s_cPendingTargetSlots)
    {
        UINT cSlots = s_cPendingTargetSlots ? s_cPendingTargetSlots * 2 : 8;
        void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CWindowNode *) * cSlots);
        if (!pv)
            return;
        if (s_rgpPendingTargets)
        {
            memcpy(pv, s_rgpPendingTargets, sizeof(CWindowNode *) * s_cPendingTargets);
            WPF::g_pProcessHeap->Free(s_rgpPendingTargets);
        }
        s_rgpPendingTargets = static_cast<CWindowNode **>(pv);
        s_cPendingTargetSlots = cSlots;
    }
    *(s_rgpPendingTargets + s_cPendingTargets) = pNode;
    ++s_cPendingTargets;
}

void RemovePendingTarget(CWindowNode *pNode)
{
    for (UINT i = 0; i < s_cPendingTargets; ++i)
    {
        if (*(s_rgpPendingTargets + i) == pNode)
        {
            *(s_rgpPendingTargets + i) = *(s_rgpPendingTargets + s_cPendingTargets - 1);
            --s_cPendingTargets;
            return;
        }
    }
}
}

// The handle's visual goes under the node (fTopmost: above the children; else below them), placed over the client area
// (PlaceDCompTargets). A target of the same kind is replaced. The handle is closed here; one that names no visual leaves
// no target, and the command succeeds, as 10240's dwmredir goes on without it.
HRESULT CWindowNode::ProcessAttachDCompTarget(CMilSlaveHandleTable *pTable,
                                              const MILCMD_WINDOWNODE_ATTACHDCOMPTARGET *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UINT slot = pCmd->fTopmost ? 1 : 0;
    HANDLE hTarget = reinterpret_cast<HANDLE>(pCmd->hTarget);
    UINT channel = 0, handle = 0;
    bool fReferenced = DCompTargets::Reference(hTarget, &channel, &handle);
    if (hTarget)
        CloseHandle(hTarget);
    DetachDCompTarget(slot);
    if (fReferenced && channel)
    {
        m_rgDCompTargets[slot].channel = channel;
        m_rgDCompTargets[slot].handle = handle;
        if (!ResolveDCompTarget(slot))
            AddPendingTarget(this);
    }
    PlatformLog::Write(L"targets: node %08X slot %u: kernel channel %u handle %u, %s",
                       static_cast<UINT>(reinterpret_cast<UINT_PTR>(this)), slot, channel, handle,
                       m_rgDCompTargets[slot].pVisual  ? L"attached"
                       : m_rgDCompTargets[slot].channel ? L"pending"
                       : fReferenced                    ? L"dropped"
                                                        : L"not referenced");
    return S_OK;
}

HRESULT CWindowNode::ProcessDetachDCompTarget(CMilSlaveHandleTable *pTable,
                                              const MILCMD_WINDOWNODE_DETACHDCOMPTARGET *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    DetachDCompTarget(pCmd->fTopmost ? 1 : 0);
    PlatformLog::Write(L"targets: node %08X slot %u detached", static_cast<UINT>(reinterpret_cast<UINT_PTR>(this)),
                       pCmd->fTopmost ? 1u : 0u);
    return S_OK;
}

// The clip of one of the node's targets (D2g), as 10240's dwmredir puts one on each target visual (CreateHwndTargetClip
// 0x180009DB0, RefreshHwndTargetClip 0x18000A4B0): the visible region of the window's client area, which dwmredir sends
// in the target's space, the bottom target's without the child windows of a WS_CLIPCHILDREN window. The node keeps a
// path geometry of its own for each, the slot visual's clip; without the flag the target has no clip. A clip that comes
// before its target's visual applies when the slot's visual is made (InsertDCompTargetVisual); the clip goes with its
// target (DetachDCompTarget).
HRESULT CWindowNode::ProcessSetDCompTargetClip(CMilSlaveHandleTable *pTable,
                                               const MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP *pCmd, const void *pvData,
                                               UINT cbData)
{
    HRESULT hr = S_OK;
    const UINT slot = pCmd->fTopmost ? 1 : 0;
    CMilPathGeometryDuce *&pClip = m_rgpDCompTargetClips[slot];
    if (pCmd->fClip)
    {
        const RGNDATA *pRgnData = static_cast<const RGNDATA *>(pvData);
        if (cbData < sizeof(RGNDATAHEADER) || pRgnData->rdh.dwSize != sizeof(RGNDATAHEADER) ||
            pRgnData->rdh.nCount > (cbData - sizeof(RGNDATAHEADER)) / sizeof(RECT))
            return TraceHR(UCEERR_MALFORMEDPACKET, 40214);
        if (!pClip)
        {
            CMilSlaveResource *pResource = nullptr;
            hr = CResourceFactory::Create(m_pComposition, pTable, TYPE_PATHGEOMETRY, &pResource);
            if (FAILED(hr))
                return TraceHR(hr, 40215);
            pClip = static_cast<CMilPathGeometryDuce *>(pResource);
        }
        hr = UpdateGeometryFromRegionData(pTable, pRgnData, pClip);
        if (FAILED(hr))
            return TraceHR(hr, 40216);
    }
    DCompTarget &target = m_rgDCompTargets[slot];
    if (target.pVisual)
        target.pVisual->SetClip(pCmd->fClip ? pClip : nullptr);
    if (!pCmd->fClip && pClip)
    {
        pClip->Release();
        pClip = nullptr;
    }
    return hr;
}

void CWindowNode::ResolvePendingDCompTargets()
{
    for (UINT i = s_cPendingTargets; i != 0; --i)
    {
        CWindowNode *pNode = *(s_rgpPendingTargets + i - 1);
        for (UINT slot = 0; slot < 2; ++slot)
        {
            if (pNode->m_rgDCompTargets[slot].channel && !pNode->m_rgDCompTargets[slot].pVisual &&
                pNode->ResolveDCompTarget(slot))
                PlatformLog::Write(L"targets: node %08X slot %u: %s", static_cast<UINT>(reinterpret_cast<UINT_PTR>(pNode)),
                                   slot, pNode->m_rgDCompTargets[slot].pVisual ? L"attached" : L"dropped");
        }
        if (!pNode->HasPendingDCompTarget())
            RemovePendingTarget(pNode);
    }
}

bool CWindowNode::HasPendingDCompTarget() const
{
    for (const DCompTarget &target : m_rgDCompTargets)
    {
        if (target.channel && !target.pVisual)
            return true;
    }
    return false;
}

// pChild under pParent at index, marked for the render pass as a client's VISUAL_INSERTCHILDAT marks it
// (CMilVisual::ProcessInsertChildAt).
static HRESULT InsertChildAndPropagate(CMilVisual *pParent, CMilVisual *pChild, UINT index)
{
    HRESULT hr = pParent->InsertChildAt(pChild, index);
    if (SUCCEEDED(hr))
    {
        CMilVisual::PropagateFlags(pParent, TRUE, FALSE, FALSE);
        CMilVisual::PropagateFlags(pChild, FALSE, TRUE, FALSE);
    }
    return hr;
}

// The target's visual, once the decoder has made it, in the slot's visual.
bool CWindowNode::ResolveDCompTarget(UINT slot)
{
    DCompTarget &target = m_rgDCompTargets[slot];
    CMilVisual *pTarget = DCompDecoder::FindVisual(target.channel, target.handle);
    if (!pTarget)
        return false;
    HRESULT hr = InsertDCompTargetVisual(slot);
    if (SUCCEEDED(hr))
        hr = InsertChildAndPropagate(target.pVisual, pTarget, 0);
    if (FAILED(hr))
    {
        RemoveDCompTargetVisual(slot);
        target.channel = 0;         // not to be tried again
        return true;
    }
    target.pTarget = pTarget;
    PlaceDCompTargets();
    return true;
}

// The slot's visual, below every child or above them (10240's dwmredir: index 0, or after the child windows and the
// bottom target), with the slot's clip if it has one.
HRESULT CWindowNode::InsertDCompTargetVisual(UINT slot)
{
    CMilSlaveResource *pResource = nullptr;
    HRESULT hr = CResourceFactory::Create(m_pComposition, nullptr, TYPE_VISUAL, &pResource);
    if (FAILED(hr))
        return hr;
    CMilVisual *pVisual = static_cast<CMilVisual *>(pResource);
    if (m_rgpDCompTargetClips[slot])
        hr = pVisual->SetClip(m_rgpDCompTargetClips[slot]);
    if (SUCCEEDED(hr))
        hr = InsertChildAndPropagate(this, pVisual, slot ? static_cast<UINT>(m_children.GetCount()) : 0);
    if (SUCCEEDED(hr))
        m_rgDCompTargets[slot].pVisual = pVisual;
    pVisual->Release();
    return hr;
}

// The target leaves the slot's visual (the kernel's visual outlives it), and the slot's visual leaves the node.
void CWindowNode::RemoveDCompTargetVisual(UINT slot)
{
    DCompTarget &target = m_rgDCompTargets[slot];
    if (target.pTarget)
        target.pVisual->RemoveChild(target.pTarget);
    if (target.pVisual)
        RemoveChildAndInvalidate(target.pVisual);
    target.pVisual = nullptr;
    target.pTarget = nullptr;
}

void CWindowNode::DetachDCompTarget(UINT slot)
{
    RemoveDCompTargetVisual(slot);
    CMilPathGeometryDuce *&pClip = m_rgpDCompTargetClips[slot];
    if (pClip)
        pClip->Release();
    pClip = nullptr;
    m_rgDCompTargets[slot].channel = 0;
    m_rgDCompTargets[slot].handle = 0;
    if (!HasPendingDCompTarget())
        RemovePendingTarget(this);
}

// PORT10: not in the original (CWindowNode.h). 10240's dwmredir counts the bottom target in the indices it gives
// (ConnectChild 0x180009C04), as it inserts the targets itself; ours does not know whether dwmcore has made it yet. An
// index past the other children puts the child last among them, below the topmost target.
UINT CWindowNode::GetChildIndex(UINT index) const
{
    UINT iFirst = m_rgDCompTargets[0].pVisual ? 1 : 0;
    UINT iEnd = static_cast<UINT>(m_children.GetCount()) - (m_rgDCompTargets[1].pVisual ? 1 : 0);
    index += iFirst;
    return index < iEnd ? index : iEnd;
}

// The slots' visuals over the client area, from the content's origin (10240's RefreshHwndTargetOffset); the targets at
// the client area's size, which the relative layout of the application's visuals follows (10240's WindowNode_SetBounds
// gives the node that size, and each target a relative size of 1).
void CWindowNode::PlaceDCompTargets()
{
    const CMilRectF rcClient = GetClientRectInNode();
    for (DCompTarget &target : m_rgDCompTargets)
    {
        if (target.pVisual)
            target.pVisual->SetOffset(rcClient.left, rcClient.top);
        if (target.pTarget)
            target.pTarget->SetSize(rcClient.right - rcClient.left, rcClient.bottom - rcClient.top);
    }
}

// PORT10: OpenDWM: the client area in the node's space (from the content's origin); no size when it has none.
CMilRectF CWindowNode::GetClientRectInNode() const
{
    const float left = static_cast<float>(m_rcClient.left - m_rcContent.left);
    const float top = static_cast<float>(m_rcClient.top - m_rcContent.top);
    const int width = m_rcClient.right - m_rcClient.left;
    const int height = m_rcClient.bottom - m_rcClient.top;
    return CMilRectF(left, top, left + static_cast<float>(width > 0 ? width : 0),
                     top + static_cast<float>(height > 0 ? height : 0));
}

// PORT10: not in the original (docs/dcomp-plan.md D2h). A clone of a node (dwmredir's GetClientNodeClone: udwm's window
// snapshots, which the minimize and close animations draw, and peek) shows its source's targets as 10240's dwmredir
// gives a clone them (CWindowContext::GetClientNodeClone 0x180007D90, CloneHwndTarget 0x180016C04): in each slot, a
// visual of its own, placed over the clone's client area (PlaceDCompTargets) with a copy of the source's clip as it is
// now, whose content draws the target (10240's CHwndBitmap::Draw, 10240 dwmcore 0x180006F90, is
// CDrawingContext::DrawVisual): what the application has under it at each frame. The clip is a copy: the source's
// changes in place (ProcessSetDCompTargetClip), and 10240's clone keeps the geometry its source had, as its dwmredir
// makes a new one for each change (RefreshHwndTargetClip 0x18000A4B0).
HRESULT CWindowNode::CopyDCompTargets(CMilSlaveHandleTable *pTable, const CWindowNode *pSource)
{
    HRESULT hr = S_OK;
    for (UINT slot = 0; slot < 2 && pSource != this; ++slot)
    {
        CMilVisual *pTarget = pSource->m_rgDCompTargets[slot].pTarget;
        if (!pTarget)
            continue;
        DetachDCompTarget(slot);
        const CMilPathGeometryDuce *pSourceClip = pSource->m_rgpDCompTargetClips[slot];
        if (pSourceClip)
        {
            CMilSlaveResource *pClip = nullptr;
            hr = CResourceFactory::Create(m_pComposition, pTable, TYPE_PATHGEOMETRY, &pClip);
            if (SUCCEEDED(hr))
            {
                m_rgpDCompTargetClips[slot] = static_cast<CMilPathGeometryDuce *>(pClip);
                MILCMD_PATHGEOMETRY cmd = {};
                cmd.type = MilCmdPathGeometry;
                cmd.fillRule = pSourceClip->m_fillRule;
                cmd.cbPathData = pSourceClip->m_cbPathData;
                hr = m_rgpDCompTargetClips[slot]->ProcessUpdate(pTable, &cmd, pSourceClip->m_pPathData, cmd.cbPathData);
            }
        }
        if (SUCCEEDED(hr))
            hr = InsertDCompTargetVisual(slot);
        CMilSlaveResource *pContent = nullptr;
        if (SUCCEEDED(hr))
            hr = CResourceFactory::Create(m_pComposition, pTable, TYPE_RENDERDATA, &pContent);
        if (SUCCEEDED(hr))
            hr = static_cast<CMilSlaveRenderData *>(pContent)->SetDrawVisual(pTarget);
        if (SUCCEEDED(hr))
            hr = m_rgDCompTargets[slot].pVisual->SetContent(pContent);
        if (pContent)
            pContent->Release();
        if (FAILED(hr))
        {
            DetachDCompTarget(slot);        // the visual and the clip, if they were made
            return TraceHR(hr, 40218);
        }
    }
    PlaceDCompTargets();
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// PORT10: OpenDWM's FlipEx content (docs/win10-plan.md §4, "Windowed DX content on 10240"). On 10240 a D3D9Ex FlipEx swap
// chain's buffers are a composition surface's (win32kbase CFlipExBuffer); win32k names it to the DWM (DxBindSwapChain),
// dwmredir hands it to the window node (WINDOWNODE_SETCOMPOSITIONSURFACE), and the node shows it where Windows 7's
// flip-model surface goes: stretched over the client area, within the DX clip dwmredir keeps for it. The surface's updates
// (DCompSurfaces, through the node's bitmap) redraw the node.

// 10240's CWindowNode::ProcessSetCompositionSurface (0x180106364): a composition-surface bitmap of the handle
// (CCompositionSurfaceManager::CreateCompositionSurfaceBitmap 0x1800F8638), queued (SetFlipExBitmap 0x180106CF4). Ours is
// a bitmap of the node's own, out of the handle table, or the one of the same surface the node kept (KeepFlipExSurface);
// the command owns the handle, which is closed here (the bitmap's surface keeps a copy). A handle that is no surface
// leaves the node as it was and the command succeeds: a failed command fails the frame (as Windows 7's flip-model surface
// did on 10240, docs/win10-plan.md §6, 2026-11-25). 0 unbinds (10240's does nothing for 0, which win32k does not send
// (guess)). The first binds and every failure are logged.
HRESULT CWindowNode::ProcessSetCompositionSurface(CMilSlaveHandleTable *pTable,
                                                  const MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE *pCmd)
{
    static UINT s_cLogged;
    HRESULT hr = S_OK;
    HANDLE hSurface = reinterpret_cast<HANDLE>(pCmd->hSurface);
    CMilCompositionSurfaceBitmapDuce *pBitmap = nullptr;    // a reference
    if (hSurface)
    {
        CMilSlaveResource *pResource = nullptr;
        hr = CResourceFactory::Create(m_pComposition, pTable, TYPE_COMPOSITIONSURFACEBITMAP, &pResource);
        pBitmap = static_cast<CMilCompositionSurfaceBitmapDuce *>(pResource);
        if (SUCCEEDED(hr))
        {
            MILCMD_COMPOSITIONSURFACEBITMAP cmd = {MilCmdCompositionSurfaceBitmap, 0, pCmd->hSurface, 0};
            hr = pBitmap->ProcessUpdate(pTable, &cmd);
        }
        CloseHandle(hSurface);
        if (SUCCEEDED(hr))
            pBitmap = KeepFlipExSurface(pBitmap);
    }
    if (SUCCEEDED(hr))
        SetFlipExSurface(pBitmap);
    else
        TraceHR(hr, 43004);
    if (FAILED(hr) || ++s_cLogged <= 100)
        PlatformLog::Write(L"flipex: node %08X: surface %I64X %s (0x%08X)",
                           static_cast<UINT>(reinterpret_cast<UINT_PTR>(this)), pCmd->hSurface,
                           FAILED(hr) ? L"not shown" : hSurface ? L"bound" : L"unbound", static_cast<UINT>(hr));
    if (pBitmap)
        pBitmap->Release();
    return S_OK;
}

// The bitmap the node kept of pBitmap's surface, or pBitmap, which the node keeps from now on in place of the oldest it
// kept. A reference to the result; pBitmap's reference is the callee's.
CMilCompositionSurfaceBitmapDuce *CWindowNode::KeepFlipExSurface(CMilCompositionSurfaceBitmapDuce *pBitmap)
{
    for (UINT i = 0; i < c_cFlipExRecent; ++i)
    {
        CMilCompositionSurfaceBitmapDuce *pKept = m_rgpFlipExRecent[i];
        if (pKept && pKept->m_pSurface == pBitmap->m_pSurface)
        {
            pKept->AddRef();
            pBitmap->Release();
            return pKept;
        }
    }
    CMilCompositionSurfaceBitmapDuce *&pOldest = m_rgpFlipExRecent[m_iFlipExRecent];
    if (pOldest)
        pOldest->Release();
    pBitmap->AddRef();
    pOldest = pBitmap;
    m_iFlipExRecent = (m_iFlipExRecent + 1) % c_cFlipExRecent;
    return pBitmap;
}

void CWindowNode::ReleaseFlipExRecent()
{
    for (UINT i = 0; i < c_cFlipExRecent; ++i)
    {
        if (m_rgpFlipExRecent[i])
            m_rgpFlipExRecent[i]->Release();
        m_rgpFlipExRecent[i] = nullptr;
    }
    m_iFlipExRecent = 0;
}

// pBitmap waits for its first buffer (GetContentBounds shows it then), in place of one that waited before it; the shown
// one again: none waits any more. nullptr: nothing is shown or kept any more.
void CWindowNode::SetFlipExSurface(CMilCompositionSurfaceBitmapDuce *pBitmap)
{
    if (!pBitmap)
    {
        UnRegisterNotifier(m_pPendingFlipExSurface);
        UnRegisterNotifier(m_pFlipExSurface);
        ReleaseFlipExRecent();
        NotifyOnChanged(NotificationEventArgs::None);
        return;
    }
    if (pBitmap == m_pPendingFlipExSurface)
        return;
    if (pBitmap == m_pFlipExSurface)
    {
        UnRegisterNotifier(m_pPendingFlipExSurface);
        return;
    }
    if (FAILED(RegisterNotifier(pBitmap)))
        return;
    UnRegisterNotifier(m_pPendingFlipExSurface);
    m_pPendingFlipExSurface = pBitmap;
    NotifyOnChanged(NotificationEventArgs::None);
}

bool CWindowNode::IsFlipExShown() const
{
    return m_pFlipExSurface && m_pFlipExSurface->GetBitmapNoRef();
}

// Where RenderContent draws Windows 7's flip-model surface: stretched over the client area (with linear interpolation
// when the sizes differ), within the DX clip.
HRESULT CWindowNode::RenderFlipExSurface(CDrawingContext *pContext)
{
    HRESULT hr = S_OK;
    bool fPushed = false;
    const CMilRectF rcClient = GetClientRectInNode();
    const CMilRectF rcSurface = m_pFlipExSurface->GetBounds();
    pContext->ApplyRenderState();
    if (rcClient.right - rcClient.left != rcSurface.right - rcSurface.left ||
        rcClient.bottom - rcClient.top != rcSurface.bottom - rcSurface.top)
    {
        MilRenderOptions options = {};
        options.fields = 16;
        options.interpolationMode = static_cast<MilBitmapInterpolationMode::Enum>(1);
        IFC(pContext->PushRenderOptions(&options), 43005);
        fPushed = true;
    }
    IFC(m_pFlipExSurface->Draw(pContext, &rcClient, GetDxClipShape()), 43006);
Cleanup:
    if (fPushed)
        pContext->PopRenderOptions();
    return hr;
}
