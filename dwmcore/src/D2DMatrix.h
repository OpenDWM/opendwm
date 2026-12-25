#pragma once

// docs/D2DMatrix.md: the 4x4 float matrix every dwmcore matrix type shares. Row vectors (p' = p * M), row-major storage,
// translation in row 3 (M[12], M[13], M[14]).

#include "dwmcore.h"

struct D2DMatrix
{
    D2DMatrix() {}
    D2DMatrix(float m11, float m12, float m13, float m14, float m21, float m22, float m23, float m24, float m31,
              float m32, float m33, float m34, float m41, float m42, float m43, float m44);

    float m[16];
};
static_assert(sizeof(D2DMatrix) == 0x40, "D2DMatrix layout");
