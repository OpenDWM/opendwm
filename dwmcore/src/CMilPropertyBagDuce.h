#pragma once

// docs/CMilPropertyBagDuce.md: OpenDWM's property bag (type 0x4F24, commands 0x4F49-0x4F4E), 10240's CPropertyBag and
// its base CPropertyBagBase: typed values (CMilExpressionValue) an application adds and changes by id, which animations
// set and expressions read. Not in the original.

#include "CMilSlaveResource.h"
#include "CMilExpressionValue.h"
#include "DynArray.h"

class CMilPropertyBagDuce : public CMilSlaveResource
{
public:
    explicit CMilPropertyBagDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    // The six PROPERTYBAG_SET*PROPERTY commands; the value's type is the opcode's.
    HRESULT ProcessSetProperty(CMilSlaveHandleTable *pTable, const MILCMD_PROPERTYBAG_SETPROPERTY *pCmd);

    // A value added (MilPropertyBagUpdate::Add) or changed (Change).
    HRESULT UpdatePropertyValue(UINT update, UINT property, UINT valueType, const float *pValue);
    // A bound animation's value (MilProperties::Set): a change.
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    // An expression's read (MilProperties::Get).
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;

    struct Entry
    {
        UINT property;
        CMilExpressionValue value;
    };

private:
    Entry *FindProperty(UINT property) const;

public:
    DynArray<Entry, 0> m_properties;        // in the order they were added
};
