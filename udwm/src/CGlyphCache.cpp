#include "CGlyphCache.h"
#include "CGlyphBitmapHolder.h"
#include "Globals.h"

// The block that precedes the glyph bits in opcode 82 (40 bytes). The binary leaves the first 8 bytes
// uninitialized; they are zeroed here.
struct MILGLYPHBITMAP_METRICS
{
    UINT Reserved0[2];
    UINT Reserved8;
    int OffsetY;            // +0x0C -(vertical centring offset)
    UINT Reserved10[3];
    UINT InkWidth;          // +0x1C in 6x subpixels
    UINT InkHeight;         // +0x20
    UINT Stride;            // +0x24
};
static_assert(sizeof(MILGLYPHBITMAP_METRICS) == 40, "MILGLYPHBITMAP_METRICS");

// 0x7FF72FB9830 CGlyphCache::CGlyphCache
CGlyphCache::CGlyphCache(MIL_CHANNEL__ *pChannel)
    : m_pChannel(pChannel)
{
}

// 0x7FF72FC067C CGlyphCache::~CGlyphCache
CGlyphCache::~CGlyphCache()
{
    if (m_pChannel && m_hCache)
        MilResource_ReleaseOnChannel(m_pChannel, m_hCache, nullptr);
}

// 0x7FF72FB978C CGlyphCache::Init
HRESULT CGlyphCache::Init()
{
    HRESULT hr = m_gen.Init();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x3E);
        return hr;
    }

    hr = MilResource_CreateOrAddRefOnChannel(m_pChannel, TYPE_GLYPHCACHE, &m_hCache);
    if (FAILED(hr))
        MilTrace(hr, 0x40);
    return hr;
}

// 0x7FF72FB34E0 CGlyphCache::AllocateFaceHandle
// The first free slot, or a new one at the end.
HRESULT CGlyphCache::AllocateFaceHandle(UINT *pFace)
{
    UINT count = m_faces.GetCount();
    UINT face;
    for (face = 0; face < count; ++face)
    {
        if (!m_faces[face])
        {
            *pFace = face;
            return S_OK;
        }
    }

    if (count == c_cMaxFaces)
    {
        MilTrace(E_OUTOFMEMORY, 0xA3);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = m_faces.Add(0);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xBB);
        MilTrace(hr, 0xA6);
        return hr;
    }

    *pFace = face;
    return hr;
}

// 0x7FF72FB386C CGlyphCache::CreateRealization
HRESULT CGlyphCache::CreateRealization(const WCHAR *pszText, const LOGFONTW &lf, SIZE *pSize, UINT *pFace,
                                       bool fRTL)
{
    UINT face = 0;
    HRESULT hr = AllocateFaceHandle(&face);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x60);
        return hr;
    }

    hr = m_gen.SetFont(lf);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x62);
        return hr;
    }

    hr = UpdateCache(face, pszText, pSize, fRTL);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x64);
        return hr;
    }

    m_faces[face] = 1;
    *pFace = face;
    return hr;
}

// 0x7FF72FB3920 CGlyphCache::UpdateCache
// Opcode 82 payload: the metrics block, the 1bpp bits (stride * rows), then a WORD 0.
HRESULT CGlyphCache::UpdateCache(UINT face, const WCHAR *pszText, SIZE *pSize, bool fRTL)
{
    CGlyphBitmapHolder holder(m_gen);
    MILCMD_GLYPHCACHE_BITMAPS cmd = { MilCmdGlyphCacheAddBitmaps, m_hCache, face, 1 };

    HRESULT hr = holder.MakeBitmap(pszText, pSize, fRTL);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xD2);
        return hr;
    }

    UINT cbBits = holder.m_cyInk * holder.m_cbStride;
    hr = MilChannel_BeginCommand(m_pChannel, &cmd, sizeof(cmd), sizeof(MILGLYPHBITMAP_METRICS) + cbBits + 2);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xDA);
        return hr;
    }

    MILGLYPHBITMAP_METRICS metrics = {};
    metrics.OffsetY = -(int)(short)holder.m_yOffset;
    metrics.InkWidth = (WORD)holder.m_cxInk;
    metrics.InkHeight = (WORD)holder.m_cyInk;
    metrics.Stride = (WORD)holder.m_cbStride;
    MilChannel_AppendCommandData(m_pChannel, &metrics, sizeof(metrics));
    MilChannel_AppendCommandData(m_pChannel, holder.m_pBits, cbBits);
    WORD terminator = 0;
    MilChannel_AppendCommandData(m_pChannel, &terminator, sizeof(terminator));
    MilChannel_EndCommand(m_pChannel);
    return hr;
}

// 0x7FF72FA8E18 CGlyphCache::RemoveGlyphBitmaps
HRESULT CGlyphCache::RemoveGlyphBitmaps(UINT face)
{
    MILCMD_GLYPHCACHE_BITMAPS cmd = { MilCmdGlyphCacheRemoveBitmaps, m_hCache, face, 1 };
    HRESULT hr = MilChannel_BeginCommand(m_pChannel, &cmd, sizeof(cmd), sizeof(WORD));
    if (FAILED(hr))
    {
        MilTrace(hr, 0x118);
        return hr;
    }

    WORD terminator = 0;
    MilChannel_AppendCommandData(m_pChannel, &terminator, sizeof(terminator));
    MilChannel_EndCommand(m_pChannel);
    return hr;
}

// 0x7FF72FA8DD4 CGlyphCache::DestroyRealization
HRESULT CGlyphCache::DestroyRealization(UINT face)
{
    HRESULT hr = RemoveGlyphBitmaps(face);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x82);
        return hr;
    }
    m_faces[face] = 0;
    return hr;
}
