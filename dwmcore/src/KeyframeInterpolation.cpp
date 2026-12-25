// docs/KeyframeInterpolation.md (OpenDWM; 19041's KeyframeInterpolation classes)

#include "KeyframeInterpolation.h"

#include <float.h>
#include <math.h>
#include <string.h>

namespace
{
namespace I = MilKeyframeInterpolation;

const double c_pi = 3.14159265358979323846;

double Clamp01(double x)
{
    return x < 0.0 ? 0.0 : x > 1.0 ? 1.0 : x;
}

float FiniteOr(float value, float other)
{
    return _finite(value) ? value : other;
}

// 10240's Math::IsWithinDelta (0x180157D9C).
bool IsWithinDelta(double value, double delta)
{
    return value >= -delta && delta >= value;
}

// 10240's CubicBezierInterpolation::EvaluateCurve (0x180157C30): the curve's coordinate at t, from the control points'
// coordinates a and b (the end points' are 0 and 1).
double EvaluateCurve(double t, double a, double b)
{
    double u = 1.0 - t;
    return u * 3.0 * (t * t) * b + u * u * 3.0 * t * a + t * (t * t);
}

// 10240's CubicBezierInterpolation::EvaluateCurveDerivative (0x180157CF0).
double EvaluateCurveDerivative(double t, double a, double b)
{
    double u = 1.0 - t;
    return u * 6.0 * t * (b - a) + u * u * 3.0 * a + (1.0 - b) * (t * t * 3.0);
}

// 10240's CubicBezierInterpolation::Compute (0x1801579D0): t for x by Newton's method (at most 30 steps, until the
// slope or the step is within 1e-6), then y at t.
double CubicBezierY(double x, const float *rgBezier)
{
    double t = x;
    double x1 = rgBezier[0];
    double y1 = rgBezier[1];
    double x2 = rgBezier[2];
    double y2 = rgBezier[3];
    for (UINT i = 0; i < 30; ++i)
    {
        double slope = EvaluateCurveDerivative(t, x1, x2);
        if (IsWithinDelta(slope, 0.000001))
            break;
        double next = t - (EvaluateCurve(t, x1, x2) - x) / slope;
        double step = t - next;
        t = next;
        if (IsWithinDelta(step, 0.000001))
            break;
    }
    return EvaluateCurve(t, y1, y2);
}

// 19041's StepInterpolation::Create (0x1800A9E18) and Compute (0x180029710): {steps, first step, last step, flags (1:
// the first step is a single frame, 2: the last one)}.
double Step(float progress, const float *rg)
{
    const int cSteps = rg[0] >= 1.0f ? static_cast<int>(rg[0]) : 1;
    int first = static_cast<int>(rg[1]);
    first = first < 0 ? 0 : first > cSteps ? cSteps : first;
    int last = static_cast<int>(rg[2]);
    last = last < first ? first : last > cSteps ? cSteps : last;
    const UINT flags = static_cast<UINT>(static_cast<int>(rg[3]));
    bool fFirstSingle = (flags & 1) != 0;
    bool fLastSingle = (flags & 2) != 0;
    if (last == first)
        fFirstSingle = fLastSingle = false;
    else if (last - first == 1 && fFirstSingle && fLastSingle)
        fLastSingle = false;
    if (fFirstSingle)
        ++first;
    if (fLastSingle)
        --last;

    int step = static_cast<int>(floorf(progress * static_cast<float>(last - first + 1)));
    if (progress == 1.0f)
        --step;
    step += first;
    if (progress == 0.0f && fFirstSingle)
        --step;
    if (progress == 1.0f && fLastSingle)
        ++step;
    return static_cast<double>(step) / cSteps;
}

// The EvaluateCurve of 19041's Xaml*Interpolation: XAML's easing functions, easing in. rg[0] is the easing mode, the
// others the function's own.
double XamlEaseIn(UINT interpolation, const float *rg, double x)
{
    switch (interpolation)
    {
    case I::XamlBack:                   // 0x180206800: {mode, amplitude}
    {
        const float amplitude = FiniteOr(rg[1], 0.0f);
        return x * x * x - sin(x * c_pi) * ((amplitude < 0.0f ? 0.0f : amplitude) * x);
    }
    case I::XamlBounce:                 // 0x180206880: {mode, bounces, bounciness}
    {
        const double bounces = rg[1] > 0.0f ? static_cast<int>(rg[1]) : 0;
        const float bounciness = FiniteOr(rg[2], 1.0f);
        const double b = bounciness < 1.01f ? 1.01f : bounciness;
        const double power = pow(b, bounces);
        const double total = (1.0 - power) / (1.0 - b) + power * 0.5;
        const double bounce = floor(log(1.0 - total * x * (1.0 - b)) / log(b));
        const double scale = (1.0 - b) * total;
        const double start = (1.0 - pow(b, bounce)) / scale;
        const double radius = ((1.0 - pow(b, bounce + 1.0)) / scale - start) * 0.5;
        const double middle = x - (start + radius);
        return -(middle - radius) * (middle + radius) / (pow(b, bounces - bounce) * radius * radius);
    }
    case I::XamlCircle:                 // 0x1800E2B80
        return 1.0 - sqrt(1.0 - x * x);
    case I::XamlElastic:                // 0x180206A10: {mode, oscillations, springiness}
    {
        const double oscillations = rg[1] > 0.0f ? static_cast<int>(rg[1]) : 0;
        const double springiness = FiniteOr(rg[2], 0.0f);
        const double growth =
            fabs(springiness) >= FLT_EPSILON ? (exp(springiness * x) - 1.0) / (exp(springiness) - 1.0) : x;
        return sin((oscillations * 2.0 * c_pi + c_pi * 0.5) * x) * growth;
    }
    case I::XamlExponential:            // 0x180004910: {mode, exponent}
    {
        const double exponent = FiniteOr(rg[1], 0.0f);
        return fabs(exponent) >= FLT_EPSILON ? (exp(exponent * x) - 1.0) / (exp(exponent) - 1.0) : x;
    }
    case I::XamlPower:                  // 0x1800E2BC0: {mode, power}
        return pow(x, static_cast<double>(FiniteOr(rg[1], 0.0f)));
    default:                            // XamlSine 0x180206AD0
        return 1.0 - sin((1.0 - x) * c_pi * 0.5);
    }
}

void Lerp(double p, const double *pA, const double *pB, double *pOut)
{
    for (UINT i = 0; i < 4; ++i)
        pOut[i] = pA[i] * (1.0 - p) + pB[i] * p;
}

// 19041's KeyframeInterpolation::InterpolateHsl (0x180206B18): the hue the short way round.
void LerpHsl(double p, const double *pA, const double *pB, double *pOut)
{
    double rgA[4], rgB[4], rg[4];
    KeyframeInterpolation::ToHsl(pA, rgA);
    KeyframeInterpolation::ToHsl(pB, rgB);
    rgA[3] = pA[3];
    rgB[3] = pB[3];
    if (fabs(rgA[0] - rgB[0]) >= c_pi)
        (rgA[0] <= rgB[0] ? rgA[0] : rgB[0]) += 2.0 * c_pi;
    Lerp(p, rgA, rgB, rg);
    double hue = fmod(rg[0], 2.0 * c_pi);
    if (hue < 0.0)                      // BUG FIX: an easing below 0 can give 19041 a negative hue
        hue += 2.0 * c_pi;
    KeyframeInterpolation::FromHsl(hue, rg[1], rg[2], pOut);
    pOut[3] = rg[3];
}

// Direct2D's Convert_D2D1_COLOR_F_sRGB_To_D2D1_COLOR_F_scRGB and back.
void ToLinear(const double *pIn, double *pOut)
{
    for (UINT i = 0; i < 3; ++i)
    {
        const double c = Clamp01(pIn[i]);
        pOut[i] = c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
    }
    pOut[3] = pIn[3];
}

void FromLinear(double *p)
{
    for (UINT i = 0; i < 3; ++i)
    {
        const double c = Clamp01(p[i]);
        p[i] = c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1.0 / 2.4) - 0.055;
    }
}

// 19041's KeyframeInterpolation::InterpolateSpherical (0x180206D04) of quaternions: the short way round.
void Slerp(double p, const double *pA, const double *pB, double *pOut)
{
    double dot = pA[0] * pB[0] + pA[1] * pB[1] + pA[2] * pB[2] + pA[3] * pB[3];
    dot = dot < -1.0 ? -1.0 : dot > 1.0 ? 1.0 : dot;
    const double sign = dot >= 0.0 ? 1.0 : -1.0;
    // BUG FIX: 19041 takes the angle of the long way with the short way's sign, which turns it off the short way.
    const double angle = acos(dot * sign);
    if (angle < FLT_EPSILON)
    {
        Lerp(p, pA, pB, pOut);
        return;
    }
    const double a = sin((1.0 - p) * angle) / sin(angle) * sign;
    const double b = sin(p * angle) / sin(angle);
    for (UINT i = 0; i < 4; ++i)
        pOut[i] = pA[i] * a + pB[i] * b;
}
}

// 19041's ColorSpaceHelpers::Color_HSLAfromRGBA (0x180004704): the hue in radians.
void KeyframeInterpolation::ToHsl(const double *pRgb, double *pHsl)
{
    const double r = pRgb[0], g = pRgb[1], b = pRgb[2];
    const double most = r > g ? (r > b ? r : b) : (g > b ? g : b);
    const double least = r < g ? (r < b ? r : b) : (g < b ? g : b);
    const double range = most - least;
    pHsl[0] = 0.0;
    pHsl[1] = 0.0;
    pHsl[2] = (most + least) * 0.5;
    if (range == 0.0)
        return;
    double hue = most == r ? fmod((g - b) / range, 6.0) : most == g ? (b - r) / range + 2.0 : (r - g) / range + 4.0;
    hue *= c_pi / 3.0;
    pHsl[0] = hue < 0.0 ? hue + 2.0 * c_pi : hue;
    pHsl[1] = range / (1.0 - fabs(most + least - 1.0));
}

// 19041's ColorSpaceHelpers::Color_RGBAfromHSLA (0x1800047B8).
void KeyframeInterpolation::FromHsl(double hue, double saturation, double lightness, double *pRgb)
{
    const double range = (1.0 - fabs(2.0 * lightness - 1.0)) * saturation;
    const double least = lightness - range * 0.5;
    const double sixth = hue / (c_pi / 3.0);
    const double most = least + range;
    const double middle = (1.0 - fabs(fmod(sixth, 2.0) - 1.0)) * range + least;
    const double rgb[6][3] = {{most, middle, least}, {middle, most, least}, {least, most, middle},
                              {least, middle, most}, {middle, least, most}, {most, least, middle}};
    const UINT i = sixth < 1.0 ? 0 : sixth < 2.0 ? 1 : sixth < 3.0 ? 2 : sixth < 4.0 ? 3 : sixth < 5.0 ? 4 : 5;
    for (UINT j = 0; j < 3; ++j)
        pRgb[j] = rgb[i][j] < 0.0 ? 0.0 : rgb[i][j];
}

bool KeyframeInterpolation::IsValid(UINT interpolation)
{
    return interpolation <= I::Step || (interpolation >= I::XamlBack && interpolation <= I::XamlSine);
}

double KeyframeInterpolation::Ease(UINT interpolation, const float *rgParameters, float progress)
{
    if (interpolation == I::Linear)
        return progress;
    if (interpolation == I::CubicBezier)
        return CubicBezierY(progress, rgParameters);
    if (interpolation == I::Step)
        return Step(progress, rgParameters);

    // 19041's XamlInterpolation::Compute (0x180029400), by the easing mode: in (and any other), out, in and out.
    const double x = progress;
    const int mode = static_cast<int>(rgParameters[0]);
    if (mode == 1)
        return 1.0 - XamlEaseIn(interpolation, rgParameters, 1.0 - x);
    if (mode == 2)
        return x < 0.5 ? XamlEaseIn(interpolation, rgParameters, x * 2.0) * 0.5
                       : (1.0 - XamlEaseIn(interpolation, rgParameters, (1.0 - x) * 2.0)) * 0.5 + 0.5;
    return XamlEaseIn(interpolation, rgParameters, x);
}

// 10240's Interpolation::LinearCombine (0x180157DC4), 19041's KeyframeInterpolation::Interpolate (0x1800297A8). As both
// do, with the progress as a float.
void KeyframeInterpolation::Combine(UINT space, double progress, const double *pA, const double *pB, double *pOut)
{
    const float p = static_cast<float>(progress);
    switch (space)
    {
    case Spherical:
        Slerp(p, pA, pB, pOut);
        break;
    case Hsl:
        LerpHsl(p, pA, pB, pOut);
        break;
    case HslLinear:
    case RgbLinear:
    {
        double rgA[4], rgB[4];
        ToLinear(pA, rgA);
        ToLinear(pB, rgB);
        if (space == HslLinear)
            LerpHsl(p, rgA, rgB, pOut);
        else
            Lerp(Clamp01(p), rgA, rgB, pOut);
        FromLinear(pOut);
        break;
    }
    case Discrete:
        memcpy(pOut, p < 1.0f ? pA : pB, 4 * sizeof(double));
        break;
    case Path:
        pOut[0] = pA[0];
        pOut[1] = pB[0];
        pOut[2] = p;
        pOut[3] = 0.0;
        break;
    default:
        for (UINT i = 0; i < 4; ++i)
            pOut[i] = pA[i] * static_cast<double>(1.0f - p) + pB[i] * static_cast<double>(p);
        break;
    }
}
