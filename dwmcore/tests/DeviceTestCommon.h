#pragma once

// Shared helpers of the tests that draw: the shader blobs (from the built dwmcore.dll's resources, which the test
// executable does not have), and a CD3DDeviceLevel1 on a WARP device (no outputs, so it works on any machine).

#include "Test.h"
#include "Startup.h"
#include "CD3DDeviceLevel1.h"
#include "CDXGIEnumeration.h"
#include "CDXGIAdapterLimited.h"
#include "CD3DRegistryDatabase.h"
#include "CHwTVertexBuffer.h"
#include "CHwBitmapColorSource.h"
#include <d3d10_1.h>

// The access the device tests need to private members (friend of the D3D classes).
struct DeviceTestAccess
{
    static void SetSurfaceToClippingMatrix(CD3DDeviceLevel1 *p, const MilPointAndSizeL *prc)
    {
        p->SetSurfaceToClippingMatrix(prc);
    }
    static CD3DResource *FindLRU(CD3DResourceManager *p) { return p->FindLRUResourceInAPreviousFrame(); }
    static CD3DResource *FindMRU(CD3DResourceManager *p) { return p->FindMRUResourceInCurrentFrame(); }
    template <class TVertex>
    static CHwTVertexMappings<TVertex> &Map(typename CHwTVertexBuffer<TVertex>::Builder *p) { return p->m_map; }
    template <class TVertex>
    static auto &TriList(CHwTVertexBuffer<TVertex> *p) { return p->m_rgVerticesTriList; }
    template <class TVertex>
    static auto &TriStrip(CHwTVertexBuffer<TVertex> *p) { return p->m_rgVerticesTriStrip; }
    template <class TVertex>
    static auto &LineList(CHwTVertexBuffer<TVertex> *p) { return p->m_rgVerticesLineList; }
    static void TransferUIntIndicesAsWords(const UINT *pIn, WORD *pOut, UINT c)
    {
        CHwVertexBuffer::Builder::TransferUIntIndicesAsWords(pIn, pOut, c);
    }
    // Gives the fields the constructors leave uninitialized (and the padding) the same bytes on both builders.
    template <class TVertex>
    static void ClearUninitialized(typename CHwTVertexBuffer<TVertex>::Builder *p)
    {
        memset(&p->m_map.m_colorStatic, 0, sizeof(p->m_map.m_colorStatic));
        memset(p->m_map.m_rgmatPointToUV, 0, sizeof(p->m_map.m_rgmatPointToUV));
        memset(p->m_map.m_rgSubrect, 0, sizeof(p->m_map.m_rgSubrect));
        memset(&p->m_vStatic, 0, sizeof(p->m_vStatic));
        memset(&p->m_rcOutsideBounds, 0, sizeof(p->m_rcOutsideBounds));
        ClearPadding<TVertex>((BYTE *)p);
    }
    template <class TVertex>
    static void ClearPadding(BYTE *pb)
    {
        typedef typename CHwTVertexBuffer<TVertex>::Builder B;
        auto zero = [pb](size_t from, size_t to) { memset(pb + from, 0, to - from); };
        zero(offsetof(B, m_cPrecomputedTriListVertices) + 4, offsetof(B, m_rguPrecomputedTriListIndices));
        zero(offsetof(B, m_map) + offsetof(CHwTVertexMappings<TVertex>, m_fAnyWaffling) + 1, offsetof(B, m_vStatic));
        zero(offsetof(B, m_fNeedInsideGeometry) + 1, offsetof(B, m_rcOutsideBounds));
        zero(offsetof(B, m_rLastTrapezoidRight) + 4, sizeof(B));
    }
    template <class TVertex>
    static UINT StripCount(CHwTVertexBuffer<TVertex> *p) { return p->m_rgVerticesTriStrip.GetCount(); }
    // A bitmap realization bound to its bitmap with no sampling bounds, no colour key and no reusable sources.
    static HRESULT SetBitmapAndContext(CHwBitmapColorSource *p, IMILBitmapSource *pBitmap,
                                       const CHwBitmapColorSource::RealizationParameters &params,
                                       const BitmapToXSpaceTransform *pmatBitmapToXSpace)
    {
        CDelayComputedBounds<CoordinateSpace::RealizationSampling> rcBounds;
        return p->SetBitmapAndContext(pBitmap, rcBounds, MilSourceModification::None, nullptr, nullptr,
                                      pmatBitmapToXSpace, params, nullptr);
    }
    static const CMilRectU &CachedBounds(const CHwBitmapColorSource *p) { return p->m_rcCachedRealizationBounds; }
    static CD3DVidMemOnlyTexture *Texture(const CHwBitmapColorSource *p) { return p->m_pVidMemOnlyTexture; }
};

// Points g_DllInstance at the built DLL (as a data file) and loads the shader tables, once.
bool LoadTestShaders();

// A CD3DDeviceLevel1 made by hand on a WARP ID3D10Device1 (the device manager only makes hardware devices).
struct WarpTestDevice
{
    ID3D10Device1 *pD3DDevice = nullptr;
    CDXGIEnumeration *pEnumeration = nullptr;
    CDXGIAdapterLimited *pAdapter = nullptr;
    CD3DDeviceLevel1 *pDevice = nullptr;

    // False (with a message) when WARP or the shaders are not available.
    bool Create(D3D10_FEATURE_LEVEL1 featureLevel = D3D10_FEATURE_LEVEL_10_1);
    void Destroy();
    ~WarpTestDevice() { Destroy(); }
};

extern const GUID c_guidDeviceTestKey;
