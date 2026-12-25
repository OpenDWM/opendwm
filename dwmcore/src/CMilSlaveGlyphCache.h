#pragma once

// docs/CMilSlaveGlyphCache.md: the glyph bitmaps udwm rasterizes, by face and glyph index (opcodes 82 and 83). Glyph
// runs read them at render time (GetBitmaps).

#include "CMilSlaveResource.h"
#include "TGlyphCacheSlaveRun.h"

class CMilSlaveGlyphCache : public CMilSlaveResource
{
public:
    explicit CMilSlaveGlyphCache(CComposition *pComposition);
    ~CMilSlaveGlyphCache() override;

    // Vtable 0x7FF4E176C30.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30

    HRESULT ProcessAddBitmaps(CMilSlaveHandleTable *pTable, const MILCMD_GLYPHCACHE_ADDBITMAPS *pCmd,
                              const void *pvData, UINT cbData);
    HRESULT ProcessRemoveBitmaps(CMilSlaveHandleTable *pTable, const MILCMD_GLYPHCACHE_REMOVEBITMAPS *pCmd,
                                 const void *pvData, UINT cbData);
    HRESULT GetBitmaps(GLYPH_BITMAP_REQUEST *pRequest);
    UINT GetFaceFlags(UINT faceIndex);
    UINT64 GetFaceSignature(UINT faceIndex);
    void Reset();

private:
    HRESULT CreateFace(UINT faceIndex, WORD flags);
    CMilGlyphCacheFace *GetFace(UINT faceIndex) const
    {
        return faceIndex < m_faces.GetCount() ? m_faces[faceIndex] : nullptr;
    }
    static void DestroyFace(CMilGlyphCacheFace *pFace)
    {
        pFace->Destroy();
        WPF::g_pProcessHeap->Free(pFace);
    }

public:
    DynArray<CMilGlyphCacheFace *, 0> m_faces;      // +0x20 by face index; inline storage for 10
    CMilGlyphCacheFace *m_rgpInlineFaces[10];       // +0x40
    UINT64 m_cFacesCreated;                         // +0x90 the faces' signatures
};
static_assert(offsetof(CMilSlaveGlyphCache, m_faces) == 0x20, "CMilSlaveGlyphCache layout");
static_assert(offsetof(CMilSlaveGlyphCache, m_cFacesCreated) == 0x90, "CMilSlaveGlyphCache layout");
static_assert(sizeof(CMilSlaveGlyphCache) == 0x98, "CMilSlaveGlyphCache layout");
