#pragma once

#include "CResource.h"

// docs/ResourceHelper.md: create-or-update helpers for geometry and double resources on the desktop
// manager's channel. *ppResource is the caller's slot: created when empty, updated in place otherwise.
class ResourceHelper
{
public:
    static HRESULT CreateGeometryFromHRGN(HRGN hrgn, CResource **ppGeometry);
    static HRESULT CreateRectangleGeometry(int x, int y, int width, int height, CResource **ppGeometry);
    static HRESULT CreateCombinedGeometry(const CResource *pGeometry1, const CResource *pGeometry2,
                                          MilCombineMode::Enum mode, CResource **ppGeometry);
    static HRESULT CreateOrUpdateDouble(double value, CResource **ppDouble);
};
