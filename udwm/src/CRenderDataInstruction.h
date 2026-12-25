#pragma once

#include "CBaseObject.h"
#include "milcore.h"

class CVisual;

// Abstract base of the C*Instruction classes (name from CVisual::AddInstruction(CRenderDataInstruction *)).
// CVisual::UpdateRenderData sums GetInstructionSize + 4 over a visual's instructions, then has each one write
// its records into the opcode 25 stream. A record is [DWORD size][DWORD type][payload], where size includes
// the size field itself. The vtable is {deleting dtor, GetInstructionSize, WriteInstruction}.
class CRenderDataInstruction : public CBaseObject
{
public:
    // *pcb = record bytes - 4 (0 to write nothing).
    virtual HRESULT GetInstructionSize(int *pcb) = 0;
    virtual HRESULT WriteInstruction(void *pv, const CVisual *pVisual) = 0;
};

// Header of every render-data record.
struct MILRENDERDATA_RECORD
{
    UINT Size;
    MILRENDERDATA Type;
};
