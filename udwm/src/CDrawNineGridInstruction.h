#pragma once

#include "CRenderDataInstruction.h"

class CResource;
class CBitmapSource;

// Edges of a nine-grid: x[0..3] then y[0..3].
struct NineGridLayout
{
    int x[4];
    int y[4];
};

// docs/CDrawNineGridInstruction.md: draws a bitmap as a nine-slice. Each visible source cell gets an image
// brush; at write time the visual's bounds (grown by the outset) are split the same way and each cell becomes
// a rectangle record (109) filled with its brush.
class CDrawNineGridInstruction : public CRenderDataInstruction
{
public:
    static HRESULT Create(CBitmapSource *pBitmap, CDrawNineGridInstruction **ppInstruction);
    static void GetNineGridLayout(MARGINS margins, const MilPointAndSizeL &rect, NineGridLayout *pLayout);
    static void GetCurrentRect(UINT iCell, NineGridLayout &layout, MilPointAndSizeL *pRect);

    CDrawNineGridInstruction();

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;

protected:
    ~CDrawNineGridInstruction() override;

    HRESULT Initialize(CBitmapSource *pBitmap);

public:
    MARGINS m_margins;          // +0x10 source insets (CBitmapSource+0x20)
    MARGINS m_outset;           // +0x20 destination outset (CBitmapSource+0x30)
    CResource *m_rgpCells[9];   // +0x30 row-major cell brushes, NULL for empty cells
    int m_cVisibleCells;        // +0x78
};
static_assert(offsetof(CDrawNineGridInstruction, m_cVisibleCells) == 0x78, "CDrawNineGridInstruction layout");
static_assert(sizeof(CDrawNineGridInstruction) == 0x80, "CDrawNineGridInstruction layout");
