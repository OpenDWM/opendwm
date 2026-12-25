// docs/CHw1DConvolutionFilterSampleCalculator.md

#include "CHw1DConvolutionFilterSampleCalculator.h"
#include <float.h>

// 0x7FF4E105920 CHw1DConvolutionFilterSampleCalculator::CHw1DConvolutionFilterSampleCalculator
// Only the counter and the sum are initialized.
CHw1DConvolutionFilterSampleCalculator::CHw1DConvolutionFilterSampleCalculator()
{
    m_iInputSample = -1;
    m_flWeightSum = FLT_MAX;
}

// 0x7FF4E1050B0 CHw1DConvolutionFilterSampleCalculator::ResetSamples
void CHw1DConvolutionFilterSampleCalculator::ResetSamples(UINT uRadius)
{
    m_iInputSample = 0;
    m_flWeightSum = 0.0f;
    m_iRadius = (int)uRadius;
}

// 0x7FF4E105490 CHw1DConvolutionFilterSampleCalculator::GetNextSamplePositionForWeightSetting
bool CHw1DConvolutionFilterSampleCalculator::GetNextSamplePositionForWeightSetting(float *pflPosition)
{
    if (m_iInputSample == 2 * m_iRadius + 1)
        return false;
    *pflPosition = (float)(m_iInputSample - m_iRadius);
    return true;
}

// 0x7FF4E1052E0 CHw1DConvolutionFilterSampleCalculator::SetInputSampleWeight
void CHw1DConvolutionFilterSampleCalculator::SetInputSampleWeight(float flWeight)
{
    if (m_iInputSample % 2 == 0)
        m_flPendingWeight = flWeight;
    else
        SetHWWeightsForInputSamples(m_iInputSample - 1, m_flPendingWeight, flWeight);

    m_iInputSample++;
    if (m_iInputSample == 2 * m_iRadius + 1)
    {
        SetHWWeightsForInputSamples(m_iInputSample - 1, flWeight, 0.0f);
        NormalizeHWSampleWeights();
    }
}

// 0x7FF4E10533C CHw1DConvolutionFilterSampleCalculator::SetHWWeightsForInputSamples
void CHw1DConvolutionFilterSampleCalculator::SetHWWeightsForInputSamples(UINT uInputSample, float flWeight0,
                                                                         float flWeight1)
{
    float flSum = flWeight0 + flWeight1;
    UINT uSample = uInputSample >> 1;
    m_rgWeights[uSample] = flSum;
    m_rgOffsets[uSample] = (float)(int)(uInputSample - m_iRadius) + flWeight1 / flSum;
    m_flWeightSum = flSum + m_flWeightSum;
}

// 0x7FF4E1050C8 CHw1DConvolutionFilterSampleCalculator::NormalizeHWSampleWeights
void CHw1DConvolutionFilterSampleCalculator::NormalizeHWSampleWeights()
{
    for (int i = 0; i < m_iRadius + 1; i++)
        m_rgWeights[i] = m_rgWeights[i] / m_flWeightSum;
}
