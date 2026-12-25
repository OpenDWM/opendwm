#pragma once

#include "CRenderDataInstruction.h"

// docs/CDrawVisualTreeInstruction.md: draws another visual's composition tree at this point (record 108).
class CDrawVisualTreeInstruction : public CRenderDataInstruction
{
public:
    static HRESULT Create(CVisual *pVisual, CDrawVisualTreeInstruction **ppInstruction);

    CDrawVisualTreeInstruction();

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;

protected:
    ~CDrawVisualTreeInstruction() override;

    HRESULT Initialize(CVisual *pVisual);

    CVisual *m_pVisual;     // +0x10
};
static_assert(sizeof(CDrawVisualTreeInstruction) == 0x18, "CDrawVisualTreeInstruction layout");
