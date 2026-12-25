#pragma once

#include "CVisual.h"
#include "CResource.h"

// Sets CDesktopManager's animation clock (seconds).
void SetGlobalTime(double t);

// A visual with a settable size, for instructions that read the visual's bounds.
class TestVisual : public CVisual
{
public:
    void SetSize(int cx, int cy)
    {
        m_size.cx = cx;
        m_size.cy = cy;
    }

    void SetResource(CResource *pResource) { m_pVisualRes = pResource; }
};
