#pragma once

// docs/CHwBitmapColorSource.md: a bitmap realized as a texture (video memory only), possibly prefiltered (scaled
// down) and possibly only the part of it the primitive samples. Shared through the bitmap's per-device cache
// (CHwBitmapCache): a realization is reused while its size, layout and display match, and refilled from the bitmap's
// dirty rectangles. Valid texels of other realizations of the same bitmap can be copied instead of uploaded (the
// reusable-source list).

#include "CColorKey.h"
#include "CDelayComputedBounds.h"
#include "CHwTexturedColorSource.h"
#include "DisplayId.h"
#include "DynArray.h"

class CBitmap;
struct CContextState;
class CHwBrushContext;
class CD3DVidMemOnlyTexture;
class CHwBitmapCache;
class CMILBrushBitmap;
class CSystemMemoryBitmap;
struct IMILBitmapLock;
struct IMILBitmapSource;
class IMILResourceCache;

typedef TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> CMilRectU;

class CHwBitmapColorSource : public CHwTexturedColorSource
{
    friend class CHwBitmapCache;
    friend struct DeviceTestAccess;     // tests

public:
    // How a dimension of the realization is laid out in the texture.
    enum TextureLayout
    {
        Natural = 0,
        RoundedUpToPow2 = 1,    // padded to a power of two (mip-mapping)
        EdgeWrapped = 2,        // wrapped by the shader (WRAP emulated with a border texel each side)
        EdgeMirrored = 3,       // mirrored by the shader (MIRROR emulated the same way)
    };

    // One dimension: its length in texels, its layout and the sampler's address mode.
    struct DimensionLayout
    {
        UINT uLength;                           // +0x00
        TextureLayout eLayout;                  // +0x04
        D3D10_TEXTURE_ADDRESS_MODE d3dta;       // +0x08
    };

    // The cache key of a realization's size and layout (CHwBitmapCache::CacheEntryList).
    struct CacheSizeLayoutParameters
    {
        UINT uWidth;                            // +0x00 the realization (texture) size
        UINT uHeight;                           // +0x04
        bool fOnlyContainsSubRectOfSource;      // +0x08
        UINT uReserved0C;                       // +0x0C zero (compared: an entry serves smaller requests)
        CMilRectU rcSourceContained;            // +0x10 in prefiltered bitmap texels
        DimensionLayout dlU;                    // +0x20
        DimensionLayout dlV;                    // +0x2C
        DisplayId idDisplay;                    // +0x38 the display the realization is for (None: any)
    };
    static_assert(sizeof(CacheSizeLayoutParameters) == 0x3C, "CacheSizeLayoutParameters layout");

    // CacheParameters (the binary's RealizationParameters): the format and the size/layout key.
    struct CacheParameters
    {
        DXGI_FORMAT fmtTexture;                 // +0x00
        bool fPremultiplied;                    // +0x04 (the source's alpha is premultiplied; false without alpha)
        ColorSpace colorSpace;                  // +0x08
        CacheSizeLayoutParameters sizeLayout;   // +0x0C
    };
    static_assert(sizeof(CacheParameters) == 0x48, "CacheParameters layout");

    // RealizationParameters: the cache parameters and what produced them.
    struct RealizationParameters : public CacheParameters
    {
        MilBitmapInterpolationMode::Enum interpolationMode;    // +0x48
        UINT uBitmapWidth;                      // +0x4C the source size
        UINT uBitmapHeight;                     // +0x50
        MilBitmapWrapMode::Enum wrapMode;       // +0x54
        bool fMinimalRealizationOnly;           // +0x58 (guess: name) mip-mapped or limited to a sub-rectangle
    };
    static_assert(sizeof(RealizationParameters) == 0x5C, "RealizationParameters layout");

    // What the brush and its target ask of a realization (80 bytes).
    struct CacheContextParameters
    {
        CacheContextParameters(bool fUnused);
        CacheContextParameters(const CD3DDeviceLevel1 *pDevice, const CContextState *pContextState,
                               CMILBrushBitmap *pBrush, DXGI_FORMAT fmtTarget, bool fTargetHasAlpha,
                               ColorSpace targetColorSpace, DisplayId idTargetDisplay);
        CacheContextParameters(MilBitmapInterpolationMode::Enum interpolationMode, bool fPrefilterEnable,
                               DXGI_FORMAT fmtTarget, bool fTargetHasAlpha, ColorSpace targetColorSpace,
                               DisplayId idTargetDisplay, MilBitmapWrapMode::Enum wrapMode);

        CMILBrushBitmap *pBrush;                                    // +0x00 (NULL without a brush)
        MilBitmapInterpolationMode::Enum interpolationMode;         // +0x08
        bool fPrefilterEnable;                                      // +0x0C
        DXGI_FORMAT fmtTarget;                                      // +0x10
        bool fTargetHasAlpha;                                       // +0x14
        ColorSpace targetColorSpace;                                // +0x18
        DisplayId idTargetDisplay;                                  // +0x1C
        TMILFlagsEnum<MilSourceModification::FlagsEnum> sourceModifications;   // +0x20
        UINT uBrushUniqueness;                                      // +0x24
        MilBitmapWrapMode::Enum wrapMode;                           // +0x28
        bool fColorKey;                                             // +0x2C
        CColorKey colorKey;                                         // +0x30
    };
    static_assert(sizeof(CacheContextParameters) == 0x50, "CacheContextParameters layout");

    enum RequiredBoundsCheck
    {
        CheckRequired = 0,              // against the required bounds (m_rcRequiredRealizationBounds)
        CheckPossibleRealization = 1,   // against the cached bounds
        CheckCachedAndUpdate = 2,       // against the realized sub-rectangle; the required bounds become the minimum
    };

    static HRESULT Create(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap, const CacheParameters &oCacheParams,
                          bool fCreateAsRenderTarget, CHwBitmapColorSource **ppSource);

    static HRESULT DeriveFromBrushAndContext(CD3DDeviceLevel1 *pDevice, CMILBrushBitmap *pBrush,
                                             const CHwBrushContext &context, CHwTexturedColorSource **ppSource);
    static HRESULT DeriveFromBitmapAndContext(
        CD3DDeviceLevel1 *pDevice, IMILBitmapSource *pBitmap, CBitmap *pCBitmap, CHwBitmapCache *pCache,
        const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcRealizationBounds,
        const CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> *pmatBitmapToSampleSpace,
        const BitmapToXSpaceTransform *pmatBitmapToXSpace, float flPrefilterThreshold, int fCanFallback,
        const D2DVector2 *pvecSuperSampleStep, IMILResourceCache *pResourceCache,
        CacheContextParameters &oContextCacheParameters, CHwTexturedColorSource **ppSource);

    static bool ComputeMinimumRealizationBounds(IMILBitmapSource *pBitmap,
                                                const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds,
                                                const CacheContextParameters &oContext, CMilRectU *prcMinimum);

    // Vtable 0x7FF4E175930.
    bool IsOpaque() const override;
    HRESULT SendVertexMapping(CHwVertexBuffer::Builder *pBuilder, MilVertexFormatAttribute mvfaLocation) override;
    HRESULT Realize() override;
    HRESULT SendDeviceStates(DWORD dwStage, DWORD dwSampler) override;
    virtual HRESULT GetPointerToValidSourceRects(CBitmap *pBitmap, DisplayId idDisplay, UINT &cRects,
                                                 const CMilRectU *&rgRects) const;                         // +0x60

    bool IsValid() const;
    bool CheckRequiredRealizationBounds(CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds,
                                        MilBitmapInterpolationMode::Enum interpolationMode,
                                        MilBitmapWrapMode::Enum wrapMode, RequiredBoundsCheck eCheck);
    void AddToReusableRealizationSourceList(CHwBitmapColorSource *&pList);
    void ReleaseReferencesToBits(bool fReleaseTexture);

    CHwBitmapColorSource(CD3DDeviceLevel1 *pDevice, CBitmap *pBitmap, const D3D10_TEXTURE2D_DESC &desc,
                         bool fPremultiplied, ColorSpace colorSpace, UINT cbTextureSize, DisplayId idDisplay);   // use Create

protected:
    ~CHwBitmapColorSource() override;

    static void GetD3DSDRequired(const CD3DDeviceLevel1 *pDevice, const CacheParameters &oCacheParams,
                                 D3D10_TEXTURE2D_DESC *pDesc, UINT *pcbSize);
    HRESULT CreateTexture(void **phSharedHandle);
    void SetBitmapAndContextCacheParameters(IMILBitmapSource *pBitmap, const CacheParameters &oCacheParams);

private:
    static HRESULT ComputeRealizationParameters(
        const CD3DDeviceLevel1 *pDevice, IMILBitmapSource *pBitmap,
        const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcRealizationBounds,
        const CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> *pmatBitmapToSampleSpace,
        DXGI_FORMAT fmtTarget, MilBitmapWrapMode::Enum wrapMode, MilBitmapInterpolationMode::Enum interpolationMode,
        int fPrefilterEnable, float flPrefilterThreshold, const CColorKey *pColorKey, int fCanFallback,
        RealizationParameters &oRealizationParams);
    static HRESULT ComputeRealizationSize(
        UINT uMaxWidth, UINT uMaxHeight,
        const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcRealizationBounds,
        const CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> *pmatBitmapToSampleSpace,
        MilBitmapWrapMode::Enum wrapMode, int fPrefilterEnable, float flPrefilterThreshold, int fCanFallback,
        RealizationParameters &oRealizationParams);
    static void InitializeSubRectParameters(RealizationParameters &oRealizationParams);
    static bool ComputeMinimumRealizationBounds(
        const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds,
        const CacheParameters &oParams, CMilRectU *prcMinimum);
    static HRESULT AdjustLayoutForConditionalNonPowerOfTwo(DimensionLayout &dl, UINT uMaxLength);
    static HRESULT ReconcileLayouts(RealizationParameters &oRealizationParams, UINT uMaxWidth, UINT uMaxHeight);

    HRESULT SetBitmapAndContext(IMILBitmapSource *pBitmap,
                                const CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcRealizationBounds,
                                TMILFlagsEnum<MilSourceModification::FlagsEnum> sourceModifications,
                                const CColorKey *pColorKey, const D2DVector2 *pvecSuperSampleStep,
                                const BitmapToXSpaceTransform *pmatBitmapToXSpace,
                                const RealizationParameters &oRealizationParams,
                                CHwBitmapColorSource *pReusableList);
    HRESULT CalcTextureTransform(const BitmapToXSpaceTransform *pmatBitmapToXSpace);
    bool IsRealizationCurrent() const;
    bool IsRealizationValid() const;
    void ReleaseRealizationSources();
    void CheckAndSetReusableSources(CHwBitmapColorSource *pReusableList);
    void CheckAndSetReusableSource(CHwBitmapColorSource *pReusable);
    bool DoPrefilterDimensionsMatch(UINT uWidth, UINT uHeight) const;
    HRESULT FillTexture();
    HRESULT FillTextureWithTransformedSource(IMILBitmapSource *pBitmap, int fBitmapIsSource);
    bool GetDirtyRects(const CMilRectU **const prgDirtyRects, UINT *const pcDirtyRects, UINT *pUniqueness) const;
    UINT ComputePrefilteredDirtyRects(const CMilRectU *rgDirtyRects, UINT cDirtyRects, CMilRectU *rgPrefiltered);
    HRESULT PrepareToPushSourceBitsToVidMem(int fBitmapIsSource, IMILBitmapSource *pBitmap, UINT cRects,
                                            CMilRectU *rgRects, IMILBitmapLock **ppLock);
    HRESULT PushTheSourceBitsToVideoMemory(UINT cRects, CMilRectU *rgRects, IMILBitmapLock *pLock);
    HRESULT UpdateFromReusableSource(IMILBitmapSource *pBitmap, int fBitmapIsSource, CHwBitmapColorSource *pReusable,
                                     UINT cRects, CMilRectU *rgRects, UINT *pcRemaining, CMilRectU **prgRemaining,
                                     UINT cBuffers, DynArray<CMilRectU> *const *rgpBuffers, UINT *piBuffer);

protected:
public:
    IMILBitmapSource *m_pBitmapSource;              // +0x60 not AddRef'd (the brush holds it)
    CMilRectU m_rcPrefilteredBitmap;                // +0x68 the realized part of the (prefiltered) bitmap
    UINT m_uBitmapWidth;                            // +0x78
    UINT m_uBitmapHeight;                           // +0x7C
    DisplayId m_idAssociatedDisplay;                // +0x80 None: any display
    BYTE m_reserved84[4];
    CD3DVidMemOnlyTexture *m_pVidMemOnlyTexture;    // +0x88
    UINT m_uCachedUniquenessToken;                  // +0x90 the bitmap's uniqueness when it was last filled
    CMilRectU m_rcCachedRealizationBounds;          // +0x94 the valid texels
    CMilRectU m_rcRequiredRealizationBounds;        // +0xA4 the texels the current primitive needs
    BYTE m_reservedB4[4];
    CBitmap *m_pBitmap;                             // +0xB8 not AddRef'd (NULL for a non-CBitmap source)
    D3D10_TEXTURE2D_DESC m_desc;                    // +0xC0
    UINT m_cbTextureSize;                           // +0xEC (GetD3DSDRequired leaves it unset)
    CHwBitmapColorSource *m_pNextReusable;          // +0xF0 the reusable list (AddRef'd links)
    CSystemMemoryBitmap *m_pSysMemCopy;             // +0xF8 a system-memory copy for partial uploads
    UINT m_uPrefilterWidth;                         // +0x100 the size of the (prefiltered) bitmap the texture holds
    UINT m_uPrefilterHeight;                        // +0x104
    bool m_fColorKey;                               // +0x108
    CColorKey m_colorKey;                           // +0x10C
    TextureLayout m_tlU;                            // +0x12C
    TextureLayout m_tlV;                            // +0x130
};
static_assert(offsetof(CHwBitmapColorSource, m_pBitmapSource) == 0x60, "CHwBitmapColorSource layout");
static_assert(offsetof(CHwBitmapColorSource, m_pVidMemOnlyTexture) == 0x88, "CHwBitmapColorSource layout");
static_assert(offsetof(CHwBitmapColorSource, m_rcCachedRealizationBounds) == 0x94, "CHwBitmapColorSource layout");
static_assert(offsetof(CHwBitmapColorSource, m_pBitmap) == 0xB8, "CHwBitmapColorSource layout");
static_assert(offsetof(CHwBitmapColorSource, m_desc) == 0xC0, "CHwBitmapColorSource layout");
static_assert(offsetof(CHwBitmapColorSource, m_pNextReusable) == 0xF0, "CHwBitmapColorSource layout");
static_assert(offsetof(CHwBitmapColorSource, m_uPrefilterWidth) == 0x100, "CHwBitmapColorSource layout");
static_assert(offsetof(CHwBitmapColorSource, m_colorKey) == 0x10C, "CHwBitmapColorSource layout");
static_assert(offsetof(CHwBitmapColorSource, m_tlV) == 0x130, "CHwBitmapColorSource layout");
static_assert(sizeof(CHwBitmapColorSource) == 0x138, "CHwBitmapColorSource layout");

bool DoesUseMipMapping(MilBitmapInterpolationMode::Enum interpolationMode);
