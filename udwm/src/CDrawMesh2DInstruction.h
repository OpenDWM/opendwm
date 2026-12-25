#pragma once

#include "CRenderDataInstruction.h"

class CResource;

// docs/CDrawMesh2DInstruction.md: draws a 2D mesh textured with a bitmap (record 106). Same layout and Initialize as
// CDrawGeometryInstruction (the binary shares the code).
class CDrawMesh2DInstruction : public CRenderDataInstruction
{
public:
    static HRESULT Create(CResource *pMesh, CResource *pTexture, CDrawMesh2DInstruction **ppInstruction);

    CDrawMesh2DInstruction();

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;

protected:
    ~CDrawMesh2DInstruction() override;

    HRESULT Initialize(CResource *pMesh, CResource *pTexture);

    CResource *m_pMesh;     // +0x10
    CResource *m_pTexture;  // +0x18 the CBitmapSource texture
};
static_assert(sizeof(CDrawMesh2DInstruction) == 0x20, "CDrawMesh2DInstruction layout");
