// docs/Assessor.md. Double arithmetic in the original's order; the comparisons fail on NaN as the original's comisd
// branches do.

#include "Assessor.h"

#include <math.h>
#include <winternl.h>

#include "Instrumentation.h"

const double Assessor::c_allowedMemoryBudgetFraction = 0.5;
const double Assessor::c_targetFramesPerSecond = 30.0;
const double Assessor::c_gpuBudget = 0.65;
const double Assessor::c_assumedAspectRatio = 1.3333333333333333;

// Indexed by (cDisplays > 1 ? 2 : 0) | (fWithTransparency != 0).
const Assessor::QuadraticPolynomial Assessor::c_dragMovePolynomials[4] = {
    {0.4594, 18.783, 196.0},
    {0.4594, 1538.1, 196.0},
    {0.7061, 23.377, 196.0},
    {0.7061, 1922.5, 196.0},
};

void Assessor::LayoutCheck()
{
    static_assert(offsetof(Assessor, m_pInput) == 0x00, "Assessor layout");
    static_assert(offsetof(Assessor, m_dBandwidth) == 0x08, "Assessor layout");
    static_assert(offsetof(Assessor, m_dVideoMemoryMB) == 0x10, "Assessor layout");
    static_assert(offsetof(Assessor, m_dEffectiveWidth) == 0x18, "Assessor layout");
    static_assert(sizeof(QuadraticPolynomial) == 24, "QuadraticPolynomial layout");
}

// 0x7FF70F628F0 Assessor::IsCloseDouble
// |a - b| below 1.1920928955078125e-05 (100 x FLT_EPSILON).
bool Assessor::IsCloseDouble(double a, double b) const
{
    double d = a - b;
    if (d < 0)
        d = -d;
    return d < 1.1920928955078125e-05;
}

// 0x7FF70F6291C Assessor::CheckVideoMemory
// Half the video memory must hold three desktops' worth of pixels, plus two display-sized surfaces with transparency.
// The pixel count is 32-bit unsigned arithmetic, as in the original.
bool Assessor::CheckVideoMemory() const
{
    double dBudget = m_dVideoMemoryMB * 1024.0 * 1024.0 * c_allowedMemoryBudgetFraction;
    UINT cTransparency = m_pInput->fWithTransparency ? 2 : 0;
    UINT cbNeeded = (3 * m_pInput->cTotalPixels + cTransparency * m_pInput->cyDisplay * m_pInput->cxDisplay) *
                    m_pInput->cBytesPerPixel;
    return dBudget >= (double)cbNeeded;
}

// 0x7FF70F62AEC Assessor::EvaluateCompositionAssessment
// The drag-move cost at the effective width, in bandwidth at 30 frames per second, must stay within the GPU budget;
// then the video and system memory checks.
bool Assessor::EvaluateCompositionAssessment() const
{
    size_t i = (m_pInput->cDisplays > 1 ? 2 : 0) | (m_pInput->fWithTransparency != 0);
    const QuadraticPolynomial &poly = c_dragMovePolynomials[i];
    double x = m_dEffectiveWidth;
    double dCost = x * poly.a * x + x * poly.b + poly.c;
    double dLoad = dCost * (double)m_pInput->cBytesPerPixel / (m_dBandwidth * 1024.0 * 1024.0) * c_targetFramesPerSecond;
    if (!(c_gpuBudget >= dLoad))
        return false;
    if (!CheckVideoMemory())
        return false;
    if (!CheckSystemMemory())
        return false;
    return true;
}

// 0x7FF70F62BAC Assessor::CheckSystemMemory
// More physical pages than 512 MB takes (rounded up), from SystemBasicInformation.
bool Assessor::CheckSystemMemory() const
{
    struct
    {
        ULONG Reserved;
        ULONG TimerResolution;
        ULONG PageSize;
        ULONG NumberOfPhysicalPages;
        BYTE rgbRest[0x30];
    } info;
    static_assert(sizeof(info) == 0x40, "SYSTEM_BASIC_INFORMATION size");

    if (NtQuerySystemInformation(SystemBasicInformation, &info, sizeof(info), nullptr) < 0 || info.PageSize == 0)
        return false;
    return (ULONGLONG)info.NumberOfPhysicalPages > ((ULONGLONG)info.PageSize + 0x1FFFFFFF) / info.PageSize;
}

// 0x7FF70F629F0 Assessor::GetAssessmentInternal
// Lines 0xE3 (null result), 0xE4 (null input), 0xE8 (cbSize below 0x28), 0xED (version not 0), 0x115 (the version
// read again before the evaluation). *pfComposition is cleared once the input is valid.
HRESULT Assessor::GetAssessmentInternal(_DWM_ASSESSMENT_INPUT *const pInput, BOOL *pfComposition)
{
    UINT line;
    if (!pfComposition)
        line = 0xE3;
    else if (!pInput)
        line = 0xE4;
    else if (pInput->cbSize < 0x28)
        line = 0xE8;
    else if (pInput->dwVersion != 0)
        line = 0xED;
    else
    {
        m_pInput = pInput;
        m_dBandwidth = (double)pInput->uBandwidth / 1000.0;
        m_dVideoMemoryMB = (double)pInput->cbVideoMemory * 9.5367431640625e-07;

        UINT cxMax = pInput->cxDisplay > pInput->cyDisplay ? pInput->cxDisplay : pInput->cyDisplay;
        UINT cxMin = pInput->cxDisplay < pInput->cyDisplay ? pInput->cxDisplay : pInput->cyDisplay;
        double dMax = (double)cxMax;
        double dMin = (double)cxMin;
        double dWidth = dMax;
        if (!IsCloseDouble(dMin * c_assumedAspectRatio, dMax))
            dWidth = sqrt(dMin * dMax * c_assumedAspectRatio);
        m_dEffectiveWidth = dWidth;

        *pfComposition = FALSE;
        if (*static_cast<volatile DWORD *>(&pInput->dwVersion) == 0)
        {
            *pfComposition = EvaluateCompositionAssessment();
            return S_OK;
        }
        line = 0x115;
    }

    DoStackCapture(E_INVALIDARG, line);
    return E_INVALIDARG;
}
