#include "CImage.h"
#include "CBitmapSource.h"
#include "CDrawGeometryInstruction.h"
#include "CDrawNineGridInstruction.h"
#include "CResource.h"
#include "Globals.h"

const UINT MilCmdVisualSetAlphaForImage = 31;

// 0x7FF72FB2280 CImage::CImage
CImage::CImage()
{
}

// 0x7FF72FBBC40 CImage::~CImage
CImage::~CImage()
{
    ReleaseInterface(m_pBitmap);
    ReleaseInterface(m_pGeometry);
    ReleaseInterface(m_pImageBrush);
    ReleaseInterface(m_pViewport);
    ReleaseInterface(m_pOpacity);
}

// 0x7FF72FB21F4 CImage::Create
HRESULT CImage::Create(MIL_CHANNEL__ *const pChannel, CImage **ppImage)
{
    if (!ppImage)
    {
        MilTrace(E_INVALIDARG, 0x13);
        return E_INVALIDARG;
    }

    CImage *pImage = HeapNew<CImage>();
    if (!pImage)
    {
        MilTrace(E_OUTOFMEMORY, 0x13);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pImage->Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x13);
        pImage->Release();
        return hr;
    }

    *ppImage = pImage;
    return hr;
}

// 0x7FF72FB21D0 CImage::Initialize
HRESULT CImage::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CVisual::Initialize(pChannel);
    if (FAILED(hr))
        MilTrace(hr, 0x2C);
    return hr;
}

// 0x7FF72FA74E8 CImage::ValidateVisual
HRESULT CImage::ValidateVisual()
{
    HRESULT hr;
    if (m_dirtyFlags & CIMAGE_DIRTY_BITMAP)
    {
        hr = UpdateBitmap();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x88);
            return hr;
        }
        m_dirtyFlags &= ~CIMAGE_DIRTY_BITMAP;
    }
    if (m_dirtyFlags & CIMAGE_DIRTY_VIEWPORT)
    {
        hr = UpdateViewPort();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x8F);
            return hr;
        }
        m_dirtyFlags &= ~CIMAGE_DIRTY_VIEWPORT;
    }

    hr = CVisual::ValidateVisual();
    if (FAILED(hr))
        MilTrace(hr, 0x94);
    return hr;
}

// 0x7FF72FB1B80 CImage::UpdateBitmap
// Geometry mode: (re)fill the image brush and draw the geometry with it (the instruction is created once).
// Nine-grid mode: drop the brush resources and draw the bitmap as a nine-grid.
HRESULT CImage::UpdateBitmap()
{
    HRESULT hr = S_OK;

    if (m_pGeometry)
    {
        if (!m_pBitmap)
        {
            hr = ClearInstructions();
            if (FAILED(hr))
                MilTrace(hr, 0xC2);
            return hr;
        }

        if (!m_pOpacity)
            SetDirtyFlags(VISUAL_DIRTY_OPACITY);     // send the opacity to the new resource
        hr = m_pBitmap->CreateOrUpdateImageBrush(&m_pImageBrush, &m_pViewport, &m_pOpacity, MilStretch::Fill);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xB3);
            return hr;
        }

        if (!m_instructions.GetCount())
        {
            CDrawGeometryInstruction *pInstruction = nullptr;
            hr = CDrawGeometryInstruction::Create(m_pImageBrush, m_pGeometry, &pInstruction);
            if (FAILED(hr))
            {
                MilTrace(hr, 0xBB);
            }
            else
            {
                hr = AddInstruction(pInstruction);
                if (FAILED(hr))
                    MilTrace(hr, 0xBD);
            }
            ReleaseInterface(pInstruction);
        }
        return hr;
    }

    ReleaseInterface(m_pImageBrush);
    ReleaseInterface(m_pViewport);
    ReleaseInterface(m_pOpacity);
    hr = ClearInstructions();
    if (FAILED(hr))
    {
        MilTrace(hr, 0xCC);
        return hr;
    }

    if (m_pBitmap)
    {
        CDrawNineGridInstruction *pInstruction = nullptr;
        hr = m_pBitmap->GetDrawNineGridInstruction(&pInstruction);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xD0);
        }
        else
        {
            hr = AddInstruction(pInstruction);
            if (FAILED(hr))
                MilTrace(hr, 0xD1);
        }
        ReleaseInterface(pInstruction);
    }
    return hr;
}

// 0x7FF72FB20E4 CImage::SetBitmapSource
HRESULT CImage::SetBitmapSource(CBitmapSource *pBitmap)
{
    if (pBitmap != m_pBitmap)
    {
        ReplaceInterface(m_pBitmap, pBitmap);
        SetDirtyFlags(CIMAGE_DIRTY_BITMAP);
    }
    return S_OK;
}

// 0x7FF72FB4E0C CImage::SetGeometry
// Switching geometry rebuilds the instructions and resets the viewport.
HRESULT CImage::SetGeometry(CResource *pGeometry)
{
    HRESULT hr = S_OK;
    if (pGeometry != m_pGeometry)
    {
        hr = ClearInstructions();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x57);
            return hr;
        }
        SetDirtyFlags(CIMAGE_DIRTY_BITMAP);
        ReplaceInterface(m_pGeometry, pGeometry);
        SetViewPort(nullptr);
    }
    return hr;
}

// 0x7FF72FB4E90 CImage::SetViewPort
void CImage::SetViewPort(const MilPointAndSizeL *pViewport)
{
    if (pViewport)
        m_viewport = *pViewport;
    else
        memset(&m_viewport, 0, sizeof(m_viewport));
    SetDirtyFlags(CIMAGE_DIRTY_VIEWPORT);
}

// 0x7FF72FB4EF8 CImage::UpdateViewPort
// Sends the brush viewport (opcode 21); a zero size means the visual's size.
HRESULT CImage::UpdateViewPort()
{
    HRESULT hr = S_OK;
    if (m_pViewport)
    {
        MILCMD_RECTRESOURCE cmd = {};
        cmd.Type = MilCmdRectResource;
        cmd.Value.X = (double)m_viewport.X;
        cmd.Value.Y = (double)m_viewport.Y;
        cmd.Value.Width = (double)(m_viewport.Width ? m_viewport.Width : m_size.cx);
        cmd.Value.Height = (double)(m_viewport.Height ? m_viewport.Height : m_size.cy);
        hr = m_pViewport->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 0xED);
    }
    return hr;
}

// 0x7FF72FB509C CImage::UpdateOpacity
// The opacity goes to the brush's opacity resource (geometry mode only).
HRESULT CImage::UpdateOpacity()
{
    HRESULT hr = S_OK;
    if (m_pOpacity)
    {
        MILCMD_DOUBLERESOURCE cmd = { MilCmdDoubleResource, 0, m_opacity };
        hr = m_pOpacity->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 0x110);
    }
    return hr;
}

// 0x7FF72FD7950 CImage::Hide
void CImage::Hide()
{
    MILCMD_DOUBLERESOURCE cmd = { MilCmdDoubleResource, 0, 0.0 };
    if (m_pOpacity)
    {
        m_pOpacity->Send(&cmd, sizeof(cmd));
    }
    else
    {
        cmd.Type = MilCmdVisualSetAlphaForImage;
        m_pVisualRes->Send(&cmd, sizeof(cmd));
    }
}
