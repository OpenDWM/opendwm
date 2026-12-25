// docs/CMilSlaveGlyphCache.md

#include "CMilSlaveGlyphCache.h"
#include "CMilSlaveHandleTable.h"

// (the factory's leaf for type 0x11)
CMilSlaveGlyphCache::CMilSlaveGlyphCache(CComposition *pComposition) : m_faces(m_rgpInlineFaces, 10)
{
    UNREFERENCED_PARAMETER(pComposition);
}

// 0x7FF4E119110 CMilSlaveGlyphCache::~CMilSlaveGlyphCache
CMilSlaveGlyphCache::~CMilSlaveGlyphCache()
{
    Reset();
}

// 0x7FF4E0F1550 CMilSlaveGlyphCache::IsOfType
bool CMilSlaveGlyphCache::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_GLYPHCACHE;
}

// 0x7FF4E119144 CMilSlaveGlyphCache::Reset
void CMilSlaveGlyphCache::Reset()
{
    for (UINT i = 0; i < m_faces.GetCount(); i++)
    {
        if (m_faces[i])
        {
            DestroyFace(m_faces[i]);
            m_faces[i] = nullptr;
        }
    }
    m_faces.SetCount(0);
}

// 0x7FF4E0D50B0 CMilSlaveGlyphCache::GetFaceFlags
UINT CMilSlaveGlyphCache::GetFaceFlags(UINT faceIndex)
{
    CMilGlyphCacheFace *pFace = GetFace(faceIndex);
    return pFace ? pFace->m_flags : 0;
}

// 0x7FF4E0D5260 CMilSlaveGlyphCache::GetFaceSignature
UINT64 CMilSlaveGlyphCache::GetFaceSignature(UINT faceIndex)
{
    CMilGlyphCacheFace *pFace = GetFace(faceIndex);
    return pFace ? pFace->m_signature : 0;
}

// 0x7FF4E0F3960 CMilSlaveGlyphCache::CreateFace
// The face index is at most the face count (ProcessAddBitmaps checks it): the list grows by one slot at most.
HRESULT CMilSlaveGlyphCache::CreateFace(UINT faceIndex, WORD flags)
{
    HRESULT hr = S_OK;
    CMilGlyphCacheFace *pFace = static_cast<CMilGlyphCacheFace *>(WPF::g_pProcessHeap->AllocClear(sizeof(CMilGlyphCacheFace)));
    if (!pFace)
    {
        DoStackCapture(E_OUTOFMEMORY, 549);
        return E_OUTOFMEMORY;
    }
    pFace->m_signature = ++m_cFacesCreated;
    pFace->m_flags = flags;

    if (faceIndex >= m_faces.GetCount())
    {
        hr = m_faces.Add(nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 555);
            DestroyFace(pFace);
            return hr;
        }
    }
    m_faces[faceIndex] = pFace;
    return hr;
}

// 0x7FF4E0F3808 CMilSlaveGlyphCache::ProcessAddBitmaps
// The records must fit in the data, each with a stride that covers its width; then the glyph indices.
HRESULT CMilSlaveGlyphCache::ProcessAddBitmaps(CMilSlaveHandleTable *pTable, const MILCMD_GLYPHCACHE_ADDBITMAPS *pCmd,
                                               const void *pvData, UINT cbData)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr = S_OK;
    UINT cGlyphs = pCmd->cGlyphs;
    UINT faceIndex = pCmd->faceIndex;
    const BYTE *pbEnd = static_cast<const BYTE *>(pvData) + cbData;
    const BYTE *pbRecords = static_cast<const BYTE *>(pvData);
    const BYTE *pb = pbRecords;

    if (cGlyphs > 0xFFFF)
        IFCFAIL(UCEERR_MALFORMEDPACKET, 353);
    if (faceIndex >= 0x10000 || faceIndex > m_faces.GetCount())
        IFCFAIL(UCEERR_MALFORMEDPACKET, 363);

    if (!GetFace(faceIndex))
    {
        hr = CreateFace(faceIndex, 0);
        if (FAILED(hr))
            return hr;
    }

    {
        CMilGlyphCacheFace *pFace = m_faces[faceIndex];
        WORD cRecords = static_cast<WORD>(cGlyphs);

        for (UINT i = 0; i < cRecords; i++)
        {
            const MILGLYPHBITMAP *pRecord = reinterpret_cast<const MILGLYPHBITMAP *>(pb);
            if (pb >= pb + 40 || pb + 40 > pbEnd)
                IFCFAIL(UCEERR_MALFORMEDPACKET, 383);
            const BYTE *pbNext = pb + (pRecord->stride * pRecord->height + 40);
            if (pb >= pbNext || pbNext > pbEnd || (pRecord->width + 7) >> 3 > pRecord->stride)
                IFCFAIL(UCEERR_MALFORMEDPACKET, 390);
            pb = pbNext;
        }

        const WORD *pIndices = reinterpret_cast<const WORD *>(pb);
        if (pb >= reinterpret_cast<const BYTE *>(pIndices + cRecords) ||
            reinterpret_cast<const BYTE *>(pIndices + cRecords) > pbEnd)
        {
            IFCFAIL(UCEERR_MALFORMEDPACKET, 399);
        }

        const BYTE *pbRecord = pbRecords;
        for (UINT i = 0; i < cRecords; i++)
        {
            const MILGLYPHBITMAP *pRecord = reinterpret_cast<const MILGLYPHBITMAP *>(pbRecord);
            hr = pFace->SetBitmap(pIndices[i], pRecord);
            if (FAILED(hr))
                break;
            pbRecord += pRecord->height * pRecord->stride + 40;
        }
    }

Cleanup:
    return hr;
}

// 0x7FF4E0F1CC0 CMilSlaveGlyphCache::ProcessRemoveBitmaps
// A face left without glyphs goes.
HRESULT CMilSlaveGlyphCache::ProcessRemoveBitmaps(CMilSlaveHandleTable *pTable,
                                                  const MILCMD_GLYPHCACHE_REMOVEBITMAPS *pCmd, const void *pvData,
                                                  UINT cbData)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr = S_OK;
    UINT cGlyphs = pCmd->cGlyphs;
    UINT faceIndex = pCmd->faceIndex;
    const WORD *pIndices = static_cast<const WORD *>(pvData);
    CMilGlyphCacheFace *pFace = GetFace(faceIndex);

    if (!pFace)
        IFCFAIL(UCEERR_MALFORMEDPACKET, 452);
    if (reinterpret_cast<const BYTE *>(pIndices) >= reinterpret_cast<const BYTE *>(pIndices + cGlyphs) ||
        reinterpret_cast<const BYTE *>(pIndices + cGlyphs) > static_cast<const BYTE *>(pvData) + cbData)
    {
        IFCFAIL(UCEERR_MALFORMEDPACKET, 461);
    }

    for (UINT i = 0; i < cGlyphs; i++)
    {
        hr = pFace->SetBitmap(pIndices[i], nullptr);
        if (FAILED(hr))
            return hr;
    }
    if (!pFace->m_cChildren)
    {
        DestroyFace(pFace);
        m_faces[faceIndex] = nullptr;
    }

Cleanup:
    return hr;
}

// 0x7FF4E0F2250 CMilSlaveGlyphCache::GetBitmaps
// The bitmaps of the request's glyphs; a missing face or glyph fails the request.
HRESULT CMilSlaveGlyphCache::GetBitmaps(GLYPH_BITMAP_REQUEST *pRequest)
{
    HRESULT hr = S_OK;
    CMilGlyphCacheFace *pFace = GetFace(pRequest->faceIndex);
    if (!pFace)
        IFCFAIL(MILERR_GLYPHBITMAPMISSED, 507);

    {
        UINT cGlyphs = pRequest->glyphCount;
        const MILGLYPHBITMAP **ppBitmaps = pRequest->ppBitmaps;
        const WORD *pIndices = pRequest->pGlyphIndices;
        pRequest->faceFlags = pFace->m_flags;
        for (UINT i = 0; i < cGlyphs; i++)
        {
            WORD glyph = pIndices[i];
            const MILGLYPHBITMAP *pBitmap = nullptr;
            CGlyphCacheSlaveRun4096 *pRun4096 = pFace->m_rgpChildren[glyph >> 12];
            if (pRun4096)
            {
                CGlyphCacheSlaveRun256 *pRun256 = pRun4096->m_rgpChildren[(glyph & 0xFFF) >> 8];
                if (pRun256)
                {
                    CGlyphCacheSlaveRun16 *pRun16 = pRun256->m_rgpChildren[(glyph & 0xFF) >> 4];
                    if (pRun16)
                        pBitmap = pRun16->m_rgpBitmaps[glyph & 0xF];
                }
            }
            if (!pBitmap)
                IFCFAIL(MILERR_GLYPHBITMAPMISSED, 520);
            ppBitmaps[i] = pBitmap;
        }
    }

Cleanup:
    return hr;
}
