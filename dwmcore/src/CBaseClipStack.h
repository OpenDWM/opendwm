#pragma once

// docs/CBaseClipStack.md: the clip stack of the render pass. Each entry is the intersection of the rectangles pushed so
// far; an empty stack means no clip (the infinite rectangle). CClipStack<Space> tags it with its coordinate space and
// owns the vtable (0x7FF4E17EDE8 for PageInPixels: the deleting destructor only).

#include "CWatermarkStack.h"
#include "TMilRect.h"

class CBaseClipStack
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    virtual ~CBaseClipStack() {}

    void Clear();
    void Pop();

public:
    HRESULT Push(const MilRectF &rc);
    HRESULT PushExact(const MilRectF &rc);
    void Top(CMilRectF *pRect);

    CWatermarkStack<CMilRectF, 8, 2, 8> m_stack;   // +0x08
};
static_assert(sizeof(CBaseClipStack) == 0x28, "CBaseClipStack layout");

template <typename Space>
class CClipStack : public CBaseClipStack
{
public:
    HRESULT Push(const CRectF<Space> &rc) { return CBaseClipStack::Push(rc); }
    HRESULT PushExact(const CRectF<Space> &rc) { return CBaseClipStack::PushExact(rc); }
    void Top(CRectF<Space> *pRect) { CBaseClipStack::Top(pRect); }
};
