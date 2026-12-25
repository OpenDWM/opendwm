#include "CDrawImageInstruction.h"
#include "CBitmapSource.h"
#include "CVisual.h"
#include "Globals.h"

// 0x7FF72FB9DE0 CDrawImageInstruction::CDrawImageInstruction
CDrawImageInstruction::CDrawImageInstruction()
{
}

// 0x7FF72FB9CE0 CDrawImageInstruction::~CDrawImageInstruction
CDrawImageInstruction::~CDrawImageInstruction()
{
    ReleaseInterface(m_pBitmap);
}

// 0x7FF72FBA138 CDrawImageInstruction::Create
HRESULT CDrawImageInstruction::Create(CBitmapSource *pBitmap, const RECT *prc, CDrawImageInstruction **ppInstruction)
{
    CDrawImageInstruction *pInstruction = HeapNew<CDrawImageInstruction>();
    if (!pInstruction)
    {
        MilTrace(E_OUTOFMEMORY, 0x30);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pInstruction->Initialize(pBitmap, prc);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x32);
        pInstruction->Release();
        return hr;
    }

    *ppInstruction = pInstruction;
    return hr;
}

// 0x7FF72FBA1D0 CDrawImageInstruction::Initialize
HRESULT CDrawImageInstruction::Initialize(CBitmapSource *pBitmap, const RECT *prc)
{
    ReleaseInterface(m_pBitmap);
    if (pBitmap)
        ReplaceInterface(m_pBitmap, pBitmap->GetResource());

    if (prc)
        m_rc = *prc;
    else
        memset(&m_rc, 0, sizeof(m_rc));
    return S_OK;
}

// 0x7FF72FB9ED4 CRectangleInstruction::GetInstructionSize (folded)
HRESULT CDrawImageInstruction::GetInstructionSize(int *pcb)
{
    *pcb = sizeof(MILRENDERDATA_RECTANGLE) - 4;
    return S_OK;
}

// 0x7FF72FB9E10 CDrawImageInstruction::WriteInstruction
HRESULT CDrawImageInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    int cb = 0;
    GetInstructionSize(&cb);

    MILRENDERDATA_RECTANGLE *pRecord = (MILRENDERDATA_RECTANGLE *)pv;
    pRecord->Header.Size = cb + 4;
    pRecord->Header.Type = MilDrawImage;
    pRecord->hResource = m_pBitmap->GetHandle();
    pRecord->Reserved = 0;

    if (IsRectEmpty(&m_rc))
    {
        pRecord->Rect.X = 0.0;
        pRecord->Rect.Y = 0.0;
        pRecord->Rect.Width = (double)pVisual->GetSize().cx;
        pRecord->Rect.Height = (double)pVisual->GetSize().cy;
    }
    else
    {
        int width = m_rc.right - m_rc.left;
        int height = m_rc.bottom - m_rc.top;
        pRecord->Rect.X = (double)m_rc.left;
        pRecord->Rect.Y = (double)m_rc.top;
        pRecord->Rect.Width = (double)(width < 0 ? 0 : width);
        pRecord->Rect.Height = (double)(height < 0 ? 0 : height);
    }
    return S_OK;
}
