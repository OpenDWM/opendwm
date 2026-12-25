#pragma once

#include "CRenderDataInstruction.h"

class CResource;
class CGlassColorizationResources;

// docs/CDrawGlassInstruction.md: draws glass (record 105) over up to four glass geometries (top, left, right,
// bottom bands), with the colorization read from the window's CGlassColorizationResources at write time.
class CDrawGlassInstruction : public CRenderDataInstruction
{
public:
    static HRESULT Create(CResource *pGeometry0, CResource *pGeometry1, CResource *pGeometry2, CResource *pGeometry3,
                          CGlassColorizationResources *pColorization, CDrawGlassInstruction **ppInstruction);

    CDrawGlassInstruction();

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;

protected:
    ~CDrawGlassInstruction() override;

    HRESULT Initialize(CResource *pGeometry0, CResource *pGeometry1, CResource *pGeometry2, CResource *pGeometry3,
                       CGlassColorizationResources *pColorization);

    CResource *m_rgpGeometry[4];                    // +0x10 [0] must be set; the others may be NULL
    CGlassColorizationResources *m_pColorization;   // +0x30
};
static_assert(sizeof(CDrawGlassInstruction) == 0x38, "CDrawGlassInstruction layout");
