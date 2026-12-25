#pragma once

#include "CVisual.h"

class CWindowData;

// docs/CClientArea.md: the visual for a window's redirected client content. Its visual resource is the window's
// client node (TYPE_WINDOWNODE), wrapped from the handle dwmredir created, so it has no render data.
class CClientArea : public CVisual
{
public:
    static HRESULT Create(MIL_CHANNEL__ *const pChannel, UINT hClientNode, CClientArea **ppClientArea);
    static HRESULT Create(MIL_CHANNEL__ *const pChannel, CWindowData *pWindowData, CClientArea **ppClientArea);

    HRESULT UpdateRenderData() override;
    HRESULT CloneVisualTree(CVisual **ppClone) override;

    HRESULT SetMaximizedClipMargins(const MARGINS *pMargins);

protected:
    CClientArea();
    ~CClientArea() override;

    virtual HRESULT Initialize(MIL_CHANNEL__ *const pChannel, UINT hClientNode);    // 19

    template <typename T, typename... Args> friend T *HeapNew(Args... args);

public:
    CWindowData *m_pWindowData;     // +0xE0 not referenced
};
static_assert(offsetof(CClientArea, m_pWindowData) == 0xE0, "CClientArea layout");
static_assert(sizeof(CClientArea) == 0xE8, "CClientArea layout");
