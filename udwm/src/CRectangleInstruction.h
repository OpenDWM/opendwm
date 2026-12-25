#pragma once

#include "CRenderDataInstruction.h"

class CResource;

// docs/CRectangleInstruction.md: a filled rectangle (record 109) with its own fill brush, solid (opcode 139)
// or linear gradient (opcode 140). Changing the fill doesn't change the record; the owner marks its visual dirty.
class CRectangleInstruction : public CRenderDataInstruction
{
public:
    static HRESULT Create(MIL_CHANNEL__ *const pChannel, CRectangleInstruction **ppInstruction);

    CRectangleInstruction();

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;

    HRESULT SetSolidFill(const D3DCOLORVALUE &color, double opacity, CResource *pOpacityAnimation);
    HRESULT SetLinearGradientFill(bool unused, const D3DCOLORVALUE &colorStart, const D3DCOLORVALUE &colorEnd,
                                  double opacity, CResource *pOpacityAnimation);
    void SetRect(const MilPointAndSizeD *pRect);

protected:
    ~CRectangleInstruction() override;

    HRESULT Initialize(MIL_CHANNEL__ *const pChannel);

public:
    CResource *m_pOpacityAnimation; // +0x10 the brush's hOpacityAnimations (a double resource)
    CResource *m_pFill;             // +0x18 TYPE_SOLIDCOLORBRUSH or TYPE_LINEARGRADIENTBRUSH, created on first use
    MilPointAndSizeD m_rect;        // +0x20
    MIL_CHANNEL__ *m_pChannel;      // +0x40 not reference counted
};
static_assert(offsetof(CRectangleInstruction, m_rect) == 0x20, "CRectangleInstruction layout");
static_assert(sizeof(CRectangleInstruction) == 0x48, "CRectangleInstruction layout");
