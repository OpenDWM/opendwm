#pragma once

// docs/CHwBrush.md: the base of the HW brushes: a primary colour source (it sends its colour source to the pipeline
// builder) with a reference count the brush pools manage. Vtable {for IMILRefCount} 0x7FF4E17FDD0 (both slots pure).

#include "CHwPipelineBuilder.h"

class CD3DDeviceLevel1;

// The reference count of the HW brushes (no destructor slot: the brushes are owned by their pools).
class IMILRefCount
{
public:
    virtual ULONG AddRef() = 0;     // +0x00
    virtual ULONG Release() = 0;    // +0x08
};

class CHwBrush : public IMILRefCount, public IHwPrimaryColorSource
{
public:
    IHwPrimaryColorSource *GetPrimaryColorSource() { return static_cast<IHwPrimaryColorSource *>(this); }

protected:
    explicit CHwBrush(CD3DDeviceLevel1 *pDevice) : m_pDevice(pDevice) {}

public:
    CD3DDeviceLevel1 *m_pDevice;    // +0x10
};
static_assert(sizeof(CHwBrush) == 0x18, "CHwBrush layout");
