#pragma once

#include "CRenderDataInstruction.h"

class CResource;
class CBitmapSource;

// docs/CDrawImageInstruction.md: draws a bitmap into a rectangle (record 112); an empty rectangle means the
// whole visual, read at write time.
class CDrawImageInstruction : public CRenderDataInstruction
{
public:
    static HRESULT Create(CBitmapSource *pBitmap, const RECT *prc, CDrawImageInstruction **ppInstruction);

    CDrawImageInstruction();

    HRESULT GetInstructionSize(int *pcb) override;
    HRESULT WriteInstruction(void *pv, const CVisual *pVisual) override;

protected:
    ~CDrawImageInstruction() override;

    HRESULT Initialize(CBitmapSource *pBitmap, const RECT *prc);

    RECT m_rc;                  // +0x10
    CResource *m_pBitmap;       // +0x20 the CBitmapSource's bitmap resource
};
static_assert(sizeof(CDrawImageInstruction) == 0x28, "CDrawImageInstruction layout");

// Record 109 (rectangle) and 112 (image): a rectangle and a resource handle, 48 bytes. The binary leaves the
// last DWORD unwritten (uninitialized heap bytes); it is zeroed here.
#pragma pack(push, 4)
struct MILRENDERDATA_RECTANGLE
{
    MILRENDERDATA_RECORD Header;
    MilPointAndSizeD Rect;
    HMIL_RESOURCE hResource;
    UINT Reserved;
};
#pragma pack(pop)
static_assert(sizeof(MILRENDERDATA_RECTANGLE) == 48, "MILRENDERDATA_RECTANGLE");
