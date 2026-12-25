#include "CDrawNineGridInstruction.h"
#include "CDrawImageInstruction.h"
#include "CBitmapSource.h"
#include "CVisual.h"
#include "Globals.h"

// 0x7FF72FB2C70 CDrawNineGridInstruction::CDrawNineGridInstruction
CDrawNineGridInstruction::CDrawNineGridInstruction()
{
}

// 0x7FF72FBBDF4 CDrawNineGridInstruction::~CDrawNineGridInstruction
CDrawNineGridInstruction::~CDrawNineGridInstruction()
{
    for (UINT i = 0; i < ARRAYSIZE(m_rgpCells); ++i)
        ReleaseInterface(m_rgpCells[i]);
}

// 0x7FF72FB2BEC CDrawNineGridInstruction::Create
HRESULT CDrawNineGridInstruction::Create(CBitmapSource *pBitmap, CDrawNineGridInstruction **ppInstruction)
{
    CDrawNineGridInstruction *pInstruction = HeapNew<CDrawNineGridInstruction>();
    if (!pInstruction)
    {
        MilTrace(E_OUTOFMEMORY, 0x34);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pInstruction->Initialize(pBitmap);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x36);
        pInstruction->Release();
        return hr;
    }

    *ppInstruction = pInstruction;
    return hr;
}

// 0x7FF72FA88E0 CDrawNineGridInstruction::GetNineGridLayout
// When two opposite margins don't fit, both inner edges collapse to the same proportional point.
void CDrawNineGridInstruction::GetNineGridLayout(MARGINS margins, const MilPointAndSizeL &rect,
                                                 NineGridLayout *pLayout)
{
    int width = rect.Width;
    int height = rect.Height;

    pLayout->x[0] = 0;
    if (margins.cxLeftWidth + margins.cxRightWidth > width)
    {
        pLayout->x[1] = width * margins.cxLeftWidth / (margins.cxLeftWidth + margins.cxRightWidth);
        pLayout->x[2] = pLayout->x[1];
    }
    else
    {
        pLayout->x[1] = margins.cxLeftWidth;
        pLayout->x[2] = width - margins.cxRightWidth;
    }
    pLayout->x[3] = width;

    pLayout->y[0] = 0;
    if (margins.cyTopHeight + margins.cyBottomHeight > height)
    {
        pLayout->y[1] = height * margins.cyTopHeight / (margins.cyTopHeight + margins.cyBottomHeight);
        pLayout->y[2] = pLayout->y[1];
    }
    else
    {
        pLayout->y[1] = margins.cyTopHeight;
        pLayout->y[2] = height - margins.cyBottomHeight;
    }
    pLayout->y[3] = height;

    for (int i = 0; i < 4; ++i)
    {
        pLayout->y[i] += rect.Y;
        pLayout->x[i] += rect.X;
    }
}

// 0x7FF72FA8980 CDrawNineGridInstruction::GetCurrentRect
void CDrawNineGridInstruction::GetCurrentRect(UINT iCell, NineGridLayout &layout, MilPointAndSizeL *pRect)
{
    UINT row = iCell / 3;
    UINT col = iCell % 3;
    pRect->Y = layout.y[row];
    pRect->X = layout.x[col];
    pRect->Width = layout.x[col + 1] - layout.x[col];
    pRect->Height = layout.y[row + 1] - layout.y[row];
}

// 0x7FF72FB28A0 CDrawNineGridInstruction::Initialize
// Creates an image brush for every non-empty source cell. The source origin is the source clip's when there
// is one; the size is always the bitmap size.
HRESULT CDrawNineGridInstruction::Initialize(CBitmapSource *pBitmap)
{
    m_margins = pBitmap->m_nineGrid;
    m_outset = pBitmap->m_outset;

    MilPointAndSizeL rcSource = { 0, 0, pBitmap->m_cx, pBitmap->m_cy };
    if (pBitmap->HasSourceClip())
    {
        rcSource.X = pBitmap->m_rcSourceClip.left;
        rcSource.Y = pBitmap->m_rcSourceClip.top;
    }

    NineGridLayout layout;
    GetNineGridLayout(m_margins, rcSource, &layout);

    HRESULT hr = S_OK;
    m_cVisibleCells = 0;
    for (UINT i = 0; i < ARRAYSIZE(m_rgpCells); ++i)
    {
        MilPointAndSizeL rcCell;
        GetCurrentRect(i, layout, &rcCell);
        if (rcCell.Width <= 0 || rcCell.Height <= 0)
        {
            m_rgpCells[i] = nullptr;
            continue;
        }

        ++m_cVisibleCells;
        hr = CResource::Create(TYPE_IMAGEBRUSH, pBitmap->GetResource()->GetChannel(), &m_rgpCells[i]);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x70);
            return hr;
        }

        MILCMD_IMAGEBRUSH cmd = {};
        cmd.Type = MilCmdImageBrush;
        cmd.Opacity = 1.0;
        cmd.Viewport.Width = 1.0;
        cmd.Viewport.Height = 1.0;
        cmd.Viewbox.X = (double)rcCell.X;
        cmd.Viewbox.Y = (double)rcCell.Y;
        cmd.Viewbox.Width = (double)rcCell.Width;
        cmd.Viewbox.Height = (double)rcCell.Height;
        cmd.ViewportUnits = BrushMappingModeRelativeToBoundingBox;
        cmd.ViewboxUnits = BrushMappingModeAbsolute;
        cmd.Stretch = MilStretch::Fill;
        cmd.AlignmentX = 1;
        cmd.AlignmentY = 1;
        cmd.hImageSource = pBitmap->GetResource()->GetHandle();
        hr = m_rgpCells[i]->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x8B);
            return hr;
        }
    }
    return hr;
}

// 0x7FF72FB1A20 CDrawNineGridInstruction::GetInstructionSize
// One 48-byte rectangle record per visible cell.
HRESULT CDrawNineGridInstruction::GetInstructionSize(int *pcb)
{
    *pcb = m_cVisibleCells ? (int)sizeof(MILRENDERDATA_RECTANGLE) * m_cVisibleCells - 4 : 0;
    return S_OK;
}

// 0x7FF72FB1A44 CDrawNineGridInstruction::WriteInstruction
HRESULT CDrawNineGridInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    int width = pVisual->GetSize().cx + m_outset.cxRightWidth + m_outset.cxLeftWidth;
    int height = pVisual->GetSize().cy + m_outset.cyBottomHeight + m_outset.cyTopHeight;
    MilPointAndSizeL rcDest = { -m_outset.cxLeftWidth, -m_outset.cyTopHeight, width < 0 ? 0 : width,
                                height < 0 ? 0 : height };

    NineGridLayout layout;
    GetNineGridLayout(m_margins, rcDest, &layout);

    MILRENDERDATA_RECTANGLE *pRecord = (MILRENDERDATA_RECTANGLE *)pv;
    for (UINT i = 0; i < ARRAYSIZE(m_rgpCells); ++i)
    {
        if (!m_rgpCells[i])
            continue;

        MilPointAndSizeL rcCell;
        GetCurrentRect(i, layout, &rcCell);
        pRecord->Header.Size = sizeof(*pRecord);
        pRecord->Header.Type = MilDrawRectangle;
        pRecord->Rect.X = (double)rcCell.X;
        pRecord->Rect.Y = (double)rcCell.Y;
        pRecord->Rect.Width = (double)rcCell.Width;
        pRecord->Rect.Height = (double)rcCell.Height;
        pRecord->hResource = m_rgpCells[i]->GetHandle();
        pRecord->Reserved = 0;
        ++pRecord;
    }
    return S_OK;
}
