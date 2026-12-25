#pragma once

// docs/TMilSlaveValue.md: a resource that holds one value (a double, colour, point, rect, size, 3x2 matrix or colour
// transform), set by its update command. Other resources take such a resource in place of a constant and read it
// with GetCurrentValue.

#include "CMilSlaveResource.h"

template <typename T, typename CMD, int N>
class TMilSlaveValue : public CMilSlaveResource
{
public:
    // Constructors: 0x7FF4E0DCB58 (double), 0x7FF4E0E247C (colour), 0x7FF4E14A808 (point), 0x7FF4E0E5C00 (rect),
    // 0x7FF4E0E6BC0 (size), 0x7FF4E14A850 (matrix), 0x7FF4E14A8B0 (colour transform). The factory allocates without
    // zeroing; the value starts at 0.
    explicit TMilSlaveValue(CComposition *pComposition)
    {
        UNREFERENCED_PARAMETER(pComposition);
        memset(&m_value, 0, sizeof(m_value));
    }

    // IsOfType: 0x7FF4E0B564C, 0x7FF4E0B565C, 0x7FF4E14A95C, 0x7FF4E0E3328, 0x7FF4E0E5F60, 0x7FF4E14A74C, 0x7FF4E14A75C.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override { return type == N; }

    // ProcessUpdate: 0x7FF4E0DB580 (double), 0x7FF4E0DB610 (point; also the colour and size instances, folded),
    // 0x7FF4E0E3384 (rect), 0x7FF4E147FB4 (matrix), 0x7FF4E147FE8 (colour transform).
    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const CMD *pCmd)
    {
        UNREFERENCED_PARAMETER(pTable);
        memcpy(&m_value, &pCmd->value, sizeof(m_value));
        NotifyOnChanged(NotificationEventArgs::None);
        return S_OK;
    }

    T m_value;      // +0x20
};

typedef TMilSlaveValue<double, MILCMD_DOUBLERESOURCE, TYPE_DOUBLERESOURCE> CMilSlaveDouble;
typedef TMilSlaveValue<D3DCOLORVALUE, MILCMD_COLORRESOURCE, TYPE_COLORRESOURCE> CMilSlaveColor;
typedef TMilSlaveValue<MilPoint2D, MILCMD_POINTRESOURCE, TYPE_POINTRESOURCE> CMilSlavePoint;
typedef TMilSlaveValue<MilPointAndSizeD, MILCMD_RECTRESOURCE, TYPE_RECTRESOURCE> CMilSlaveRect;
typedef TMilSlaveValue<MilSizeD, MILCMD_SIZERESOURCE, TYPE_SIZERESOURCE> CMilSlaveSize;
typedef TMilSlaveValue<_MilMatrix3x2D, MILCMD_MATRIXRESOURCE, TYPE_MATRIXRESOURCE> CMilSlaveMatrix;
typedef TMilSlaveValue<MilColorTransform, MILCMD_COLORTRANSFORMRESOURCE, TYPE_COLORTRANSFORMRESOURCE>
    CMilSlaveColorTransform;

static_assert(offsetof(CMilSlaveDouble, m_value) == 0x20 && sizeof(CMilSlaveDouble) == 40, "TMilSlaveValue layout");
static_assert(sizeof(CMilSlaveColor) == 48 && sizeof(CMilSlavePoint) == 48 && sizeof(CMilSlaveSize) == 48,
              "TMilSlaveValue layout");
static_assert(sizeof(CMilSlaveRect) == 64 && sizeof(CMilSlaveMatrix) == 80, "TMilSlaveValue layout");
static_assert(sizeof(CMilSlaveColorTransform) == 136, "TMilSlaveValue layout");

// GetCurrentValue / GetTypeSpecificResource instances (Globals.md section 6.1).
inline HRESULT GetDoubleCurrentValue(const double *pDefault, CMilSlaveResource *pResource, double *pOut)
{
    return GetCurrentValue<double, CMilSlaveDouble>(pDefault, pResource, TYPE_DOUBLERESOURCE, pOut);
}
inline HRESULT GetColorCurrentValue(const D3DCOLORVALUE *pDefault, CMilSlaveResource *pResource, D3DCOLORVALUE *pOut)
{
    return GetCurrentValue<D3DCOLORVALUE, CMilSlaveColor>(pDefault, pResource, TYPE_COLORRESOURCE, pOut);
}
inline HRESULT GetRectCurrentValue(const MilPointAndSizeD *pDefault, CMilSlaveResource *pResource,
                                   MilPointAndSizeD *pOut)
{
    return GetCurrentValue<MilPointAndSizeD, CMilSlaveRect>(pDefault, pResource, TYPE_RECTRESOURCE, pOut);
}
inline HRESULT GetSizeCurrentValue(const MilSizeD *pDefault, CMilSlaveResource *pResource, MilSizeD *pOut)
{
    return GetCurrentValue<MilSizeD, CMilSlaveSize>(pDefault, pResource, TYPE_SIZERESOURCE, pOut);
}

// 0x7FF4E11C0DC GetRectangleCurrentValue
HRESULT GetRectangleCurrentValue(const MilPointAndSizeD *pDefault, CMilSlaveResource *pResource,
                                 MilPointAndSizeF *pOut);
