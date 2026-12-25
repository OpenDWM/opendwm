// docs/TriangleWaffler.md: the waffle cutter.

#include "TriangleWaffler.h"
#include "Instrumentation.h"
#include "milcore.h"
#include <math.h>

// 0x7FF4E15E378 SortByScore<PointXYA>
// Sorts the three points by their scores (three compare-exchanges); MILERR_BADNUMBER when the scores are then not in
// order (a NaN).
HRESULT SortByScore(PointXYA &p0, PointXYA &p1, PointXYA &p2, float &s0, float &s1, float &s2)
{
    PointXYA t;
    float s;
    if (s0 > s1)
    {
        s = s1, s1 = s0, s0 = s;
        t = p0, p0 = p1, p1 = t;
    }
    if (s1 > s2)
    {
        s = s1, s1 = s2, s2 = s;
        t = p1, p1 = p2, p2 = t;
    }
    if (s0 > s1)
    {
        s = s1, s1 = s0, s0 = s;
        t = p0, p0 = p1, p1 = t;
    }
    if (!(s1 >= s0) || !(s2 >= s1))
        return MILERR_BADNUMBER;
    return S_OK;
}

// The value between a and b, b when it lies beyond b (NaN: per the binary's branches).
static float ClampBetween(float v, float a, float b)
{
    if (b > a)
    {
        if (v > b)
            return b;
        if (v >= a)
            return v;
        return a;
    }
    if (v > a)
        return a;
    if (v < b)
        return b;
    return v;
}

// 0x7FF4E15D850 (unnamed) the point of the edge p0-p1 (scores s0, s1) at the level, interpolated from the nearer end
// and clamped to the edge.
static void InterpolateAtLevel(float s0, const PointXYA &p0, float s1, const PointXYA &p1, float rLevel, PointXYA &out)
{
    float d0 = rLevel - s0;
    float d1 = -(rLevel - s1);
    if (d1 > d0)
    {
        float t = d0 / (d1 + d0);
        if (t > 1.0f)
            t = 1.0f;
        else if (!(t >= 0.0f))
            t = 0.0f;
        float u = 1.0f - t;
        out.x = u * p0.x + t * p1.x;
        out.y = u * p0.y + t * p1.y;
        out.a = u * p0.a + t * p1.a;
        out.x = ClampBetween(out.x, p0.x, p1.x);
        out.y = ClampBetween(out.y, p0.y, p1.y);
        out.a = ClampBetween(out.a, p0.a, p1.a);
    }
    else
    {
        float t = d1 / (d1 + d0);
        if (t > 1.0f)
            t = 1.0f;
        else if (!(t >= 0.0f))
            t = 0.0f;
        float u = 1.0f - t;
        out.x = t * p0.x + u * p1.x;
        out.y = u * p1.y + t * p0.y;
        out.a = u * p1.a + t * p0.a;
        out.x = ClampBetween(out.x, p1.x, p0.x);
        out.y = ClampBetween(out.y, p1.y, p0.y);
        out.a = ClampBetween(out.a, p1.a, p0.a);
    }
}

// The integer level at or below the score, saturated (NaN: INT_MIN).
static int FloorToLevel(float s)
{
    if (!(s >= -2147483648.0f))
        return INT_MIN;
    if (!(2147483648.0f > s))
        return INT_MAX;
    return (int)floorf(s);
}

// 0x7FF4E15DA88 TriangleWaffler<PointXYA>::AddTriangle
// Sorts the vertices by level, then for each integer level from the lowest vertex's to the highest's sends the piece
// of the triangle between the level and the next one: a triangle, quad or pentagon depending on how many vertices lie
// below and above the band.
template <typename T>
HRESULT TriangleWaffler<T>::AddTriangle(const T &v0, const T &v1, const T &v2)
{
    T p0 = v0, p1 = v1, p2 = v2;
    float rgScores[3];
    rgScores[0] = (m_rB * p0.y + m_rA * p0.x) + m_rC;
    rgScores[1] = (m_rB * p1.y + m_rA * p1.x) + m_rC;
    rgScores[2] = (m_rB * p2.y + m_rA * p2.x) + m_rC;
    HRESULT hr = SortByScore(p0, p1, p2, rgScores[0], rgScores[1], rgScores[2]);
    UINT line = 0;
    if (FAILED(hr))
    {
        line = 235;
        goto Error;
    }

    int rgLevels[3];
    for (int i = 0; i < 3; i++)
        rgLevels[i] = FloorToLevel(rgScores[i]);
    if (rgLevels[2] == INT_MAX)
    {
        hr = MILERR_BADNUMBER;
        line = 257;
        goto Error;
    }

    {
        const float s0 = rgScores[0], s1 = rgScores[1], s2 = rgScores[2];
        for (int level = rgLevels[0]; level <= rgLevels[2]; level++)
        {
            int cBelow = 0, cAbove = 0;
            for (int i = 0; i < 3; i++)
            {
                cBelow += rgLevels[i] < level;
                cAbove += rgLevels[i] > level;
            }
            const float rLow = (float)level;
            T a, b, c, d;
            switch ((cBelow << 4) | cAbove)
            {
            case 0x00:  // the whole triangle
                hr = SendTriangle(p0, p1, p2);
                line = 298;
                break;
            case 0x01:  // p2 above
            {
                const float rHigh = (float)(level + 1);
                InterpolateAtLevel(s1, p1, s2, p2, rHigh, a);
                InterpolateAtLevel(s0, p0, s2, p2, rHigh, b);
                hr = SendQuad(p0, p1, a, b);
                line = 305;
                break;
            }
            case 0x02:  // p1 and p2 above
            {
                const float rHigh = (float)(level + 1);
                InterpolateAtLevel(s0, p0, s1, p1, rHigh, a);
                InterpolateAtLevel(s0, p0, s2, p2, rHigh, b);
                hr = SendTriangle(p0, a, b);
                line = 312;
                break;
            }
            case 0x10:  // p0 below
                InterpolateAtLevel(s0, p0, s1, p1, rLow, a);
                InterpolateAtLevel(s2, p2, s0, p0, rLow, b);
                hr = SendQuad(a, p1, p2, b);
                line = 320;
                break;
            case 0x11:  // p0 below, p2 above
            {
                const float rHigh = (float)(level + 1);
                InterpolateAtLevel(s0, p0, s1, p1, rLow, a);
                InterpolateAtLevel(s1, p1, s2, p2, rHigh, b);
                InterpolateAtLevel(s2, p2, s0, p0, rHigh, c);
                InterpolateAtLevel(s2, p2, s0, p0, rLow, d);
                hr = SendPent(a, p1, b, c, d);
                line = 329;
                break;
            }
            case 0x12:  // p0 below, p1 and p2 above
            {
                const float rHigh = (float)(level + 1);
                InterpolateAtLevel(s0, p0, s1, p1, rLow, a);
                InterpolateAtLevel(s0, p0, s2, p2, rLow, d);
                InterpolateAtLevel(s0, p0, s1, p1, rHigh, b);
                InterpolateAtLevel(s0, p0, s2, p2, rHigh, c);
                hr = SendQuad(a, b, c, d);
                line = 338;
                break;
            }
            case 0x20:  // p0 and p1 below
                InterpolateAtLevel(s1, p1, s2, p2, rLow, a);
                InterpolateAtLevel(s2, p2, s0, p0, rLow, b);
                hr = SendTriangle(a, p2, b);
                line = 345;
                break;
            case 0x21:  // p0 and p1 below, p2 above
            {
                const float rHigh = (float)(level + 1);
                InterpolateAtLevel(s1, p1, s2, p2, rLow, a);
                InterpolateAtLevel(s1, p1, s2, p2, rHigh, b);
                InterpolateAtLevel(s2, p2, s0, p0, rHigh, c);
                InterpolateAtLevel(s2, p2, s0, p0, rLow, d);
                hr = SendQuad(a, b, c, d);
                line = 354;
                break;
            }
            default:
                break;
            }
            if (FAILED(hr))
                goto Error;
        }
    }
    return hr;

Error:
    DoStackCapture(hr, line);
    return hr;
}

// 0x7FF4E15E234 TriangleWaffler<PointXYA>::SendTriangle
template <typename T>
HRESULT TriangleWaffler<T>::SendTriangle(const T &p0, const T &p1, const T &p2)
{
    HRESULT hr = m_pSink->AddTriangle(p0, p1, p2);
    if (FAILED(hr))
        DoStackCapture(hr, 415);
    return hr;
}

// 0x7FF4E15E264 TriangleWaffler<PointXYA>::SendQuad
// A fan from p0.
template <typename T>
HRESULT TriangleWaffler<T>::SendQuad(const T &p0, const T &p1, const T &p2, const T &p3)
{
    HRESULT hr = m_pSink->AddTriangle(p0, p1, p2);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 432);
        return hr;
    }
    hr = m_pSink->AddTriangle(p0, p2, p3);
    if (FAILED(hr))
        DoStackCapture(hr, 433);
    return hr;
}

// 0x7FF4E15E2DC TriangleWaffler<PointXYA>::SendPent
// A fan from p0.
template <typename T>
HRESULT TriangleWaffler<T>::SendPent(const T &p0, const T &p1, const T &p2, const T &p3, const T &p4)
{
    HRESULT hr = m_pSink->AddTriangle(p0, p1, p2);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 451);
        return hr;
    }
    hr = m_pSink->AddTriangle(p0, p2, p3);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 452);
        return hr;
    }
    hr = m_pSink->AddTriangle(p0, p3, p4);
    if (FAILED(hr))
        DoStackCapture(hr, 453);
    return hr;
}

template class TriangleWaffler<PointXYA>;
