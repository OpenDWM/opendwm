#pragma once

#include "CRenderDataInstruction.h"

class CResource;

// docs/CPushTransformInstruction.md: pushes a transform for the records that follow (record 119), until a
// CPopInstruction.
class CPushTransformInstruction : public CRenderDataInstruction
{
public:
    static HRESULT Create(CResource *pTransform, CPushTransformInstruction **ppInstruction);

    CPushTransformInstruction();

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;

protected:
    ~CPushTransformInstruction() override;

    HRESULT Initialize(CResource *pTransform);

    CResource *m_pTransform;    // +0x10
};
static_assert(sizeof(CPushTransformInstruction) == 0x18, "CPushTransformInstruction layout");

// Record shared by CPushTransformInstruction and CDrawScene3DInstruction. The binary leaves the last DWORD
// unwritten (uninitialized heap bytes); it is zeroed here.
struct MILRENDERDATA_RESOURCE16
{
    MILRENDERDATA_RECORD Header;
    HMIL_RESOURCE hResource;
    UINT Reserved;
};
