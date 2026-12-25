#pragma once

// docs/CHwTexturedColorSourceBrush.md: a brush over a given texture source (made on the stack by the render targets
// for intermediate surfaces). The reference counts do nothing.

#include "CHwBrush.h"

class CHwTexturedColorSource;

class CHwTexturedColorSourceBrush : public CHwBrush
{
public:
    CHwTexturedColorSourceBrush(CD3DDeviceLevel1 *pDevice, CHwTexturedColorSource *pTexturedColorSource);
    DECLARE_PROCESS_HEAP_DELETE
    virtual ~CHwTexturedColorSourceBrush();                                 // +0x10

    // IMILRefCount (vtable 0x7FF4E17A6B8): folded bodies answering 1 and 0.
    ULONG AddRef() override { return 1; }
    ULONG Release() override { return 0; }

    // IHwPrimaryColorSource (vtable 0x7FF4E17E2B0)
    HRESULT SendOperations(CHwPipelineBuilder *pBuilder) override;

public:
    CHwTexturedColorSource *m_pTexturedColorSource;     // +0x18 not AddRef'd
};
static_assert(sizeof(CHwTexturedColorSourceBrush) == 0x20, "CHwTexturedColorSourceBrush layout");
