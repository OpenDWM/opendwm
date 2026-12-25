#include "CDrawGlassInstruction.h"
#include "CGlassColorizationResources.h"
#include "Globals.h"

struct MILRENDERDATA_DRAWGLASS
{
    MILRENDERDATA_RECORD Header;
    HMIL_RESOURCE hGeometry[4];
    HMIL_RESOURCE hColor;
    HMIL_RESOURCE hAfterglow;
    HMIL_RESOURCE hColorBalance;
    HMIL_RESOURCE hAfterglowBalance;
    HMIL_RESOURCE hBlurBalance;
};
static_assert(sizeof(MILRENDERDATA_DRAWGLASS) == 44, "MILRENDERDATA_DRAWGLASS");

// 0x7FF72FB1588 CDrawGlassInstruction::CDrawGlassInstruction
CDrawGlassInstruction::CDrawGlassInstruction()
{
}

// 0x7FF72FBB660 CDrawGlassInstruction::~CDrawGlassInstruction
CDrawGlassInstruction::~CDrawGlassInstruction()
{
    for (UINT i = 0; i < ARRAYSIZE(m_rgpGeometry); ++i)
        ReleaseInterface(m_rgpGeometry[i]);
    ReleaseInterface(m_pColorization);
}

// 0x7FF72FB15AC CDrawGlassInstruction::Create
HRESULT CDrawGlassInstruction::Create(CResource *pGeometry0, CResource *pGeometry1, CResource *pGeometry2,
                                      CResource *pGeometry3, CGlassColorizationResources *pColorization,
                                      CDrawGlassInstruction **ppInstruction)
{
    CDrawGlassInstruction *pInstruction = HeapNew<CDrawGlassInstruction>();
    if (!pInstruction)
    {
        MilTrace(E_OUTOFMEMORY, 0x39);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pInstruction->Initialize(pGeometry0, pGeometry1, pGeometry2, pGeometry3, pColorization);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x41);
        pInstruction->Release();
        return hr;
    }

    *ppInstruction = pInstruction;
    return hr;
}

// 0x7FF72FB1668 CDrawGlassInstruction::Initialize
HRESULT CDrawGlassInstruction::Initialize(CResource *pGeometry0, CResource *pGeometry1, CResource *pGeometry2,
                                          CResource *pGeometry3, CGlassColorizationResources *pColorization)
{
    ReplaceInterface(m_rgpGeometry[0], pGeometry0);
    ReplaceInterface(m_rgpGeometry[1], pGeometry1);
    ReplaceInterface(m_rgpGeometry[2], pGeometry2);
    ReplaceInterface(m_rgpGeometry[3], pGeometry3);
    ReplaceInterface(m_pColorization, pColorization);
    return S_OK;
}

// 0x7FF72FB1468 CDrawGlassInstruction::GetInstructionSize
HRESULT CDrawGlassInstruction::GetInstructionSize(int *pcb)
{
    *pcb = sizeof(MILRENDERDATA_DRAWGLASS) - 4;
    return S_OK;
}

// 0x7FF72FB1478 CDrawGlassInstruction::WriteInstruction
HRESULT CDrawGlassInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    UNREFERENCED_PARAMETER(pVisual);

    MILRENDERDATA_DRAWGLASS *pRecord = (MILRENDERDATA_DRAWGLASS *)pv;
    memset(pRecord, 0, sizeof(*pRecord));
    pRecord->Header.Size = sizeof(*pRecord);
    pRecord->Header.Type = MilDrawGlass;
    pRecord->hGeometry[0] = m_rgpGeometry[0]->GetHandle();
    pRecord->hGeometry[1] = GetHandle(m_rgpGeometry[1]);
    pRecord->hGeometry[2] = GetHandle(m_rgpGeometry[2]);
    pRecord->hGeometry[3] = GetHandle(m_rgpGeometry[3]);

    const CGlassColorizationResources *pColorization = m_pColorization;
    pRecord->hColor = GetHandle(pColorization->m_pColor);
    pRecord->hAfterglow = GetHandle(pColorization->m_pAfterglow);
    pRecord->hColorBalance = GetHandle(pColorization->m_pColorBalance);
    pRecord->hAfterglowBalance = GetHandle(pColorization->m_pAfterglowBalance);
    pRecord->hBlurBalance = GetHandle(pColorization->m_pBlurBalance);
    return S_OK;
}
