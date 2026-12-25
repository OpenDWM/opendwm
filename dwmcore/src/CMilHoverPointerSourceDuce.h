#pragma once

// docs/CMilInteractionDuce.md: where the pointer hovers over an interaction's visual (type 0x4F50), 19041's
// CHoverPointerSource (79). XAML makes one for ElementCompositionPreview.GetPointerPositionPropertySet and for its Reveal
// light, whose expressions read its Point. The Master Input Thread finds the point (platform/DragRegions.h, HitTestHover)
// and puts it into the HoverPoint both threads share. Not in the original.

#include "CMilExpressionValue.h"
#include "CMilSlaveResource.h"

class CComposition;

class HoverPoint
{
public:
    explicit HoverPoint(CComposition *pComposition);
    void AddRef() { InterlockedIncrement(&m_cRef); }
    void Release();

    void Close();                           // the source goes: it wakes nobody
    void Set(float x, float y);             // any thread; a new point asks for a composition pass
    void Get(float *pPoint);

private:
    ~HoverPoint() {}

    volatile LONG m_cRef;
    SRWLOCK m_lock;
    CComposition *m_pComposition;           // no reference; Close clears it
    float m_rgPoint[2];                     // in the visual's space
};

class CMilHoverPointerSourceDuce : public CMilSlaveResource
{
public:
    explicit CMilHoverPointerSourceDuce(CComposition *pComposition);
    ~CMilHoverPointerSourceDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    // MilProperties: CHoverPointerSource::GetProperty (0x1800D3180).
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;

    HoverPoint *GetPoint() const { return m_pPoint; }       // nullptr: no memory

private:
    HoverPoint *m_pPoint;                   // a reference
};
