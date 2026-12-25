// docs/CFilterEffectRenderer.md (OpenDWM; docs/FilterEffects.md)

#include "CFilterEffectRenderer.h"
#include "CDrawingContext.h"
#include "CMilCompositionSurfaceBitmapDuce.h"
#include "CMilFilterEffectDuce.h"
#include "IMILRenderTarget.h"
#include "Instrumentation.h"
#include "MilImaging.h"
#include "WPF.h"

#include <math.h>
#include <string.h>

namespace
{
const UINT c_cMaxDepth = 16;                // as CMilFilterEffectDuce's
const UINT c_inputPoint = 0;                // FilterEffectInputFlags: nearest, transparent outside
const float c_rLimit = 16777216.0f;         // effect-space coordinates are kept within this

bool IsEmpty(const RECT &rc)
{
    return rc.right <= rc.left || rc.bottom <= rc.top;
}

RECT Intersection(const RECT &a, const RECT &b)
{
    RECT rc;
    if (!IntersectRect(&rc, &a, &b))
        SetRectEmpty(&rc);
    return rc;
}

float Clamp(float r)
{
    return r < -c_rLimit ? -c_rLimit : (r > c_rLimit ? c_rLimit : r);
}

// The whole pixels that rc touches.
RECT RoundOut(const CMilRectF &rc)
{
    RECT rcOut = {};
    if (!(rc.right > rc.left && rc.bottom > rc.top))
        return rcOut;
    rcOut.left = static_cast<LONG>(floorf(Clamp(rc.left)));
    rcOut.top = static_cast<LONG>(floorf(Clamp(rc.top)));
    rcOut.right = static_cast<LONG>(ceilf(Clamp(rc.right)));
    rcOut.bottom = static_cast<LONG>(ceilf(Clamp(rc.bottom)));
    return rcOut;
}

CMilRectF ToFloat(const RECT &rc)
{
    if (IsEmpty(rc))
        return CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    return CMilRectF(static_cast<float>(rc.left), static_cast<float>(rc.top), static_cast<float>(rc.right),
                     static_cast<float>(rc.bottom));
}

void SetParams(FilterEffectPass *pPass, UINT i, float x, float y = 0.0f, float z = 0.0f, float w = 0.0f)
{
    pPass->params[i][0] = x;
    pPass->params[i][1] = y;
    pPass->params[i][2] = z;
    pPass->params[i][3] = w;
}

// A colour matrix in D2D's row form ([r g b a 1] x rows 0-4) from SVG's feColorMatrix column form (R' = a00 R + a01 G +
// a02 B), alpha kept: D2D's saturation and hue rotation.
void SetColumns(FilterEffectPass *pPass, const float (&a)[3][3])
{
    for (UINT i = 0; i < 3; ++i)
    {
        for (UINT j = 0; j < 3; ++j)
            pPass->params[i][j] = a[j][i];
    }
    pPass->params[3][3] = 1.0f;
    SetParams(pPass, 5, 1.0f);
}

// D2D's brightness: its documentation's transfer curve, whose helpers are the inverse pair LogItoD(DtoLogI(x)) = x (the
// documentation's images print DtoLogI without its C, and LogItoD without its B * input term; guess, from the identity
// the defaults must give). The curve's constants for the shader (FilterEffects.hlsl, PSBrightness).
const double c_A = 42.0, c_B = 380.0, c_C = c_B * c_B / (4.0 * c_A);

double DtoLogI(double d)
{
    return -c_B / (2.0 * c_A) + sqrt((255.0 * d + c_C) / c_A);
}

double LogItoD(double l)
{
    return (c_A * l * l + c_B * l) / 255.0;
}

void SetBrightness(FilterEffectPass *pPass, const MILCMD_BRIGHTNESSEFFECT &brightness)
{
    double whiteX = brightness.whitePoint[0], whiteY = brightness.whitePoint[1];
    double blackX = brightness.blackPoint[0], blackY = brightness.blackPoint[1];
    double m = DtoLogI(whiteY) - DtoLogI(whiteX);
    double whiteClip = LogItoD(DtoLogI(1.0) - m);
    double elbow = whiteClip > 0.0 ? 0.37 / whiteClip : 1e30;
    double slope = LogItoD(DtoLogI(elbow) + m) / elbow;
    double blackOutput = blackX >= elbow ? LogItoD(DtoLogI(blackX) + m) : blackX * slope;
    double denominator = blackOutput - whiteY;
    double scale = fabs(denominator) > 1e-9 ? (blackY - whiteY) / denominator : 0.0;
    SetParams(pPass, 0, static_cast<float>(whiteY), static_cast<float>(m), static_cast<float>(elbow),
              static_cast<float>(slope));
    SetParams(pPass, 1, static_cast<float>(scale));
}

// The table transfer's tables, entry i of each channel at table[i]; a table longer than the shader's is resampled at as
// many points, evenly over [0, 1] (exact there, between them a straight line).
void SetTables(FilterEffectPass *pPass, const CMilFilterEffectDuce &effect, float (*pTable)[4])
{
    const MILCMD_TABLETRANSFEREFFECT &table = effect.GetParameters().tableTransfer;
    memset(pTable, 0, c_cFilterEffectTableEntries * sizeof(pTable[0]));
    for (UINT channel = 0; channel < 4; ++channel)
    {
        UINT cEntries = 0;
        const float *pEntries = effect.GetTable(channel, &cEntries);
        if (table.disable[channel] || !cEntries)
            continue;
        UINT cOut = cEntries < c_cFilterEffectTableEntries ? cEntries : c_cFilterEffectTableEntries;
        for (UINT i = 0; i < cOut; ++i)
        {
            if (cOut == cEntries)
            {
                pTable[i][channel] = pEntries[i];
                continue;
            }
            float x = static_cast<float>(i) / (cOut - 1) * (cEntries - 1);
            UINT k = static_cast<UINT>(x) < cEntries - 1 ? static_cast<UINT>(x) : cEntries - 2;
            pTable[i][channel] = pEntries[k] + (x - k) * (pEntries[k + 1] - pEntries[k]);
        }
        pPass->params[0][channel] = static_cast<float>(cOut);
    }
    SetParams(pPass, 1, table.clampOutput ? 1.0f : 0.0f);
    pPass->pTable = pTable;
}

// SVG 1.1's feTurbulence reference implementation: the lattice for a seed (its init: the gradients of four channels,
// normalized, then the selector shuffled, both repeated past 256) and the stitch values (its turbulence's), into a
// pass's table and parameters (FilterEffects.hlsl, PSTurbulence). D2D's turbulence follows SVG's (guess: its properties
// are feTurbulence's; its algorithm is not documented beyond "Perlin noise").
const int c_bSize = 0x100;
const int c_perlinN = 0x1000;
const long c_randM = 2147483647, c_randA = 16807, c_randQ = 127773, c_randR = 2836;

long SetupSeed(long seed)
{
    if (seed <= 0)
        seed = -(seed % (c_randM - 1)) + 1;
    if (seed > c_randM - 1)
        seed = c_randM - 1;
    return seed;
}

long Random(long seed)
{
    long result = c_randA * (seed % c_randQ) - c_randR * (seed / c_randQ);
    if (result <= 0)
        result += c_randM;
    return result;
}

void SetTurbulence(FilterEffectPass *pPass, const MILCMD_TURBULENCEEFFECT &turbulence, float (*pTable)[4])
{
    int rgSelector[c_bSize + c_bSize + 2];
    double rgGradient[4][c_bSize + c_bSize + 2][2];
    long seed = SetupSeed(turbulence.seed);
    int i = 0, j, k;
    for (k = 0; k < 4; ++k)
    {
        for (i = 0; i < c_bSize; ++i)
        {
            rgSelector[i] = i;
            for (j = 0; j < 2; ++j)
            {
                seed = Random(seed);
                rgGradient[k][i][j] = static_cast<double>((seed % (c_bSize + c_bSize)) - c_bSize) / c_bSize;
            }
            double s = sqrt(rgGradient[k][i][0] * rgGradient[k][i][0] + rgGradient[k][i][1] * rgGradient[k][i][1]);
            if (s > 0.0)
            {
                rgGradient[k][i][0] /= s;
                rgGradient[k][i][1] /= s;
            }
        }
    }
    while (--i)
    {
        k = rgSelector[i];
        seed = Random(seed);
        j = seed % c_bSize;
        rgSelector[i] = rgSelector[j];
        rgSelector[j] = k;
    }
    for (i = 0; i < c_bSize + 2; ++i)
    {
        rgSelector[c_bSize + i] = rgSelector[i];
        for (k = 0; k < 4; ++k)
        {
            for (j = 0; j < 2; ++j)
                rgGradient[k][c_bSize + i][j] = rgGradient[k][i][j];
        }
    }
    const int c_cLattice = c_bSize + c_bSize + 2;
    memset(pTable, 0, c_cFilterEffectTableEntries * sizeof(pTable[0]));
    for (i = 0; i < c_cLattice; ++i)
    {
        for (k = 0; k < 4; ++k)
        {
            pTable[(k >> 1) * c_cLattice + i][(k & 1) * 2] = static_cast<float>(rgGradient[k][i][0]);
            pTable[(k >> 1) * c_cLattice + i][(k & 1) * 2 + 1] = static_cast<float>(rgGradient[k][i][1]);
        }
        pTable[2 * c_cLattice + i][0] = static_cast<float>(rgSelector[i]);
    }
    pPass->pTable = pTable;

    // Stitching: the frequencies made whole numbers of cycles over the tile (the output's rectangle).
    double rgFrequency[2] = {turbulence.baseFrequency[0], turbulence.baseFrequency[1]};
    int rgStitch[4] = {};
    if (turbulence.stitchable)
    {
        for (int axis = 0; axis < 2; ++axis)
        {
            double size = turbulence.size[axis];
            if (rgFrequency[axis] != 0.0 && size > 0.0)
            {
                double lo = floor(size * rgFrequency[axis]) / size;
                double hi = ceil(size * rgFrequency[axis]) / size;
                rgFrequency[axis] = lo > 0.0 && rgFrequency[axis] / lo < hi / rgFrequency[axis] ? lo : hi;
            }
            int width = static_cast<int>(size * rgFrequency[axis] + 0.5);
            rgStitch[axis * 2] = width;
            rgStitch[axis * 2 + 1] = static_cast<int>(turbulence.offset[axis] * rgFrequency[axis] + c_perlinN + width);
        }
    }
    UINT octaves = turbulence.octaves < 32 ? turbulence.octaves : 32;
    SetParams(pPass, 0, static_cast<float>(rgFrequency[0]), static_cast<float>(rgFrequency[1]),
              static_cast<float>(octaves), turbulence.noise == 0 ? 1.0f : 0.0f);
    SetParams(pPass, 1, turbulence.stitchable ? 1.0f : 0.0f, static_cast<float>(rgStitch[0]),
              static_cast<float>(rgStitch[1]), static_cast<float>(rgStitch[2]));
    SetParams(pPass, 2, static_cast<float>(rgStitch[3]));
}
}

FilterEffectPass NewFilterEffectPass(FilterEffectShader::Enum shader, const FilterEffectImage &output)
{
    FilterEffectPass pass = {};
    pass.shader = shader;
    pass.compositeMode = c_filterEffectSourceCopy;
    pass.rcTarget.right = output.rcBounds.right - output.rcBounds.left;
    pass.rcTarget.bottom = output.rcBounds.bottom - output.rcBounds.top;
    pass.ptOrigin.x = output.rcBounds.left;
    pass.ptOrigin.y = output.rcBounds.top;
    return pass;
}

// An input sampled where it lies (its texels are effect-space pixels, moved by its origin).
void SetFilterEffectInput(FilterEffectPass *pPass, UINT slot, const FilterEffectImage &image, UINT flags)
{
    FilterEffectInput &input = pPass->rgInputs[slot];
    input.pBitmap = image.pBitmap;
    input.rgMap[0][0] = 1.0f;
    input.rgMap[0][2] = -static_cast<float>(image.ptOrigin.x);
    input.rgMap[1][1] = 1.0f;
    input.rgMap[1][2] = -static_cast<float>(image.ptOrigin.y);
    input.rcValid = image.rcBounds;
    OffsetRect(&input.rcValid, -image.ptOrigin.x, -image.ptOrigin.y);
    input.flags = flags;
    if (slot >= pPass->cInputs)
        pPass->cInputs = slot + 1;
}

void ReleaseFilterEffectImage(FilterEffectImage *pImage)
{
    if (pImage->pBitmap)
        pImage->pBitmap->Release();
    *pImage = FilterEffectImage();
}

CFilterEffectRenderer::CFilterEffectRenderer(CDrawingContext *pContext)
    : m_pContext(pContext), m_content(), m_pTable(nullptr)
{
}

CFilterEffectRenderer::~CFilterEffectRenderer()
{
    if (m_pTable)
        WPF::g_pProcessHeap->Free(m_pTable);
}

HRESULT CFilterEffectRenderer::Render(const CMilFilterEffectDuce *pEffect, const FilterEffectImage &content,
                                      const RECT &rcNeeded, FilterEffectImage *pOutput)
{
    *pOutput = FilterEffectImage();
    m_content = content;
    HRESULT hr = Evaluate(pEffect, rcNeeded, 0, pOutput);
    m_content = FilterEffectImage();
    if (FAILED(hr))
    {
        CMilFilterEffectDuce::CountUndrawable();
        return TraceHR(hr, 42401);
    }
    return S_OK;
}

// The effect's inputs (each over the part this effect needs of it), then its output over what its inputs give it within
// rcNeeded, in a new intermediate of that size.
HRESULT CFilterEffectRenderer::Evaluate(const CMilFilterEffectDuce *pEffect, const RECT &rcNeeded, UINT depth,
                                        FilterEffectImage *pOutput)
{
    HRESULT hr = S_OK;
    FilterEffectImage rgInputs[2] = {};
    CMilRectF rgBounds[2];
    FilterEffectOutput output = {};
    RECT rcOutput;

    if (depth == c_cMaxDepth)
        IFCFAIL(E_INVALIDARG, 42411);
    for (UINT i = 0; i < pEffect->GetInputCount(); ++i)
    {
        IFC(GetInput(pEffect, i, rcNeeded, depth, &rgInputs[i]), 42412);
        rgBounds[i] = ToFloat(rgInputs[i].rcBounds);
    }
    rcOutput = Intersection(RoundOut(pEffect->GetBoundsFromInputs(rgBounds)), rcNeeded);
    if (IsEmpty(rcOutput))
        goto Cleanup;
    IFC(CreateOutput(m_pContext, rcOutput, &output), 42413);
    IFC(DrawEffect(pEffect, rgInputs, output), 42414);
    *pOutput = output.image;
    output.image.pBitmap = nullptr;

Cleanup:
    for (FilterEffectImage &input : rgInputs)
        ReleaseFilterEffectImage(&input);
    ReleaseFilterEffectImage(&output.image);
    if (output.pTarget)
        output.pTarget->Release();
    return hr;
}

// An input slot: nothing, the visual's drawing, another effect's output, or a composition surface's part (rcSource of
// its buffer, cropped to it and moved to the origin: CFilterEffect::GetInputEffectForAtlasedSurface 0x180111DF0).
HRESULT CFilterEffectRenderer::GetInput(const CMilFilterEffectDuce *pEffect, UINT slot, const RECT &rcOutputNeeded,
                                        UINT depth, FilterEffectImage *pInput)
{
    CMilFilterEffectDuce::Input input = pEffect->GetInput(slot);
    *pInput = FilterEffectImage();
    switch (input.kind)
    {
    case CMilFilterEffectDuce::InputKind::Content:
        *pInput = m_content;
        if (pInput->pBitmap)
            pInput->pBitmap->AddRef();
        return S_OK;
    case CMilFilterEffectDuce::InputKind::Effect:
        return Evaluate(input.pEffect, RoundOut(pEffect->GetInputNeeded(slot, ToFloat(rcOutputNeeded))), depth + 1,
                        pInput);
    case CMilFilterEffectDuce::InputKind::Surface:
    {
        IMILBitmapSource *pBitmap =
            static_cast<const CMilCompositionSurfaceBitmapDuce *>(input.pSurface)->GetBitmapNoRef();
        UINT cx = 0, cy = 0;
        if (!pBitmap || FAILED(pBitmap->GetSize(&cx, &cy)))
            return S_OK;
        const RECT rcBuffer = {0, 0, static_cast<LONG>(cx), static_cast<LONG>(cy)};
        pInput->rcBounds = Intersection(input.rcSource, rcBuffer);
        OffsetRect(&pInput->rcBounds, -input.rcSource.left, -input.rcSource.top);
        pInput->ptOrigin.x = -input.rcSource.left;
        pInput->ptOrigin.y = -input.rcSource.top;
        pInput->pBitmap = pBitmap;
        pBitmap->AddRef();
        return S_OK;
    }
    case CMilFilterEffectDuce::InputKind::Invalid:
        return TraceHR(E_INVALIDARG, 42421);
    default:
        return S_OK;
    }
}

HRESULT CFilterEffectRenderer::CreateOutput(CDrawingContext *pContext, const RECT &rc, FilterEffectOutput *pOutput,
                                            DXGI_FORMAT format)
{
    IMILRenderTargetBitmap *pBitmapTarget = nullptr;
    HRESULT hr = pContext->CreateIntermediate(rc.right - rc.left, rc.bottom - rc.top, &pBitmapTarget,
                                              &pOutput->pTarget, format);
    if (SUCCEEDED(hr))
        hr = pBitmapTarget->GetBitmapSource(&pOutput->image.pBitmap);
    if (pBitmapTarget)
        pBitmapTarget->Release();
    if (FAILED(hr))
        return TraceHR(hr, 42431);
    pOutput->image.ptOrigin.x = rc.left;
    pOutput->image.ptOrigin.y = rc.top;
    pOutput->image.rcBounds = rc;
    return S_OK;
}

HRESULT CFilterEffectRenderer::EnsureTable()
{
    if (!m_pTable)
    {
        m_pTable = static_cast<float(*)[4]>(
            WPF::g_pProcessHeap->Alloc(c_cFilterEffectTableEntries * sizeof(m_pTable[0])));
        if (!m_pTable)
            return TraceHR(E_OUTOFMEMORY, 42441);
    }
    return S_OK;
}

// Each effect as its passes (docs/FilterEffects.md has the formulas). Inputs are sampled at texel centres (nearest),
// transparent outside them, except where a pass says otherwise.
HRESULT CFilterEffectRenderer::DrawEffect(const CMilFilterEffectDuce *pEffect, const FilterEffectImage (&rgInputs)[2],
                                          const FilterEffectOutput &output)
{
    const CMilFilterEffectDuce::Parameters &p = pEffect->GetParameters();
    FilterEffectPass pass;
    switch (pEffect->GetType())
    {
    case TYPE_GAUSSIANBLUREFFECT:
        return DrawBlur(m_pContext, p.blur.standardDeviation, p.blur.standardDeviation, p.blur.borderMode == 1, nullptr,
                        rgInputs[0], output);
    case TYPE_SHADOWEFFECT:
    {
        const float *c = p.shadow.color;
        const float rgColor[4] = {c[0] * c[3], c[1] * c[3], c[2] * c[3], c[3]};
        return DrawBlur(m_pContext, p.shadow.standardDeviation, p.shadow.standardDeviation, false, rgColor, rgInputs[0],
                        output);
    }
    case TYPE_COLORMATRIXEFFECT:
        pass = NewFilterEffectPass(FilterEffectShader::ColorMatrix, output.image);
        memcpy(pass.params, p.colorMatrix.matrix, sizeof(p.colorMatrix.matrix));
        SetParams(&pass, 5, p.colorMatrix.alphaMode == 2 ? 0.0f : 1.0f, p.colorMatrix.clampOutput ? 1.0f : 0.0f);
        break;
    case TYPE_SATURATIONEFFECT:
    {
        // SVG's saturate, its value clamped to D2D's [0, 1].
        float s = p.saturation.saturation > 0.0f ? (p.saturation.saturation < 1.0f ? p.saturation.saturation : 1.0f)
                                                 : 0.0f;
        const float a[3][3] = {{0.213f + 0.787f * s, 0.715f - 0.715f * s, 0.072f - 0.072f * s},
                               {0.213f - 0.213f * s, 0.715f + 0.285f * s, 0.072f - 0.072f * s},
                               {0.213f - 0.213f * s, 0.715f - 0.715f * s, 0.072f + 0.928f * s}};
        pass = NewFilterEffectPass(FilterEffectShader::ColorMatrix, output.image);
        SetColumns(&pass, a);
        break;
    }
    case TYPE_HUEROTATIONEFFECT:
    {
        // SVG's hueRotate, in degrees.
        const float c_rRadiansPerDegree = 0.017453292f;
        float c = cosf(p.hueRotation.angle * c_rRadiansPerDegree), s = sinf(p.hueRotation.angle * c_rRadiansPerDegree);
        const float a[3][3] = {{0.213f + 0.787f * c - 0.213f * s, 0.715f - 0.715f * c - 0.715f * s,
                                0.072f - 0.072f * c + 0.928f * s},
                               {0.213f - 0.213f * c + 0.143f * s, 0.715f + 0.285f * c + 0.140f * s,
                                0.072f - 0.072f * c - 0.283f * s},
                               {0.213f - 0.213f * c - 0.787f * s, 0.715f - 0.715f * c + 0.715f * s,
                                0.072f + 0.928f * c + 0.072f * s}};
        pass = NewFilterEffectPass(FilterEffectShader::ColorMatrix, output.image);
        SetColumns(&pass, a);
        break;
    }
    case TYPE_LINEARTRANSFEREFFECT:
        // A diagonal colour matrix on straight colour: each channel times its slope plus its intercept.
        pass = NewFilterEffectPass(FilterEffectShader::ColorMatrix, output.image);
        for (UINT i = 0; i < 4; ++i)
        {
            const MilLinearTransfer &channel = p.linearTransfer.channels[i];
            pass.params[i][i] = channel.disable ? 1.0f : channel.slope;
            pass.params[4][i] = channel.disable ? 0.0f : channel.intercept;
        }
        SetParams(&pass, 5, 1.0f, p.linearTransfer.clampOutput ? 1.0f : 0.0f);
        break;
    case TYPE_BRIGHTNESSEFFECT:
        pass = NewFilterEffectPass(FilterEffectShader::Brightness, output.image);
        SetBrightness(&pass, p.brightness);
        break;
    case TYPE_TABLETRANSFEREFFECT:
    {
        HRESULT hr = EnsureTable();
        if (FAILED(hr))
            return hr;
        pass = NewFilterEffectPass(FilterEffectShader::TableTransfer, output.image);
        SetTables(&pass, *pEffect, m_pTable);
        break;
    }
    case TYPE_FLOODEFFECT:
    {
        const float *c = p.flood.color;
        pass = NewFilterEffectPass(FilterEffectShader::Flood, output.image);
        SetParams(&pass, 0, c[0] * c[3], c[1] * c[3], c[2] * c[3], c[3]);
        return DrawFilterEffectPass(output.pTarget, pass);
    }
    case TYPE_TURBULENCEEFFECT:
    {
        HRESULT hr = EnsureTable();
        if (FAILED(hr))
            return hr;
        pass = NewFilterEffectPass(FilterEffectShader::Turbulence, output.image);
        SetTurbulence(&pass, p.turbulence, m_pTable);
        return DrawFilterEffectPass(output.pTarget, pass);
    }
    case TYPE_ARITHMETICCOMPOSITEEFFECT:
        pass = NewFilterEffectPass(FilterEffectShader::Arithmetic, output.image);
        memcpy(pass.params[0], p.arithmetic.coefficients, sizeof(p.arithmetic.coefficients));
        SetParams(&pass, 1, p.arithmetic.clampOutput ? 1.0f : 0.0f);
        SetFilterEffectInput(&pass, 1, rgInputs[1], c_inputPoint);
        break;
    case TYPE_BLENDEFFECT:
        pass = NewFilterEffectPass(FilterEffectShader::Blend, output.image);
        SetParams(&pass, 0, static_cast<float>(p.blend.mode));
        SetFilterEffectInput(&pass, 1, rgInputs[1], c_inputPoint);
        break;
    case TYPE_COMPOSITEEFFECT:
    {
        // Input 0 (the destination) copied, then input 1 (the source) drawn over it with the mode's blend; a bounded
        // source copy only over the source's bounds. A mode D2D does not have is taken for source over (guess).
        // Source in, destination in, source out and destination atop leave the destination out when the source's
        // bounds do not contain it, as Windows' DWM draws them (10240 and 19045; dcompsuite's composite page): the in
        // modes then draw nothing, the out and atop ones the source alone. Why (guess): D2D's output rectangle for these
        // modes, the inputs' intersection or the source's, leaves part of the destination out.
        const UINT c_sourceIn = 2, c_destinationIn = 3, c_sourceOut = 4, c_destinationAtop = 7, c_boundedSourceCopy = 11;
        const UINT mode = p.composite.mode < c_cFilterEffectCompositeModes ? p.composite.mode : 0;
        const RECT &rcDestination = rgInputs[0].rcBounds;
        const RECT rcCovered = Intersection(rgInputs[1].rcBounds, rcDestination);
        const bool fDestination = (mode != c_sourceIn && mode != c_destinationIn && mode != c_sourceOut &&
                                   mode != c_destinationAtop) || EqualRect(&rcCovered, &rcDestination);
        pass = NewFilterEffectPass(FilterEffectShader::Sample, output.image);
        if (fDestination)
        {
            SetFilterEffectInput(&pass, 0, rgInputs[0], c_inputPoint);
            HRESULT hr = DrawFilterEffectPass(output.pTarget, pass);
            if (FAILED(hr))
                return hr;
        }
        pass.compositeMode = mode;
        SetFilterEffectInput(&pass, 0, rgInputs[1], c_inputPoint);
        if (pass.compositeMode == c_boundedSourceCopy)
        {
            pass.rcTarget = Intersection(rgInputs[1].rcBounds, output.image.rcBounds);
            OffsetRect(&pass.rcTarget, -output.image.rcBounds.left, -output.image.rcBounds.top);
        }
        return DrawFilterEffectPass(output.pTarget, pass);
    }
    case TYPE_AFFINETRANSFORM2DEFFECT:
    {
        // The input through the inverse of the matrix (x' = x m11 + y m21 + dx); nearest for its nearest-neighbour mode,
        // bilinear for the others (guess for cubic, anisotropic and high-quality cubic); a hard border leaves the
        // edge aliased.
        const float *m = p.affineTransform.matrix;
        float det = m[0] * m[3] - m[1] * m[2];
        if (!(fabsf(det) > 1e-12f))
            return S_OK;
        const float inverse[6] = {m[3] / det, -m[1] / det, -m[2] / det, m[0] / det,
                                  (m[2] * m[5] - m[3] * m[4]) / det, (m[1] * m[4] - m[0] * m[5]) / det};
        pass = NewFilterEffectPass(FilterEffectShader::Sample, output.image);
        UINT flags = (p.affineTransform.interpolationMode ? FilterEffectInputFlags::Linear : 0) |
                     (p.affineTransform.borderMode == 1 ? FilterEffectInputFlags::Hard : 0);
        SetFilterEffectInput(&pass, 0, rgInputs[0], flags);
        FilterEffectInput &input = pass.rgInputs[0];
        const float ox = static_cast<float>(rgInputs[0].ptOrigin.x), oy = static_cast<float>(rgInputs[0].ptOrigin.y);
        const float rgMap[2][3] = {{inverse[0], inverse[2], inverse[4] - ox}, {inverse[1], inverse[3], inverse[5] - oy}};
        memcpy(input.rgMap, rgMap, sizeof(rgMap));
        return DrawFilterEffectPass(output.pTarget, pass);
    }
    default:
        return TraceHR(E_INVALIDARG, 42451);
    }
    SetFilterEffectInput(&pass, 0, rgInputs[0], c_inputPoint);
    return DrawFilterEffectPass(output.pTarget, pass);
}

// D2D's Gaussian blur, or its shadow (prgShadowColor: the colour, premultiplied, times the blurred alpha), as two passes
// of one direction each: along x into an intermediate over the rows the second pass reads (three deviations above and
// below the output), then along y into the output. Soft borders are transparent outside the input; a hard border
// mirrors it at its edges.
HRESULT CFilterEffectRenderer::DrawBlur(CDrawingContext *pContext, float rDeviationX, float rDeviationY, bool fHard,
                                        const float *prgShadowColor, const FilterEffectImage &input,
                                        const FilterEffectOutput &output)
{
    HRESULT hr = S_OK;
    FilterEffectOutput alongX = {};
    float rRadiusX = ceilf(3.0f * (rDeviationX > 0.0f ? rDeviationX : 0.0f));
    float rRadiusY = ceilf(3.0f * (rDeviationY > 0.0f ? rDeviationY : 0.0f));
    UINT flags = FilterEffectInputFlags::Linear | (fHard ? FilterEffectInputFlags::Mirror : 0);
    RECT rcAlongX = output.image.rcBounds;
    InflateRect(&rcAlongX, 0, static_cast<int>(rRadiusY));
    RECT rcReach = input.rcBounds;
    if (!fHard)
        InflateRect(&rcReach, static_cast<int>(rRadiusX), 0);
    rcAlongX = Intersection(rcAlongX, rcReach);
    FilterEffectPass pass = {};

    if (IsEmpty(rcAlongX))
        goto Cleanup;
    IFC(CreateOutput(pContext, rcAlongX, &alongX), 42461);
    pass = NewFilterEffectPass(FilterEffectShader::Blur, alongX.image);
    SetFilterEffectInput(&pass, 0, input, flags);
    SetParams(&pass, 0, 1.0f, 0.0f, rDeviationX, rRadiusX);
    IFC(DrawFilterEffectPass(alongX.pTarget, pass), 42462);

    pass = NewFilterEffectPass(FilterEffectShader::Blur, output.image);
    SetFilterEffectInput(&pass, 0, alongX.image, flags);
    SetParams(&pass, 0, 0.0f, 1.0f, rDeviationY, rRadiusY);
    if (prgShadowColor)
    {
        SetParams(&pass, 1, 1.0f);
        SetParams(&pass, 2, prgShadowColor[0], prgShadowColor[1], prgShadowColor[2], prgShadowColor[3]);
    }
    IFC(DrawFilterEffectPass(output.pTarget, pass), 42463);

Cleanup:
    ReleaseFilterEffectImage(&alongX.image);
    if (alongX.pTarget)
        alongX.pTarget->Release();
    return hr;
}
