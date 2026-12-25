// docs/CD3DGlyphRunPainter.md

#include "CD3DGlyphRunPainter.h"
#include "CBrushRealizer.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DGlyphBank.h"
#include "CD3DGlyphRun.h"
#include "CD3DGlyphTank.h"
#include "CD3DVertexBuffer.h"
#include "CGlyphRunRealization.h"
#include "CHwRenderStateManager.h"
#include "CMILBrushSolid.h"
#include "DisplaySettings.h"
#include "Instrumentation.h"
#include "MilMath.h"
#include "PixelConvert.h"

// A text vertex (CD3DVertexXYZDUV2's layout).
struct GlyphVertex
{
    float x, y, z;      // +0x00
    DWORD dwDiffuse;    // +0x0C opaque black (the shaders take the colour from the constants)
    float u, v;         // +0x10
    float reserved[2];  // +0x18 not written
};
static_assert(sizeof(GlyphVertex) == 0x20, "GlyphVertex layout");

// 0x7FF4E0D5340 CD3DGlyphRunPainter::CD3DGlyphRunPainter
// Only the CGlyphRunMaker part is initialized.
CD3DGlyphRunPainter::CD3DGlyphRunPainter()
{
}

// 0x7FF4E0D5360 CD3DGlyphRunPainter::ValidateGlyphRun
// The realization's run for this device, made on first use; a run found again is persistent (its alpha maps stay
// in the tanks).
HRESULT CD3DGlyphRunPainter::ValidateGlyphRun()
{
    HRESULT hr;
    UINT index = m_pDevice->GetIndex();
    if (index == 0xFFFFFFFF)
    {
        hr = E_FAIL;
        DoStackCapture(hr, 283);
        return hr;
    }
    hr = m_pRealization->GetD3DGlyphRun(index, &m_pGlyphRun);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 285);
        return hr;
    }
    if (!m_pGlyphRun)
    {
        m_pGlyphRun = static_cast<CD3DGlyphRun *>(WPF::g_pProcessHeap->AllocClear(sizeof(CD3DGlyphRun)));
        if (!m_pGlyphRun)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 290);
            return hr;
        }
        m_pRealization->SetD3DGlyphRun(index, m_pGlyphRun);
        return hr;
    }
    m_pGlyphRun->m_flags |= CBaseGlyphRun::c_fPersistent;
    return hr;
}

// 0x7FF4E0F29D8 CD3DGlyphRunPainter::EnsureAlphaMap
HRESULT CD3DGlyphRunPainter::EnsureAlphaMap()
{
    HRESULT hr = S_OK;
    if (!m_pAlphaMap)
    {
        hr = MakeAlphaMap(m_pGlyphRun);
        if (FAILED(hr))
            DoStackCapture(hr, 366);
    }
    return hr;
}

// The quad of the current sub-glyph as a triangle strip: (left, top), (right, top), (left, bottom), (right, bottom)
// through the render transform, with the tank coordinates (inlined in DrawRectangle and DrawClearTypeRectangle).
void CD3DGlyphRunPainter::FillQuad(void *pvVertices) const
{
    const float rgX[4] = { m_rLeft, m_rRight, m_rLeft, m_rRight };
    const float rgY[4] = { m_rTop, m_rTop, m_rBottom, m_rBottom };
    GlyphVertex *pVertex = static_cast<GlyphVertex *>(pvVertices);
    for (UINT i = 0; i < 4; i++, pVertex++)
    {
        const MILMatrix3x2 &m = *m_pmatRender;
        float x = rgX[i];
        float y = rgY[i];
        pVertex->x = ((y * m.m_21) + (x * m.m_11)) + m.m_dx;
        pVertex->y = ((x * m.m_12) + (y * m.m_22)) + m.m_dy;
        pVertex->z = 0.5f;
        pVertex->dwDiffuse = 0xFF000000;
        pVertex->u = (x * m_rUScale) + m_rUOffset;
        pVertex->v = (y * m_rVScale) + m_rVOffset;
    }
}

// 0x7FF4E11BBEC CD3DGlyphRunPainter::DrawRectangle
HRESULT CD3DGlyphRunPainter::DrawRectangle()
{
    CD3DVertexBuffer *pBuffer = &m_pDevice->m_vbScratch20;
    pBuffer->Clear();
    CHwRenderStateManager *pManager = m_pDevice->GetRenderStateManager();
    ID3D10InputLayout *pLayout = m_pDevice->GetInputLayout(VertexType::XYZDUV2);
    if (pManager->GetInputLayout() != pLayout)
        pManager->ForceSetInputLayout(pLayout);

    void *pvVertices = nullptr;
    HRESULT hr = pBuffer->GetMultipleVertices(&pvVertices, 4);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 436);
        return hr;
    }
    FillQuad(pvVertices);
    m_pDevice->SetD3DTexture(0, m_pTankSurface);
    m_pDevice->GetRenderStateManager()->UpdateConstantBuffers();
    hr = m_pDevice->FlushBufferStrip(pBuffer);
    if (FAILED(hr))
        DoStackCapture(hr, 447);
    return hr;
}

// 0x7FF4E0D62C0 CD3DGlyphRunPainter::DrawClearTypeRectangle
// DrawRectangle with the subpixel offsets of the ClearType taps.
HRESULT CD3DGlyphRunPainter::DrawClearTypeRectangle()
{
    CD3DVertexBuffer *pBuffer = &m_pDevice->m_vbScratch20;
    pBuffer->Clear();
    CHwRenderStateManager *pManager = m_pDevice->GetRenderStateManager();
    ID3D10InputLayout *pLayout = m_pDevice->GetInputLayout(VertexType::XYZDUV2);
    if (pManager->GetInputLayout() != pLayout)
        pManager->ForceSetInputLayout(pLayout);

    void *pvVertices = nullptr;
    HRESULT hr = pBuffer->GetMultipleVertices(&pvVertices, 4);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 468);
        return hr;
    }
    FillQuad(pvVertices);
    m_pDevice->SetClearTypeOffsets(m_rClearTypeOffsetX, m_rClearTypeOffsetY);
    m_pDevice->SetD3DTexture(0, m_pTankSurface);
    m_pDevice->GetRenderStateManager()->UpdateConstantBuffers();
    hr = m_pDevice->FlushBufferStrip(pBuffer);
    if (FAILED(hr))
        DoStackCapture(hr, 479);
    return hr;
}

// 0x7FF4E0D5A70 CD3DGlyphRunPainter::Paint
// Draws the run when it meets the clip, with the brush's colour (converted to sRGB for an sRGB target; another
// colour space keeps the previous colour). ClearType is off at small scales. Each sub-glyph outside the clip is
// skipped; the others are uploaded when their tank is missing or lost, drawn, and freed again for a run drawn once.
// The target's format and alpha and the display are not used.
HRESULT CD3DGlyphRunPainter::Paint(DrawGlyphsParameters &parameters, bool fClearType, CD3DDeviceLevel1 *pDevice,
                                   DXGI_FORMAT, bool, ColorSpace colorSpace, DisplayId)
{
    m_pDevice = pDevice;
    const DisplaySettings *pDisplaySettings = *reinterpret_cast<const DisplaySettings *const *>(
        reinterpret_cast<const BYTE *>(parameters.pContextState) + 0x1B0);
    HRESULT hr = S_OK;

    MilPointAndSizeL rcClip = pDevice->GetClipRect();
    float clipLeft = (float)rcClip.X;
    float clipRight = (float)rcClip.Width + (float)rcClip.X;
    float clipTop = (float)rcClip.Y;
    float clipBottom = (float)rcClip.Height + (float)rcClip.Y;
    const MilRectF &rcBounds = parameters.rcBounds;

    if (!(rcBounds.left < rcBounds.right) || !(rcBounds.top < rcBounds.bottom) || !(clipLeft < clipRight) ||
        !(clipTop < clipBottom) || !(rcBounds.right > clipLeft) || !(clipRight > rcBounds.left) ||
        !(rcBounds.bottom > clipTop) || !(clipBottom > rcBounds.top))
        return hr;
    if (!Init(pDevice->GetGlyphBank()->GetPainterMemory(), parameters.pGlyphRun, parameters.pContextState))
        return hr;

    hr = ValidateGlyphRun();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 95);
        return hr;
    }
    hr = m_pGlyphRun->ValidateGeometry(this);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 97);
        return hr;
    }
    if (m_pGlyphRun->m_flags & CBaseGlyphRun::c_fEmpty)
        return hr;
    if (m_fSmallScale)
        fClearType = false;

    CMILBrush *pBrush = parameters.pBrushRealizer->GetRealizedBrushNoRef(false);
    const D3DCOLORVALUE &brushColor = static_cast<CMILBrushSolid *>(pBrush)->m_color;
    if (colorSpace == ColorSpace_sRGB)
        m_color = Convert_MilColorF_scRGB_To_MilColorF_sRGB(&brushColor);
    else if (colorSpace == ColorSpace_scRGB)
        m_color = brushColor;

    if (m_color.a != 0.0f)
    {
        if (fClearType)
            pDevice->SetRenderState_ClearTypeText(&m_color, pDisplaySettings);
        else
            pDevice->SetRenderState_Text(&m_color, pDisplaySettings);
        pDevice->GetRenderStateManager()->Set2DTransformForVertexShader(0);
        float rGamma = pDisplaySettings->gammaExponent;

        for (m_pSubGlyph = m_pGlyphRun->m_pSubGlyphs; m_pSubGlyph; m_pSubGlyph = m_pSubGlyph->m_pNext)
        {
            CD3DSubGlyph *pSubGlyph = m_pSubGlyph;
            m_rLeft = ((float)pSubGlyph->m_rc.left + 1.5f) * 0.33333334f;
            m_rRight = ((float)pSubGlyph->m_rc.right - 1.5f) * 0.33333334f;
            m_rTop = (float)pSubGlyph->m_rc.top + g_fTranslucent_Draw_Scale;
            m_rBottom = (float)pSubGlyph->m_rc.bottom - g_fTranslucent_Draw_Scale;

            if (m_pGlyphRun->m_flags & CBaseGlyphRun::c_fMultipleSubGlyphs)
            {
                // Skip a sub-glyph whose transformed corners all lie on one side of the clip.
                const MILMatrix3x2 &m = m_matRender;
                float rgX[4], rgY[4];
                const float rgPX[4] = { m_rLeft, m_rRight, m_rRight, m_rLeft };
                const float rgPY[4] = { m_rTop, m_rTop, m_rBottom, m_rBottom };
                for (UINT i = 0; i < 4; i++)
                {
                    rgX[i] = ((rgPX[i] * m.m_11) + (rgPY[i] * m.m_21)) + m.m_dx;
                    rgY[i] = ((rgPX[i] * m.m_12) + (rgPY[i] * m.m_22)) + m.m_dy;
                }
                float clipRightI = (float)(rcClip.X + rcClip.Width);
                float clipBottomI = (float)(rcClip.Y + rcClip.Height);
                float clipTopF = (float)rcClip.Y;
                if ((rgX[0] > clipRightI && rgX[1] > clipRightI && rgX[2] > clipRightI && rgX[3] > clipRightI) ||
                    (clipLeft > rgX[0] && clipLeft > rgX[1] && clipLeft > rgX[2] && clipLeft > rgX[3]) ||
                    (rgY[0] > clipBottomI && rgY[1] > clipBottomI && rgY[2] > clipBottomI && rgY[3] > clipBottomI) ||
                    (clipTopF > rgY[0] && clipTopF > rgY[1] && clipTopF > rgY[2] && clipTopF > rgY[3]))
                    continue;
            }

            if (!pSubGlyph->m_pTank || !pSubGlyph->m_pTank->IsValid())
            {
                hr = pSubGlyph->ValidateAlphaMap(this);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 172);
                    return hr;
                }
            }

            m_pmatRender = &m_matRender;
            CD3DGlyphTank *pTank = pSubGlyph->m_pTank;
            m_rVScale = pTank->m_rInvHeight;
            // (3 subpixels per pixel; the binary reads the 3.0 from CCommonRegistryData::m_flBlurSigma's storage)
            m_rUScale = pTank->m_rInvWidth * 3.0f;
            m_rUOffset = (float)pSubGlyph->m_ptOffset.x * pTank->m_rInvWidth;
            m_rVOffset = (float)pSubGlyph->m_ptOffset.y * pTank->m_rInvHeight;
            m_pTankSurface = pTank->m_pSurface;
            pSubGlyph->m_pTank->m_uUsedThisPeriod += (pSubGlyph->m_rc.right - pSubGlyph->m_rc.left) *
                                                     (pSubGlyph->m_rc.bottom - pSubGlyph->m_rc.top);
            m_rClearTypeOffsetX = (rGamma * m_matRenderInverse.m_11) * m_rUScale;
            m_rClearTypeOffsetY = (rGamma * m_matRenderInverse.m_12) * m_rVScale;

            if (fClearType)
            {
                hr = DrawClearTypeRectangle();
                if (FAILED(hr))
                    DoStackCapture(hr, 203);
            }
            else
            {
                hr = DrawRectangle();
                if (FAILED(hr))
                    DoStackCapture(hr, 207);
            }
            if (!(m_pGlyphRun->m_flags & CBaseGlyphRun::c_fPersistent))
                pSubGlyph->FreeAlphaMap();
            if (FAILED(hr))
                return hr;
        }
    }
    return hr;
}
