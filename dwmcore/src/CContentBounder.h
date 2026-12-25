#pragma once

// docs/CContentBounder.md: measures render data by drawing it into a CSwRenderTargetGetBounds through a drawing context of
// its own. Both are made on the first measurement.

#include "dwmcore.h"
#include "TMilRect.h"
#include "WPF.h"

class CComposition;
class CDrawingContext;
class CMilSlaveResource;
class CSwRenderTargetGetBounds;

class CContentBounder
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT Create(CComposition *pComposition, CContentBounder **ppBounder);
    ~CContentBounder();

    HRESULT GetContentBounds(CMilSlaveResource *pContent, CMilRectF *prcBounds, bool *pfHasBlur);

private:
    explicit CContentBounder(CComposition *pComposition);
    HRESULT Initialize(CComposition *pComposition);

public:
    CSwRenderTargetGetBounds *m_pBoundsTarget;      // +0x00
    CDrawingContext *m_pDrawingContext;             // +0x08
    CComposition *m_pComposition;                   // +0x10
};
static_assert(sizeof(CContentBounder) == 24, "CContentBounder layout");
