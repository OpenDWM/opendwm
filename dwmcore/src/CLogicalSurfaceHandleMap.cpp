// docs/CLogicalSurfaceHandleMap.md.

#include "CLogicalSurfaceHandleMap.h"
#include "CMilGdiSpriteBitmap.h"

static CMilGdiSpriteBitmap *SpriteFromLink(LIST_ENTRY *pLink)
{
    return CONTAINING_RECORD(pLink, CMilGdiSpriteBitmap, m_dxSharedLink);
}

// Inlined in the CComposition constructor.
CLogicalSurfaceHandleMap::CLogicalSurfaceHandleMap()
{
    CGenericTableMap<UINT64, LSEENTRY>::Initialize(&m_table);
    m_dxSharedList.Flink = &m_dxSharedList;
    m_dxSharedList.Blink = &m_dxSharedList;
}

// 0x7FF4E0B4F18 CLogicalSurfaceHandleMap::FindGdiSpriteBitmap
void CLogicalSurfaceHandleMap::FindGdiSpriteBitmap(UINT64 handle, CMilGdiSpriteBitmap **ppSprite)
{
    UINT64 key = handle;
    LSEENTRY *pEntry = static_cast<LSEENTRY *>(RtlLookupElementGenericTable(&m_table, &key));
    *ppSprite = pEntry ? pEntry->pSprite : nullptr;
}

// 0x7FF4E0E28C0 CLogicalSurfaceHandleMap::CreateLogicalSurfaceEntry
// A handle already in the table keeps its record and gets the new sprite.
HRESULT CLogicalSurfaceHandleMap::CreateLogicalSurfaceEntry(UINT64 handle, CMilGdiSpriteBitmap *pSprite)
{
    LSEENTRY entry = {handle, pSprite};
    LSEENTRY *pEntry = static_cast<LSEENTRY *>(RtlInsertElementGenericTable(&m_table, &entry, sizeof(entry), nullptr));
    if (!pEntry)
    {
        DoStackCapture(E_OUTOFMEMORY, 70);
        return E_OUTOFMEMORY;
    }
    pEntry->pSprite = pSprite;
    return S_OK;
}

// 0x7FF4E0F0AD4 CLogicalSurfaceHandleMap::RemoveLogicalSurfaceEntry
void CLogicalSurfaceHandleMap::RemoveLogicalSurfaceEntry(CMilGdiSpriteBitmap *pSprite, UINT64 handle)
{
    UINT64 key = handle;
    LSEENTRY *pEntry = static_cast<LSEENTRY *>(RtlLookupElementGenericTable(&m_table, &key));
    if (pEntry && pEntry->pSprite == pSprite)
        RtlDeleteElementGenericTable(&m_table, pEntry);
}

// 0x7FF4E0FA4F0 CLogicalSurfaceHandleMap::RecreateTexturesForDeviceBitmaps
HRESULT CLogicalSurfaceHandleMap::RecreateTexturesForDeviceBitmaps()
{
    HRESULT hr = S_OK;
    for (LIST_ENTRY *pLink = m_dxSharedList.Flink; pLink != &m_dxSharedList;)
    {
        CMilGdiSpriteBitmap *pSprite = SpriteFromLink(pLink);
        pLink = pLink->Flink;
        if (!(pSprite->m_spriteFlags & CMilGdiSpriteBitmap::FlagSuperseded))
        {
            hr = pSprite->RecreateTextures();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 221);
                return hr;
            }
        }
    }
    return hr;
}

// 0x7FF4E0FCB5C CLogicalSurfaceHandleMap::EnsureTextures
HRESULT CLogicalSurfaceHandleMap::EnsureTextures()
{
    HRESULT hr = S_OK;
    IMilRedirectedGDISurface *pSurface = nullptr;
    for (LIST_ENTRY *pLink = m_dxSharedList.Flink; pLink != &m_dxSharedList;)
    {
        CMilGdiSpriteBitmap *pSprite = SpriteFromLink(pLink);
        pLink = pLink->Flink;
        if ((pSprite->m_fTexturesEnsured && !pSprite->ExternallyDeviceResourceReleased()) ||
            (pSprite->m_spriteFlags & CMilGdiSpriteBitmap::FlagSuperseded))
            continue;

        if (pSprite->HasValidDeviceBitmapObject(&pSurface))
        {
            hr = pSprite->EnsureTextures(pSurface, static_cast<DXGIFunctionContext::Enum>(12));
            if (FAILED(hr))
            {
                DoStackCapture(hr, 175);
                break;
            }
            if (pSurface)
            {
                pSurface->Release();
                pSurface = nullptr;
            }
        }
        else
        {
            hr = pSprite->RecreateTextures();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 180);
                break;
            }
        }

        hr = pSprite->ForceDirty(static_cast<DXGIFunctionContext::Enum>(15));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 187);
            break;
        }
    }
    if (pSurface)
        pSurface->Release();
    return hr;
}

// 0x7FF4E141D0C CLogicalSurfaceHandleMap::CreateDxSharedEntry
HRESULT CLogicalSurfaceHandleMap::CreateDxSharedEntry(CMilGdiSpriteBitmap *pSprite)
{
    LIST_ENTRY *pLink = &pSprite->m_dxSharedLink;
    LIST_ENTRY *pLast = m_dxSharedList.Blink;
    pLink->Blink = pLast;
    pLink->Flink = &m_dxSharedList;
    pLast->Flink = pLink;
    m_dxSharedList.Blink = pLink;
    return S_OK;
}

// 0x7FF4E141D34 CLogicalSurfaceHandleMap::RemoveDxSharedEntry
void CLogicalSurfaceHandleMap::RemoveDxSharedEntry(CMilGdiSpriteBitmap *pSprite)
{
    LIST_ENTRY *pPrev = pSprite->m_dxSharedLink.Blink;
    LIST_ENTRY *pNext = pSprite->m_dxSharedLink.Flink;
    pPrev->Flink = pNext;
    pNext->Blink = pPrev;
}

// 0x7FF4E141D50 CLogicalSurfaceHandleMap::FindGdiSpriteBitmapFromDxShared
// Newest first.
void CLogicalSurfaceHandleMap::FindGdiSpriteBitmapFromDxShared(UINT64 hShared, CMilGdiSpriteBitmap **ppSprite)
{
    *ppSprite = nullptr;
    for (LIST_ENTRY *pLink = m_dxSharedList.Blink; pLink != &m_dxSharedList; pLink = pLink->Blink)
    {
        CMilGdiSpriteBitmap *pSprite = SpriteFromLink(pLink);
        for (UINT i = 0; i < pSprite->m_cShared; i++)
        {
            if (pSprite->m_rgShared[i] == hShared)
            {
                *ppSprite = pSprite;
                return;
            }
        }
    }
}
