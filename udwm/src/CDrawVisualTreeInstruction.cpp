#include "CDrawVisualTreeInstruction.h"
#include "CResource.h"
#include "CVisual.h"
#include "Globals.h"

struct MILRENDERDATA_DRAWVISUALTREE
{
    MILRENDERDATA_RECORD Header;
    HMIL_RESOURCE hVisual;
};

// 0x7FF72FC44AC CDrawVisualTreeInstruction::CDrawVisualTreeInstruction
CDrawVisualTreeInstruction::CDrawVisualTreeInstruction()
{
}

// 0x7FF72FC4470 CDrawVisualTreeInstruction::~CDrawVisualTreeInstruction
CDrawVisualTreeInstruction::~CDrawVisualTreeInstruction()
{
    ReleaseInterface(m_pVisual);
}

// 0x7FF72FC476C CDrawVisualTreeInstruction::Create
HRESULT CDrawVisualTreeInstruction::Create(CVisual *pVisual, CDrawVisualTreeInstruction **ppInstruction)
{
    CDrawVisualTreeInstruction *pInstruction = HeapNew<CDrawVisualTreeInstruction>();
    if (!pInstruction)
    {
        MilTrace(E_OUTOFMEMORY, 0x2C);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pInstruction->Initialize(pVisual);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x2E);
        pInstruction->Release();
        return hr;
    }

    *ppInstruction = pInstruction;
    return hr;
}

// 0x7FF72FC47F0 CDrawVisualTreeInstruction::Initialize
// Called once on a new object; the original doesn't release a previous visual (there is none).
HRESULT CDrawVisualTreeInstruction::Initialize(CVisual *pVisual)
{
    ReplaceInterface(m_pVisual, pVisual);
    return S_OK;
}

// 0x7FF72FC44D0 CDrawVisualTreeInstruction::GetInstructionSize
HRESULT CDrawVisualTreeInstruction::GetInstructionSize(int *pcb)
{
    *pcb = sizeof(MILRENDERDATA_DRAWVISUALTREE) - 4;
    return S_OK;
}

// 0x7FF72FC44E0 CDrawVisualTreeInstruction::WriteInstruction
// Writes the child visual's resource handle (0 when it has none).
HRESULT CDrawVisualTreeInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    UNREFERENCED_PARAMETER(pVisual);

    MILRENDERDATA_DRAWVISUALTREE *pRecord = (MILRENDERDATA_DRAWVISUALTREE *)pv;
    pRecord->Header.Size = sizeof(*pRecord);
    pRecord->Header.Type = MilDrawVisualTree;
    pRecord->hVisual = m_pVisual ? GetHandle(m_pVisual->GetVisualResource()) : 0;
    return S_OK;
}
