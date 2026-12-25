// docs/CGradientColorData.md

#include "CGradientColorData.h"

// The inlined DynArray::AddMultipleAndSet of SetColors: a memcpy when the capacity allows, else the heap path.
template <typename T>
static HRESULT AppendMultiple(DynArray<T, 0> &array, const T *pSrc, UINT cAdd)
{
    HRESULT hr = S_OK;
    UINT cNew = array.m_cCount + cAdd;
    if (cNew < array.m_cCount)
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        DoStackCapture(hr, 176);
    }
    else if (cNew > array.m_cCapacity)
    {
        hr = array.AddMultipleAndSet(pSrc, cAdd);
        if (FAILED(hr))
            DoStackCapture(hr, 187);
    }
    else
    {
        memcpy(array.GetDataBuffer() + array.m_cCount, pSrc, sizeof(T) * cAdd);
        array.m_cCount = cNew;
    }
    return hr;
}

// 0x7FF4E171B08 CGradientColorData::SetColors
// Positions spread evenly over [0, 1]. A single colour becomes two stops of that colour at 0 and 1.
HRESULT CGradientColorData::SetColors(const D3DCOLORVALUE *pColors, UINT cColors)
{
    HRESULT hr = S_OK;
    UINT line = 0;
    m_colors.m_cCount = 0;
    m_positions.m_cCount = 0;
    if (cColors == 0)
        return hr;

    UINT cLast = cColors - 1;
    if (cColors == 1)
    {
        hr = m_colors.Add(*pColors);
        if (FAILED(hr))
        {
            line = 123;
            goto Error;
        }
        hr = m_colors.Add(*pColors);
        if (FAILED(hr))
        {
            line = 124;
            goto Error;
        }
    }
    else
    {
        hr = AppendMultiple(m_colors, pColors, cColors);
        if (FAILED(hr))
        {
            line = 128;
            goto Error;
        }
    }

    hr = m_positions.Add(0.0f);
    if (FAILED(hr))
    {
        line = 139;
        goto Error;
    }
    for (int i = 1; (UINT)i < cLast; i++)
    {
        hr = m_positions.Add((float)i / (float)(int)cLast);
        if (FAILED(hr))
        {
            line = 144;
            goto Error;
        }
    }
    hr = m_positions.Add(1.0f);
    if (FAILED(hr))
    {
        line = 151;
        goto Error;
    }
    return hr;

Error:
    DoStackCapture(hr, line);
    m_colors.m_cCount = 0;
    m_positions.m_cCount = 0;
    return hr;
}

// 0x7FF4E171E50 CGradientColorData::AddColorWithPosition
HRESULT CGradientColorData::AddColorWithPosition(const D3DCOLORVALUE *pColor, float position)
{
    UINT line;
    HRESULT hr = m_colors.Add(*pColor);
    if (FAILED(hr))
    {
        line = 188;
        goto Error;
    }
    hr = m_positions.Add(position);
    if (FAILED(hr))
    {
        line = 189;
        goto Error;
    }
    return hr;

Error:
    DoStackCapture(hr, line);
    m_colors.m_cCount = 0;
    m_positions.m_cCount = 0;
    return hr;
}

// 0x7FF4E171F5C CGradientColorData::CopyFrom
HRESULT CGradientColorData::CopyFrom(const CGradientColorData *pSrc)
{
    UINT line;
    m_colors.m_cCount = 0;
    m_positions.m_cCount = 0;
    HRESULT hr = m_colors.AddMultipleAndSet(pSrc->m_colors.GetDataBuffer(), pSrc->m_colors.m_cCount);
    if (FAILED(hr))
    {
        line = 228;
        goto Error;
    }
    hr = m_positions.AddMultipleAndSet(pSrc->m_positions.GetDataBuffer(), pSrc->m_positions.m_cCount);
    if (FAILED(hr))
    {
        line = 229;
        goto Error;
    }
    return hr;

Error:
    DoStackCapture(hr, line);
    m_colors.m_cCount = 0;
    m_positions.m_cCount = 0;
    return hr;
}

// 0x7FF4E171FE0 CGradientColorData::ApplyOpacity
// Scales the alpha of every colour (the colours are not premultiplied).
HRESULT CGradientColorData::ApplyOpacity(float opacity)
{
    D3DCOLORVALUE *p = m_colors.GetDataBuffer();
    for (UINT i = 0; i < m_colors.m_cCount; i++)
        p[i].a = opacity * p[i].a;
    return S_OK;
}
