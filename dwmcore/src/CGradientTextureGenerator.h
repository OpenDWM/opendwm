#pragma once

// docs/CGradientTextureGenerator.md: turns the colours and positions of a linear gradient into a 1-D texture of
// premultiplied 32bpp BGRA texels and the matrix that maps device space onto it. All methods are static.

#include "dwmcore.h"
#include "milcore.h"
#include "DynArray.h"
#include "CBaseMatrix.h"

class CMILMatrix;

struct MILGradientStop
{
    float position;             // +0x00
    D3DCOLORVALUE color;        // +0x04
};
static_assert(sizeof(MILGradientStop) == 20, "MILGradientStop layout");

// The texture's size and where the gradient [0, 1] lies in it, in texels.
class CGradientSpanInfo
{
public:
    UINT m_texelCount;          // +0x00 texture width, a power of two up to 1024
    float m_spanStart;          // +0x04 texel where the gradient starts (1 for Extend: texel 0 holds the start colour)
    float m_spanEnd;            // +0x08 texel where it ends
    float m_gradientLength;     // +0x0C the gradient's length in device pixels (doubled for Flip), clamped to [0, 1024]
};
static_assert(sizeof(CGradientSpanInfo) == 0x10, "CGradientSpanInfo layout");

void ArrayInsertionSort(MILGradientStop *pStops, UINT count);

class CGradientTextureGenerator
{
public:
    static HRESULT CalculateTextureSizeAndMapping(
        const MilPoint2F *pStart, const MilPoint2F *pEnd, const MilPoint2F *pDirection,
        const CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> *pMatrix,
        MilGradientWrapMode::Enum wrapMode, BOOL fRadial, CGradientSpanInfo *pInfo, CMILMatrix *pTextureMapping);

    template <typename T>
    static HRESULT GenerateGradientTexture(const D3DCOLORVALUE *pColors, const float *pPositions, UINT cStops,
                                           MilGradientWrapMode::Enum wrapMode,
                                           MilColorInterpolationMode::Enum interpolationMode,
                                           const CGradientSpanInfo *pInfo, UINT cTexels, T *pTexels);

private:
    static void CalculateTextureSize(const MilPoint2F *pPoints, bool fDegenerate, MilGradientWrapMode::Enum wrapMode,
                                     CGradientSpanInfo *pInfo);
    static void CalculateTextureMappingForLinearGradient(const MilPoint2F *pPoints, bool fDegenerate,
                                                         CGradientSpanInfo *pInfo, CMILMatrix *pTextureMapping);
    static HRESULT CopyStops(const D3DCOLORVALUE *pColors, const float *pPositions, UINT cStops,
                             DynArray<MILGradientStop, 0> *pStops);
    static void PrepareStopsForInterpolation(DynArray<MILGradientStop, 0> *pStops,
                                             MilColorInterpolationMode::Enum interpolationMode);
    static void CreateWellFormedGradientArray(const CGradientSpanInfo *pInfo, DynArray<MILGradientStop, 0> *pStops,
                                              MilColorInterpolationMode::Enum interpolationMode, bool fSort,
                                              D3DCOLORVALUE *pStartColor, D3DCOLORVALUE *pEndColor);
    static HRESULT RepositionStopsForSmallGradientSpans(const CGradientSpanInfo *pInfo,
                                                        const D3DCOLORVALUE *pStartColor,
                                                        const D3DCOLORVALUE *pEndColor,
                                                        DynArray<MILGradientStop, 0> *pStops);
    static void SetFirstStop(DynArray<MILGradientStop, 0> *pStops, UINT *pNext, D3DCOLORVALUE *pStartColor);
    static void SetMiddleStops(DynArray<MILGradientStop, 0> *pStops, UINT *pNext, UINT *pWrite);
    static void SetLastStop(DynArray<MILGradientStop, 0> *pStops, UINT next, UINT write, D3DCOLORVALUE *pEndColor);
    static void AddWeightedStopPairContribution(const MILGradientStop *pLeft, const MILGradientStop *pRight,
                                                float texelStart, float texelEnd, float texelScale,
                                                D3DCOLORVALUE *pSum);
    static BOOL MoveToNextStopPair(MILGradientStop **ppLeft, MILGradientStop **ppRight, const MILGradientStop *pLast);

    template <typename T>
    static void SetOutputTexel(const D3DCOLORVALUE *pColor, MilColorInterpolationMode::Enum interpolationMode,
                               T *pTexel);
    template <typename T>
    static void FillTexture(const DynArray<MILGradientStop, 0> *pStops, MilGradientWrapMode::Enum wrapMode,
                            MilColorInterpolationMode::Enum interpolationMode, const D3DCOLORVALUE *pStartColor,
                            const D3DCOLORVALUE *pEndColor, const CGradientSpanInfo *pInfo, UINT cTexels, T *pTexels);
    template <typename T>
    static void FillGradientSpan(const DynArray<MILGradientStop, 0> *pStops,
                                 MilColorInterpolationMode::Enum interpolationMode, UINT cTexels, T *pTexels);
    template <typename T>
    static void ReflectTexels(UINT cTexels, T *pTexels);
    template <typename T>
    static void FillSingleTexelGradientSpan(MILGradientStop **ppLeft, MILGradientStop **ppRight,
                                            const MILGradientStop *pLast,
                                            MilColorInterpolationMode::Enum interpolationMode, int texel,
                                            float texelWidth, float texelCount, T *pTexel);
};
