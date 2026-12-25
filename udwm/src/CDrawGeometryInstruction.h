#pragma once

#include "CRenderDataInstruction.h"

class CResource;

// docs/CDrawGeometryInstruction.md: fills a geometry with a brush (record 111).
class CDrawGeometryInstruction : public CRenderDataInstruction
{
public:
    static HRESULT Create(CResource *pBrush, CResource *pGeometry, CDrawGeometryInstruction **ppInstruction);

    CDrawGeometryInstruction();

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;

protected:
    ~CDrawGeometryInstruction() override;

    HRESULT Initialize(CResource *pBrush, CResource *pGeometry);

    CResource *m_pBrush;        // +0x10
    CResource *m_pGeometry;     // +0x18
};
static_assert(sizeof(CDrawGeometryInstruction) == 0x20, "CDrawGeometryInstruction layout");
