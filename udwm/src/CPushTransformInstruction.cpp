#include "CPushTransformInstruction.h"
#include "CResource.h"
#include "Globals.h"

// 0x7FF72FD92D4 CPushTransformInstruction::CPushTransformInstruction
CPushTransformInstruction::CPushTransformInstruction()
{
}

// 0x7FF72FD9338 CPushTransformInstruction::~CPushTransformInstruction
CPushTransformInstruction::~CPushTransformInstruction()
{
    ReleaseInterface(m_pTransform);
}

// 0x7FF72FD9374 CPushTransformInstruction::Create
HRESULT CPushTransformInstruction::Create(CResource *pTransform, CPushTransformInstruction **ppInstruction)
{
    CPushTransformInstruction *pInstruction = HeapNew<CPushTransformInstruction>();
    if (!pInstruction)
    {
        MilTrace(E_OUTOFMEMORY, 0x2E);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pInstruction->Initialize(pTransform);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x30);
        pInstruction->Release();
        return hr;
    }

    *ppInstruction = pInstruction;
    return hr;
}

// 0x7FF72FAEFCC CPushTransformInstruction::Initialize (also used by CDrawScene3DInstruction)
HRESULT CPushTransformInstruction::Initialize(CResource *pTransform)
{
    ReplaceInterface(m_pTransform, pTransform);
    return S_OK;
}

// 0x7FF72FA798C CDrawScene3DInstruction::GetInstructionSize (folded)
HRESULT CPushTransformInstruction::GetInstructionSize(int *pcb)
{
    *pcb = sizeof(MILRENDERDATA_RESOURCE16) - 4;
    return S_OK;
}

// 0x7FF72FD9428 CPushTransformInstruction::WriteInstruction
HRESULT CPushTransformInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    UNREFERENCED_PARAMETER(pVisual);

    MILRENDERDATA_RESOURCE16 *pRecord = (MILRENDERDATA_RESOURCE16 *)pv;
    pRecord->Header.Size = sizeof(*pRecord);
    pRecord->Header.Type = MilPushTransform;
    pRecord->hResource = m_pTransform->GetHandle();
    pRecord->Reserved = 0;
    return S_OK;
}
