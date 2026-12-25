#pragma once

#include "CGlyphGen.h"
#include "DynArrayImpl.h"
#include "milcore.h"

// docs/CGlyphCache.md: the process-wide glyph cache. Each realization (a string in a font) is rasterized and
// stored in dwmcore's glyph cache resource under a face handle.
class CGlyphCache
{
public:
    explicit CGlyphCache(MIL_CHANNEL__ *pChannel);
    ~CGlyphCache();

    HRESULT Init();
    HRESULT CreateRealization(const WCHAR *pszText, const LOGFONTW &lf, SIZE *pSize, UINT *pFace, bool fRTL);
    HRESULT DestroyRealization(UINT face);

    HMIL_RESOURCE GetHandle() const { return m_hCache; }

    // Face handles run from 0 to c_cMaxFaces - 1; CText uses c_cMaxFaces as "no face".
    static const UINT c_cMaxFaces = 0x100000;

private:
    HRESULT AllocateFaceHandle(UINT *pFace);
    HRESULT UpdateCache(UINT face, const WCHAR *pszText, SIZE *pSize, bool fRTL);
    HRESULT RemoveGlyphBitmaps(UINT face);

    MIL_CHANNEL__ *m_pChannel;  // +0x00
    DynArray<BYTE> m_faces;     // +0x08 1 = in use
    CGlyphGen m_gen;            // +0x28
    HMIL_RESOURCE m_hCache;     // +0xA0 TYPE_GLYPHCACHE
};
static_assert(sizeof(CGlyphCache) == 0xA8, "CGlyphCache layout");
