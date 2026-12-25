#pragma once

// docs/CMILBrushBitmap.md: a brush that samples a bitmap source through a bitmap-to-sample (or bitmap-to-world)
// matrix, with an opacity, a colour key and a wrap mode. CMILBrushBitmapLocalSetterWrapper fills one per draw.

#include "CMILBrush.h"
#include "CMILResourceCache.h"
#include "CBaseMatrix.h"
#include "CColorKey.h"
#include "MilImaging.h"

// What the brush's matrix maps the bitmap to. Names from WPF.
enum XSpaceDefinition
{
    XSpaceIsSampleSpace = 0,    // the matrix is the bitmap-to-sample transform
    XSpaceIsWorldSpace = 1,     // the world-to-device transform still applies
};

class CMILBrushBitmap : public CMILObject, public CMILBrush, public CMILResourceCache
{
public:
    static HRESULT Create(CMILFactory *pFactory, IMILBitmapSource *pBitmap, CMILBrushBitmap **ppBrush);

    explicit CMILBrushBitmap(CMILFactory *pFactory);   // (protected in the original)
    ~CMILBrushBitmap() override;

    // Vtables 0x7FF4E178088 (CMILObject), 0x7FF4E17AEC0 (CMILBrush), 0x7FF4E17AEE8 (CMILResourceCache).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    // CMILBrush
    BrushTypes GetType() const override;
    BOOL ObviouslyHasZeroAlpha() const override;

    HRESULT SetBitmap(IMILBitmapSource *pBitmap);
    void SetBitmapToXSpaceTransform(const CBaseMatrix *pMatrix, XSpaceDefinition xSpace);
    HRESULT SetWrapMode(MilBitmapWrapMode::Enum mode, D3DCOLORVALUE *pBorderColor);
    HRESULT SetSourceModifications(TMILFlagsEnum<MilSourceModification::FlagsEnum> flags, const D3DCOLORVALUE *pKeyMin,
                                   const D3DCOLORVALUE *pKeyMax);
    void GetBitmapToSampleSpaceTransform(const CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> &worldToDevice,
                                         CMatrix<CoordinateSpace::RealizationSampling, CoordinateSpace::DeviceHPC> &bitmapToSample);
    void GetBitmapToWorldSpaceTransform(CMatrix<CoordinateSpace::RealizationSampling, CoordinateSpace::BaseSampling> &bitmapToWorld);

    void UpdateUniqueness()
    {
        if (++m_uniqueness == 0)
            m_uniqueness = 1;
    }

    UINT m_uniqueness;                                  // +0x60 starts at 1
    XSpaceDefinition m_xSpace;                          // +0x64 XSpaceIsWorldSpace
    CBaseMatrix m_bitmapToXSpace;                       // +0x68 identity
    IMILBitmapSource *m_pBitmap;                        // +0xA8 AddRef'd (except through the setter wrapper)
    MilBitmapWrapMode::Enum m_wrapMode;                 // +0xB0 Extend
    D3DCOLORVALUE m_borderColor;                        // +0xB4 transparent black
    CColorKey m_colorKey;                               // +0xC4
    TMILFlagsEnum<MilSourceModification::FlagsEnum> m_sourceModifications;     // +0xE4
    float m_opacity;                                    // +0xE8 1.0
};
static_assert(offsetof(CMILBrushBitmap, m_uniqueness) == 0x60, "CMILBrushBitmap layout");
static_assert(offsetof(CMILBrushBitmap, m_bitmapToXSpace) == 0x68, "CMILBrushBitmap layout");
static_assert(offsetof(CMILBrushBitmap, m_pBitmap) == 0xA8, "CMILBrushBitmap layout");
static_assert(offsetof(CMILBrushBitmap, m_colorKey) == 0xC4, "CMILBrushBitmap layout");
static_assert(offsetof(CMILBrushBitmap, m_opacity) == 0xE8, "CMILBrushBitmap layout");
static_assert(sizeof(CMILBrushBitmap) == 0xF0, "CMILBrushBitmap layout");

// docs/CMILBrushBitmapLocalSetterWrapper.md: points a brush at the values of one draw (without AddRef'ing the bitmap)
// and detaches the bitmap again when it goes out of scope.
class CMILBrushBitmapLocalSetterWrapper
{
public:
    CMILBrushBitmapLocalSetterWrapper(CMILBrushBitmap *pBrush, IMILBitmapSource *pBitmap,
                                      TMILFlagsEnum<MilSourceModification::FlagsEnum> flags, const CColorKey *pColorKey,
                                      MilBitmapWrapMode::Enum wrapMode, const CBaseMatrix *pMatrix,
                                      XSpaceDefinition xSpace)
    {
        Initialize(pBrush, pBitmap, flags, pColorKey, wrapMode, pMatrix, xSpace);
    }
    ~CMILBrushBitmapLocalSetterWrapper();

private:
    void Initialize(CMILBrushBitmap *pBrush, IMILBitmapSource *pBitmap,
                    TMILFlagsEnum<MilSourceModification::FlagsEnum> flags, const CColorKey *pColorKey,
                    MilBitmapWrapMode::Enum wrapMode, const CBaseMatrix *pMatrix, XSpaceDefinition xSpace);

    CMILBrushBitmap *m_pBrush;      // +0x00
};
static_assert(sizeof(CMILBrushBitmapLocalSetterWrapper) == 8, "CMILBrushBitmapLocalSetterWrapper layout");
