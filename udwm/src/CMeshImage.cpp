#include "CMeshImage.h"
#include "CBitmapSource.h"
#include "CDrawNineGridInstruction.h"
#include "CMesh2DVisual.h"
#include "CResource.h"
#include "Globals.h"
#include "Mesh2D.h"

#pragma pack(push, 4)
struct MILCMD_MESHGEOMETRY2D        // 128, followed by the four arrays
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT cbPositions;
    UINT cbTextureCoordinates;
    UINT cbColors;
    UINT cbIndices;
};

struct MILCMD_MESHGEOMETRY2D_SETCONSTANTOPACITY    // 102
{
    UINT Type;
    HMIL_RESOURCE Handle;
    DWORD Color;
};
#pragma pack(pop)

const UINT MilCmdMeshGeometry2DSetConstantOpacity = 102;
const UINT MilCmdMeshGeometry2D = 128;

// 0x7FF72FE33A0: the two triangles of a quad over its TL, TR, BR, BL vertices.
static const UINT c_rgQuadIndices[6] = { 1, 0, 3, 3, 2, 1 };

static const RECT c_rcUnbounded = { (LONG)0x80000000, (LONG)0x80000000, 0x7FFFFFFF, 0x7FFFFFFF };

// 0x7FF72FB1DF4 CMeshImage::CMeshImage
CMeshImage::CMeshImage()
    : m_color(0xFFFFFFFF), m_fMirror(false)
{
    m_clipBounds = c_rcUnbounded;
    m_insetFromParent.cxLeftWidth = 0x7FFFFFFF;
    m_insetFromParent.cyTopHeight = 0x7FFFFFFF;
    m_insetFromParent.cxRightWidth = 0x7FFFFFFF;
    m_insetFromParent.cyBottomHeight = 0x7FFFFFFF;
}

// 0x7FF72FBB74C CMeshImage::~CMeshImage
CMeshImage::~CMeshImage()
{
    if (m_pRects)
    {
        m_pRects->~DynArray();
        WPF::g_pProcessHeap->Free(m_pRects);
    }
    ReleaseInterface(m_pSource);
    ReleaseInterface(m_pMeshRes);
}

// 0x7FF72FB1D68 CMeshImage::Create
HRESULT CMeshImage::Create(MIL_CHANNEL__ *const pChannel, CMeshImage **ppImage)
{
    if (!ppImage)
    {
        MilTrace(E_INVALIDARG, 0x93);
        return E_INVALIDARG;
    }

    CMeshImage *pImage = HeapNew<CMeshImage>();
    if (!pImage)
    {
        MilTrace(E_OUTOFMEMORY, 0x93);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pImage->Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x93);
        pImage->Release();
        return hr;
    }

    *ppImage = pImage;
    return hr;
}

// 0x7FF72FB1C74 CMeshImage::Initialize
HRESULT CMeshImage::Initialize(MIL_CHANNEL__ *pChannel)
{
    m_pChannel = pChannel;
    return S_OK;
}

// 0x7FF72FA8544 CMeshImage::SetDirtyFlags
// Marks this image and its owner visual (0x2000 mesh, 0x1000 mesh layout).
void CMeshImage::SetDirtyFlags(DWORD flags, DWORD ownerFlags)
{
    m_dirtyFlags |= flags;
    if (m_pOwner)
        m_pOwner->SetDirtyFlags(ownerFlags);
}

// 0x7FF72FA7B0C CMeshImage::DisconnectFromParent
void CMeshImage::DisconnectFromParent()
{
    if (m_pOwner)
        m_pOwner->RemoveMeshImage(this);
}

// 0x7FF72FA7D50 CMeshImage::SetMarginClip
void CMeshImage::SetMarginClip(const RECT *prc)
{
    if (!prc)
    {
        if (!m_fHasMarginClip)
            return;
        m_fHasMarginClip = false;
    }
    else
    {
        if (m_fHasMarginClip && EqualRect(&m_marginClip, prc))
            return;
        m_fHasMarginClip = true;
        m_marginClip = *prc;
    }
    SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESH);
}

// 0x7FF72FA8198 CMeshImage::EnsureMeshResource
HRESULT CMeshImage::EnsureMeshResource()
{
    HRESULT hr = S_OK;
    if (!m_pMeshRes)
    {
        hr = CResource::Create(TYPE_MESHGEOMETRY2D, m_pChannel, &m_pMeshRes);
        if (FAILED(hr))
            MilTrace(hr, 0x517);
    }
    return hr;
}

// 0x7FF72FA7EB0 CMeshImage::Validate
// Rebuilds the mesh (opcode 128: positions, texture coordinates, colours, indices) when the geometry is dirty, or
// only resends the colour (opcode 102).
HRESULT CMeshImage::Validate()
{
    HRESULT hr = EnsureMeshResource();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x208);
        return hr;
    }

    if (m_dirtyFlags & 1)
    {
        Mesh2D mesh;
        mesh.m_pClip = m_fHasMarginClip ? &m_marginClip : nullptr;
        mesh.Reset();

        UINT cVertices = 0, cIndices = 0;
        AddApproximateMeshSize(&cVertices, &cIndices);

        hr = mesh.m_positions.Grow(sizeof(D2DVector3), cVertices);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x21C);
            return hr;
        }
        hr = mesh.m_texcoords.Grow(sizeof(Mesh2DTexCoord), cVertices);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x21D);
            return hr;
        }
        hr = mesh.m_colors.Grow(sizeof(DWORD), cVertices);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x21E);
            return hr;
        }
        hr = mesh.m_indices.Grow(sizeof(UINT), cIndices);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x21F);
            return hr;
        }

        hr = AppendMesh(mesh);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x227);
            return hr;
        }

        MILCMD_MESHGEOMETRY2D cmd = {};
        cmd.Type = MilCmdMeshGeometry2D;
        cmd.cbPositions = sizeof(D2DVector3) * mesh.m_positions.GetCount();
        cmd.cbTextureCoordinates = sizeof(Mesh2DTexCoord) * mesh.m_texcoords.GetCount();
        cmd.cbColors = sizeof(DWORD) * mesh.m_colors.GetCount();
        cmd.cbIndices = sizeof(UINT) * mesh.m_indices.GetCount();
        hr = m_pMeshRes->BeginCommand(&cmd, sizeof(cmd),
                                      cmd.cbPositions + cmd.cbTextureCoordinates + cmd.cbColors + cmd.cbIndices);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x241);
            return hr;
        }

        const struct { void *pv; UINT cb; UINT line; } rgArrays[4] =
        {
            { mesh.m_positions.m_pData, cmd.cbPositions, 0x243 },
            { mesh.m_texcoords.m_pData, cmd.cbTextureCoordinates, 0x244 },
            { mesh.m_colors.m_pData, cmd.cbColors, 0x245 },
            { mesh.m_indices.m_pData, cmd.cbIndices, 0x246 },
        };
        for (UINT i = 0; i < 4; ++i)
        {
            hr = m_pMeshRes->AppendCommandData(rgArrays[i].pv, rgArrays[i].cb);
            if (FAILED(hr))
            {
                MilTrace(hr, rgArrays[i].line);
                return hr;
            }
        }

        hr = m_pMeshRes->EndCommand();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x247);
            return hr;
        }
    }
    else if (m_dirtyFlags & 2)
    {
        MILCMD_MESHGEOMETRY2D_SETCONSTANTOPACITY cmd = { MilCmdMeshGeometry2DSetConstantOpacity, 0, m_color };
        hr = m_pMeshRes->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x252);
            return hr;
        }
    }

    m_dirtyFlags &= ~3u;
    return hr;
}

// 0x7FF72FA8410 CMeshImage::SetOffset
void CMeshImage::SetOffset(const POINT &pt)
{
    if (pt.x != m_offset.x || pt.y != m_offset.y)
    {
        m_offset = pt;
        SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESH);
    }
}

// 0x7FF72FA8438 CMeshImage::SetSize
void CMeshImage::SetSize(const SIZE &size)
{
    if (m_size.cx != size.cx || m_size.cy != size.cy)
    {
        m_size = size;
        SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESH);
    }
}

// 0x7FF72FA850C CMeshImage::AddApproximateMeshSize
// The vertex and index counts AppendMesh can produce at most.
void CMeshImage::AddApproximateMeshSize(UINT *pcVertices, UINT *pcIndices)
{
    if (!m_pSource)
        return;

    if (m_pRects)
    {
        *pcVertices += 4 * m_pRects->GetCount();
        *pcIndices += 6 * m_pRects->GetCount();
    }
    else
    {
        AddNineGridMeshSize(m_pSource->m_nineGrid, pcVertices, pcIndices);
    }
}

// 0x7FF72FA89D0 CMeshImage::AddNineGridMeshSize
// One quad per row and column that has a non-zero margin, plus the centre.
void CMeshImage::AddNineGridMeshSize(const MARGINS &nineGrid, UINT *pcVertices, UINT *pcIndices)
{
    UINT cCells = ((nineGrid.cxRightWidth > 0) + (nineGrid.cxLeftWidth > 0) + 1)
                * ((nineGrid.cyBottomHeight > 0) + (nineGrid.cyTopHeight > 0) + 1);
    *pcVertices += 4 * cCells;
    *pcIndices += 6 * cCells;
}

// 0x7FF72FA8570 CMeshImage::AppendMesh
// Without rectangles the whole source is drawn as a nine-grid. Each rectangle (visual coordinates) maps to the
// matching part of the source: the viewport (or the image size) spans the source clip rectangle.
HRESULT CMeshImage::AppendMesh(Mesh2D &mesh)
{
    if (!m_pSource)
        return S_OK;

    HRESULT hr;
    if (!m_pRects)
    {
        hr = AppendMeshNineGrid(mesh, m_pSource);
        if (FAILED(hr))
            MilTrace(hr, 0x39D);
        return hr;
    }

    hr = S_OK;
    for (UINT i = 0; i < m_pRects->GetCount(); ++i)
    {
        const RECT &rc = (*m_pRects)[i];
        if (IsRectEmpty(&rc))
            continue;

        int width = rc.right - rc.left;
        int height = rc.bottom - rc.top;
        MilPointAndSizeF dst = { (float)rc.left, (float)rc.top, (float)(width < 0 ? 0 : width),
                                 (float)(height < 0 ? 0 : height) };

        int cxViewport = m_viewport.Width ? m_viewport.Width : m_size.cx;
        int cyViewport = m_viewport.Height ? m_viewport.Height : m_size.cy;
        const RECT &rcSource = m_pSource->m_rcSourceClip;
        int cxSource = rcSource.right - rcSource.left;
        int cySource = rcSource.bottom - rcSource.top;
        double scaleX = (double)(cxSource < 0 ? 0 : cxSource) / (double)cxViewport;
        double scaleY = (double)(cySource < 0 ? 0 : cySource) / (double)cyViewport;

        MilPointAndSizeD uv;
        uv.X = (double)(dst.X - (float)m_viewport.X) * scaleX + (double)rcSource.left;
        uv.Y = (double)(dst.Y - (float)m_viewport.Y) * scaleY + (double)rcSource.top;
        uv.Width = (double)dst.Width * scaleX;
        uv.Height = (double)dst.Height * scaleY;
        if ((double)rcSource.left > uv.X || (double)rcSource.top > uv.Y || uv.Width + uv.X > (double)rcSource.right
            || uv.Height + uv.Y > (double)rcSource.bottom)
        {
            ClipRectAndSimilarRect(rcSource, *(TypedRect_WH<double> *)&uv, *(TypedRect_WH<float> *)&dst);
        }

        hr = AppendMeshRect(mesh, &rcSource, uv, dst, m_fMirror);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x3D3);
            return hr;
        }
    }
    return hr;
}

// 0x7FF72FA8614 CMeshImage::AppendMeshRect
// Appends one quad: dst in visual coordinates, uv in source texels. Both are clipped together to the image's clip
// bounds (offset by the image position) and the mesh clip. Mirroring reflects the texture coordinates about
// prcSource, or swaps left and right when there is none.
HRESULT CMeshImage::AppendMeshRect(Mesh2D &mesh, const RECT *prcSource, MilPointAndSizeD uv, MilPointAndSizeF dst,
                                   bool fMirror)
{
    bool fBounded = !EqualRect(&m_clipBounds, &c_rcUnbounded);
    if (fBounded || mesh.m_pClip)
    {
        RECT rc = m_clipBounds;
        OffsetRect(&rc, m_offset.x, m_offset.y);
        if (mesh.m_pClip)
        {
            if (fBounded)
                IntersectRect(&rc, &rc, mesh.m_pClip);
            else
                rc = *mesh.m_pClip;
        }
        ClipRectAndSimilarRect(rc, *(TypedRect_WH<float> *)&dst, *(TypedRect_WH<double> *)&uv);
    }

    if (!(dst.Width > 0.0f) || !(dst.Height > 0.0f))
        return S_OK;

    float z = mesh.m_z;
    D2DVector3 positions[4] =
    {
        D2DVector3(dst.X, dst.Y, z),
        D2DVector3(dst.X + dst.Width, dst.Y, z),
        D2DVector3(dst.X + dst.Width, dst.Y + dst.Height, z),
        D2DVector3(dst.X, dst.Y + dst.Height, z),
    };

    double u0 = uv.X, v0 = uv.Y;
    double u1 = u0 + uv.Width, v1 = v0 + uv.Height;
    Mesh2DTexCoord texcoords[4] = { { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
    if (fMirror)
    {
        if (prcSource)
        {
            double left = (double)prcSource->left, right = (double)prcSource->right;
            texcoords[1].u = texcoords[2].u = right - u1 + left;
            texcoords[0].u = texcoords[3].u = right - u0 + left;
        }
        else
        {
            Mesh2DTexCoord t = texcoords[1];
            texcoords[1] = texcoords[0];
            texcoords[0] = t;
            t = texcoords[3];
            texcoords[3] = texcoords[2];
            texcoords[2] = t;
        }
    }

    UINT iFirstVertex = mesh.m_positions.GetCount();
    HRESULT hr = mesh.m_positions.AddMultipleAndSet(sizeof(D2DVector3), 4, positions);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xBB);
        MilTrace(hr, 0x4E8);
        return hr;
    }

    hr = mesh.m_texcoords.AddMultipleAndSet(sizeof(Mesh2DTexCoord), 4, texcoords);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xBB);
        MilTrace(hr, 0x4E9);
        return hr;
    }

    DWORD *pColors = nullptr;
    hr = mesh.m_colors.AddMultiple(4, &pColors);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xE0);
        MilTrace(hr, 0x4EA);
        return hr;
    }
    for (UINT i = 0; i < 4; ++i)
        pColors[i] = m_color;

    for (UINT i = 0; i < ARRAYSIZE(c_rgQuadIndices); ++i)
    {
        hr = mesh.m_indices.Add(iFirstVertex + c_rgQuadIndices[i]);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xBB);
            MilTrace(hr, 0x4EE);
            return hr;
        }
    }
    return hr;
}

// 0x7FF72FA8A78 CMeshImage::AppendMeshNineGrid
// Draws pSource as a nine-grid over the image rectangle grown by the source's outset. A hidden margin pushes that
// edge's cells outside the rectangle; hidden cells are skipped. The centre row and column sample half a texel in
// from each side so neighbouring cells don't bleed in.
HRESULT CMeshImage::AppendMeshNineGrid(Mesh2D &mesh, CBitmapSource *pSource)
{
    const MARGINS nineGrid = pSource->m_nineGrid;
    const RECT &rcClip = pSource->m_rcSourceClip;
    int cxSource = rcClip.right - rcClip.left;
    int cySource = rcClip.bottom - rcClip.top;
    MilPointAndSizeL rcSource = { rcClip.left, rcClip.top, cxSource < 0 ? 0 : cxSource, cySource < 0 ? 0 : cySource };
    NineGridLayout layoutSource;
    CDrawNineGridInstruction::GetNineGridLayout(nineGrid, rcSource, &layoutSource);

    const MARGINS &outset = pSource->m_outset;
    MilPointAndSizeL rcDest;
    rcDest.X = m_offset.x - outset.cxLeftWidth;
    rcDest.Y = m_offset.y - outset.cyTopHeight;
    rcDest.Width = outset.cxLeftWidth + outset.cxRightWidth + m_size.cx;
    rcDest.Height = outset.cyTopHeight + outset.cyBottomHeight + m_size.cy;
    if (m_hiddenMargins & MeshHiddenMargins::Left)
    {
        rcDest.X -= nineGrid.cxLeftWidth;
        rcDest.Width += nineGrid.cxLeftWidth;
    }
    if (m_hiddenMargins & MeshHiddenMargins::Right)
        rcDest.Width += nineGrid.cxRightWidth;
    if (m_hiddenMargins & MeshHiddenMargins::Top)
    {
        rcDest.Y -= nineGrid.cyTopHeight;
        rcDest.Height += nineGrid.cyTopHeight;
    }
    if (m_hiddenMargins & MeshHiddenMargins::Bottom)
        rcDest.Height += nineGrid.cyBottomHeight;

    NineGridLayout layoutDest;
    CDrawNineGridInstruction::GetNineGridLayout(nineGrid, rcDest, &layoutDest);

    HRESULT hr = S_OK;
    for (UINT i = 0; i < 9; ++i)
    {
        MilPointAndSizeL cellSource, cellDest;
        CDrawNineGridInstruction::GetCurrentRect(i, layoutSource, &cellSource);
        CDrawNineGridInstruction::GetCurrentRect(i, layoutDest, &cellDest);
        if (cellDest.Width <= 0 || cellDest.Height <= 0)
            continue;

        UINT row = i / 3, col = i % 3;
        if ((col == 0 && (m_hiddenMargins & MeshHiddenMargins::Left))
            || (col == 2 && (m_hiddenMargins & MeshHiddenMargins::Right))
            || (row == 0 && (m_hiddenMargins & MeshHiddenMargins::Top))
            || (row == 2 && (m_hiddenMargins & MeshHiddenMargins::Bottom)))
            continue;

        MilPointAndSizeF dst = { (float)cellDest.X, (float)cellDest.Y, (float)cellDest.Width, (float)cellDest.Height };
        MilPointAndSizeD uv = { (double)cellSource.X, (double)cellSource.Y, (double)cellSource.Width,
                                (double)cellSource.Height };
        if (col == 1)
        {
            uv.X = (double)cellSource.X + 0.5;
            uv.Width = (double)cellSource.Width + 0.0 - 1.0;
        }
        if (row == 1)
        {
            uv.Y = (double)cellSource.Y + 0.5;
            uv.Height = (double)cellSource.Height + 0.0 - 1.0;
        }

        hr = AppendMeshRect(mesh, nullptr, uv, dst, m_fMirror);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x481);
            return hr;
        }
    }
    return hr;
}

// 0x7FF72FA9368 CMeshImage::SetOpacity
void CMeshImage::SetOpacity(float opacity)
{
    int value = (int)floor((double)(opacity * 255.0f) + 0.5);
    BYTE alpha = value > 255 ? 255 : (value < 0 ? 0 : (BYTE)value);
    DWORD color = 0x01010101u * alpha;
    if (color != m_color)
    {
        SetDirtyFlags(2, CMESH2DVISUAL_DIRTY_MESH);
        m_color = color;
    }
}

// 0x7FF72FA9850 CMeshImage::SetBitmapSource
void CMeshImage::SetBitmapSource(CBitmapSource *pSource)
{
    if (pSource != m_pSource)
    {
        ReplaceInterface(m_pSource, pSource);
        SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESH);
    }
}

// 0x7FF72FA9B60 CMeshImage::SetHiddenMargins
void CMeshImage::SetHiddenMargins(UINT flags)
{
    if (m_hiddenMargins != flags)
    {
        m_hiddenMargins = flags;
        SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESH);
    }
}

// 0x7FF72FA9EC8 CMeshImage::SetViewPort
void CMeshImage::SetViewPort(const MilPointAndSizeL *pViewport)
{
    if (pViewport)
        m_viewport = *pViewport;
    else
        memset(&m_viewport, 0, sizeof(m_viewport));
    SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESH);
}

// 0x7FF72FAA118 CMeshImage::SetInsetFromParent
void CMeshImage::SetInsetFromParent(const MARGINS &inset)
{
    if (m_insetFromParent.cxLeftWidth != inset.cxLeftWidth || m_insetFromParent.cxRightWidth != inset.cxRightWidth
        || m_insetFromParent.cyTopHeight != inset.cyTopHeight
        || m_insetFromParent.cyBottomHeight != inset.cyBottomHeight)
    {
        m_insetFromParent = inset;
        SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESHLAYOUT);
    }
}

// 0x7FF72FAA158 CMeshImage::SetGeometry
// Draws the region's rectangles instead of the nine-grid; NULL goes back to the nine-grid.
HRESULT CMeshImage::SetGeometry(HRGN const hrgn)
{
    HRESULT hr = S_OK;
    RGNDATA *pRgnData = nullptr;

    if (!hrgn)
    {
        if (m_pRects)
        {
            m_pRects->~DynArray();
            WPF::g_pProcessHeap->Free(m_pRects);
            m_pRects = nullptr;
        }
        SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESH);
        goto Cleanup;
    }

    {
        SetLastError(0);
        DWORD cb = GetRegionData(hrgn, 0, nullptr);
        if (!cb)
        {
            hr = HrFromLastError();
            MilTrace(hr, 642);
            goto Cleanup;
        }

        pRgnData = (RGNDATA *)GpMalloc(0, cb);
        if (!pRgnData)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0x285);
            goto Cleanup;
        }
        memset(pRgnData, 0, cb);

        SetLastError(0);
        if (!GetRegionData(hrgn, cb, pRgnData))
        {
            hr = HrFromLastError();
            MilTrace(hr, 653);
            goto Cleanup;
        }
    }

    if (!m_pRects)
    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(DynArray<RECT>));
        m_pRects = pv ? new (pv) DynArray<RECT>() : nullptr;
        if (!m_pRects)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0x291);
            goto Cleanup;
        }
    }

    m_pRects->m_cCount = 0;
    if (pRgnData->rdh.nCount)
    {
        RECT *pRects = nullptr;
        hr = m_pRects->AddMultiple(pRgnData->rdh.nCount, &pRects);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x298);
            goto Cleanup;
        }
        memcpy(pRects, pRgnData->Buffer, sizeof(RECT) * pRgnData->rdh.nCount);
    }
    SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESH);

Cleanup:
    GpFree(pRgnData);
    return hr;
}

// 0x7FF72FB2FC0 CMeshImage::SetClip
void CMeshImage::SetClip(const RECT &rc)
{
    if (!EqualRect(&m_clipBounds, &rc))
    {
        m_clipBounds = rc;
        SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESH);
    }
}

// 0x7FF72FBF180 CMeshImage::ReleaseCompositionResources
// Drops the mesh resource (a clone keeps the old one) so the next validation builds a new one.
void CMeshImage::ReleaseCompositionResources()
{
    ReleaseInterface(m_pMeshRes);
    SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESHLAYOUT);
}
