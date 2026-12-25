#include "CDrawMesh2DInstruction.h"
#include "CResource.h"
#include "Globals.h"

struct MILRENDERDATA_DRAWMESH2D
{
    MILRENDERDATA_RECORD Header;
    HMIL_RESOURCE hMesh;
    HMIL_RESOURCE hTexture;
};

// 0x7FF72FA7E88 CDrawMesh2DInstruction::CDrawMesh2DInstruction
CDrawMesh2DInstruction::CDrawMesh2DInstruction()
{
}

// 0x7FF72FA7790 CDrawMesh2DInstruction::~CDrawMesh2DInstruction
CDrawMesh2DInstruction::~CDrawMesh2DInstruction()
{
    ReleaseInterface(m_pTexture);
    ReleaseInterface(m_pMesh);
}

// 0x7FF72FA7DF4 CDrawMesh2DInstruction::Create
HRESULT CDrawMesh2DInstruction::Create(CResource *pMesh, CResource *pTexture, CDrawMesh2DInstruction **ppInstruction)
{
    CDrawMesh2DInstruction *pInstruction = HeapNew<CDrawMesh2DInstruction>();
    if (!pInstruction)
    {
        MilTrace(E_OUTOFMEMORY, 0x32);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pInstruction->Initialize(pMesh, pTexture);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x34);
        pInstruction->Release();
        return hr;
    }

    *ppInstruction = pInstruction;
    return hr;
}

// 0x7FF72FA7A00 CDrawGeometryInstruction::Initialize (shared code)
HRESULT CDrawMesh2DInstruction::Initialize(CResource *pMesh, CResource *pTexture)
{
    ReplaceInterface(m_pMesh, pMesh);
    ReplaceInterface(m_pTexture, pTexture);
    return S_OK;
}

// 0x7FF72FA798C CDrawScene3DInstruction::GetInstructionSize (folded)
HRESULT CDrawMesh2DInstruction::GetInstructionSize(int *pcb)
{
    *pcb = sizeof(MILRENDERDATA_DRAWMESH2D) - 4;
    return S_OK;
}

// 0x7FF72FA7CD8 CDrawMesh2DInstruction::WriteInstruction
HRESULT CDrawMesh2DInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    UNREFERENCED_PARAMETER(pVisual);

    MILRENDERDATA_DRAWMESH2D *pRecord = (MILRENDERDATA_DRAWMESH2D *)pv;
    pRecord->Header.Size = sizeof(*pRecord);
    pRecord->Header.Type = MilDrawMesh2D;
    pRecord->hMesh = m_pMesh->GetHandle();
    pRecord->hTexture = m_pTexture->GetHandle();
    return S_OK;
}
