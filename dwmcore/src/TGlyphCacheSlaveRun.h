#pragma once

// docs/TGlyphCacheSlaveRun.md: the glyph bitmaps of one face, a radix tree over the 16-bit glyph index with 16 children
// per level (bits 12-15, 8-11, 4-7, 0-3). A level counts its children and frees itself when the count drops to 0. Every
// node is 136 bytes (16 pointers and the count) and allocated zeroed.

#include "CGlyphRunMaker.h"
#include "Instrumentation.h"

// The last level: 16 copies of glyph bitmaps (GpFree'd).
struct CGlyphCacheSlaveRun16
{
    MILGLYPHBITMAP *m_rgpBitmaps[16];   // +0x00
    UINT m_cBitmaps;                    // +0x80

    void Destroy()
    {
        for (int i = 15; i >= 0; i--)
            GpFree(m_rgpBitmaps[i]);
    }
};
static_assert(offsetof(CGlyphCacheSlaveRun16, m_cBitmaps) == 0x80, "CGlyphCacheSlaveRun16 layout");

// A level of IndexBits bits of the glyph index (16, 12 or 8): the top 4 bits choose the child.
template <UINT IndexBits, class TChild>
class TGlyphCacheSlaveRun
{
public:
    // The child of its lower bits (an allocated node).
    static const UINT c_cChildBits = IndexBits - 4;

    HRESULT SetBitmap(UINT index, const MILGLYPHBITMAP *pBitmap);
    void Destroy();

    TChild *m_rgpChildren[16];          // +0x00
    UINT m_cChildren;                   // +0x80
};

typedef TGlyphCacheSlaveRun<8, CGlyphCacheSlaveRun16> CGlyphCacheSlaveRun256;
typedef TGlyphCacheSlaveRun<12, CGlyphCacheSlaveRun256> CGlyphCacheSlaveRun4096;
static_assert(sizeof(CGlyphCacheSlaveRun256) == 0x88 && sizeof(CGlyphCacheSlaveRun4096) == 0x88,
              "TGlyphCacheSlaveRun layout");

// A face (CMilSlaveGlyphCache's entries, 152 bytes): the top level and the face's flags and signature.
struct CMilGlyphCacheFace : public TGlyphCacheSlaveRun<16, CGlyphCacheSlaveRun4096>
{
    WORD m_flags;                       // +0x88 copied into GLYPH_BITMAP_REQUEST.faceFlags
    UINT64 m_signature;                 // +0x90 unique per face (the cache's creation counter)
};
static_assert(offsetof(CMilGlyphCacheFace, m_flags) == 0x88, "CMilGlyphCacheFace layout");
static_assert(sizeof(CMilGlyphCacheFace) == 0x98, "CMilGlyphCacheFace layout");

// 0x7FF4E0F1A70 TGlyphCacheSlaveRun<12,CGlyphCacheSlaveRun256>::~TGlyphCacheSlaveRun<12,CGlyphCacheSlaveRun256>
// (the destructor of every level: the children, last first)
template <UINT IndexBits, class TChild>
void TGlyphCacheSlaveRun<IndexBits, TChild>::Destroy()
{
    for (int i = 15; i >= 0; i--)
    {
        TChild *pChild = m_rgpChildren[i];
        if (pChild)
        {
            pChild->Destroy();
            WPF::g_pProcessHeap->Free(pChild);
        }
    }
}

// 0x7FF4E0F17C0 TGlyphCacheSlaveRun<16,CGlyphCacheSlaveRun4096>::SetBitmap
// 0x7FF4E0F1880 TGlyphCacheSlaveRun<12,CGlyphCacheSlaveRun256>::SetBitmap
// Stores (or with NULL removes) the bitmap of the glyph; a child left empty is freed.
template <UINT IndexBits, class TChild>
HRESULT TGlyphCacheSlaveRun<IndexBits, TChild>::SetBitmap(UINT index, const MILGLYPHBITMAP *pBitmap)
{
    UINT i = index >> c_cChildBits;
    if (!m_rgpChildren[i])
    {
        m_rgpChildren[i] = static_cast<TChild *>(WPF::g_pProcessHeap->AllocClear(sizeof(TChild)));
        if (!m_rgpChildren[i])
        {
            DoStackCapture(E_OUTOFMEMORY, 186);
            return E_OUTOFMEMORY;
        }
        m_cChildren++;
    }

    HRESULT hr = m_rgpChildren[i]->SetBitmap(index & ((1u << c_cChildBits) - 1), pBitmap);
    if (SUCCEEDED(hr))
    {
        TChild *pChild = m_rgpChildren[i];
        if (!pChild->m_cChildren)
        {
            pChild->Destroy();
            WPF::g_pProcessHeap->Free(pChild);
            m_rgpChildren[i] = nullptr;
            m_cChildren--;
        }
    }
    return hr;
}

// 0x7FF4E0F1930 TGlyphCacheSlaveRun<8,CGlyphCacheSlaveRun16>::SetBitmap
// The level above the bitmaps: copies the bitmap (40-byte header and height * stride bytes) into its slot.
template <>
inline HRESULT TGlyphCacheSlaveRun<8, CGlyphCacheSlaveRun16>::SetBitmap(UINT index, const MILGLYPHBITMAP *pBitmap)
{
    HRESULT hr = S_OK;
    UINT i = (index & 0xFF) >> 4;
    if (!m_rgpChildren[i])
    {
        m_rgpChildren[i] = static_cast<CGlyphCacheSlaveRun16 *>(WPF::g_pProcessHeap->AllocClear(sizeof(CGlyphCacheSlaveRun16)));
        if (!m_rgpChildren[i])
        {
            DoStackCapture(E_OUTOFMEMORY, 186);
            return E_OUTOFMEMORY;
        }
        m_cChildren++;
    }

    CGlyphCacheSlaveRun16 *pRun = m_rgpChildren[i];
    UINT slot = index & 0xF;
    MILGLYPHBITMAP *pCopy = nullptr;
    if (pBitmap)
    {
        SIZE_T cb = pBitmap->height * pBitmap->stride + 40;
        pCopy = static_cast<MILGLYPHBITMAP *>(WPF::g_pProcessHeap->Alloc(cb));
        if (!pCopy)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 99);
        }
        else
        {
            memcpy(pCopy, pBitmap, cb);
        }
    }
    if (SUCCEEDED(hr))
    {
        if (pRun->m_rgpBitmaps[slot])
        {
            WPF::g_pProcessHeap->Free(pRun->m_rgpBitmaps[slot]);
            pRun->m_cBitmaps--;
        }
        pRun->m_rgpBitmaps[slot] = pCopy;
        if (pCopy)
            pRun->m_cBitmaps++;

        if (!pRun->m_cBitmaps)
        {
            pRun->Destroy();
            WPF::g_pProcessHeap->Free(pRun);
            m_rgpChildren[i] = nullptr;
            m_cChildren--;
        }
    }
    return hr;
}
