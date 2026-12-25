#pragma once

// docs/Assessor.md: the composition assessment behind DwmpGetAssessment (#118), which dwm.exe's DoAssessment calls.

#include <windows.h>
#include <stddef.h>

// What the caller describes (dwm.exe fills it, ../dwm/docs/dwm.md section 7). Field names marked (guess) come from how
// Assessor uses them.
struct _DWM_ASSESSMENT_INPUT
{
    DWORD cbSize;               // +0x00 at least 0x28
    DWORD dwVersion;            // +0x04 must be 0
    BOOL fWithTransparency;     // +0x08 (guess) selects the drag-move polynomial and doubles the video memory need
    UINT cDisplays;             // +0x0C more than 1 selects the multi-display polynomial
    UINT cTotalPixels;          // +0x10 the desktop's pixels
    UINT cBytesPerPixel;        // +0x14 4
    UINT cxDisplay;             // +0x18
    UINT cyDisplay;             // +0x1C
    UINT uBandwidth;            // +0x20 (guess) memory bandwidth, MB/s x 1000 (dwm.exe's uTier0)
    UINT cbVideoMemory;         // +0x24 dedicated video memory in bytes (dwm.exe's uTier1)
};
static_assert(sizeof(_DWM_ASSESSMENT_INPUT) == 0x28, "_DWM_ASSESSMENT_INPUT layout");

class Assessor
{
public:
    // 0x7FF70F629F0: validates pInput and scores it into *pfComposition (TRUE: composition is expected to run well).
    HRESULT GetAssessmentInternal(_DWM_ASSESSMENT_INPUT *const pInput, BOOL *pfComposition);

private:
    struct QuadraticPolynomial
    {
        double a, b, c;         // a x^2 + b x + c
    };

    static const double c_allowedMemoryBudgetFraction;          // 0x7FF70F6B8F8 0.5
    static const double c_targetFramesPerSecond;                // 0x7FF70F6B900 30.0
    static const double c_gpuBudget;                            // 0x7FF70F6B908 0.65
    static const double c_assumedAspectRatio;                   // 0x7FF70F6B910 4/3
    static const QuadraticPolynomial c_dragMovePolynomials[4];  // 0x7FF70F6B940

    bool IsCloseDouble(double a, double b) const;
    bool CheckVideoMemory() const;
    bool EvaluateCompositionAssessment() const;
    bool CheckSystemMemory() const;

    static void LayoutCheck();

    const _DWM_ASSESSMENT_INPUT *m_pInput;      // +0x00
    double m_dBandwidth;                        // +0x08 uBandwidth / 1000
    double m_dVideoMemoryMB;                    // +0x10 cbVideoMemory / 2^20
    double m_dEffectiveWidth;                   // +0x18 the width of a 4:3 display of the same area
};
static_assert(sizeof(Assessor) == 0x20, "Assessor layout");
