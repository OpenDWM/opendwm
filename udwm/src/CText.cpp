#include "CText.h"
#include "CBitmapSource.h"
#include "CDesktopManager.h"
#include "CGlyphCache.h"
#include "CMesh2DVisual.h"
#include "CMeshImage.h"
#include "CPopInstruction.h"
#include "CPushTransformInstruction.h"
#include "CResource.h"
#include "CTextInstruction.h"
#include "CTopLevelWindow.h"
#include "D2DMath.h"
#include "Globals.h"

#pragma pack(push, 4)
struct MILCMD_GLYPHRUN_CREATE       // 84, followed by a WORD 0
{
    UINT Type;
    HMIL_RESOURCE Handle;
    HMIL_RESOURCE hGlyphCache;
    UINT Reserved;              // 1
    BOOL fKnownFace;
};

struct MILCMD_GLYPHRUN_ADDREALIZATION   // 85
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT Reserved;
    UINT FaceHandle;
};

struct MILCMD_MATRIXTRANSFORM_UPDATE    // 135
{
    UINT Type;
    HMIL_RESOURCE Handle;
    double M11, M12, M21, M22, Dx, Dy;
    UINT Reserved;
};
#pragma pack(pop)

const UINT MilCmdGlyphRunCreate = 84;
const UINT MilCmdGlyphRunAddRealization = 85;
const UINT MilCmdMatrixTransformUpdate = 135;

// 0x7FF72FEA200: the faces the glyph cache renders specially, sorted for a binary search.
static const WCHAR *const c_rgKnownFaces[2] = { L"Meiryo", L"Segoe UI" };

// 0x7FF72FB3C64 CText::CText
CText::CText()
    : m_face(c_faceNone), m_color((COLORREF)-1)
{
}

// 0x7FF72FBB9C8 CText::~CText
CText::~CText()
{
    if (m_pszText)
    {
        WPF::g_pProcessHeap->Free(m_pszText);
        m_pszText = nullptr;
    }
    ReleaseResources();
    ReleaseInterface(m_pGlow);
    m_pWindow = nullptr;
}

// 0x7FF72FB3CA4 CText::Initialize
HRESULT CText::Initialize(MIL_CHANNEL__ *const pChannel, bool fNoGlow)
{
    HRESULT hr = CVisual::Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x46);
        return hr;
    }
    if (!fNoGlow)
    {
        hr = CMeshImage::Create(pChannel, &m_pGlow);
        if (FAILED(hr))
            MilTrace(hr, 0x4A);
    }
    return hr;
}

// 0x7FF72FB3E1C CText::SetTopLevelWindow
void CText::SetTopLevelWindow(CTopLevelWindow *pWindow)
{
    m_pWindow = pWindow;
}

// 0x7FF72FA8D3C CText::ReleaseResources
void CText::ReleaseResources()
{
    ClearInstructions();
    if (m_face < c_faceNone)
    {
        CDesktopManager::s_pDesktopManagerInstance->m_pGlyphCache->DestroyRealization(m_face);
        m_face = c_faceNone;
    }
    if (m_pGlow)
        m_pGlow->DisconnectFromParent();
    ReleaseInterface(m_pGlyphRun);
    ReleaseInterface(m_pBrush);
    ReleaseInterface(m_pTransform);
}

// 0x7FF72FAAA80 CText::SetSize
// A new size invalidates the realization when the height changes or the text no longer fits (or didn't).
HRESULT CText::SetSize(const SIZE *pSize)
{
    if (!(m_textFlags & CTEXT_REALIZED) || pSize->cy != m_size.cy || pSize->cx < m_sizeGlyphs.cx
        || m_size.cx < m_sizeGlyphs.cx)
        SetDirtyFlags(CTEXT_DIRTY_RESOURCES);
    if ((m_textFlags & CTEXT_REVERSEALIGNMENT) && pSize->cx != m_size.cx)
        SetDirtyFlags(CTEXT_DIRTY_ALIGNMENT);

    HRESULT hr = CVisual::SetSize(pSize);
    if (FAILED(hr))
        MilTrace(hr, 0x143);
    return hr;
}

// 0x7FF72FAAAE8 CText::SetFont
void CText::SetFont(const LOGFONTW &lf)
{
    if (memcmp(&m_font, &lf, sizeof(m_font)) == 0)
        return;

    m_textFlags &= ~CTEXT_REALIZED;
    m_font = lf;
    m_fKnownFace = FALSE;

    int low = 0, high = ARRAYSIZE(c_rgKnownFaces);
    while (low < high)
    {
        int mid = (low + high) >> 1;
        int cmp = _wcsicmp(m_font.lfFaceName, c_rgKnownFaces[mid]);
        if (cmp == 0)
        {
            m_fKnownFace = TRUE;
            break;
        }
        if (cmp < 0)
            high = mid;
        else
            low = mid + 1;
    }

    SetDirtyFlags(CTEXT_DIRTY_RESOURCES);
}

// 0x7FF72FAAB44 CText::SetColor
void CText::SetColor(COLORREF color)
{
    if (color != m_color)
    {
        m_color = color;
        SetDirtyFlags(CTEXT_DIRTY_COLOR);
    }
}

// 0x7FF72FAAB60 CText::SetGlowImage
void CText::SetGlowImage(CBitmapSource *pGlow)
{
    m_pGlow->SetBitmapSource(pGlow);
}

// 0x7FF72FAAB80 CText::SetGlowOpacity
void CText::SetGlowOpacity(float opacity)
{
    m_pGlow->SetOpacity(opacity);
}

// 0x7FF72FAAB94 CText::SetRTLReading
void CText::SetRTLReading(bool fRTL)
{
    if (((m_textFlags & CTEXT_RTLREADING) != 0) != fRTL)
    {
        m_textFlags ^= CTEXT_RTLREADING;
        SetDirtyFlags(CTEXT_DIRTY_RESOURCES);
    }
}

// 0x7FF72FAABC0 CText::SetReverseAlignment
void CText::SetReverseAlignment(bool fReverse)
{
    if (((m_textFlags & CTEXT_REVERSEALIGNMENT) != 0) != fReverse)
    {
        m_textFlags ^= CTEXT_REVERSEALIGNMENT;
        SetDirtyFlags(CTEXT_DIRTY_RESOURCES);
    }
}

// 0x7FF72FB3B10 CText::SetText
// Copies the string (an empty string leaves no text).
HRESULT CText::SetText(const WCHAR *pszText)
{
    HRESULT hr = S_OK;
    SetDirtyFlags(CTEXT_DIRTY_RESOURCES);
    m_textFlags &= ~CTEXT_REALIZED;
    if (m_pszText)
    {
        WPF::g_pProcessHeap->Free(m_pszText);
        m_pszText = nullptr;
    }

    if (!pszText)
        return hr;

    size_t cch = 0;
    while (cch < 0x7FFFFFFF && pszText[cch])
        ++cch;
    if (cch == 0x7FFFFFFF)
    {
        MilTrace(E_INVALIDARG, 0x6C);
        return E_INVALIDARG;
    }
    if (!cch)
        return hr;

    m_pszText = (WCHAR *)WPF::g_pProcessHeap->Alloc(2 * cch + 2);
    if (!m_pszText)
    {
        MilTrace(E_OUTOFMEMORY, 0x74);
        return E_OUTOFMEMORY;
    }
    memcpy(m_pszText, pszText, 2 * cch);
    m_pszText[cch] = L'\0';
    return hr;
}

// 0x7FF72FB2E58 CText::ValidateVisual
// Resources first (unless a layout pass is pending, which validates them), then the visual; the glow follows the
// text after layout, offset or reverse-alignment changes.
HRESULT CText::ValidateVisual()
{
    bool fUpdateGlow = (m_dirtyFlags & (CTEXT_DIRTY_ALIGNMENT | VISUAL_DIRTY_OFFSET | VISUAL_DIRTY_LAYOUT)) != 0;
    HRESULT hr;
    if (!(m_dirtyFlags & VISUAL_DIRTY_LAYOUT))
    {
        hr = ValidateResources();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x15E);
            return hr;
        }
    }

    hr = CVisual::ValidateVisual();
    if (FAILED(hr))
        MilTrace(hr, 0x161);
    else if (fUpdateGlow)
        UpdateGlow();
    return hr;
}

// 0x7FF72FB319C CText::UpdateLayout
HRESULT CText::UpdateLayout()
{
    HRESULT hr = CVisual::UpdateLayout();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x26A);
        return hr;
    }
    hr = ValidateResources();
    if (FAILED(hr))
        MilTrace(hr, 0x26B);
    return hr;
}

// 0x7FF72FB2C94 CText::ValidateResources
// Rebuilds [PushTransform] DrawGlyphRun [Pop] when the resources are dirty, then the colour and the alignment.
HRESULT CText::ValidateResources()
{
    HRESULT hr = S_OK;
    CPushTransformInstruction *pPush = nullptr;
    CTextInstruction *pText = nullptr;
    CPopInstruction *pPop = nullptr;

    if (m_dirtyFlags & CTEXT_DIRTY_RESOURCES)
    {
        ReleaseResources();
        if (m_pszText)
        {
            hr = CResource::Create(TYPE_SOLIDCOLORBRUSH, m_pVisualRes->GetChannel(), &m_pBrush);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x184);
                return hr;
            }
            SetDirtyFlags(CTEXT_DIRTY_COLOR);

            hr = CreateGlyphRun();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x187);
                return hr;
            }
            hr = CreateGlyphRunRealization();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x188);
                return hr;
            }

            if (m_textFlags & CTEXT_REVERSEALIGNMENT)
            {
                hr = CResource::Create(TYPE_MATRIXTRANSFORM, m_pVisualRes->GetChannel(), &m_pTransform);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x18C);
                    return hr;
                }
                hr = CPushTransformInstruction::Create(m_pTransform, &pPush);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x18D);
                    goto Cleanup;
                }
                hr = AddInstruction(pPush);
                if (FAILED(hr))
                {
                    MilTrace(hr, 398);
                    goto Cleanup;
                }
            }

            pText = HeapNew<CTextInstruction>(m_pBrush->GetHandle(), m_pGlyphRun->GetHandle());
            if (!pText)
            {
                hr = E_OUTOFMEMORY;
                MilTrace(hr, 0x192);
                goto Cleanup;
            }
            hr = AddInstruction(pText);
            if (FAILED(hr))
            {
                MilTrace(hr, 403);
                goto Cleanup;
            }

            if (m_textFlags & CTEXT_REVERSEALIGNMENT)
            {
                hr = CPopInstruction::Create(&pPop);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x197);
                    goto Cleanup;
                }
                hr = AddInstruction(pPop);
                if (FAILED(hr))
                {
                    MilTrace(hr, 408);
                    goto Cleanup;
                }
                SetDirtyFlags(CTEXT_DIRTY_ALIGNMENT);
            }
        }
        m_dirtyFlags &= ~CTEXT_DIRTY_RESOURCES;
    }

    if (m_dirtyFlags & CTEXT_DIRTY_COLOR)
    {
        hr = UpdateTextColor();
        if (FAILED(hr))
        {
            MilTrace(hr, 419);
            goto Cleanup;
        }
        m_dirtyFlags &= ~CTEXT_DIRTY_COLOR;
    }

    if (m_dirtyFlags & CTEXT_DIRTY_ALIGNMENT)
    {
        hr = UpdateReverseAlignmentTransform();
        if (FAILED(hr))
        {
            MilTrace(hr, 426);
            goto Cleanup;
        }
        m_dirtyFlags &= ~CTEXT_DIRTY_ALIGNMENT;
    }

Cleanup:
    ReleaseInterface(pPush);
    ReleaseInterface(pText);
    ReleaseInterface(pPop);
    return hr;
}

// 0x7FF72FB2EC0 CText::UpdateGlow
// Sizes and places the glow over the drawn text (right-aligned with reverse alignment, centred vertically) and
// clips it to the visual, in the frame mesh's coordinates (m_ptGlowInset).
void CText::UpdateGlow()
{
    if (!m_pGlow)
        return;

    SIZE size = { m_size.cx < m_sizeGlyphs.cx ? m_size.cx : m_sizeGlyphs.cx,
                  m_size.cy < m_sizeGlyphs.cy ? m_size.cy : m_sizeGlyphs.cy };
    m_pGlow->SetSize(size);

    POINT pt = m_offset;
    if (m_textFlags & CTEXT_REVERSEALIGNMENT)
    {
        int shift = m_size.cx - m_sizeGlyphs.cx;
        pt.x += shift < 0 ? 0 : shift;
    }
    pt.y += (m_size.cy - size.cy) / 2;
    m_pGlow->SetOffset(pt);

    RECT rcClip;
    rcClip.left = 1 - (m_ptGlowInset.x + pt.x);
    rcClip.top = -(m_ptGlowInset.y + pt.y);
    rcClip.right = m_size.cx;
    rcClip.bottom = rcClip.top + m_size.cy - 1;
    if (m_pGlow->GetBitmapSource())
        rcClip.right += m_pGlow->GetBitmapSource()->m_outset.cxRightWidth;
    m_pGlow->SetClip(rcClip);
}

// 0x7FF72FB3538 CText::CreateGlyphRun
// A glyph run on the glyph cache (opcode 84). The glow joins the window frame's mesh right after the last
// non-client image.
HRESULT CText::CreateGlyphRun()
{
    CResource *pGlyphRun = nullptr;
    HMIL_RESOURCE hGlyphCache = CDesktopManager::s_pDesktopManagerInstance->m_pGlyphCache->GetHandle();
    ReleaseInterface(m_pGlyphRun);

    HRESULT hr = CResource::Create(TYPE_GLYPHRUN, m_pVisualRes->GetChannel(), &pGlyphRun);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1CB);
        goto Cleanup;
    }

    {
        MILCMD_GLYPHRUN_CREATE cmd = { MilCmdGlyphRunCreate, 0, hGlyphCache, 1, m_fKnownFace };
        hr = pGlyphRun->BeginCommand(&cmd, sizeof(cmd), sizeof(WORD));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1D5);
            goto Cleanup;
        }
        WORD terminator = 0;
        hr = pGlyphRun->AppendCommandData(&terminator, sizeof(terminator));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1D6);
            goto Cleanup;
        }
        hr = pGlyphRun->EndCommand();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1D7);
            goto Cleanup;
        }
    }

    m_pGlyphRun = pGlyphRun;
    pGlyphRun = nullptr;

    if (m_pGlow)
    {
        CMesh2DVisual *pMesh = static_cast<CMesh2DVisual *>(m_pParent);
        if (m_pGlow->m_pOwner != pMesh)
        {
            m_pGlow->DisconnectFromParent();
            CMeshImage *pAfter = m_pWindow ? m_pWindow->GetLastNonClientMeshImage() : nullptr;
            hr = pMesh->InsertAfterMeshImage(m_pGlow, pAfter);
            if (FAILED(hr))
                MilTrace(hr, 0x1E7);
        }
    }

Cleanup:
    ReleaseInterface(pGlyphRun);
    return hr;
}

// 0x7FF72FB36A0 CText::UpdateTextColor
HRESULT CText::UpdateTextColor()
{
    HRESULT hr = S_OK;
    if (m_pBrush)
    {
        MILCMD_SOLIDCOLORBRUSH cmd = {};
        cmd.Type = MilCmdSolidColorBrush;
        cmd.Opacity = 1.0;
        cmd.Color.r = GammaLUT_sRGB_to_scRGB[GetRValue(m_color)] / 255.0f;
        cmd.Color.g = GammaLUT_sRGB_to_scRGB[GetGValue(m_color)] / 255.0f;
        cmd.Color.b = GammaLUT_sRGB_to_scRGB[GetBValue(m_color)] / 255.0f;
        cmd.Color.a = 1.0f;
        hr = m_pBrush->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 0x28B);
    }
    return hr;
}

// 0x7FF72FB378C CText::CreateGlyphRunRealization
// Rasterizes the text into the glyph cache (at most the visual's size) and adds the face to the glyph run
// (opcode 85). The mirror transform depends on the text width.
HRESULT CText::CreateGlyphRunRealization()
{
    HRESULT hr = S_OK;
    if (m_pszText)
    {
        CGlyphCache *pCache = CDesktopManager::s_pDesktopManagerInstance->m_pGlyphCache;
        m_sizeGlyphs = m_size;
        hr = pCache->CreateRealization(m_pszText, m_font, &m_sizeGlyphs, &m_face, (m_textFlags & CTEXT_RTLREADING) != 0);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x210);
            return hr;
        }

        UpdateGlow();
        m_textFlags |= CTEXT_REALIZED;
        MILCMD_GLYPHRUN_ADDREALIZATION cmd = { MilCmdGlyphRunAddRealization, 0, 0, m_face };
        hr = m_pGlyphRun->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            pCache->DestroyRealization(m_face);
            m_face = c_faceNone;
        }
    }
    else
    {
        m_sizeGlyphs.cx = 0;
        m_sizeGlyphs.cy = 0;
        m_textFlags |= CTEXT_REALIZED;
        m_face = c_faceNone;
    }

    if (m_stateFlags & VISUAL_STATE_RTLMIRRORED)
        SetDirtyFlags(VISUAL_DIRTY_TRANSFORM);
    return hr;
}

// 0x7FF72FD9A4C CText::UpdateReverseAlignmentTransform
// Shifts the text right by the unused width (left when mirrored).
HRESULT CText::UpdateReverseAlignmentTransform()
{
    HRESULT hr = S_OK;
    if (m_pTransform && (m_textFlags & CTEXT_REVERSEALIGNMENT))
    {
        int shift = m_size.cx - m_sizeGlyphs.cx;
        if (shift < 0)
            shift = 0;
        if (m_stateFlags & VISUAL_STATE_RTLMIRRORED)
            shift = -shift;

        MILCMD_MATRIXTRANSFORM_UPDATE cmd = { MilCmdMatrixTransformUpdate, 0, 1.0, 0.0, 0.0, 1.0, (double)shift, 0.0, 0 };
        hr = m_pTransform->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 0x2AE);
    }
    return hr;
}

// 0x7FF72FD9B30 CText::GetMirrorTransform
// Mirrors about the drawn text's width rather than the visual's.
void CText::GetMirrorTransform(D2DMatrix *pMatrix)
{
    D2DMatrixIdentity(pMatrix);
    pMatrix->m[0] = -1.0f;
    pMatrix->m[12] = (float)(m_sizeGlyphs.cx < m_size.cx ? m_sizeGlyphs.cx : m_size.cx);
}

// 0x7FF72FBEF68 CText::CloneVisualTree
// The clone has no glow and no window.
HRESULT CText::CloneVisualTree(CVisual **ppClone)
{
    CText *pClone = HeapNew<CText>();
    if (!pClone)
    {
        MilTrace(E_OUTOFMEMORY, 0x306);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pClone->Initialize(m_pVisualRes->GetChannel(), true);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x307);
    }
    else
    {
        *ppClone = pClone;
        pClone->AddRef();
        hr = CVisual::CloneVisualTree(ppClone);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x30B);
        }
        else
        {
            hr = pClone->SetText(m_pszText);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x30D);
            }
            else
            {
                pClone->SetFont(m_font);
                pClone->SetColor(m_color);
                pClone->SetRTLReading((m_textFlags & CTEXT_RTLREADING) != 0);
                pClone->SetReverseAlignment((m_textFlags & CTEXT_REVERSEALIGNMENT) != 0);
                pClone->m_ptGlowInset = m_ptGlowInset;
            }
        }
    }
    pClone->Release();
    return hr;
}
