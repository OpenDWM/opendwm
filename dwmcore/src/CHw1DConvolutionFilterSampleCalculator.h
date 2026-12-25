#pragma once

// docs/CHw1DConvolutionFilterSampleCalculator.md: folds the 2r+1 taps of a 1-D convolution into r+1 bilinear samples:
// each pair of input taps (weights a, b at positions p, p+1) becomes one sample of weight a+b at p + b/(a+b); the
// last tap is paired with 0. The weights are normalized to sum to 1 once all are set (CBlurEffect).

#include "dwmcore.h"

class CHw1DConvolutionFilterSampleCalculator
{
public:
    static const int c_cMaxSamples = 100;

    CHw1DConvolutionFilterSampleCalculator();

    void ResetSamples(UINT uRadius);
    bool GetNextSamplePositionForWeightSetting(float *pflPosition);
    void SetInputSampleWeight(float flWeight);

    int GetRadius() const { return m_iRadius; }
    const float *GetWeights() const { return m_rgWeights; }
    const float *GetOffsets() const { return m_rgOffsets; }

private:
    void SetHWWeightsForInputSamples(UINT uInputSample, float flWeight0, float flWeight1);
    void NormalizeHWSampleWeights();

public:
    int m_iRadius;                          // +0x000 r: the input taps are -r..r
    float m_rgWeights[c_cMaxSamples];       // +0x004 the HW samples' weights (r+1 used)
    float m_rgOffsets[c_cMaxSamples];       // +0x194 their positions in texels
    int m_iInputSample;                     // +0x324 the next input tap (-1 until reset)
    float m_flWeightSum;                    // +0x328 (FLT_MAX until reset)
    float m_flPendingWeight;                // +0x32C the even tap waiting for its pair
};
static_assert(offsetof(CHw1DConvolutionFilterSampleCalculator, m_rgOffsets) == 0x194, "layout");
static_assert(offsetof(CHw1DConvolutionFilterSampleCalculator, m_iInputSample) == 0x324, "layout");
static_assert(sizeof(CHw1DConvolutionFilterSampleCalculator) == 0x330, "layout");
