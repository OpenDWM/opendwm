#pragma once

// docs/CHwBitmapBrush.md: the device's one bitmap brush (CHwBrushPool): the bitmap colour source derived for the
// primitive's bitmap brush and context. Release drops that source (after the primitive).

#include "CHwBrush.h"

class CHwTexturedColorSource;
class CHwBrushContext;
class CMILBrush;

class CHwBitmapBrush : public CHwBrush
{
public:
    explicit CHwBitmapBrush(CD3DDeviceLevel1 *pDevice);
    DECLARE_PROCESS_HEAP_DELETE
    virtual ~CHwBitmapBrush();                                              // +0x10

    // IMILRefCount (vtable 0x7FF4E17A898): AddRef answers 1 (folded 0x7FF4E0B44B4).
    ULONG AddRef() override { return 1; }
    ULONG Release() override;

    // IHwPrimaryColorSource (vtable 0x7FF4E17B108)
    HRESULT SendOperations(CHwPipelineBuilder *pBuilder) override;

    HRESULT SetBrushAndContext(CMILBrush *pBrush, const CHwBrushContext &context);

public:
    CHwTexturedColorSource *m_pTexturedColorSource;     // +0x18 the primitive's source
};
static_assert(sizeof(CHwBitmapBrush) == 0x20, "CHwBitmapBrush layout");
