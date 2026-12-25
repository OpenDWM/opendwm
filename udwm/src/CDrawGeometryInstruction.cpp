#include "CDrawGeometryInstruction.h"
#include "CResource.h"
#include "Globals.h"

struct MILRENDERDATA_DRAWGEOMETRY
{
    MILRENDERDATA_RECORD Header;
    HMIL_RESOURCE hBrush;
    HMIL_RESOURCE hGeometry;
};

// 0x7FF72FB4AD0 CDrawGeometryInstruction::CDrawGeometryInstruction
CDrawGeometryInstruction::CDrawGeometryInstruction()
{
}

// 0x7FF72FB4144 CDrawGeometryInstruction::~CDrawGeometryInstruction
CDrawGeometryInstruction::~CDrawGeometryInstruction()
{
    ReleaseInterface(m_pGeometry);
    ReleaseInterface(m_pBrush);
}

// 0x7FF72FB4A3C CDrawGeometryInstruction::Create
HRESULT CDrawGeometryInstruction::Create(CResource *pBrush, CResource *pGeometry,
                                         CDrawGeometryInstruction **ppInstruction)
{
    CDrawGeometryInstruction *pInstruction = HeapNew<CDrawGeometryInstruction>();
    if (!pInstruction)
    {
        MilTrace(E_OUTOFMEMORY, 0x31);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pInstruction->Initialize(pBrush, pGeometry);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x33);
        pInstruction->Release();
        return hr;
    }

    *ppInstruction = pInstruction;
    return hr;
}

// 0x7FF72FA7A00 CDrawGeometryInstruction::Initialize (also used by CDrawMesh2DInstruction)
HRESULT CDrawGeometryInstruction::Initialize(CResource *pBrush, CResource *pGeometry)
{
    ReplaceInterface(m_pBrush, pBrush);
    ReplaceInterface(m_pGeometry, pGeometry);
    return S_OK;
}

// 0x7FF72FA798C CDrawScene3DInstruction::GetInstructionSize (folded)
HRESULT CDrawGeometryInstruction::GetInstructionSize(int *pcb)
{
    *pcb = sizeof(MILRENDERDATA_DRAWGEOMETRY) - 4;
    return S_OK;
}

// 0x7FF72FB49E0 CDrawGeometryInstruction::WriteInstruction
HRESULT CDrawGeometryInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    UNREFERENCED_PARAMETER(pVisual);

    MILRENDERDATA_DRAWGEOMETRY *pRecord = (MILRENDERDATA_DRAWGEOMETRY *)pv;
    pRecord->Header.Size = sizeof(*pRecord);
    pRecord->Header.Type = MilDrawGeometry;
    pRecord->hBrush = m_pBrush->GetHandle();
    pRecord->hGeometry = m_pGeometry->GetHandle();
    return S_OK;
}
