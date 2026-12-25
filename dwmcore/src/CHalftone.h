#pragma once

// docs/CHalftone.md: maps 32bppBGRA pixels to palette indices for the indexed destination formats: by the nearest colour
// (a 16x16x16 lookup), by error diffusion, or by an ordered dither onto a fixed colour cube whose indices are permuted
// into the target palette. It is the operator data (ScanOpParams::pData) of the dither operators.

#include "PixelConvert.h"

// A dither threshold matrix (the original's DITHERPATTERN).
struct DITHERPATTERN
{
    UINT id;
    UINT width;
    UINT height;
    UINT range;             // the largest threshold
    BYTE matrix[1];         // width * height thresholds
};

class CHalftone
{
public:
    CHalftone();
    ~CHalftone();

    HRESULT Initialize(MilBitmapPaletteType::Enum paletteType, MilBitmapDitherType::Enum ditherType,
                       BYTE alphaThreshold, ColorPalette *pPalette);
    HRESULT InitErrorDiffusionBuffers(int width);
    HRESULT HrCheckFormat(MilPixelFormat::Enum format);

    static BYTE FindNearestColor(const ColorPalette *pPalette, UINT color);
    static void ComputePalettePermutationTable(const ColorPalette *pFrom, const ColorPalette *pTo, BYTE *pTable);
    static HRESULT AllocPalette(ColorPalette **ppPalette, int cEntries = 256);
    static void GetFixedPalette(ColorPalette *pPalette, MilBitmapPaletteType::Enum type);

    BYTE GetNearestEntry(int r, int g, int b);
    BYTE *BuildNearestEntryTable(ColorPalette *pPalette);

private:
    void Cleanup();
    BYTE CalcNearestEntry(int r, int g, int b, ColorPalette *pPalette);

public:
    MilBitmapPaletteType::Enum m_paletteType;   // +0x000 (0 is taken as 1)
    MilBitmapDitherType::Enum m_ditherType;     // +0x004
    ColorPalette *m_pFixedPalette;              // +0x008 the dither cube's palette (owned)
    ColorPalette *m_pPalette;                   // +0x010 the target palette (not owned)
    BYTE m_rgPermutation[256];                  // +0x018 fixed-palette index -> target index
    BYTE m_transparentIndex;                    // +0x118 the entry nearest to 0x00000000
    BYTE m_alphaThreshold;                      // +0x119 pixels with less alpha get m_transparentIndex
    int m_levels[3];                            // +0x11C cube levels of R, G, B (rgPaletteAttributes)
    UINT m_matrixWidth;                         // +0x128
    UINT m_matrixHeight;                        // +0x12C
    UINT m_matrixRange;                         // +0x130
    BYTE *m_pDitherTable;                       // +0x138 per cell: 3 x 256 contributions (6 x 256 for 16x16)
    int *m_pErrorCurrent;                       // +0x140 error diffusion: 3 * (width + 6) ints
    int *m_pErrorNext;                          // +0x148
    BYTE *m_pNearestTable;                      // +0x150 16x16x16 nearest entries
};
static_assert(offsetof(CHalftone, m_transparentIndex) == 0x118, "CHalftone layout");
static_assert(offsetof(CHalftone, m_levels) == 0x11C, "CHalftone layout");
static_assert(offsetof(CHalftone, m_pDitherTable) == 0x138, "CHalftone layout");
static_assert(sizeof(CHalftone) == 0x158, "CHalftone layout");

void PaletteInsertUniqueColors(ColorPalette *pPalette, const UINT *pColors = nullptr, UINT cColors = 16,
                               UINT cMax = 256);
