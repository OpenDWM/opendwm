#pragma once

// docs/CMilTranslateTransform3DDuce.md: OpenDWM's 3D translation (type 0x4F00, command 0x4F03), 10240's
// CTranslateTransform3D. A 3D transform (0x0E), as Windows 7's matrix transform is. Not in the original.

#include "CMilTransform3DDuce.h"

struct CMilExpressionValue;

class CMilTranslateTransform3DDuce : public CMilTransform3DDuce
{
public:
    explicit CMilTranslateTransform3DDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    HRESULT GetRealization(CMILMatrix *pMatrix) override;
    HRESULT Append(CMILMatrix *pMatrix) override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_TRANSLATETRANSFORM3D *pCmd);
    // An animation's value (MilAnimatedProperty: x, y or z).
    HRESULT SetProperty(UINT property, float value);
    // An expression's read (docs/MilProperties.md): the same properties.
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue);

private:
    double *Field(UINT property);

public:

    double m_x;         // 0 by default, as 10240's (CResourceFactory::Create 0x180068F74)
    double m_y;
    double m_z;
};
