#pragma once

// docs/MilProperties.md: OpenDWM's typed properties, 10240's virtual CResource::SetProperty (vtable +80) and
// IExpressionSource::GetSourcePropertyValue: a resource's property set to a typed value (by an animation, a scalar, an
// expression) or read (by an expression), by the resource's type. Not in the original.

#include "milcore.h"

class CMilSlaveResource;
struct CMilExpressionValue;

namespace MilProperties
{
// The property (MilAnimatedProperty, per type) set to the value of type valueType (MilExpressionType). E_INVALIDARG,
// traced, for a resource, property or value type that 10240's resource of that type does not take.
HRESULT Set(CMilSlaveResource *pTarget, MIL_RESOURCE_TYPE type, UINT property, UINT valueType, const float *pValue);

// The property's value as 10240's expression sources give it: visuals, the 3D transforms of components, translations and
// rotations, manipulation transforms, rectangle geometries and property bags. E_INVALIDARG, traced, for any other
// resource or a property the source does not give.
HRESULT Get(CMilSlaveResource *pSource, MIL_RESOURCE_TYPE type, UINT property, CMilExpressionValue *pValue);

// PORT10: the property by 19041's id.
UINT MapFrom19041(MIL_RESOURCE_TYPE type, UINT property);
}
