// docs/CMilPrimitiveGroupDuce.md (OpenDWM; 10240's CPrimitiveGroup)

#include "CMilPrimitiveGroupDuce.h"

#include <string.h>

#include "CDrawingContext.h"
#include "CEffectList.h"
#include "CMILMatrix.h"
#include "CMilCompositionSurfaceBitmapDuce.h"
#include "CMilPrimitiveColorDuce.h"
#include "IMILEffectList.h"
#include "MilImaging.h"
#include "CMilSharedSectionDuce.h"
#include "CMilSlaveHandleTable.h"
#include "DynArray.h"
#include "PixelConvert.h"
#include "PrimitiveMesh.h"
#include "WPF.h"
#include "platform/Log.h"

using namespace PrimitiveBuffer;

namespace
{
const UINT c_cbPrimitive = sizeof(Primitive);
const UINT c_cbLayer = sizeof(Layer);
const UINT c_cMaxRejectsLogged = 20;    // D2g's diagnostic: buffers ProcessAddPrimitives could not take
UINT s_cRejectsLogged;

void ToMatrix(const Primitive &primitive, CMILMatrix *pMatrix)
{
    pMatrix->SetToIdentity();
    pMatrix->m[0] = primitive.m11;
    pMatrix->m[1] = primitive.m12;
    pMatrix->m[4] = primitive.m21;
    pMatrix->m[5] = primitive.m22;
    pMatrix->m[12] = primitive.dx;
    pMatrix->m[13] = primitive.dy;
}

// A layer's colour as a solid colour of dwmcore's: scRGB, alpha clamped to 0..1.
D3DCOLORVALUE LayerColor(const Layer &layer)
{
    const D3DCOLORVALUE color = {layer.color[0], layer.color[1], layer.color[2], layer.color[3]};
    return Convert_MilColorF_sRGB_To_MilColorF_scRGB(color);
}

// A state's sampler (D2D's interpolation, then its extend modes along x and y) as the pipeline samples: linear for D2D's
// linear and multi-sample linear, nearest-neighbour for the others (10240's GetSamplerModeType 0x1800168CC), and
// nearest-neighbour whatever the state when the visual asks for it (its render options; 10240 passes the drawing
// context's D2D interpolation, GetD2DInterpolationMode 0x180097434, to CHWDrawListCache::AppendHWDrawListEntries
// 0x1800DE8A4, which then takes ForceSamplerModeTypeToNearestNeighbor 0x1800072FC: guess, the flag's source is lost in
// the pseudocode). An extend mode past mirror clamps, as GetSamplerModeType takes it.
MilBitmapSampling StateSampling(const UINT (&sampler)[3], MilBitmapInterpolationMode::Enum contextMode)
{
    static const MilBitmapWrapMode::Enum c_rgWrapModes[3][3] = {
        // x clamped, wrapped, mirrored (rows); y clamped, wrapped, mirrored (columns)
        {MilBitmapWrapMode::Extend, MilBitmapWrapMode::ExtendXTileY, MilBitmapWrapMode::ExtendXFlipY},
        {MilBitmapWrapMode::TileXExtendY, MilBitmapWrapMode::Tile, MilBitmapWrapMode::FlipY},
        {MilBitmapWrapMode::FlipXExtendY, MilBitmapWrapMode::FlipX, MilBitmapWrapMode::FlipXY},
    };
    const bool fLinear = (sampler[0] == 1 || sampler[0] == 3) &&
                         contextMode != MilBitmapInterpolationMode::NearestNeighbor;
    const UINT x = sampler[1] <= 2 ? sampler[1] : 0;
    const UINT y = sampler[2] <= 2 ? sampler[2] : 0;
    MilBitmapSampling sampling;
    sampling.interpolationMode = fLinear ? MilBitmapInterpolationMode::Linear
                                         : MilBitmapInterpolationMode::NearestNeighbor;
    sampling.wrapMode = c_rgWrapModes[x][y];
    return sampling;
}

// Whether a layer's 3x2 matrix (its surface's or its mask's) maps the whole primitive to one point: D2D's solid fills
// in a state with a surface or mask (D2g: Start's background and tiles, both matrices 0).
bool IsConstant(const float (&m)[10])
{
    return m[0] == 0.0f && m[1] == 0.0f && m[2] == 0.0f && m[3] == 0.0f;
}
}

CMilPrimitiveGroupDuce::~CMilPrimitiveGroupDuce()
{
    UnRegisterNotifiers();
    FreeContent();
    if (m_rgpSurfaces)
        WPF::g_pProcessHeap->Free(m_rgpSurfaces);
    if (m_rgpColors)
        WPF::g_pProcessHeap->Free(m_rgpColors);
}

void CMilPrimitiveGroupDuce::UnRegisterNotifiers()
{
    ReleaseSurfaces();
    ReleaseColors();
}

void CMilPrimitiveGroupDuce::ReleaseSurfaces()
{
    for (UINT i = 0; i < m_cSurfaceResources; ++i)
        UnRegisterNotifierInternal(*(m_rgpSurfaces + i));
    m_cSurfaceResources = 0;
}

// 10240's CPrimitiveGroup::ReleaseColorResources (0x1800566C0).
void CMilPrimitiveGroupDuce::ReleaseColors()
{
    for (UINT i = 0; i < m_cColorResources; ++i)
        UnRegisterNotifierInternal(*(m_rgpColors + i));
    m_cColorResources = 0;
}

HRESULT CMilPrimitiveGroupDuce::EnsureSlots(void **ppv, UINT cUsed, UINT cMore, UINT *pcSlots)
{
    if (cMore <= *pcSlots - cUsed)
        return S_OK;
    const UINT64 cSlots = static_cast<UINT64>(cUsed) + cMore + 8;
    if (cSlots > 0x10000000)
        return TraceHR(E_OUTOFMEMORY, 41921);
    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(void *) * static_cast<size_t>(cSlots));
    if (!pv)
        return TraceHR(E_OUTOFMEMORY, 41922);
    if (*ppv)
    {
        memcpy(pv, *ppv, sizeof(void *) * cUsed);
        WPF::g_pProcessHeap->Free(*ppv);
    }
    *ppv = pv;
    *pcSlots = static_cast<UINT>(cSlots);
    return S_OK;
}

void CMilPrimitiveGroupDuce::ApplyColorResource(const DrawingState &state, Layer *pLayer) const
{
    const UINT i = pLayer->iColor < 7 ? pLayer->iColor : 7;
    if (i >= state.cColors || static_cast<UINT64>(state.iFirstColor) + i >= m_cColorResources)
        return;
    const D3DCOLORVALUE &color = (*(m_rgpColors + state.iFirstColor + i))->GetColor();
    pLayer->color[0] *= color.r;
    pLayer->color[1] *= color.g;
    pLayer->color[2] *= color.b;
    pLayer->color[3] *= color.a;
}

CMilCompositionSurfaceBitmapDuce *CMilPrimitiveGroupDuce::GetShownSurface(UINT64 i) const
{
    CMilCompositionSurfaceBitmapDuce *pSurface = i < m_cSurfaceResources ? *(m_rgpSurfaces + i) : nullptr;
    return pSurface && pSurface->GetBitmapNoRef() ? pSurface : nullptr;
}

bool CMilPrimitiveGroupDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_PRIMITIVEGROUP || type == TYPE_DCOMPCONTENT;
}

void CMilPrimitiveGroupDuce::FreeContent()
{
    if (m_pStates)
        WPF::g_pProcessHeap->Free(m_pStates);
    if (m_pbPrimitives)
        WPF::g_pProcessHeap->Free(m_pbPrimitives);
    if (m_pbHitTest)
        WPF::g_pProcessHeap->Free(m_pbHitTest);
    if (m_pHitShapes)
        m_pHitShapes->Release();
    m_pStates = nullptr;
    m_cStates = 0;
    m_pbPrimitives = nullptr;
    m_cbPrimitives = 0;
    m_cSurfaces = 0;
    m_cMaskSurfaces = 0;
    m_pbHitTest = nullptr;
    m_cbHitTest = 0;
    m_ibHitTestClip = 0xFFFFFFFF;
    m_pHitShapes = nullptr;
    m_fHitShapes = false;
}

// 10240's CPrimitiveGroup::ProcessAddPrimitives (0x180056F38) and ResolveSharedMemoryBuffer (0x180056CCC). 10240 reads
// the header here and copies the states and primitives when it first draws (CPrimitiveGroupDrawListGenerator); ours
// copies them here, while the batch that names them is still the client's to keep unchanged. A buffer that is not in
// the section's view, or whose parts do not fit it, leaves the group without content; the command still succeeds, as
// 10240's. Its failure lines are OpenDWM's.
HRESULT CMilPrimitiveGroupDuce::ProcessAddPrimitives(CMilSlaveHandleTable *pTable,
                                                     const MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES *pCmd)
{
    HRESULT hr = S_OK;
    const CMilSharedSectionDuce *pSection =
        static_cast<const CMilSharedSectionDuce *>(pTable->GetResource(pCmd->hSection, TYPE_SHAREDSECTION));
    const BYTE *pb = nullptr;
    Header header;
    if (!pSection)
        IFCFAIL(UCEERR_MALFORMEDPACKET, 40701);
    if (pCmd->cbAllocation < sizeof(Header))
        IFCFAIL(UCEERR_MALFORMEDPACKET, 40702);

    FreeContent();
    pb = pSection->Resolve(pCmd->ibAllocation, pCmd->cbAllocation);
    if (pb)
    {
        memcpy(&header, pb, sizeof(header));
        UINT64 cbParts = static_cast<UINT64>(header.cbStates) + header.cbPrimitives + header.cbHitTest;
        UINT64 cHitTest = header.cbPrimitives / 148 + static_cast<UINT64>(header.cHitTestExtra);
        bool fValid = cbParts <= pCmd->cbAllocation - sizeof(Header) && cHitTest <= 0xFFFFFFFF &&
                      (header.ibHitTestClip == 0xFFFFFFFF ||
                       (header.cbPrimitives >= 148 && header.ibHitTestClip <= header.cbPrimitives - 148));
        UINT cStates = fValid ? header.cbStates / sizeof(DrawingState) : 0;
        if (!fValid && s_cRejectsLogged++ < c_cMaxRejectsLogged)     // D2g's diagnostic
            PlatformLog::Write(L"primitives: header rejected: allocation %u, states %u, primitives %u, hit test %u, "
                               L"extra %u, clip %u", pCmd->cbAllocation, header.cbStates, header.cbPrimitives,
                               header.cbHitTest, header.cHitTestExtra, header.ibHitTestClip);
        if (cStates && header.cbPrimitives)
        {
            m_pStates = static_cast<DrawingState *>(WPF::g_pProcessHeap->Alloc(cStates * sizeof(DrawingState)));
            m_pbPrimitives = static_cast<BYTE *>(WPF::g_pProcessHeap->Alloc(header.cbPrimitives));
            if (!m_pStates || !m_pbPrimitives)
            {
                FreeContent();
                IFCFAIL(E_OUTOFMEMORY, 40703);
            }
            memcpy(m_pStates, pb + sizeof(Header), cStates * sizeof(DrawingState));
            memcpy(m_pbPrimitives, pb + sizeof(Header) + header.cbStates, header.cbPrimitives);
            m_cStates = cStates;
            m_cbPrimitives = header.cbPrimitives;
            m_cSurfaces = header.cSurfaces;
            m_cMaskSurfaces = header.cMaskSurfaces;
        }
        // PORT10: the hit-test records, for GetHitShapes.
        if (fValid && header.cbHitTest)
        {
            m_pbHitTest = static_cast<BYTE *>(WPF::g_pProcessHeap->Alloc(header.cbHitTest));
            if (!m_pbHitTest)
            {
                FreeContent();
                IFCFAIL(E_OUTOFMEMORY, 40704);
            }
            memcpy(m_pbHitTest, pb + sizeof(Header) + header.cbStates + header.cbPrimitives, header.cbHitTest);
            m_cbHitTest = header.cbHitTest;
        }
        if (fValid)
            m_ibHitTestClip = header.ibHitTestClip;
    }
    else if (s_cRejectsLogged++ < c_cMaxRejectsLogged)      // D2g's diagnostic
    {
        PlatformLog::Write(L"primitives: allocation %u at %u outside the section's view (%u)", pCmd->cbAllocation,
                           pCmd->ibAllocation, pSection->m_cbView);
    }
    // As 10240's, the new primitives are drawn where the SETDIRTYRECT that follows them says (D4).
Cleanup:
    return hr;
}

// 10240's CPrimitiveGroup::ProcessSetDirtyRect (0x180057164): each rectangle, out to whole pixels, is redrawn in the
// visuals that show the group (CMilVisual::InvalidateContentRect). A count of 0, a size that is not the count's, or a
// rectangle past 2^24 redraws them whole. Nothing fails, as in 10240.
HRESULT CMilPrimitiveGroupDuce::ProcessSetDirtyRect(CMilSlaveHandleTable *pTable,
                                                    const MILCMD_PRIMITIVEGROUP_SETDIRTYRECT *pCmd, const void *pvData,
                                                    UINT cbData)
{
    UNREFERENCED_PARAMETER(pTable);
    const float c_rMax = 16777216.0f;
    const float *pf = static_cast<const float *>(pvData);
    bool fValid = pCmd->cRects && cbData == 16ull * pCmd->cRects;
    for (UINT i = 0; fValid && i < pCmd->cRects; ++i)
        fValid = pf[4 * i] >= -c_rMax && pf[4 * i + 1] >= -c_rMax && pf[4 * i + 2] <= c_rMax && pf[4 * i + 3] <= c_rMax;
    if (!fValid)
    {
        NotifyOnChanged(NotificationEventArgs::None);
        return S_OK;
    }
    for (UINT i = 0; i < pCmd->cRects; ++i, pf += 4)
    {
        MilRectF rc = {floorf(pf[0]), floorf(pf[1]), ceilf(pf[2]), ceilf(pf[3])};
        CMilVisual::InvalidateContentRect(this, rc);
    }
    return S_OK;
}

// 10240's CPrimitiveGroup::ProcessSetBoundsRect (0x18005738C): a well-ordered rectangle that differs replaces the
// bounds; anything else is ignored.
HRESULT CMilPrimitiveGroupDuce::ProcessSetBoundsRect(CMilSlaveHandleTable *pTable,
                                                     const MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (pCmd->left <= pCmd->right && pCmd->top <= pCmd->bottom &&
        (pCmd->left != m_rcBounds.left || pCmd->top != m_rcBounds.top || pCmd->right != m_rcBounds.right ||
         pCmd->bottom != m_rcBounds.bottom))
    {
        m_rcBounds.left = pCmd->left;
        m_rcBounds.top = pCmd->top;
        m_rcBounds.right = pCmd->right;
        m_rcBounds.bottom = pCmd->bottom;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 10240's CPrimitiveGroup::ProcessAddSurfaceResources (0x180057014): the composition-surface bitmaps are appended; one
// that is not fails the command and drops every surface, as 10240's. Its failure lines are OpenDWM's.
HRESULT CMilPrimitiveGroupDuce::ProcessAddSurfaceResources(CMilSlaveHandleTable *pTable,
                                                           const MILCMD_PRIMITIVEGROUP_ADDSURFACERESOURCES *pCmd,
                                                           const void *pvData, UINT cbData)
{
    HRESULT hr = S_OK;
    const UINT *pHandles = static_cast<const UINT *>(pvData);
    if (pCmd->cSurfaces > cbData / sizeof(UINT))
        IFCFAIL(UCEERR_MALFORMEDPACKET, 40721);
    IFC(EnsureSlots(reinterpret_cast<void **>(&m_rgpSurfaces), m_cSurfaceResources, pCmd->cSurfaces, &m_cSurfaceSlots),
        40722);
    for (UINT i = 0; i < pCmd->cSurfaces; ++i)
    {
        CMilCompositionSurfaceBitmapDuce *pSurface = static_cast<CMilCompositionSurfaceBitmapDuce *>(
            pTable->GetResource(*(pHandles + i), TYPE_COMPOSITIONSURFACEBITMAP));
        if (!pSurface)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 40723);
        IFC(RegisterNotifier(pSurface), 40724);
        *(m_rgpSurfaces + m_cSurfaceResources) = pSurface;
        ++m_cSurfaceResources;
    }
Cleanup:
    if (FAILED(hr))
        ReleaseSurfaces();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 10240's CPrimitiveGroup::ProcessClearSurfaceResources (0x18005713C).
HRESULT CMilPrimitiveGroupDuce::ProcessClearSurfaceResources(CMilSlaveHandleTable *pTable,
                                                             const MILCMD_PRIMITIVEGROUP_CLEARSURFACERESOURCES *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    ReleaseSurfaces();
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// 10240's CPrimitiveGroup::ProcessAddColorResources (0x18010CC8C): the primitive colours are appended; a handle that is
// not one fails the command and drops every colour, as 10240's (UCEERR_MALFORMEDPACKET). The group depends on them:
// it draws again when one changes. Its failure lines are OpenDWM's.
HRESULT CMilPrimitiveGroupDuce::ProcessAddColorResources(CMilSlaveHandleTable *pTable,
                                                         const MILCMD_PRIMITIVEGROUP_ADDCOLORRESOURCES *pCmd,
                                                         const void *pvData, UINT cbData)
{
    HRESULT hr = S_OK;
    const UINT *pHandles = static_cast<const UINT *>(pvData);
    if (pCmd->cColors > cbData / sizeof(UINT))
        IFCFAIL(UCEERR_MALFORMEDPACKET, 41923);
    IFC(EnsureSlots(reinterpret_cast<void **>(&m_rgpColors), m_cColorResources, pCmd->cColors, &m_cColorSlots), 41924);
    for (UINT i = 0; i < pCmd->cColors; ++i)
    {
        CMilPrimitiveColorDuce *pColor =
            static_cast<CMilPrimitiveColorDuce *>(pTable->GetResource(*(pHandles + i), TYPE_PRIMITIVECOLOR));
        if (!pColor)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 41925);
        IFC(RegisterNotifier(pColor), 41926);
        *(m_rgpColors + m_cColorResources) = pColor;
        ++m_cColorResources;
    }
Cleanup:
    if (FAILED(hr))
        ReleaseColors();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 10240's CPrimitiveGroup::ProcessClearColorResources (0x18010CE5C).
HRESULT CMilPrimitiveGroupDuce::ProcessClearColorResources(CMilSlaveHandleTable *pTable,
                                                           const MILCMD_PRIMITIVEGROUP_CLEARCOLORRESOURCES *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    ReleaseColors();
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

void PrimitiveBuffer::HitShapes::Release()
{
    if (InterlockedDecrement(&cRef) == 0)
        WPF::g_pProcessHeap->Free(this);
}

bool PrimitiveBuffer::HitShapes::Contains(float x, float y) const
{
    for (UINT i = 0; i < cQuads; ++i)
    {
        const float *q = rgQuads[i];
        bool fPositive = false;
        bool fNegative = false;
        for (UINT k = 0; k < 4; ++k)
        {
            const float *a = q + 2 * k;
            const float *b = q + 2 * ((k + 1) % 4);
            float cross = (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
            fPositive = fPositive || cross > 0.0f;
            fNegative = fNegative || cross < 0.0f;
        }
        if (fPositive != fNegative)
            return true;
    }
    return false;
}

namespace
{
struct HitQuad
{
    float v[8];
};

// rc = {left, top, right, bottom} under m = {m11, m12, m21, m22, dx, dy} (row vectors), or as it is.
HRESULT AddHitQuad(DynArray<HitQuad> *pQuads, const float *rc, const float *m)
{
    const float rgCorners[8] = {rc[0], rc[1], rc[2], rc[1], rc[2], rc[3], rc[0], rc[3]};
    HitQuad quad;
    for (UINT k = 0; k < 4; ++k)
    {
        float x = rgCorners[2 * k];
        float y = rgCorners[2 * k + 1];
        quad.v[2 * k] = m ? x * m[0] + y * m[2] + m[4] : x;
        quad.v[2 * k + 1] = m ? x * m[1] + y * m[3] + m[5] : y;
    }
    return pQuads->Add(quad);
}
}

// PORT10: 19041's CPrimitiveGroup::HitTest (0x180013DA0) hits a point in the group's bounds that lies in its hit-test
// regions, which CreateHitTestRegions (0x180013EB0) makes when HitTest first needs them, and ours here:
// - the hit-test records: a rectangle, a flag byte, and after it a 3x2 matrix when the flag is set;
// - the primitives of the states that count. A state with flag 0x20 whose primitives are not at ibHitTestClip counts,
//   and the states after it do not until a state with flag 0x20 at ibHitTestClip; any other state counts unless it has
//   flag 0x02;
// each its rectangle under its matrix. 19041 joins them with D2D (pixel-aligned rectangles as a region, the others as a
// path filled by winding, where shapes of opposite orientation cancel); ours keeps the parallelograms, and a point in any
// is in. A record past the buffer, or a counted state whose primitives are not in it, leaves 19041's group without
// regions (never hit), as here. 19041 steps through every state's primitives as 148 bytes (one layer); ours as the state
// says (GetPrimitives). ApplicationFrameHost's title-bar groups have shapes over XAML's drag region; their opacity 0 is
// what lets a drag through (platform/DragRegions.h).
PrimitiveBuffer::HitShapes *CMilPrimitiveGroupDuce::GetHitShapes()
{
    if (!m_fHitShapes)
    {
        m_fHitShapes = true;
        m_pHitShapes = BuildHitShapes();
    }
    if (m_pHitShapes)
        m_pHitShapes->AddRef();
    return m_pHitShapes;
}

PrimitiveBuffer::HitShapes *CMilPrimitiveGroupDuce::BuildHitShapes() const
{
    DynArray<HitQuad> quads;
    for (UINT ib = 0; ib < m_cbHitTest;)
    {
        float rc[4];
        float m[6];
        if (m_cbHitTest - ib < 17)
            return nullptr;
        memcpy(rc, m_pbHitTest + ib, sizeof(rc));
        bool fMatrix = m_pbHitTest[ib + 16] != 0;
        ib += 17;
        if (fMatrix)
        {
            if (m_cbHitTest - ib < sizeof(m))
                return nullptr;
            memcpy(m, m_pbHitTest + ib, sizeof(m));
            ib += sizeof(m);
        }
        if (FAILED(AddHitQuad(&quads, rc, fMatrix ? m : nullptr)))
            return nullptr;
    }
    bool fSkip = false;
    for (UINT i = 0; i < m_cStates; ++i)
    {
        const DrawingState &state = m_pStates[i];
        bool fCount;
        if ((state.flags & 0x20) && state.ibPrimitives != m_ibHitTestClip)
        {
            fCount = true;
            fSkip = true;
        }
        else
        {
            fCount = !fSkip && !(state.flags & 0x02);
            if (state.flags & 0x20)
                fSkip = false;
        }
        if (!fCount || !state.cPrimitives)
            continue;
        const BYTE *pb;
        UINT cbStride;
        if (!GetPrimitives(state, &pb, &cbStride))
            return nullptr;
        for (UINT k = 0; k < state.cPrimitives; ++k, pb += cbStride)
        {
            Primitive primitive;
            memcpy(&primitive, pb, sizeof(primitive));
            if (FAILED(AddHitQuad(&quads, &primitive.left, &primitive.m11)))
                return nullptr;
        }
    }
    if (!quads.GetCount())
        return nullptr;
    const SIZE_T cb = offsetof(HitShapes, rgQuads) + sizeof(HitQuad) * static_cast<SIZE_T>(quads.GetCount());
    HitShapes *pShapes = static_cast<HitShapes *>(WPF::g_pProcessHeap->Alloc(cb));
    if (!pShapes)
        return nullptr;
    pShapes->cRef = 1;
    pShapes->cQuads = quads.GetCount();
    memcpy(pShapes->rgQuads, quads.GetDataBuffer(), sizeof(HitQuad) * static_cast<SIZE_T>(quads.GetCount()));
    return pShapes;
}

bool CMilPrimitiveGroupDuce::GetPrimitives(const DrawingState &state, const BYTE **ppbFirst, UINT *pcbStride) const
{
    UINT64 cbStride = c_cbPrimitive + static_cast<UINT64>(c_cbLayer) * state.cLayers;
    if (!state.cPrimitives || cbStride > m_cbPrimitives || state.ibPrimitives > m_cbPrimitives ||
        cbStride * state.cPrimitives > m_cbPrimitives - state.ibPrimitives)
        return false;
    *ppbFirst = m_pbPrimitives + state.ibPrimitives;
    *pcbStride = static_cast<UINT>(cbStride);
    return true;
}

// 10240 draws a group through D2D or a draw list it builds (CPrimitiveGroup::Draw 0x1800562C0,
// CPrimitiveGroupDrawListGenerator::UpdateHWDrawListCache 0x180015EBC); ours draws it through the Windows 7 pipeline,
// in the same order:
// - a clip state's first primitive, under its matrix, clips the states after it until the next clip state
//   (CDrawingContext::PushPrimitiveClip);
// - a state with a layer and a surface in the header's counts fills each rectangle with the surface's buffer through
//   the layer's surface matrix, times the layer's colour; one with a mask, with the layer's colour times the mask's
//   alpha through the layer's mask matrix (XAML's text: its colour through a glyph mask) (DrawLayerPrimitive). With
//   both, the one whose matrix is a constant counts as opaque white (guess); with neither constant (XAML's image in an
//   ellipse: Start's account picture), the surface's fill times the mask's alpha, through an intermediate
//   (DrawMaskedPrimitive). A surface or mask without a buffer yet draws nothing;
// - every other primitive fills its rectangle, under its matrix, with its layer's colour, or white without a layer.
// Each primitive is drawn as 10240 meshes it (PrimitiveMesh, D7c-edges): its edges antialiased, moved by half a pixel or
// left aliased as its edge flags say, its texture coordinates clamped to the layer's clamp rectangles.
// Under a heat-mapped visual (CDrawingContext::GetHeatMapColor, D7b) every primitive but the clips' fills its
// rectangle with the heat-map colour, its surfaces and masks left out, as 10240's heat-map copy of the group does
// (CPrimitiveGroup::BuildHeatMap 0x18010C3CC).
// A primitive whose matrix cannot be inverted is skipped, as in 10240 (CDrawListPrimitiveBuilder::AppendRect
// 0x180016A30). A layer's colour is first multiplied by its colour resource's (ApplyColorResource, D7c). A clip's edges
// are the pipeline's: antialiased (PushPrimitiveClip).
HRESULT CMilPrimitiveGroupDuce::Draw(CDrawingContext *pContext)
{
    HRESULT hr = S_OK;
    bool fClip = false;
    const float rOpacity = pContext->GetContentOpacity();     // OpenDWM's multiply opacity (D4)
    const D3DCOLORVALUE *pHeatMapColor = pContext->GetHeatMapColor();
    for (UINT iState = 0; iState < m_cStates; ++iState)
    {
        const DrawingState &state = m_pStates[iState];
        const BYTE *pb;
        UINT cbStride;
        if (!GetPrimitives(state, &pb, &cbStride))
            continue;
        if (state.flags & c_stateClip)
        {
            if (fClip)
                pContext->PopPrimitiveClip();
            fClip = false;
            Primitive primitive;
            memcpy(&primitive, pb, sizeof(primitive));
            CMILMatrix matrix;
            ToMatrix(primitive, &matrix);
            CMilRectF rc(primitive.left, primitive.top, primitive.right, primitive.bottom);
            IFC(pContext->PushPrimitiveClip(rc, matrix), 40711);
            fClip = true;
            continue;
        }
        const CMilCompositionSurfaceBitmapDuce *pSurface = nullptr;
        const CMilCompositionSurfaceBitmapDuce *pMask = nullptr;
        const MilBitmapSampling surfaceSampling = StateSampling(state.surfaceSampler, pContext->GetInterpolationMode());
        const MilBitmapSampling maskSampling = StateSampling(state.maskSampler, pContext->GetInterpolationMode());
        if (state.cLayers && !pHeatMapColor)
        {
            // The first m_cSurfaces surfaces are the states' surfaces, the rest their masks (CreateNewGenerator).
            if (state.iSurface < m_cSurfaces && !(pSurface = GetShownSurface(state.iSurface)))
                continue;
            if (state.iMask < m_cMaskSurfaces &&
                !(pMask = GetShownSurface(static_cast<UINT64>(m_cSurfaces) + state.iMask)))
                continue;
        }

        for (UINT i = 0; i < state.cPrimitives; ++i, pb += cbStride)
        {
            Primitive primitive;
            memcpy(&primitive, pb, sizeof(primitive));
            PrimitiveMesh mesh;
            if (!BuildMesh(pContext, primitive, &mesh))
                continue;
            Layer layer;
            if (state.cLayers)
            {
                memcpy(&layer, pb + c_cbPrimitive, sizeof(layer));
                ApplyColorResource(state, &layer);
            }
            if (pSurface && pMask)
            {
                // One pass samples one texture here (DrawLayerPrimitive): with both, the one whose matrix is a constant
                // is taken as opaque white, (guess) the texel D2D points solid fills at; with neither, two passes.
                if (IsConstant(layer.mask))
                    IFC(DrawLayerPrimitive(pContext, mesh, layer, pSurface->GetBitmapNoRef(), pSurface->IsOpaque(), false,
                                           rOpacity, surfaceSampling),
                        40714);
                else if (IsConstant(layer.surface))
                    IFC(DrawLayerPrimitive(pContext, mesh, layer, pMask->GetBitmapNoRef(), false, true, rOpacity,
                                           maskSampling),
                        40714);
                else
                    IFC(DrawMaskedPrimitive(pContext, mesh, layer, pSurface->GetBitmapNoRef(), pSurface->IsOpaque(),
                                            surfaceSampling, pMask->GetBitmapNoRef(), maskSampling, rOpacity),
                        40715);
                continue;
            }
            if (pSurface || pMask)
            {
                IFC(DrawLayerPrimitive(pContext, mesh, layer, (pSurface ? pSurface : pMask)->GetBitmapNoRef(),
                                       pSurface && pSurface->IsOpaque(), !pSurface, rOpacity,
                                       pSurface ? surfaceSampling : maskSampling),
                    40714);
                continue;
            }
            D3DCOLORVALUE color = {1.0f, 1.0f, 1.0f, 1.0f};
            if (pHeatMapColor)
                color = Convert_MilColorF_sRGB_To_MilColorF_scRGB(*pHeatMapColor);
            else if (state.cLayers)
                color = LayerColor(layer);
            color.a *= rOpacity;
            IFC(pContext->FillPrimitiveMesh(mesh, nullptr, nullptr, surfaceSampling, &color), 40713);
        }
    }
Cleanup:
    if (fClip)
        pContext->PopPrimitiveClip();
    return hr;
}

// A primitive's mesh (PrimitiveMesh::Build, D7c-edges): its rectangle under its matrix, in the world the context draws
// (CDrawingContext::GetWorldToDevice), with its edge flags, or none under a visual of hard borders (AppendRect
// 0x180016A30 clears them for D2D1_ANTIALIAS_MODE_ALIASED). False: nothing to draw.
bool CMilPrimitiveGroupDuce::BuildMesh(CDrawingContext *pContext, const Primitive &primitive, PrimitiveMesh *pMesh)
{
    CBaseMatrix worldToDevice;
    pContext->GetWorldToDevice(&worldToDevice);
    const float matrix[6] = {primitive.m11, primitive.m12, primitive.m21, primitive.m22, primitive.dx, primitive.dy};
    return pMesh->Build(CMilRectF(primitive.left, primitive.top, primitive.right, primitive.bottom), matrix,
                        pContext->HasHardBorders() ? 0 : primitive.edgeFlags, worldToDevice);
}

// A primitive of a state with a surface or a mask: its mesh filled with the surface's buffer times the layer's colour,
// or with the layer's colour times the mask's alpha. The layer's surface or mask matrix maps the primitive's space to
// the buffer's 0..1, at each vertex, clamped to the layer's clamp rectangle (PrimitiveMesh::SetTextureCoordinates, as
// CDrawListPrimitiveBuilder::AppendRect 0x180016A30 computes them). Windows 7's pipeline has precompiled shaders only
// (CHwSurfaceRenderTargetSharedData::DerivePipelineShader), none for a colour through an alpha mask, but one for a
// texture through a colour transform: so the mask's buffer is drawn through a colour transform whose alpha row is the
// layer's premultiplied colour, which gives the same colour x the mask's alpha. rOpacity multiplies the layer's alpha
// (OpenDWM's multiply opacity, D4). A surface whose alpha means nothing (DCompSurfaces::IsOpaque) is taken at alpha 1
// (D4). The buffer is drawn whole: a surface's source rectangle, rotation and matrix are a swap chain's, which XAML
// shows as a visual's content (guess).
HRESULT CMilPrimitiveGroupDuce::DrawLayerPrimitive(CDrawingContext *pContext, PrimitiveMesh &mesh, const Layer &layer,
                                                   IMILBitmapSource *pBitmap, bool fOpaque, bool fMask,
                                                   float rOpacity, const MilBitmapSampling &sampling)
{
    const float alpha = LayerColor(layer).a * rOpacity;
    if (!pBitmap || !(alpha > 0.0f))
        return S_OK;
    UINT width = 0, height = 0;
    HRESULT hr = pBitmap->GetSize(&width, &height);
    if (FAILED(hr))
        return TraceHR(hr, 40738);
    if (!width || !height)
        return S_OK;
    mesh.SetTextureCoordinates(fMask ? layer.mask : layer.surface, width, height);
    float rgColor[3];
    for (UINT i = 0; i < 3; ++i)
    {
        float c = layer.color[i];
        rgColor[i] = c > 0.0f ? (c < 1.0f ? c : 1.0f) : 0.0f;
    }
    return TraceHR(pContext->FillPrimitiveMeshLayer(mesh, pBitmap, fMask, fOpaque && !fMask, rgColor, alpha, sampling),
                   40736);
}

// A primitive whose layer has a surface and a mask, both varying over it: the surface's fill (GetLayerFill: its buffer
// times the layer's colour) times the mask's alpha, each at the mesh's clamped texture coordinates (CDrawingContext::
// FillMeshWithBitmapThroughMask), as 10240's compositor samples them together (CDrawListPrimitiveBuilder::AppendRect
// 0x180016A30).
HRESULT CMilPrimitiveGroupDuce::DrawMaskedPrimitive(CDrawingContext *pContext, PrimitiveMesh &mesh, const Layer &layer,
                                                    IMILBitmapSource *pSurface, bool fOpaque,
                                                    const MilBitmapSampling &surfaceSampling, IMILBitmapSource *pMask,
                                                    const MilBitmapSampling &maskSampling, float rOpacity)
{
    HRESULT hr = S_OK;
    IMILEffectList *pEffects = nullptr;
    bool fDraw = false;
    UINT width = 0, height = 0;
    PrimitiveMesh maskMesh;

    if (!pSurface || !pMask)
        goto Cleanup;
    IFC(GetLayerFill(layer, pSurface, fOpaque, false, rOpacity, &width, &height, &pEffects, &fDraw), 40741);
    if (!fDraw)
        goto Cleanup;
    mesh.SetTextureCoordinates(layer.surface, width, height);
    IFC(pMask->GetSize(&width, &height), 40742);
    if (!width || !height)
        goto Cleanup;
    maskMesh = mesh;
    maskMesh.SetTextureCoordinates(layer.mask, width, height);
    IFC(pContext->FillMeshWithBitmapThroughMask(mesh, pSurface, surfaceSampling, pEffects, maskMesh, pMask,
                                                maskSampling),
        40744);
Cleanup:
    if (pEffects)
        pEffects->Release();
    return hr;
}

// What DrawLayerPrimitive fills a primitive with: the buffer's size, and the effects that give the layer's colour (none:
// *ppEffects stays nullptr). *pfDraw false: nothing to draw (an empty buffer, no alpha).
HRESULT CMilPrimitiveGroupDuce::GetLayerFill(const Layer &layer, IMILBitmapSource *pBitmap, bool fOpaque,
                                             bool fMask, float rOpacity, UINT *pWidth, UINT *pHeight,
                                             IMILEffectList **ppEffects, bool *pfDraw)
{
    HRESULT hr = S_OK;
    fOpaque = fOpaque && !fMask;
    IMILEffectList *pEffects = nullptr;
    float alpha = LayerColor(layer).a * rOpacity;

    float rgColor[3];
    bool fTint = false;
    for (UINT i = 0; i < 3; ++i)
    {
        float c = layer.color[i];
        rgColor[i] = c > 0.0f ? (c < 1.0f ? c : 1.0f) : 0.0f;
        fTint = fTint || rgColor[i] < 1.0f;
    }

    *ppEffects = nullptr;
    *pfDraw = false;
    IFC(pBitmap->GetSize(pWidth, pHeight), 40738);
    if (!*pWidth || !*pHeight || !(alpha > 0.0f))
        goto Cleanup;
    if (fMask || fTint || fOpaque || alpha < 1.0f)
        IFC(MILCreateEffectList(&pEffects), 40732);
    if (fMask || fTint || fOpaque)
    {
        // The pipeline's colour is premultiplied and in the target's sRGB; the layer's is sRGB, not premultiplied. A
        // mask's alpha becomes the colour; a surface's texel is multiplied by it, as 10240's vertex colour does, and an
        // opaque surface's alpha is the layer's.
        MilColorTransform transform = {};
        for (UINT i = 0; i < 3; ++i)
        {
            if (fMask)
                transform.m[3][i] = rgColor[i] * alpha;
            else
                transform.m[i][i] = rgColor[i] * alpha;
        }
        if (fOpaque)
            transform.m[4][3] = alpha;
        else
            transform.m[3][3] = alpha;
        IFC(pEffects->Add(CLSID_MILEffectColorTransform, sizeof(transform), &transform), 40737);
    }
    else if (alpha < 1.0f)
    {
        IFC(pEffects->Add(CLSID_MILEffectAlphaScale, sizeof(alpha), &alpha), 40733);
    }
    *ppEffects = pEffects;
    pEffects = nullptr;
    *pfDraw = true;
Cleanup:
    if (pEffects)
        pEffects->Release();
    return hr;
}
