#pragma once

// docs/CMilPrimitiveColorDuce.md: OpenDWM's primitive colour (type 0x4F14, command 0x4F33), 10240's CPrimitiveColor: a
// colour a primitive group's primitives multiply theirs by (PRIMITIVEGROUP_ADDCOLORRESOURCES), which animations drive.
// Not in the original.

#include "CMilSlaveResource.h"

class CMilPrimitiveColorDuce : public CMilSlaveResource
{
public:
    // 10240's (CResourceFactory::Create 0x180068F74, a cleared object): transparent black.
    explicit CMilPrimitiveColorDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessSetValue(CMilSlaveHandleTable *pTable, const MILCMD_PRIMITIVECOLOR_SETVALUE *pCmd);
    // An animation's value (MilAnimatedProperty::PrimitiveColorR..A).
    HRESULT SetProperty(UINT property, float value);

    const D3DCOLORVALUE &GetColor() const { return m_color; }

    D3DCOLORVALUE m_color;      // a D2D colour: sRGB, not premultiplied
};
