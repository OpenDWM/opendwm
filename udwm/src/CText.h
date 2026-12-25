#pragma once

#include "CVisual.h"

class CBitmapSource;
class CMeshImage;
class CTopLevelWindow;

// CText dirty bits.
enum : DWORD
{
    CTEXT_DIRTY_RESOURCES = 0x1000,  // rebuild brush, glyph run, realization and instructions
    CTEXT_DIRTY_COLOR     = 0x2000,
    CTEXT_DIRTY_ALIGNMENT = 0x8000,  // reverse-alignment transform
};

// CText::m_textFlags bits.
enum : BYTE
{
    CTEXT_REALIZED          = 0x01,
    CTEXT_RTLREADING        = 0x02,
    CTEXT_REVERSEALIGNMENT  = 0x04,
};

// docs/CText.md: a caption text visual. The string is rasterized into the glyph cache (one face per realization)
// and drawn with a glyph run and a solid brush; reverse alignment right-aligns it with a transform. An optional
// glow image is inserted into the parent window's frame mesh.
class CText : public CVisual
{
public:
    static const UINT c_faceNone = 0x100000;

    HRESULT ValidateVisual() override;
    HRESULT UpdateLayout() override;
    HRESULT SetSize(const SIZE *pSize) override;
    HRESULT CloneVisualTree(CVisual **ppClone) override;
    virtual HRESULT Initialize(MIL_CHANNEL__ *const pChannel, bool fNoGlow);    // 19

    HRESULT SetText(const WCHAR *pszText);
    void SetFont(const LOGFONTW &lf);
    void SetColor(COLORREF color);
    void SetGlowImage(CBitmapSource *pGlow);
    void SetGlowOpacity(float opacity);
    void SetRTLReading(bool fRTL);
    void SetReverseAlignment(bool fReverse);
    void SetTopLevelWindow(CTopLevelWindow *pWindow);

    CText();

protected:
    ~CText() override;

    void GetMirrorTransform(D2DMatrix *pMatrix) override;

    void ReleaseResources();
    HRESULT ValidateResources();
    void UpdateGlow();
    HRESULT CreateGlyphRun();
    HRESULT UpdateTextColor();
    HRESULT CreateGlyphRunRealization();
    HRESULT UpdateReverseAlignmentTransform();

public:
    BYTE m_textFlags;               // +0xE0
    WCHAR *m_pszText;               // +0xE8 heap copy
    LOGFONTW m_font;                // +0xF0
    BOOL m_fKnownFace;              // +0x14C the face is Meiryo or Segoe UI
    CResource *m_pBrush;            // +0x150 TYPE_SOLIDCOLORBRUSH
    CResource *m_pGlyphRun;         // +0x158 TYPE_GLYPHRUN
    CResource *m_pTransform;        // +0x160 TYPE_MATRIXTRANSFORM (reverse alignment)
    UINT m_face;                    // +0x168 glyph cache face, c_faceNone when none
    SIZE m_sizeGlyphs;              // +0x16C the realization's size
    COLORREF m_color;               // +0x174
    CMeshImage *m_pGlow;            // +0x178
    CTopLevelWindow *m_pWindow;     // +0x180 not referenced
    POINT m_ptGlowInset;            // +0x188
};
static_assert(offsetof(CText, m_font) == 0xF0, "CText layout");
static_assert(offsetof(CText, m_fKnownFace) == 0x14C, "CText layout");
static_assert(offsetof(CText, m_sizeGlyphs) == 0x16C, "CText layout");
static_assert(offsetof(CText, m_ptGlowInset) == 0x188, "CText layout");
static_assert(sizeof(CText) == 0x190, "CText layout");
