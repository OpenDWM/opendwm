#include "CTopLevelMesh2DVisual.h"
#include "CBitmapSource.h"
#include "CDesktopManager.h"
#include "CDrawMesh2DInstruction.h"
#include "CMeshImage.h"
#include "CResource.h"
#include "Globals.h"

#pragma pack(push, 4)
struct MILCMD_GEOMETRY2DGROUP_HEADER    // 129
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT cbHandles;
};
#pragma pack(pop)

const UINT MilCmdGeometry2DGroupUpdate = 129;

static inline bool IsLivePreviewImage(UINT i)
{
    return i >= CTopLevelMesh2DVisual::c_iFirstLivePreviewImage && i <= CTopLevelMesh2DVisual::c_iLastLivePreviewImage;
}

// 0x7FF72FB12E8 CTopLevelMesh2DVisual::CTopLevelMesh2DVisual
CTopLevelMesh2DVisual::CTopLevelMesh2DVisual()
{
}

// 0x7FF72FBB4C0 CTopLevelMesh2DVisual::~CTopLevelMesh2DVisual
CTopLevelMesh2DVisual::~CTopLevelMesh2DVisual()
{
}

// 0x7FF72FBEA68 CTopLevelMesh2DVisual::CloneVisualTree
// During a live-preview clone the frame is cloned as a plain canvas (its mesh is drawn by the preview instead).
HRESULT CTopLevelMesh2DVisual::CloneVisualTree(CVisual **ppClone)
{
    HRESULT hr;
    if (m_fCloneAsCanvas)
    {
        hr = CCanvas::CloneVisualTree(ppClone);
        if (FAILED(hr))
            MilTrace(hr, 0x7F);
    }
    else
    {
        hr = CMesh2DVisual::CloneVisualTree(ppClone);
        if (FAILED(hr))
            MilTrace(hr, 0x83);
    }
    return hr;
}

// 0x7FF72FA81C4 CTopLevelMesh2DVisual::UpdateMesh
// CMesh2DVisual::UpdateMesh, except that images 13..22 are validated but not drawn.
HRESULT CTopLevelMesh2DVisual::UpdateMesh()
{
    RECT rcClip;
    const RECT *prcClip = GetMeshClip(&rcClip);
    CResource *pMeshList = nullptr;
    CResource *pTexture = nullptr;

    HRESULT hr = ClearInstructions();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x34);
        return hr;
    }

    hr = CResource::Create(TYPE_GEOMETRY2DGROUP, m_pVisualRes->GetChannel(), &pMeshList);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x3C);
        goto Cleanup;
    }

    {
        UINT count = m_meshImages.GetCount();
        UINT cDrawn = 0;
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
                    MilTrace(hr, 0x4E);
                    goto Cleanup;
                }
                if (!IsLivePreviewImage(i))
                    ++cDrawn;
            }
        }

        if (!pTexture)
            goto Cleanup;

        MILCMD_GEOMETRY2DGROUP_HEADER cmd = { MilCmdGeometry2DGroupUpdate, 0, 4 * cDrawn };
        hr = pMeshList->BeginCommand(&cmd, sizeof(cmd), 4 * cDrawn);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x5C);
            goto Cleanup;
        }

        for (UINT i = 0; i < count; ++i)
        {
            if (IsLivePreviewImage(i))
                continue;
            CMeshImage *pImage = m_meshImages[i];
            if (pImage->m_pSource && pImage->m_pSource->GetResource())
            {
                HMIL_RESOURCE hMesh = pImage->m_pMeshRes->GetHandle();
                hr = pMeshList->AppendCommandData(&hMesh, sizeof(hMesh));
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x68);
                    pMeshList->EndCommand();    // the original leaves the command open here
                    goto Cleanup;
                }
            }
        }

        hr = pMeshList->EndCommand();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x6D);
            goto Cleanup;
        }

        hr = AddDrawMesh2DInstruction(pTexture, pMeshList);
        if (FAILED(hr))
            MilTrace(hr, 0x6E);
    }

Cleanup:
    ReleaseInterface(pMeshList);
    return hr;
}

// 0x7FF72FD9030 CTopLevelMesh2DVisual::GetInstructionForLivePreview
// A mesh instruction drawing images 13..22 (13..26 with drop shadows on), textured with the last image's texture.
HRESULT CTopLevelMesh2DVisual::GetInstructionForLivePreview(bool fWithShadow, CDrawMesh2DInstruction **ppInstruction)
{
    CResource *pMeshList = nullptr;
    HRESULT hr = CResource::Create(TYPE_GEOMETRY2DGROUP, m_pVisualRes->GetChannel(), &pMeshList);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x9C);
        goto Cleanup;
    }

    {
        CResource *pTexture = nullptr;
        for (UINT i = m_meshImages.GetCount(); i-- > 0;)
        {
            CMeshImage *pImage = m_meshImages[i];
            pTexture = pImage->m_pSource ? pImage->m_pSource->GetResource() : nullptr;
            if (pTexture)
                break;
        }
        if (!pTexture)
            goto Cleanup;

        UINT iLast = (fWithShadow && CDesktopManager::s_pDesktopManagerInstance->m_fDropShadow)
                     ? c_iLastLivePreviewImageWithShadow : c_iLastLivePreviewImage;
        UINT cHandles = iLast - (c_iFirstLivePreviewImage - 1);
        MILCMD_GEOMETRY2DGROUP_HEADER cmd = { MilCmdGeometry2DGroupUpdate, 0, 4 * cHandles };
        hr = pMeshList->BeginCommand(&cmd, sizeof(cmd), 4 * cHandles);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xAE);
            goto Cleanup;
        }

        for (UINT i = c_iFirstLivePreviewImage; i <= iLast; ++i)
        {
            HMIL_RESOURCE hMesh = m_meshImages[i]->m_pMeshRes->GetHandle();
            hr = pMeshList->AppendCommandData(&hMesh, sizeof(hMesh));
            if (FAILED(hr))
            {
                MilTrace(hr, 0xB3);
                pMeshList->EndCommand();        // the original leaves the command open here
                goto Cleanup;
            }
        }

        hr = pMeshList->EndCommand();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xB6);
            goto Cleanup;
        }

        hr = CDrawMesh2DInstruction::Create(pMeshList, pTexture, ppInstruction);
        if (FAILED(hr))
            MilTrace(hr, 0xB8);
    }

Cleanup:
    ReleaseInterface(pMeshList);
    return hr;
}
