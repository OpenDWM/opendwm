#include "CDrawScene3DInstruction.h"
#include "CPushTransformInstruction.h"
#include "CResource.h"
#include "Globals.h"

// 0x7FF72FAED6C CDrawScene3DInstruction::CDrawScene3DInstruction
CDrawScene3DInstruction::CDrawScene3DInstruction()
{
}

// 0x7FF72FACDB0 CDrawScene3DInstruction::~CDrawScene3DInstruction
CDrawScene3DInstruction::~CDrawScene3DInstruction()
{
    ReleaseInterface(m_pScene);
}

// 0x7FF72FAEF48 CDrawScene3DInstruction::Create
HRESULT CDrawScene3DInstruction::Create(CResource *pScene, CDrawScene3DInstruction **ppInstruction)
{
    CDrawScene3DInstruction *pInstruction = HeapNew<CDrawScene3DInstruction>();
    if (!pInstruction)
    {
        MilTrace(E_OUTOFMEMORY, 0x2F);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pInstruction->Initialize(pScene);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x31);
        pInstruction->Release();
        return hr;
    }

    *ppInstruction = pInstruction;
    return hr;
}

// 0x7FF72FAEFCC CPushTransformInstruction::Initialize (shared code)
HRESULT CDrawScene3DInstruction::Initialize(CResource *pScene)
{
    ReplaceInterface(m_pScene, pScene);
    return S_OK;
}

// 0x7FF72FA798C CDrawScene3DInstruction::GetInstructionSize
HRESULT CDrawScene3DInstruction::GetInstructionSize(int *pcb)
{
    *pcb = sizeof(MILRENDERDATA_RESOURCE16) - 4;
    return S_OK;
}

// 0x7FF72FAED90 CDrawScene3DInstruction::WriteInstruction
HRESULT CDrawScene3DInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    UNREFERENCED_PARAMETER(pVisual);

    MILRENDERDATA_RESOURCE16 *pRecord = (MILRENDERDATA_RESOURCE16 *)pv;
    pRecord->Header.Size = sizeof(*pRecord);
    pRecord->Header.Type = MilDrawScene3D;
    pRecord->hResource = m_pScene->GetHandle();
    pRecord->Reserved = 0;
    return S_OK;
}
