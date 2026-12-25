#pragma once

#include "CMesh2DVisual.h"

class CDrawMesh2DInstruction;

// docs/CTopLevelMesh2DVisual.md: a window frame's mesh visual. Images 13..22 (and 23..26 with drop shadows) are
// the parts Aero Peek draws separately, so they are left out of the frame's own mesh.
class CTopLevelMesh2DVisual : public CMesh2DVisual
{
public:
    static const UINT c_iFirstLivePreviewImage = 13;
    static const UINT c_iLastLivePreviewImage = 22;
    static const UINT c_iLastLivePreviewImageWithShadow = 26;

    HRESULT CloneVisualTree(CVisual **ppClone) override;
    HRESULT UpdateMesh() override;

    HRESULT GetInstructionForLivePreview(bool fWithShadow, CDrawMesh2DInstruction **ppInstruction);

    CTopLevelMesh2DVisual();

protected:
    ~CTopLevelMesh2DVisual() override;

    friend class CTopLevelWindow;  // Initialize (CVisual slot 1) on the frame mesh it creates

public:
    bool m_fCloneAsCanvas;  // +0x108 set by CTopLevelWindow::CloneVisualTreeForLivePreview
};
static_assert(offsetof(CTopLevelMesh2DVisual, m_fCloneAsCanvas) == 0x108, "CTopLevelMesh2DVisual layout");
static_assert(sizeof(CTopLevelMesh2DVisual) == 0x110, "CTopLevelMesh2DVisual layout");
