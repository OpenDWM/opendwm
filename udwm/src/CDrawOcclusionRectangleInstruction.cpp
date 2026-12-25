#include "CDrawOcclusionRectangleInstruction.h"
#include "CVisual.h"
#include "Globals.h"

#pragma pack(push, 4)
struct MILRENDERDATA_DRAWOCCLUSIONRECTANGLE
{
    MILRENDERDATA_RECORD Header;
    MilPointAndSizeD Rect;
};
#pragma pack(pop)
static_assert(sizeof(MILRENDERDATA_DRAWOCCLUSIONRECTANGLE) == 40, "MILRENDERDATA_DRAWOCCLUSIONRECTANGLE");

// 0x7FF72FD1CF4 CDrawOcclusionRectangleInstruction::CDrawOcclusionRectangleInstruction
CDrawOcclusionRectangleInstruction::CDrawOcclusionRectangleInstruction()
{
}

// 0x7FF72FD1D50 CDrawOcclusionRectangleInstruction::~CDrawOcclusionRectangleInstruction
CDrawOcclusionRectangleInstruction::~CDrawOcclusionRectangleInstruction()
{
}

// 0x7FF72FD1D68 CDrawOcclusionRectangleInstruction::Create
HRESULT CDrawOcclusionRectangleInstruction::Create(const MARGINS &margins,
                                                   CDrawOcclusionRectangleInstruction **ppInstruction)
{
    CDrawOcclusionRectangleInstruction *pInstruction = HeapNew<CDrawOcclusionRectangleInstruction>();
    if (!pInstruction)
    {
        MilTrace(E_OUTOFMEMORY, 0x2C);
        return E_OUTOFMEMORY;
    }

    pInstruction->m_margins = margins;
    *ppInstruction = pInstruction;
    return S_OK;
}

// 0x7FF72FD1DEC CDrawOcclusionRectangleInstruction::GetInstructionSize
HRESULT CDrawOcclusionRectangleInstruction::GetInstructionSize(int *pcb)
{
    *pcb = sizeof(MILRENDERDATA_DRAWOCCLUSIONRECTANGLE) - 4;
    return S_OK;
}

// 0x7FF72FD1DFC CDrawOcclusionRectangleInstruction::WriteInstruction
HRESULT CDrawOcclusionRectangleInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    int cb = 0;
    GetInstructionSize(&cb);

    MILRENDERDATA_DRAWOCCLUSIONRECTANGLE *pRecord = (MILRENDERDATA_DRAWOCCLUSIONRECTANGLE *)pv;
    pRecord->Header.Size = cb + 4;
    pRecord->Header.Type = MilDrawOcclusionRectangle;
    pRecord->Rect.X = (double)m_margins.cxLeftWidth;
    pRecord->Rect.Y = (double)m_margins.cyTopHeight;

    int width = pVisual->GetSize().cx - m_margins.cxRightWidth - m_margins.cxLeftWidth;
    int height = pVisual->GetSize().cy - m_margins.cyBottomHeight - m_margins.cyTopHeight;
    pRecord->Rect.Width = (double)(width < 0 ? 0 : width);
    pRecord->Rect.Height = (double)(height < 0 ? 0 : height);
    return S_OK;
}
