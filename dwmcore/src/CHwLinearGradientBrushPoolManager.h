#pragma once

// docs/CHwLinearGradientBrushPoolManager.md: the pool of linear-gradient brushes (CHwBrushPool's second pool).

#include "CHwBrushPoolManager.h"

class CHwLinearGradientBrushPoolManager : public CHwBrushPoolManager
{
public:
    explicit CHwLinearGradientBrushPoolManager(CD3DDeviceLevel1 *pDevice) : CHwBrushPoolManager(pDevice) {}

protected:
    // Vtable 0x7FF4E17F9B8.
    HRESULT CreateHwBrush(CMILBrush *pBrush, const CHwBrushContext &context, CHwBrush **const ppHwBrush) override;
};
static_assert(sizeof(CHwLinearGradientBrushPoolManager) == 0x60, "CHwLinearGradientBrushPoolManager layout");
