#pragma once

// docs/CHwSolidBrush.md: the device's one solid-colour brush (CHwBrushPool), recoloured for each solid primitive. It is
// its own constant colour source; the reference counts do nothing (the pool owns it).

#include "CHwBrush.h"
#include "CHwConstantColorSource.h"

class CHwSolidBrush : public CHwBrush, public CHwConstantMilColorFColorSource
{
public:
    explicit CHwSolidBrush(CD3DDeviceLevel1 *pDevice);
    ~CHwSolidBrush() override {}

    // IMILRefCount (vtable 0x7FF4E179DE0) and the colour source's CMILRefCountBase slots (vtable 0x7FF4E179920,
    // adjustor thunks): AddRef answers 1, Release 0 (folded bodies 0x7FF4E0B44B4, 0x7FF4E0B44A8).
    ULONG AddRef() override { return 1; }
    ULONG Release() override { return 0; }

    // IHwPrimaryColorSource (vtable 0x7FF4E17EE60)
    HRESULT SendOperations(CHwPipelineBuilder *pBuilder) override;

    void SetColor(const D3DCOLORVALUE &color);
};
static_assert(sizeof(CHwSolidBrush) == 0x50, "CHwSolidBrush layout");
