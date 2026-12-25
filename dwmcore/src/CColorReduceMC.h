#pragma once

// docs/CColorReduceMC.md: a median-cut palette generator over a 32x32x32 histogram of 24bppBGR pixels. When the image
// has at most maxColors distinct colours they are used exactly.

#include "CColorReduce.h"

class CColorReduceMC : public CColorReduce
{
public:
    // A box of histogram cells (28 bytes). Axis 0 is red (the low index bits), 1 green, 2 blue.
    struct Box
    {
        BYTE min0, max0, min1, max1, min2, max2;    // +0x00 inclusive cell ranges
        UINT sum0;          // +0x08 sum of count * axis-0 cell
        UINT sum1;          // +0x0C
        UINT sum2;          // +0x10
        UINT count;         // +0x14 pixels in the box
        UINT index;         // +0x18 SortBoxes: the box order, most pixels first
    };
    static_assert(sizeof(Box) == 28, "Box layout");

    CColorReduceMC() : m_pHistogram(nullptr), m_pUniqueColors(nullptr) {}
    ~CColorReduceMC() override;

    // Vtable 0x7FF4E1835E0.
    HRESULT AddPixels(BYTE *pbPixels, int cPixels) override;
    HRESULT AddPixelCounts(BYTE *pbPixels, WORD *pCounts, int cPixels) override;
    LOGPALETTE *GenerateLOGPALETTE() override;
    HRESULT Reset() override;

    // The bit counts are ignored in the binary (always 5).
    HRESULT Init(UINT maxColors, UINT bitsR = 5, UINT bitsG = 5, UINT bitsB = 5);

private:
    void ReallyAddUniqueColor(ULONG color);
    UINT HistogramIndex(const BYTE *p) const;
    void ShrinkBox(Box *pBox);
    BOOL SplitBestBox(Box *pBoxes, int cBoxes);
    void SortBoxes(Box *pBoxes, UINT cBoxes);

public:
    UINT m_bits[3];             // +0x10 index bits per axis (5)
    UINT m_shift[3];            // +0x1C the byte shift per axis (3)
    UINT m_levels[3];           // +0x28 cells per axis (32)
    UINT m_maxColors;           // +0x34
    UINT m_cUniqueColors;       // +0x38 grows to maxColors + 1, then stops
    UINT *m_pHistogram;         // +0x40 32768 counts, saturating at 0x1FFFFF
    UINT *m_pUniqueColors;      // +0x48 0x00BBGGRR
};
static_assert(offsetof(CColorReduceMC, m_pHistogram) == 0x40, "CColorReduceMC layout");
static_assert(sizeof(CColorReduceMC) == 0x50, "CColorReduceMC layout");

IColorReduce *ColorReduce_CreateMedianCut(UINT maxColors, UINT bitsR = 5, UINT bitsG = 5, UINT bitsB = 5);
