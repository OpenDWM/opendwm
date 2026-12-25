#include "CMeshButton.h"
#include "CBitmapSource.h"
#include "CMesh2DVisual.h"
#include "Globals.h"
#include "Mesh2D.h"

// 0x7FF72FB1FB8 CMeshButton::CMeshButton
CMeshButton::CMeshButton()
{
}

// 0x7FF72FBB928 CMeshButton::~CMeshButton
CMeshButton::~CMeshButton()
{
    ReleaseInterface(m_pGlow);
    ReleaseInterface(m_pCentered);
}

// 0x7FF72FB1F2C CMeshButton::Create
HRESULT CMeshButton::Create(MIL_CHANNEL__ *const pChannel, CMeshButton **ppButton)
{
    if (!ppButton)
    {
        MilTrace(E_INVALIDARG, 0xBA);
        return E_INVALIDARG;
    }

    CMeshButton *pButton = HeapNew<CMeshButton>();
    if (!pButton)
    {
        MilTrace(E_OUTOFMEMORY, 0xBA);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pButton->Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xBA);
        pButton->Release();
        return hr;
    }

    *ppButton = pButton;
    return hr;
}

// 0x7FF72FA98C4 CMeshButton::SetGlowImage
void CMeshButton::SetGlowImage(CBitmapSource *pGlow)
{
    if (pGlow != m_pGlow)
    {
        ReplaceInterface(m_pGlow, pGlow);
        SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESH);
    }
}

// 0x7FF72FA98F8 CMeshButton::SetCenteredImage
void CMeshButton::SetCenteredImage(CBitmapSource *pImage)
{
    if (pImage != m_pCentered)
    {
        ReplaceInterface(m_pCentered, pImage);
        SetDirtyFlags(1, CMESH2DVISUAL_DIRTY_MESH);
    }
}

// 0x7FF72FA9B3C CMeshButton::SetReverseRTLMirror
// Marks the owner's mesh dirty without dirtying the image (the owner must be set).
void CMeshButton::SetReverseRTLMirror(bool fReverse)
{
    if (m_fReverseRTLMirror != fReverse)
    {
        m_fReverseRTLMirror = fReverse;
        m_pOwner->SetDirtyFlags(CMESH2DVISUAL_DIRTY_MESH);
    }
}

// 0x7FF72FA94F0 CMeshButton::AddApproximateMeshSize
void CMeshButton::AddApproximateMeshSize(UINT *pcVertices, UINT *pcIndices)
{
    CMeshImage::AddApproximateMeshSize(pcVertices, pcIndices);
    if (m_pGlow)
        AddNineGridMeshSize(m_pGlow->m_nineGrid, pcVertices, pcIndices);
    if (m_pCentered)
        AddNineGridMeshSize(m_pCentered->m_nineGrid, pcVertices, pcIndices);
}

// 0x7FF72FA9554 CMeshButton::AppendMesh
// The frame, then the glow, then the glyph: centred in the frame's content area (the frame bitmap's content
// margins), never scaled up, its position rounded to whole pixels.
HRESULT CMeshButton::AppendMesh(Mesh2D &mesh)
{
    HRESULT hr = CMeshImage::AppendMesh(mesh);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x29A);
        return hr;
    }

    if (m_pGlow)
    {
        hr = AppendMeshNineGrid(mesh, m_pGlow);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x29E);
            return hr;
        }
    }

    if (!m_pCentered)
        return hr;

    MARGINS content = {};
    if (m_pSource)
        content = m_pSource->m_contentMargins;

    float cxGlyph = (float)m_pCentered->m_cx;
    float cyGlyph = (float)m_pCentered->m_cy;
    if (!(cxGlyph > 0.0f) || !(cyGlyph > 0.0f))
        return hr;

    float x = (float)m_offset.x + (float)content.cxLeftWidth;
    float y = (float)m_offset.y + (float)content.cyTopHeight;
    float cxAvailable = (float)m_size.cx + (0.0f - (float)(content.cxLeftWidth + content.cxRightWidth));
    float cyAvailable = (float)m_size.cy + (0.0f - (float)(content.cyTopHeight + content.cyBottomHeight));
    if (cxAvailable <= 0.0f)
        cxAvailable = 0.0f;
    if (cyAvailable <= 0.0f)
        cyAvailable = 0.0f;

    float scale = cxAvailable / cxGlyph;
    if (cyAvailable / cyGlyph <= scale)
        scale = cyAvailable / cyGlyph;
    if (!(scale <= 1.0f))
        scale = 1.0f;

    MilPointAndSizeF dst;
    dst.Width = scale * cxGlyph;
    dst.Height = scale * cyGlyph;
    float dx = (cxAvailable - dst.Width) * 0.5f;
    float dy = (cyAvailable - dst.Height) * 0.5f;
    dst.X = (float)(int)floor((double)dx + 0.5) + x;
    dst.Y = (float)(int)floor((double)dy + 0.5) + y;

    const RECT &rcSource = m_pCentered->m_rcSourceClip;
    int cxSource = rcSource.right - rcSource.left;
    int cySource = rcSource.bottom - rcSource.top;
    MilPointAndSizeD uv = { (double)rcSource.left, (double)rcSource.top, (double)(cxSource < 0 ? 0 : cxSource),
                            (double)(cySource < 0 ? 0 : cySource) };

    hr = AppendMeshRect(mesh, nullptr, uv, dst, m_fReverseRTLMirror);
    if (FAILED(hr))
        MilTrace(hr, 0x2CB);
    return hr;
}
