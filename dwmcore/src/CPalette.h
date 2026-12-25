#pragma once

// docs/CPalette.md: a palette of up to 256 0xAARRGGBB colours (IMILPalette and IWICPalette): predefined, custom,
// copied from another palette, or generated from a bitmap by median cut.

#include "CMILCOMBase.h"
#include "CMTALock.h"
#include "MilImaging.h"
#include "PixelConvert.h"

class CPalette : public CMILCOMBase, public CMTALock, public IMILPalette, public IWICPalette
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CPalette();
    ~CPalette() override;

    // Vtable 0x7FF4E178008 (CMILCOMBase), 0x7FF4E17E050 (IPalette = IMILPalette), 0x7FF4E183520 (IWICPalette),
    // 0x7FF4E183510 (CMTALock).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;      // +0x20
    virtual HRESULT HrGetGUID(GUID *pGuid);                         // +0x28

    // IMILPalette (and IWICPalette where the signatures agree)
    HRESULT STDMETHODCALLTYPE InitializePredefined(MilBitmapPaletteType::Enum type, BOOL fAddTransparent) override;
    HRESULT STDMETHODCALLTYPE InitializeCustom(UINT *pColors, UINT cCount) override;
    HRESULT STDMETHODCALLTYPE InitializeFromBitmap(IMILBitmapSource *pSource, UINT cCount,
                                                   BOOL fAddTransparent) override;
    HRESULT STDMETHODCALLTYPE InitializeFromPalette(IMILPalette *pPalette) override;
    HRESULT STDMETHODCALLTYPE GetType(MilBitmapPaletteType::Enum *pType) override;
    HRESULT STDMETHODCALLTYPE GetColorCount(UINT *pcCount) override;
    HRESULT STDMETHODCALLTYPE GetColors(UINT cCount, UINT *pColors, UINT *pcActual) override;
    HRESULT STDMETHODCALLTYPE IsBlackWhite(BOOL *pfIsBlackWhite) override;
    HRESULT STDMETHODCALLTYPE IsGrayscale(BOOL *pfIsGrayscale) override;
    HRESULT STDMETHODCALLTYPE HasAlpha(BOOL *pfHasAlpha) override;
    // IWICPalette
    HRESULT STDMETHODCALLTYPE InitializePredefined(WICBitmapPaletteType type, BOOL fAddTransparent) override;
    HRESULT STDMETHODCALLTYPE InitializeFromBitmap(IWICBitmapSource *pSource, UINT cCount,
                                                   BOOL fAddTransparent) override;
    HRESULT STDMETHODCALLTYPE InitializeFromPalette(IWICPalette *pPalette) override;
    HRESULT STDMETHODCALLTYPE GetType(WICBitmapPaletteType *pType) override;

    BOOL IsGrayscale();
    BOOL IsBlackWhite();
    BOOL HasAlpha();

protected:
    HRESULT InitializeWithMedianCut(IMILBitmapLock *pLock, const ColorPalette *pSrcPalette, UINT cCount);
    void InsertUniqueColors(const UINT *pColors = nullptr, UINT cColors = 16, UINT cMax = 256);

public:
    UINT m_rgColors[256];       // +0x58 0xAARRGGBB
    UINT m_cColors;             // +0x458
    MilBitmapPaletteType::Enum m_type;  // +0x45C 0 for custom and generated palettes
};
static_assert(offsetof(CPalette, m_rgColors) == 0x58, "CPalette layout");
static_assert(offsetof(CPalette, m_cColors) == 0x458, "CPalette layout");
static_assert(sizeof(CPalette) == 0x460, "CPalette layout");
