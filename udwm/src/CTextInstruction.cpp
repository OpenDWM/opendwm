#include "CTextInstruction.h"

struct MILRENDERDATA_DRAWGLYPHRUN
{
    MILRENDERDATA_RECORD Header;
    HMIL_RESOURCE hBrush;
    HMIL_RESOURCE hGlyphRun;
};

// 0x7FF72FB3764 CTextInstruction::CTextInstruction
CTextInstruction::CTextInstruction(HMIL_RESOURCE hBrush, HMIL_RESOURCE hGlyphRun)
    : m_hBrush(hBrush), m_hGlyphRun(hGlyphRun)
{
}

// 0x7FF72FA798C CDrawScene3DInstruction::GetInstructionSize (folded)
HRESULT CTextInstruction::GetInstructionSize(int *pcb)
{
    *pcb = sizeof(MILRENDERDATA_DRAWGLYPHRUN) - 4;
    return S_OK;
}

// 0x7FF72FB2E04 CTextInstruction::WriteInstruction
HRESULT CTextInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    UNREFERENCED_PARAMETER(pVisual);

    MILRENDERDATA_DRAWGLYPHRUN *pRecord = (MILRENDERDATA_DRAWGLYPHRUN *)pv;
    pRecord->Header.Size = sizeof(*pRecord);
    pRecord->Header.Type = MilDrawGlyphRun;
    pRecord->hBrush = m_hBrush;
    pRecord->hGlyphRun = m_hGlyphRun;
    return S_OK;
}
