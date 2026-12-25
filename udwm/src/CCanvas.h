#pragma once

#include "CVisual.h"

// docs/CCanvas.md: a visual whose layout pass also re-lays out every child.
class CCanvas : public CVisual
{
public:
    static HRESULT Create(MIL_CHANNEL__ *const pChannel, CCanvas **ppCanvas);

    HRESULT UpdateLayout() override;
    HRESULT CloneVisualTree(CVisual **ppClone) override;

protected:
    CCanvas();
    ~CCanvas() override;

    HRESULT Initialize(MIL_CHANNEL__ *const pChannel) override;

    template <typename T, typename... Args> friend T *HeapNew(Args... args);
};
static_assert(sizeof(CCanvas) == 0xE0, "CCanvas layout");
