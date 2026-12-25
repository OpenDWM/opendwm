#pragma once

#include "CRenderDataInstruction.h"

// docs/CPopInstruction.md: ends the scope of a CPushTransformInstruction (record 120, no payload).
class CPopInstruction : public CRenderDataInstruction
{
public:
    static HRESULT Create(CPopInstruction **ppInstruction);

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;
};
static_assert(sizeof(CPopInstruction) == 0x10, "CPopInstruction layout");
