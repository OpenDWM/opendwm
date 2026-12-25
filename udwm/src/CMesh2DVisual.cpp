#include "CMesh2DVisual.h"
#include "CBitmapSource.h"
#include "CDrawMesh2DInstruction.h"
#include "CMeshImage.h"
#include "CResource.h"
#include "Globals.h"

#pragma pack(push, 4)
struct MILCMD_GEOMETRY2DGROUP       // 129, followed by the mesh handles
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT cbHandles;
};
#pragma pack(pop)

const UINT MilCmdGeometry2DGroup = 129;

// 0x7FF72FB1310 CMesh2DVisual::CMesh2DVisual
CMesh2DVisual::CMesh2DVisual()
{
}

// 0x7FF72FBB4D4 CMesh2DVisual::~CMesh2DVisual
CMesh2DVisual::~CMesh2DVisual()
{
    RemoveAllMeshImages();
    WPF::g_pProcessHeap->Free(m_pClipMargins);
}

// PORT10: not in the original, whose plain mesh visuals are its subclasses' (CTopLevelMesh2DVisual, CButton,
// CAnimatedGlassSheet). A mesh visual of its own: an accent's drop shadows (CTopLevelWindow::UpdateAccentShadows).
HRESULT CMesh2DVisual::Create(MIL_CHANNEL__ *const pChannel, CMesh2DVisual **ppVisual)
{
    if (!ppVisual)
    {
        MilTrace(E_INVALIDARG, 40061);
        return E_INVALIDARG;
    }

    CMesh2DVisual *pVisual = HeapNew<CMesh2DVisual>();
    if (!pVisual)
    {
        MilTrace(E_OUTOFMEMORY, 40061);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pVisual->Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 40061);
        pVisual->Release();
        return hr;
    }

    *ppVisual = pVisual;
    return hr;
}

// 0x7FF72FB1190 CMesh2DVisual::Initialize
HRESULT CMesh2DVisual::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CCanvas::Initialize(pChannel);
    if (FAILED(hr))
        MilTrace(hr, 0x3C);
    return hr;
}

// 0x7FF72FA3070 CMesh2DVisual::ValidateVisualPostSubgraph
// Lays out the mesh images, rebuilds the mesh and resends the render data.
HRESULT CMesh2DVisual::ValidateVisualPostSubgraph()
{
    HRESULT hr = S_OK;
    if (m_dirtyFlags & CMESH2DVISUAL_DIRTY_MESHLAYOUT)
    {
        UpdateMeshLayout();
        m_dirtyFlags &= ~CMESH2DVISUAL_DIRTY_MESHLAYOUT;
    }
    if (m_dirtyFlags & CMESH2DVISUAL_DIRTY_MESH)
    {
        hr = UpdateMesh();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xB6);
            return hr;
        }
        m_dirtyFlags &= ~CMESH2DVISUAL_DIRTY_MESH;
    }
    if (m_dirtyFlags & VISUAL_DIRTY_RENDERDATA)
    {
        hr = UpdateRenderData();
        if (FAILED(hr))
            MilTrace(hr, 0xBD);
        else
            m_dirtyFlags &= ~VISUAL_DIRTY_RENDERDATA;
    }
    return hr;
}

// 0x7FF72FB03B0 CMesh2DVisual::UpdateLayout
HRESULT CMesh2DVisual::UpdateLayout()
{
    HRESULT hr = CCanvas::UpdateLayout();
    if (FAILED(hr))
        MilTrace(hr, 0xCF);
    else
        SetDirtyFlags(CMESH2DVISUAL_DIRTY_MESHLAYOUT);
    return hr;
}

// 0x7FF72FA4920 CMesh2DVisual::UpdateMeshLayout
// Canvas layout of each image inside this visual.
void CMesh2DVisual::UpdateMeshLayout()
{
    for (UINT i = 0; i < m_meshImages.GetCount(); ++i)
    {
        CMeshImage *pImage = m_meshImages[i];
        POINT pt;
        SIZE size;
        if (DoCanvasLayout(m_size, pImage->m_insetFromParent, pImage->m_size, &pt, &size))
        {
            pImage->SetOffset(pt);
            pImage->SetSize(size);
        }
    }
}

// 0x7FF72FA71D0 CMesh2DVisual::InsertMeshImageAtIndex
HRESULT CMesh2DVisual::InsertMeshImageAtIndex(CMeshImage *pImage, UINT index)
{
    HRESULT hr;
    if (index > m_meshImages.GetCount())
    {
        hr = E_INVALIDARG;
        MilTrace(hr, 0x1AC);
        MilTrace(hr, 0x78);
        return hr;
    }

    hr = m_meshImages.AddMultiple(1, nullptr);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1B5);
        MilTrace(hr, 0x78);
        return hr;
    }
    for (UINT i = m_meshImages.GetCount() - 1; i > index; --i)
        m_meshImages[i] = m_meshImages[i - 1];
    m_meshImages[index] = pImage;

    pImage->AddRef();
    pImage->m_pOwner = this;
    SetDirtyFlags(CMESH2DVISUAL_DIRTY_MESH);
    return hr;
}

// 0x7FF72FA7294 CMesh2DVisual::RemoveMeshImage
// Releases the image even if it isn't in the list (callers only pass members).
void CMesh2DVisual::RemoveMeshImage(CMeshImage *pImage)
{
    UINT count = m_meshImages.GetCount();
    for (UINT i = 0; i < count; ++i)
    {
        if (m_meshImages[i] == pImage)
        {
            for (UINT j = i; j + 1 < count; ++j)
                m_meshImages[j] = m_meshImages[j + 1];
            --m_meshImages.m_cCount;
            break;
        }
    }

    pImage->m_pOwner = nullptr;
    pImage->Release();
    SetDirtyFlags(CMESH2DVISUAL_DIRTY_MESH);
}

// 0x7FF72FA7308 CMesh2DVisual::InsertAfterMeshImage
// After pAfter, or at the bottom when it is NULL.
HRESULT CMesh2DVisual::InsertAfterMeshImage(CMeshImage *pImage, CMeshImage *pAfter)
{
    UINT index = 0;
    if (pAfter)
    {
        UINT i;
        for (i = 0; i < m_meshImages.GetCount(); ++i)
        {
            if (m_meshImages[i] == pAfter)
                break;
        }
        if (i == m_meshImages.GetCount())
        {
            MilTrace(E_INVALIDARG, 0x5F);
            return E_INVALIDARG;
        }
        index = i + 1;
    }

    HRESULT hr = InsertMeshImageAtIndex(pImage, index);
    if (FAILED(hr))
        MilTrace(hr, 0x66);
    return hr;
}

// 0x7FF72FB1A0C CMesh2DVisual::AddMeshImage
HRESULT CMesh2DVisual::AddMeshImage(CMeshImage *pImage)
{
    return InsertMeshImageAtIndex(pImage, m_meshImages.GetCount());
}

// 0x7FF72FBB520 CMesh2DVisual::RemoveAllMeshImages
void CMesh2DVisual::RemoveAllMeshImages()
{
    for (UINT i = 0; i < m_meshImages.GetCount(); ++i)
    {
        m_meshImages[i]->m_pOwner = nullptr;
        m_meshImages[i]->Release();
    }
    m_meshImages.Reset();
    SetDirtyFlags(CMESH2DVISUAL_DIRTY_MESH);
}

// 0x7FF72FBE3C8 CMesh2DVisual::SetClipMargins
HRESULT CMesh2DVisual::SetClipMargins(const MARGINS *pMargins)
{
    if (!pMargins)
    {
        if (!m_pClipMargins)
            return S_OK;
        WPF::g_pProcessHeap->Free(m_pClipMargins);
        m_pClipMargins = nullptr;
    }
    else if (!m_pClipMargins)
    {
        m_pClipMargins = (MARGINS *)WPF::g_pProcessHeap->Alloc(sizeof(MARGINS));
        if (!m_pClipMargins)
        {
            MilTrace(E_OUTOFMEMORY, 0x171);
            return E_OUTOFMEMORY;
        }
        *m_pClipMargins = *pMargins;
    }
    else if (pMargins->cxLeftWidth != m_pClipMargins->cxLeftWidth
             || pMargins->cxRightWidth != m_pClipMargins->cxRightWidth
             || pMargins->cyTopHeight != m_pClipMargins->cyTopHeight
             || pMargins->cyBottomHeight != m_pClipMargins->cyBottomHeight)
    {
        *m_pClipMargins = *pMargins;
    }
    else
    {
        return S_OK;
    }

    SetDirtyFlags(CMESH2DVISUAL_DIRTY_MESH);
    return S_OK;
}

const RECT *CMesh2DVisual::GetMeshClip(RECT *prc) const
{
    if (!m_pClipMargins)
        return nullptr;
    prc->left = m_pClipMargins->cxLeftWidth;
    prc->top = m_pClipMargins->cyTopHeight;
    prc->right = m_size.cx - m_pClipMargins->cxRightWidth;
    prc->bottom = m_size.cy - m_pClipMargins->cyBottomHeight;
    return prc;
}

// 0x7FF72FA7D88 CMesh2DVisual::AddDrawMesh2DInstruction
HRESULT CMesh2DVisual::AddDrawMesh2DInstruction(CResource *pTexture, CResource *pMeshList)
{
    CDrawMesh2DInstruction *pInstruction = nullptr;
    HRESULT hr = CDrawMesh2DInstruction::Create(pMeshList, pTexture, &pInstruction);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x151);
    }
    else
    {
        hr = AddInstruction(pInstruction);
        if (FAILED(hr))
            MilTrace(hr, 0x153);
    }
    ReleaseInterface(pInstruction);
    return hr;
}

// 0x7FF72FB18B8 CMesh2DVisual::UpdateMesh
// Validates every image that has a texture (clipped to the clip margins), then draws them as one mesh list with
// the first texture found.
HRESULT CMesh2DVisual::UpdateMesh()
{
    RECT rcClip;
    const RECT *prcClip = GetMeshClip(&rcClip);
    CResource *pMeshList = nullptr;
    CResource *pTexture = nullptr;

    HRESULT hr = ClearInstructions();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x109);
        return hr;
    }

    hr = CResource::Create(TYPE_GEOMETRY2DGROUP, m_pVisualRes->GetChannel(), &pMeshList);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x111);
        goto Cleanup;
    }

    {
        UINT count = m_meshImages.GetCount();
        UINT cValid = 0;
        for (UINT i = 0; i < count; ++i)
        {
            CMeshImage *pImage = m_meshImages[i];
            CResource *pImageTexture = pImage->m_pSource ? pImage->m_pSource->GetResource() : nullptr;
            if (!pTexture)
                pTexture = pImageTexture;
            if (pImageTexture)
            {
                pImage->SetMarginClip(prcClip);
                hr = pImage->Validate();
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x123);
                    goto Cleanup;
                }
                ++cValid;
            }
        }

        if (!pTexture)
            goto Cleanup;

        MILCMD_GEOMETRY2DGROUP cmd = { MilCmdGeometry2DGroup, 0, 4 * cValid };
        hr = pMeshList->BeginCommand(&cmd, sizeof(cmd), 4 * cValid);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x12C);
            goto Cleanup;
        }

        for (UINT i = 0; i < count; ++i)
        {
            CMeshImage *pImage = m_meshImages[i];
            if (pImage->m_pSource && pImage->m_pSource->GetResource())
            {
                HMIL_RESOURCE hMesh = pImage->m_pMeshRes->GetHandle();
                hr = pMeshList->AppendCommandData(&hMesh, sizeof(hMesh));
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x135);
                    pMeshList->EndCommand();    // the original leaves the command open here
                    goto Cleanup;
                }
            }
        }

        hr = pMeshList->EndCommand();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x139);
            goto Cleanup;
        }

        hr = AddDrawMesh2DInstruction(pTexture, pMeshList);
        if (FAILED(hr))
            MilTrace(hr, 0x13A);
    }

Cleanup:
    ReleaseInterface(pMeshList);
    return hr;
}

// 0x7FF72FBF110 CMesh2DVisual::CloneVisualTree
// The clone is a plain canvas sharing this visual's mesh instruction; this visual's images drop their mesh
// resources so its next validation builds new ones and the clone keeps the old ones.
HRESULT CMesh2DVisual::CloneVisualTree(CVisual **ppClone)
{
    HRESULT hr = CCanvas::CloneVisualTree(ppClone);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x187);
        return hr;
    }

    for (UINT i = 0; i < m_meshImages.GetCount(); ++i)
        m_meshImages[i]->ReleaseCompositionResources();
    return hr;
}
