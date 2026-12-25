// docs/CGradientTextureGenerator.md
//
// Every float comparison follows the original's comiss/ucomiss branches, so NaN positions and lengths take the same
// paths as there (the pseudocode shows most of them inverted).

#include "CGradientTextureGenerator.h"
#include "CMILMatrix.h"
#include "MilMath.h"
#include "PixelConvert.h"
#include "Instrumentation.h"

static const float c_stopEpsilon = 1.1920929e-6f;  // 0x35A00000 (10 * FLT_EPSILON)

// The colour (1 - t) * a + t * b, per channel.
static D3DCOLORVALUE LerpColor(const D3DCOLORVALUE &a, const D3DCOLORVALUE &b, float t)
{
    float s = 1.0f - t;
    D3DCOLORVALUE c;
    c.r = s * a.r + t * b.r;
    c.g = s * a.g + t * b.g;
    c.b = s * a.b + t * b.b;
    c.a = s * a.a + t * b.a;
    return c;
}

// 0x7FF4E173D20 ArrayInsertionSort<MILGradientStop>
// Stable: an element moves down past the ones with a greater position only (a NaN on either side stops it).
void ArrayInsertionSort(MILGradientStop *pStops, UINT count)
{
    for (UINT i = 1; i < count; i++)
    {
        MILGradientStop key;
        memcpy(&key, &pStops[i], sizeof(key));
        UINT j = i;
        while (j != 0 && pStops[j - 1].position > key.position)
        {
            memcpy(&pStops[j], &pStops[j - 1], sizeof(MILGradientStop));
            j--;
        }
        memcpy(&pStops[j], &key, sizeof(key));
    }
}

// 0x7FF4E1725EC CGradientTextureGenerator::CalculateTextureSizeAndMapping
// Transforms the three points to device space. The gradient runs from pStart in the direction perpendicular to
// pStart -> pDirection, up to the projection of pEnd on that line. A zero or NaN length makes it degenerate (one
// texel, zero mapping). The sixth parameter is not read.
HRESULT CGradientTextureGenerator::CalculateTextureSizeAndMapping(
    const MilPoint2F *pStart, const MilPoint2F *pEnd, const MilPoint2F *pDirection,
    const CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> *pMatrix,
    MilGradientWrapMode::Enum wrapMode, BOOL fUnused, CGradientSpanInfo *pInfo, CMILMatrix *pTextureMapping)
{
    UNREFERENCED_PARAMETER(fUnused);

    bool fDegenerate = false;
    MilPoint2F pts[3] = { *pStart, *pEnd, *pDirection };
    pMatrix->Transform(pts, pts, 3);

    float dx = pts[2].X - pts[0].X;
    float ndy = -(pts[2].Y - pts[0].Y);
    float len = (float)sqrt((double)(dx * dx + ndy * ndy));
    if (len == 0.0f || _isnan((double)len))
    {
        fDegenerate = true;
    }
    else
    {
        float inv = 1.0f / len;
        float ux = dx * inv;
        float uy = inv * ndy;
        float d = (pts[1].Y - pts[0].Y) * ux + (pts[1].X - pts[0].X) * uy;
        float py = ux * d;
        float px = d * uy;
        float len2 = (float)sqrt((double)(py * py + px * px));
        if (len2 == 0.0f || _isnan((double)len2))
        {
            fDegenerate = true;
        }
        else
        {
            pts[1].X = px + pts[0].X;
            pts[1].Y = py + pts[0].Y;
        }
    }

    CalculateTextureSize(pts, fDegenerate, wrapMode, pInfo);
    CalculateTextureMappingForLinearGradient(pts, fDegenerate, pInfo, pTextureMapping);
    float scale = 1.0f / (float)(__int64)pInfo->m_texelCount;
    pTextureMapping->Scale(scale, scale);
    return S_OK;
}

// 0x7FF4E172844 CGradientTextureGenerator::CalculateTextureSize
// Extend gets a texel per pixel of the gradient plus one at each end for the end colours; Flip a texel per pixel of
// the doubled length (the span covers the first half); Tile a texel per pixel. Powers of two, at most 1024.
void CGradientTextureGenerator::CalculateTextureSize(const MilPoint2F *pPoints, bool fDegenerate,
                                                     MilGradientWrapMode::Enum wrapMode, CGradientSpanInfo *pInfo)
{
    bool fStartTexel = false;
    bool fEndTexel = false;
    UINT texels = 1;
    float spanStart = 0.0f;
    float spanEnd = 0.0f;
    float length = 0.0f;

    if (!fDegenerate)
    {
        float distance = Distance(pPoints[0], pPoints[1]);
        if (wrapMode == MilGradientWrapMode::Flip)
            distance = distance * 2.0f;
        if (distance > 1024.0f)
            length = 1024.0f;
        else if (!(distance >= 0.0f))
            length = 0.0f;
        else
            length = distance;

        UINT n;
        if (wrapMode == MilGradientWrapMode::Extend)
        {
            if (length >= 1.0f)
                n = (UINT)(__int64)floorf(length);
            else
                n = (length >= 0.00390625f) ? 1 : 0;
            fStartTexel = true;
            n += 2;
            fEndTexel = true;
        }
        else
        {
            UINT f = (UINT)(__int64)floorf(length);
            n = (f > 1) ? f : 1;
            if (!(length > 1.0f))
                length = 1.0f;
        }

        texels = 1024;
        if (n < 1024)
            texels = RoundToPow2(n);

        UINT inner = texels;
        if (fStartTexel)
            inner = texels - 1;
        if (fEndTexel)
            inner--;
        spanEnd = (float)(__int64)inner;
        spanStart = 0.0f;
        if (fStartTexel)
        {
            spanStart = 0.0f + 1.0f;
            spanEnd = spanEnd + 1.0f;
        }
        else if (wrapMode == MilGradientWrapMode::Flip && texels > 1)
        {
            spanEnd = spanEnd * g_fTranslucent_Draw_Scale;
        }
    }

    pInfo->m_gradientLength = length;
    pInfo->m_spanStart = spanStart;
    pInfo->m_spanEnd = spanEnd;
    pInfo->m_texelCount = texels;
}

// 0x7FF4E1729BC CGradientTextureGenerator::CalculateTextureMappingForLinearGradient
// The matrix that maps a device point to its texel (before the 1/texels scale): the projection on pPoints[0] ->
// pPoints[1], scaled to the span. A gradient shorter than a pixel is centred in a pixel. A single texel gets the zero
// matrix.
void CGradientTextureGenerator::CalculateTextureMappingForLinearGradient(const MilPoint2F *pPoints, bool fDegenerate,
                                                                         CGradientSpanInfo *pInfo,
                                                                         CMILMatrix *pTextureMapping)
{
    if (fDegenerate)
    {
        pInfo->m_texelCount = 1;
        pTextureMapping->SetToZeroMatrix();
        return;
    }

    if (pInfo->m_texelCount > 1)
    {
        float dx = pPoints[1].X - pPoints[0].X;
        float dy = pPoints[1].Y - pPoints[0].Y;
        float dx2 = dx * dx;
        float span = pInfo->m_spanEnd - pInfo->m_spanStart;
        float m11, m21, offsetX;
        if (1.0f > pInfo->m_gradientLength)
        {
            float len = (float)sqrt((double)(dy * dy + dx2));
            if (len == 0.0f || _isnan((double)len))
            {
                pInfo->m_texelCount = 1;
                pTextureMapping->SetToZeroMatrix();
                return;
            }
            float inv = 1.0f / len;
            float ux = dx * inv;
            float uy = dy * inv;
            float x0 = pPoints[0].X;
            float y0;
            if (span > 0.0f)
            {
                float k = (1.0f - pInfo->m_gradientLength) * g_fTranslucent_Draw_Scale;
                x0 = x0 + (0.0f - ux * k);
                y0 = pPoints[0].Y + (0.0f - uy * k);
            }
            else
            {
                y0 = pPoints[0].Y;
                span = 1.0f;
            }
            m11 = ux * span;
            m21 = uy * span;
            offsetX = pInfo->m_spanStart - (y0 * uy + x0 * ux) * span;
        }
        else
        {
            float lengthSquared = dy * dy + dx2;
            if (lengthSquared == 0.0f || _isnan((double)lengthSquared))
            {
                pInfo->m_texelCount = 1;
                pTextureMapping->SetToZeroMatrix();
                return;
            }
            float k = span / lengthSquared;
            m11 = k * dx;
            m21 = k * dy;
            offsetX = pInfo->m_spanStart - (dx * pPoints[0].X + dy * pPoints[0].Y) * k;
        }
        pTextureMapping->SetToIdentity();
        pTextureMapping->m[5] = 0.0f;
        pTextureMapping->m[0] = m11;
        pTextureMapping->m[4] = m21;
        pTextureMapping->m[12] = offsetX;
    }

    if (pInfo->m_texelCount == 1)
        pTextureMapping->SetToZeroMatrix();
}

// 0x7FF4E172C00 CGradientTextureGenerator::CopyStops
// Reserves four more stops than given, for the ones the well-forming adds in place.
HRESULT CGradientTextureGenerator::CopyStops(const D3DCOLORVALUE *pColors, const float *pPositions, UINT cStops,
                                             DynArray<MILGradientStop, 0> *pStops)
{
    HRESULT hr = pStops->Grow(sizeof(MILGradientStop), cStops + 4, FALSE);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 713);
        return hr;
    }
    for (UINT i = 0; i < cStops; i++)
    {
        MILGradientStop stop;
        stop.position = pPositions[i];
        stop.color = pColors[i];
        hr = pStops->Add(stop);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 725);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E172D30 CGradientTextureGenerator::PrepareStopsForInterpolation
// sRGB interpolation converts the (scRGB) stop colours to sRGB first.
void CGradientTextureGenerator::PrepareStopsForInterpolation(DynArray<MILGradientStop, 0> *pStops,
                                                             MilColorInterpolationMode::Enum interpolationMode)
{
    if (interpolationMode == MilColorInterpolationMode::SRgbLinearInterpolation)
    {
        MILGradientStop *p = pStops->GetDataBuffer();
        for (UINT i = 0; i < pStops->GetCount(); i++)
            p[i].color = Convert_MilColorF_scRGB_To_MilColorF_sRGB(&p[i].color);
    }
}

// 0x7FF4E172DA0 CGradientTextureGenerator::CreateWellFormedGradientArray
// Sorts the stops (when asked) and rewrites them in place so that they start at exactly 0 and end at exactly 1, with
// the colours the gradient has there, dropping the stops outside [0, 1] and collapsing near-duplicates. Returns the
// colours at 0 and 1 (the end texels of Extend). pInfo and the interpolation mode are not read.
void CGradientTextureGenerator::CreateWellFormedGradientArray(const CGradientSpanInfo *pInfo,
                                                              DynArray<MILGradientStop, 0> *pStops,
                                                              MilColorInterpolationMode::Enum interpolationMode,
                                                              bool fSort, D3DCOLORVALUE *pStartColor,
                                                              D3DCOLORVALUE *pEndColor)
{
    UNREFERENCED_PARAMETER(pInfo);
    UNREFERENCED_PARAMETER(interpolationMode);

    if (fSort)
        ArrayInsertionSort(pStops->GetDataBuffer(), pStops->GetCount());
    UINT next;
    SetFirstStop(pStops, &next, pStartColor);
    UINT write = 1;
    if (next < pStops->GetCount())
        SetMiddleStops(pStops, &next, &write);
    SetLastStop(pStops, next, write, pEndColor);
    pStops->SetCount(write + 1);
}

// 0x7FF4E172E1C CGradientTextureGenerator::RepositionStopsForSmallGradientSpans
// For a gradient shorter than a pixel: frames the stops with the start and end colours and squeezes the inner stops
// into the gradient's length around the pixel's centre. The start colour is inserted twice when it differs (bitwise)
// from the first stop's, else once; the end colour likewise.
HRESULT CGradientTextureGenerator::RepositionStopsForSmallGradientSpans(const CGradientSpanInfo *pInfo,
                                                                        const D3DCOLORVALUE *pStartColor,
                                                                        const D3DCOLORVALUE *pEndColor,
                                                                        DynArray<MILGradientStop, 0> *pStops)
{
    HRESULT hr;
    MILGradientStop stop;
    stop.position = 0.0f;
    stop.color = *pStartColor;
    if (memcmp(pStartColor, &(*pStops)[0].color, sizeof(D3DCOLORVALUE)) != 0)
    {
        hr = pStops->InsertAt(stop, 0);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 920);
            return hr;
        }
    }
    hr = pStops->InsertAt(stop, 0);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 926);
        return hr;
    }

    stop.position = 1.0f;
    stop.color = *pEndColor;
    if (memcmp(pEndColor, &pStops->Last().color, sizeof(D3DCOLORVALUE)) != 0)
    {
        hr = pStops->Add(stop);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 944);
            return hr;
        }
    }
    hr = pStops->Add(stop);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 949);
        return hr;
    }

    float offset = (1.0f - pInfo->m_gradientLength) * g_fTranslucent_Draw_Scale;
    MILGradientStop *p = pStops->GetDataBuffer();
    for (UINT i = 1; i < pStops->GetCount() - 1; i++)
        p[i].position = pInfo->m_gradientLength * p[i].position + offset;
    return hr;
}

// 0x7FF4E173070 CGradientTextureGenerator::SetFirstStop
// Makes stop 0 the stop at position 0 and returns the index of the first stop after it:
// - the first stop is past 0 (or NaN): a copy of it is inserted at 0 (CopyStops left room);
// - every stop is before 0: the last one's colour at 0, nothing follows;
// - stops at (about) 0: the last of them at 0, the start colour is the first one's;
// - else the colour interpolated at 0 between the last stop before 0 and the first after.
void CGradientTextureGenerator::SetFirstStop(DynArray<MILGradientStop, 0> *pStops, UINT *pNext,
                                             D3DCOLORVALUE *pStartColor)
{
    MILGradientStop *p = pStops->GetDataBuffer();
    UINT count = pStops->GetCount();

    if (!(0.0f > p[0].position) && !(c_stopEpsilon > fabsf(p[0].position - 0.0f)))
    {
        pStops->SetCount(count + 1);
        for (UINT i = count; i != 0; i--)
            memcpy(&p[i], &p[i - 1], sizeof(MILGradientStop));
        D3DCOLORVALUE c = p[0].color;
        *pNext = 1;
        p[0].position = 0.0f;
        *pStartColor = c;
        return;
    }

    UINT i = 0;
    while (i < count && 0.0f > p[i].position && !(c_stopEpsilon > fabsf(p[i].position - 0.0f)))
        i++;

    if (i == count)
    {
        p[0].position = 0.0f;
        *pNext = count;
        p[0].color = p[count - 1].color;
        *pStartColor = p[count - 1].color;
        return;
    }

    if (c_stopEpsilon > fabsf(p[i].position - 0.0f))
    {
        *pStartColor = p[i].color;
        i++;
        while (i < count && c_stopEpsilon > fabsf(p[i].position - 0.0f))
            i++;
        p[0].position = 0.0f;
        *pNext = i;
        p[0].color = p[i - 1].color;
        return;
    }

    *pNext = i;
    float t = (0.0f - p[i - 1].position) / (p[i].position - p[i - 1].position);
    D3DCOLORVALUE c = LerpColor(p[i - 1].color, p[i].color, t);
    p[0].color = c;
    p[0].position = 0.0f;
    *pStartColor = c;
}

// 0x7FF4E1732B8 CGradientTextureGenerator::SetMiddleStops
// Copies the stops inside (0, 1) down to index *pWrite on. A run of stops at (relatively) the previous source stop's
// position collapses into the run's last stop, moved to that position (a hard colour step).
void CGradientTextureGenerator::SetMiddleStops(DynArray<MILGradientStop, 0> *pStops, UINT *pNext, UINT *pWrite)
{
    MILGradientStop *p = pStops->GetDataBuffer();
    UINT count = pStops->GetCount();
    UINT i = *pNext;
    UINT j = *pWrite;

    while (i < count)
    {
        float pos = p[i].position;
        if (!(1.0f > pos) || c_stopEpsilon > fabsf(pos - 1.0f))
            break;
        float prev = p[i - 1].position;
        float div = (pos == 0.0f) ? 1.0f : pos;
        if (c_stopEpsilon > fabsf((prev - pos) / div))
        {
            i++;
            while (i < count)
            {
                pos = p[i].position;
                if (!(1.0f > pos) || c_stopEpsilon > fabsf(pos - 1.0f))
                    break;
                div = (pos == 0.0f) ? 1.0f : pos;
                if (!(c_stopEpsilon > fabsf((prev - pos) / div)))
                    break;
                i++;
            }
            i--;
            p[i].position = prev;
        }
        memcpy(&p[j], &p[i], sizeof(MILGradientStop));
        i++;
        j++;
    }

    *pWrite = j;
    *pNext = i;
}

// 0x7FF4E17347C CGradientTextureGenerator::SetLastStop
// Writes the stop at position 1 at index `write`: the last stop's colour when no stop is left; the first of the stops
// at (about) 1 (the end colour is the last of them); else the colour interpolated at 1.
void CGradientTextureGenerator::SetLastStop(DynArray<MILGradientStop, 0> *pStops, UINT next, UINT write,
                                            D3DCOLORVALUE *pEndColor)
{
    MILGradientStop *p = pStops->GetDataBuffer();
    UINT count = pStops->GetCount();

    if (next == count)
    {
        p[write].position = 1.0f;
        p[write].color = p[count - 1].color;
        *pEndColor = p[count - 1].color;
        return;
    }

    if (c_stopEpsilon > fabsf(p[next].position - 1.0f))
    {
        p[write].position = 1.0f;
        p[write].color = p[next].color;
        UINT i = next + 1;
        while (i < count && c_stopEpsilon > fabsf(p[i].position - 1.0f))
            i++;
        *pEndColor = p[i - 1].color;
        return;
    }

    float t = (1.0f - p[next - 1].position) / (p[next].position - p[next - 1].position);
    D3DCOLORVALUE c = LerpColor(p[next - 1].color, p[next].color, t);
    p[write].position = 1.0f;
    p[write].color = c;
    *pEndColor = c;
}

// 0x7FF4E173628 CGradientTextureGenerator::AddWeightedStopPairContribution
// Adds the colour at the middle of the overlap of [texelStart, texelEnd] with the stop pair, weighted by the overlap
// times texelScale (the texel count: the overlap's share of the texel).
void CGradientTextureGenerator::AddWeightedStopPairContribution(const MILGradientStop *pLeft,
                                                                const MILGradientStop *pRight, float texelStart,
                                                                float texelEnd, float texelScale, D3DCOLORVALUE *pSum)
{
    float lo = texelStart;
    if (!(texelStart > pLeft->position))
        lo = pLeft->position;
    float hi = texelEnd;
    if (!(pRight->position > texelEnd))
        hi = pRight->position;

    float overlap = hi - lo;
    if (0.0f > overlap || c_stopEpsilon > fabsf(overlap - 0.0f))
        return;

    float weight = overlap * texelScale;
    float t = ((overlap * g_fTranslucent_Draw_Scale + lo) - pLeft->position) / (pRight->position - pLeft->position);
    D3DCOLORVALUE c = LerpColor(pLeft->color, pRight->color, t);
    pSum->a = c.a * weight + pSum->a;
    pSum->r = c.r * weight + pSum->r;
    pSum->g = c.g * weight + pSum->g;
    pSum->b = c.b * weight + pSum->b;
}

// 0x7FF4E173748 CGradientTextureGenerator::MoveToNextStopPair
// Advances to the next pair, skipping a zero-width pair (a hard step). FALSE at the end.
BOOL CGradientTextureGenerator::MoveToNextStopPair(MILGradientStop **ppLeft, MILGradientStop **ppRight,
                                                   const MILGradientStop *pLast)
{
    if (*ppRight == pLast)
        return FALSE;
    MILGradientStop *pLeft = *ppLeft + 1;
    MILGradientStop *pRight = *ppRight + 1;
    *ppLeft = pLeft;
    *ppRight = pRight;
    if (pLeft->position != pRight->position)
        return TRUE;
    if (pRight == pLast)
        return FALSE;
    *ppLeft = pLeft + 1;
    *ppRight = pRight + 1;
    return TRUE;
}

// The byte nearest to v * 255, clamped (NaN gives 0: cvttsd2si's 0x80000000 is negative).
static UINT ToByte(float v)
{
    int n = (int)floor((double)(v * 255.0f) + 0.5);
    if (n > 255)
        return 255;
    return n >= 0 ? (UINT)n : 0;
}

// The sRGB byte of a linear value (NaN and values <= 0 give 0, values >= 1 give 255).
static UINT LinearToSRGB(float v)
{
    if (!(v > 0.0f))
        return 0;
    if (!(1.0f > v))
        return 0xFF;
    return GammaLUT_scRGB_to_sRGB[(UINT)(__int64)floor((double)(v * 3354.0f) + 0.5)];
}

// 0x7FF4E1737F0 CGradientTextureGenerator::SetOutputTexel<uint>
// A premultiplied 32bpp BGRA texel. sRGB interpolation packs the clamped, premultiplied colour; scRGB interpolation
// unpremultiplies it, encodes the channels to sRGB and premultiplies again. Other modes leave the texel unwritten.
template <>
void CGradientTextureGenerator::SetOutputTexel<UINT>(const D3DCOLORVALUE *pColor,
                                                     MilColorInterpolationMode::Enum interpolationMode, UINT *pTexel)
{
    D3DCOLORVALUE c;
    ClampAndPremultiply(pColor, c);
    if (interpolationMode == MilColorInterpolationMode::SRgbLinearInterpolation)
    {
        UINT a = ToByte(c.a);
        UINT r = ToByte(c.r);
        UINT g = ToByte(c.g);
        UINT b = ToByte(c.b);
        *pTexel = (a << 24) | (r << 16) | (g << 8) | b;
    }
    else if (interpolationMode == MilColorInterpolationMode::ScRgbLinearInterpolation)
    {
        Unpremultiply(&c);
        UINT a = ToByte(c.a);
        UINT r = LinearToSRGB(c.r);
        UINT g = LinearToSRGB(c.g);
        UINT b = LinearToSRGB(c.b);
        *pTexel = Premultiply((a << 24) | (r << 16) | (g << 8) | b);
    }
}

// 0x7FF4E174094 CGradientTextureGenerator::ReflectTexels<uint>
// Mirrors the first cTexels texels into the next cTexels.
template <typename T>
void CGradientTextureGenerator::ReflectTexels(UINT cTexels, T *pTexels)
{
    T *pDst = pTexels + (int)cTexels;
    const T *pSrc = pDst - 1;
    for (UINT i = 0; i < cTexels; i++)
        *pDst++ = *pSrc--;
}

// 0x7FF4E1740C4 CGradientTextureGenerator::FillSingleTexelGradientSpan<uint>
// Sums the weighted colours of the stop pairs that overlap the texel, moving the pair forward past the texel's end.
template <typename T>
void CGradientTextureGenerator::FillSingleTexelGradientSpan(MILGradientStop **ppLeft, MILGradientStop **ppRight,
                                                            const MILGradientStop *pLast,
                                                            MilColorInterpolationMode::Enum interpolationMode,
                                                            int texel, float texelWidth, float texelCount, T *pTexel)
{
    D3DCOLORVALUE sum = { 0.0f, 0.0f, 0.0f, 0.0f };
    BOOL fMore = TRUE;
    float start = (float)texel * texelWidth;
    float end = (float)(texel + 1) * texelWidth;
    while (end > (*ppRight)->position)
    {
        AddWeightedStopPairContribution(*ppLeft, *ppRight, start, end, texelCount, &sum);
        fMore = MoveToNextStopPair(ppLeft, ppRight, pLast);
        if (!fMore)
            break;
    }
    if (fMore)
        AddWeightedStopPairContribution(*ppLeft, *ppRight, start, end, texelCount, &sum);
    SetOutputTexel(&sum, interpolationMode, pTexel);
}

// 0x7FF4E173EB0 CGradientTextureGenerator::FillGradientSpan<uint>
// A texel inside one stop pair takes the colour at its centre; a texel that contains stops is box-filtered over them.
template <typename T>
void CGradientTextureGenerator::FillGradientSpan(const DynArray<MILGradientStop, 0> *pStops,
                                                 MilColorInterpolationMode::Enum interpolationMode, UINT cTexels,
                                                 T *pTexels)
{
    int n = (int)cTexels;
    MILGradientStop *pLeft = pStops->GetDataBuffer();
    MILGradientStop *pRight = pLeft + 1;
    const MILGradientStop *pLast = &pLeft[pStops->GetCount() - 1];
    float count = (float)n;
    float width = 1.0f / count;
    float halfWidth = width * g_fTranslucent_Draw_Scale;

    int texel = 0;
    if (n <= 0)
        return;
    for (;;)
    {
        float right = pRight->position;
        int end = (int)floorf(right * count);
        if (end > n)
            end = n;
        else if (end < 0)
            end = 0;

        if (texel < end)
        {
            float pairWidth = right - pLeft->position;
            do
            {
                float t = (((float)texel * width + halfWidth) - pLeft->position) / pairWidth;
                D3DCOLORVALUE c = LerpColor(pLeft->color, pRight->color, t);
                SetOutputTexel(&c, interpolationMode, pTexels);
                texel++;
                pTexels++;
            } while (texel < end);
        }

        if (texel >= n)
            break;
        FillSingleTexelGradientSpan(&pLeft, &pRight, pLast, interpolationMode, texel, width, count, pTexels);
        texel++;
        pTexels++;
        if (texel >= n)
            break;
    }
}

// 0x7FF4E173DE8 CGradientTextureGenerator::FillTexture<uint>
// Extend: the end colours in the first and last texels, the gradient between. Flip: the gradient in the first half,
// mirrored into the second. Tile: the gradient over the whole texture.
template <typename T>
void CGradientTextureGenerator::FillTexture(const DynArray<MILGradientStop, 0> *pStops,
                                            MilGradientWrapMode::Enum wrapMode,
                                            MilColorInterpolationMode::Enum interpolationMode,
                                            const D3DCOLORVALUE *pStartColor, const D3DCOLORVALUE *pEndColor,
                                            const CGradientSpanInfo *pInfo, UINT cTexels, T *pTexels)
{
    UNREFERENCED_PARAMETER(cTexels);

    bool fReflect = false;
    UINT total = pInfo->m_texelCount;
    UINT first = 0;
    UINT span = total;
    if (wrapMode == MilGradientWrapMode::Flip)
    {
        if (total > 1)
        {
            fReflect = true;
            span >>= 1;
        }
    }
    else if (wrapMode == MilGradientWrapMode::Extend)
    {
        if (total > 1)
        {
            SetOutputTexel(pStartColor, interpolationMode, pTexels);
            first = 1;
            span--;
        }
        SetOutputTexel(pEndColor, interpolationMode, &pTexels[total - 1]);
        span--;
    }
    if (span != 0)
        FillGradientSpan(pStops, interpolationMode, span, &pTexels[first]);
    if (fReflect)
        ReflectTexels(span, pTexels);
}

// 0x7FF4E173B50 CGradientTextureGenerator::GenerateGradientTexture<uint>
template <>
HRESULT CGradientTextureGenerator::GenerateGradientTexture<UINT>(const D3DCOLORVALUE *pColors, const float *pPositions,
                                                                 UINT cStops, MilGradientWrapMode::Enum wrapMode,
                                                                 MilColorInterpolationMode::Enum interpolationMode,
                                                                 const CGradientSpanInfo *pInfo, UINT cTexels,
                                                                 UINT *pTexels)
{
    static const HRESULT s_rgHRList[] = { E_INVALIDARG };   // 0x7FF4E182160 MILINSTRUMENTATIONHRESULTLIST

    HRESULT hr;
    UINT line;
    DynArray<MILGradientStop, 0> stops;
    D3DCOLORVALUE startColor, endColor;

    if (cTexels < pInfo->m_texelCount)
    {
        hr = E_INVALIDARG;
        line = 576;
        goto Error;
    }
    if (cStops > 0x7FFFFFFB)
    {
        hr = E_INVALIDARG;
        line = 582;
        goto Error;
    }
    hr = CopyStops(pColors, pPositions, cStops, &stops);
    if (FAILED(hr))
    {
        line = 593;
        goto Error;
    }
    PrepareStopsForInterpolation(&stops, interpolationMode);
    CreateWellFormedGradientArray(pInfo, &stops, interpolationMode, true, &startColor, &endColor);
    if (pInfo->m_gradientLength < 1.0f && pInfo->m_gradientLength != 0.0f && pInfo->m_spanStart != 0.0f)
    {
        hr = RepositionStopsForSmallGradientSpans(pInfo, &startColor, &endColor, &stops);
        if (FAILED(hr))
        {
            line = 621;
            goto Error;
        }
        CreateWellFormedGradientArray(pInfo, &stops, interpolationMode, false, &startColor, &endColor);
    }
    FillTexture(&stops, wrapMode, interpolationMode, &startColor, &endColor, pInfo, cTexels, pTexels);
    return hr;

Error:
    MilInstrumentationCheckHR(5, s_rgHRList, 1, hr, line);
    return hr;
}
