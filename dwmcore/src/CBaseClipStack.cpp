// docs/CBaseClipStack.md

#include "CBaseClipStack.h"

// 0x7FF4E14A030 CBaseClipStack::`scalar deleting destructor' (the vtable of CClipStack<PageInPixels>)

// 0x7FF4E0B6478 CBaseClipStack::Clear
void CBaseClipStack::Clear()
{
    m_stack.Clear();
}

// 0x7FF4E0B8330 CBaseClipStack::Top
void CBaseClipStack::Top(CMilRectF *pRect)
{
    if (m_stack.IsEmpty())
        *pRect = CMilRectF::sc_rcInfinite;
    else
        m_stack.Top(pRect);
}

// 0x7FF4E0BE790 CBaseClipStack::Push
// Pushes rc intersected with the current clip.
HRESULT CBaseClipStack::Push(const MilRectF &rc)
{
    CMilRectF rcClip;
    Top(&rcClip);
    CMilRectF rcNew(rc);
    rcClip.Intersect(rcNew);
    HRESULT hr = m_stack.Push(rcClip);
    if (FAILED(hr))
        DoStackCapture(hr, 64);
    return hr;
}

// 0x7FF4E0BE8D8 CBaseClipStack::Pop
void CBaseClipStack::Pop()
{
    m_stack.Pop();
}

// 0x7FF4E11D6C4 CBaseClipStack::PushExact
// Pushes rc as the clip, without intersecting it with the current one.
HRESULT CBaseClipStack::PushExact(const MilRectF &rc)
{
    CMilRectF rcNew(rc);
    return m_stack.Push(rcNew);
}
