#pragma once

// docs/KeyframeInterpolation.md: OpenDWM's keyframe interpolations (CMilKeyframeSequence): the easing of the progress
// from one keyframe to the next, and the values' combination by it, 19041's KeyframeInterpolation and its classes (the
// first two easings are 10240's Interpolation too). Not in the original.

#include "milcore.h"

namespace KeyframeInterpolation
{
// 19041's KeyframeAnimationCoordinateSpace: how two values are combined.
enum Space : UINT
{
    Linear = 0,
    Spherical = 1,                      // a quaternion
    Hsl = 2,                            // a colour
    HslLinear = 3,                      // a colour, in linear light
    // 4 is a colour in RGB, which is Linear
    RgbLinear = 5,
    Discrete = 6,                       // a boolean: the first until the end
    Path = 7,                           // OpenDWM's: {the first path's index, the second's, the progress}
};

bool IsValid(UINT interpolation);       // a MilKeyframeInterpolation
// The eased progress, from the interpolation's parameters as the keyframe has them.
double Ease(UINT interpolation, const float *rgParameters, float progress);
void Combine(UINT space, double progress, const double *pA, const double *pB, double *pOut);

// A colour's {hue in radians, saturation, lightness} and back; the alpha is left alone.
void ToHsl(const double *pRgb, double *pHsl);
void FromHsl(double hue, double saturation, double lightness, double *pRgb);
}
