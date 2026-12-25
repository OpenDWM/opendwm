#include "CRectangleInstruction.h"
#include "CDrawImageInstruction.h"
#include "CResource.h"
#include "Globals.h"

// 0x7FF72FD9478 CRectangleInstruction::CRectangleInstruction
CRectangleInstruction::CRectangleInstruction()
{
}

// 0x7FF72FD94E0 CRectangleInstruction::~CRectangleInstruction
CRectangleInstruction::~CRectangleInstruction()
{
    ReleaseInterface(m_pOpacityAnimation);
    ReleaseInterface(m_pFill);
}

// 0x7FF72FD5D68 CRectangleInstruction::Create
HRESULT CRectangleInstruction::Create(MIL_CHANNEL__ *const pChannel, CRectangleInstruction **ppInstruction)
{
    if (!ppInstruction)
    {
        MilTrace(E_INVALIDARG, 0x13);
        return E_INVALIDARG;
    }

    CRectangleInstruction *pInstruction = HeapNew<CRectangleInstruction>();
    if (!pInstruction)
    {
        MilTrace(E_OUTOFMEMORY, 0x13);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pInstruction->Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x13);
        pInstruction->Release();
        return hr;
    }

    *ppInstruction = pInstruction;
    return hr;
}

// 0x7FF72FD952C CRectangleInstruction::Initialize
HRESULT CRectangleInstruction::Initialize(MIL_CHANNEL__ *const pChannel)
{
    m_pChannel = pChannel;
    return S_OK;
}

// 0x7FF72FB9ED4 CRectangleInstruction::GetInstructionSize
HRESULT CRectangleInstruction::GetInstructionSize(int *pcb)
{
    *pcb = sizeof(MILRENDERDATA_RECTANGLE) - 4;
    return S_OK;
}

// 0x7FF72FD953C CRectangleInstruction::WriteInstruction
// Without a fill the handle field is left unwritten by the original; it is 0 here.
HRESULT CRectangleInstruction::WriteInstruction(void *pv, const CVisual *pVisual)
{
    UNREFERENCED_PARAMETER(pVisual);

    int cb = 0;
    GetInstructionSize(&cb);

    MILRENDERDATA_RECTANGLE *pRecord = (MILRENDERDATA_RECTANGLE *)pv;
    pRecord->Header.Size = cb + 4;
    pRecord->Header.Type = MilDrawRectangle;
    pRecord->Rect = m_rect;
    pRecord->hResource = GetHandle(m_pFill);
    pRecord->Reserved = 0;
    return S_OK;
}

// 0x7FF72FD95A8 CRectangleInstruction::SetSolidFill
// The binary ignores the colour and sends opaque black, its only caller's (CFlip3D) value.
HRESULT CRectangleInstruction::SetSolidFill(const D3DCOLORVALUE &color, double opacity, CResource *pOpacityAnimation)
{
    if (!m_pFill)
    {
        HRESULT hr = CResource::Create(TYPE_SOLIDCOLORBRUSH, m_pChannel, &m_pFill);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x66);
            return hr;
        }
    }

    if (pOpacityAnimation != m_pOpacityAnimation)
        ReplaceInterface(m_pOpacityAnimation, pOpacityAnimation);

    MILCMD_SOLIDCOLORBRUSH cmd = {};
    cmd.Type = MilCmdSolidColorBrush;
    cmd.Opacity = opacity;
    cmd.Color = *(const MilColorF *)&color;
    cmd.hOpacityAnimations = GetHandle(pOpacityAnimation);
    HRESULT hr = m_pFill->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x77);
    return hr;
}

// 0x7FF72FD96AC CRectangleInstruction::SetLinearGradientFill
// A vertical gradient (relative to the bounding box) from colorStart at the top to colorEnd at the bottom.
// The binary ignores the bool (and the colours, using its only caller's white-to-grey constants) and doesn't
// store the opacity animation: it releases m_pOpacityAnimation (its caller passes NULL). Here the resource is
// stored and sent as hOpacityAnimations.
HRESULT CRectangleInstruction::SetLinearGradientFill(bool unused, const D3DCOLORVALUE &colorStart,
                                                     const D3DCOLORVALUE &colorEnd, double opacity,
                                                     CResource *pOpacityAnimation)
{
    UNREFERENCED_PARAMETER(unused);

    if (!m_pFill)
    {
        HRESULT hr = CResource::Create(TYPE_LINEARGRADIENTBRUSH, m_pChannel, &m_pFill);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x90);
            return hr;
        }
    }

    if (pOpacityAnimation != m_pOpacityAnimation)
        ReplaceInterface(m_pOpacityAnimation, pOpacityAnimation);

    MilGradientStop stops[2];
    stops[0].Position = 0.0;
    stops[0].Color = *(const MilColorF *)&colorStart;
    stops[1].Position = 1.0;
    stops[1].Color = *(const MilColorF *)&colorEnd;

    MILCMD_LINEARGRADIENTBRUSH cmd = {};
    cmd.Type = MilCmdLinearGradientBrush;
    cmd.Opacity = opacity;
    cmd.StartPoint.X = 0.0;
    cmd.StartPoint.Y = 0.0;
    cmd.EndPoint.X = 0.0;
    cmd.EndPoint.Y = 1.0;
    cmd.hOpacityAnimations = GetHandle(pOpacityAnimation);
    cmd.MappingMode = BrushMappingModeRelativeToBoundingBox;
    cmd.GradientStopsSize = sizeof(stops);

    HRESULT hr = m_pFill->BeginCommand(&cmd, sizeof(cmd), sizeof(stops));
    if (FAILED(hr))
    {
        MilTrace(hr, 0xB9);
        return hr;
    }
    hr = m_pFill->AppendCommandData(&stops[0], sizeof(stops[0]));
    if (FAILED(hr))
    {
        MilTrace(hr, 0xBA);
        return hr;
    }
    hr = m_pFill->AppendCommandData(&stops[1], sizeof(stops[1]));
    if (FAILED(hr))
    {
        MilTrace(hr, 0xBB);
        return hr;
    }
    hr = m_pFill->EndCommand();
    if (FAILED(hr))
        MilTrace(hr, 0xBC);
    return hr;
}

// 0x7FF72FD985C CRectangleInstruction::SetRect
void CRectangleInstruction::SetRect(const MilPointAndSizeD *pRect)
{
    if (pRect)
        m_rect = *pRect;
    else
        memset(&m_rect, 0, sizeof(m_rect));
}
