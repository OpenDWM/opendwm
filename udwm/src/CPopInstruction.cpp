#include "CPopInstruction.h"
#include "Globals.h"

// 0x7FF72FD9210 CPopInstruction::Create
HRESULT CPopInstruction::Create(CPopInstruction **ppInstruction)
{
    CPopInstruction *pInstruction = HeapNew<CPopInstruction>();
    if (!pInstruction)
    {
        MilTrace(E_OUTOFMEMORY, 0x1C);
        return E_OUTOFMEMORY;
    }

    *ppInstruction = pInstruction;
    return S_OK;
}

// 0x7FF72FD9288 CPopInstruction::GetInstructionSize
HRESULT CPopInstruction::GetInstructionSize(int *pcb)
{
    *pcb = sizeof(MILRENDERDATA_RECORD) - 4;
    return S_OK;
}

// 0x7FF72FD9298 CPopInstruction::WriteInstruction
HRESULT CPopInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    UNREFERENCED_PARAMETER(pVisual);

    MILRENDERDATA_RECORD *pRecord = (MILRENDERDATA_RECORD *)pv;
    pRecord->Size = sizeof(*pRecord);
    pRecord->Type = MilPop;
    return S_OK;
}
