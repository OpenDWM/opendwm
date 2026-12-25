#pragma once

#include "CRenderDataInstruction.h"

class CResource;

// docs/CDrawScene3DInstruction.md: draws a Scene3D resource (record 115).
class CDrawScene3DInstruction : public CRenderDataInstruction
{
public:
    static HRESULT Create(CResource *pScene, CDrawScene3DInstruction **ppInstruction);

    CDrawScene3DInstruction();

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;

protected:
    ~CDrawScene3DInstruction() override;

    HRESULT Initialize(CResource *pScene);

    CResource *m_pScene;    // +0x10
};
static_assert(sizeof(CDrawScene3DInstruction) == 0x18, "CDrawScene3DInstruction layout");
