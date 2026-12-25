#pragma once

// docs/CHwBrushPool.md: the HW brushes of a device (CHwSurfaceRenderTargetSharedData +0x08): one solid brush and one
// bitmap brush reused for every primitive, and a pool of linear-gradient brushes.

#include "dwmcore.h"

class CD3DDeviceLevel1;
class CHwBitmapBrush;
class CHwBrush;
class CHwBrushContext;
class CHwBrushPoolManager;
class CHwSolidBrush;
class CMILBrush;

class CHwBrushPool
{
public:
    CHwBrushPool();
    ~CHwBrushPool();

    HRESULT Init(CD3DDeviceLevel1 *pDevice);
    HRESULT GetHwBrush(CMILBrush *pBrush, const CHwBrushContext &context, CHwBrush **const ppHwBrush);

public:
    CHwSolidBrush *m_pSolidBrush;                   // +0x00
    CHwBrushPoolManager *m_pLinearGradientPool;     // +0x08 a CHwLinearGradientBrushPoolManager
    CHwBitmapBrush *m_pBitmapBrush;                 // +0x10
};
static_assert(sizeof(CHwBrushPool) == 0x18, "CHwBrushPool layout");
