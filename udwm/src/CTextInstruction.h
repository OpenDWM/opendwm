#pragma once

#include "CRenderDataInstruction.h"

// docs/CTextInstruction.md: draws a glyph run with a brush (record 114). Holds raw handles owned by the CText
// that creates it; CText rebuilds the instruction whenever those resources change.
class CTextInstruction : public CRenderDataInstruction
{
public:
    CTextInstruction(HMIL_RESOURCE hBrush, HMIL_RESOURCE hGlyphRun);

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;

    HMIL_RESOURCE m_hBrush;     // +0x10
    HMIL_RESOURCE m_hGlyphRun;  // +0x14
};
static_assert(sizeof(CTextInstruction) == 0x18, "CTextInstruction layout");
