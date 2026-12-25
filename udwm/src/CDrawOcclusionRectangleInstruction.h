#pragma once

#include "CRenderDataInstruction.h"

// docs/CDrawOcclusionRectangleInstruction.md: an occlusion rectangle (record 107), the visual's bounds inset by
// margins, computed at write time.
class CDrawOcclusionRectangleInstruction : public CRenderDataInstruction
{
public:
    static HRESULT Create(const MARGINS &margins, CDrawOcclusionRectangleInstruction **ppInstruction);

    CDrawOcclusionRectangleInstruction();

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;

protected:
    ~CDrawOcclusionRectangleInstruction() override;

    MARGINS m_margins;  // +0x10
};
static_assert(sizeof(CDrawOcclusionRectangleInstruction) == 0x20, "CDrawOcclusionRectangleInstruction layout");
