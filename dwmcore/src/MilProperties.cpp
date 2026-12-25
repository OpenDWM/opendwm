// docs/MilProperties.md (OpenDWM; 10240's typed SetProperty and GetSourcePropertyValue of each class)

#include "MilProperties.h"

#include "CMilComponentTransform2DDuce.h"
#include "CMilComponentTransform3DDuce.h"
#include "CMilCompositionBrushDuce.h"
#include "CMilEffectGroupDuce.h"
#include "CMilExpressionValue.h"
#include "CMilFilterEffectDuce.h"
#include "CMilHoverPointerSourceDuce.h"
#include "CMilInteractionSourceDuce.h"
#include "CMilInteractionTrackerDuce.h"
#include "CMilKeyframeAnimationDuce.h"
#include "CMilManipulationTransformDuce.h"
#include "CMilMatrixTransform3DDuce.h"
#include "CMilMatrixTransformDuce.h"
#include "CMilNaturalAnimationDuce.h"
#include "CMilNode.h"
#include "CMilPrimitiveColorDuce.h"
#include "CMilPropertyBagDuce.h"
#include "CMilRectangleGeometryDuce.h"
#include "CMilRotateTransform3DDuce.h"
#include "CMilRotateTransformDuce.h"
#include "CMilScaleTransform3DDuce.h"
#include "CMilScaleTransformDuce.h"
#include "CMilSkewTransformDuce.h"
#include "CMilTranslateTransform3DDuce.h"
#include "CMilTranslateTransformDuce.h"
#include "CMilVisual.h"
#include "Instrumentation.h"

namespace
{
// The classes whose 10240 SetProperty takes floats only.
HRESULT SetFloat(CMilSlaveResource *pTarget, MIL_RESOURCE_TYPE type, UINT property, float value)
{
    switch (type)
    {
    case TYPE_EFFECTGROUP:
        return static_cast<CMilEffectGroupDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_TRANSLATETRANSFORM:
        return static_cast<CMilTranslateTransformDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_MATRIXTRANSFORM:
        return static_cast<CMilMatrixTransformDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_SCALETRANSFORM:
        return static_cast<CMilScaleTransformDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_TRANSLATETRANSFORM3D:
        return static_cast<CMilTranslateTransform3DDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_ROTATETRANSFORM3D:
        return static_cast<CMilRotateTransform3DDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_SCALETRANSFORM3D:
        return static_cast<CMilScaleTransform3DDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_MATRIXTRANSFORM3D:
        return static_cast<CMilMatrixTransform3DDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_ROTATETRANSFORM:
        return static_cast<CMilRotateTransformDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_SKEWTRANSFORM:
        return static_cast<CMilSkewTransformDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_PRIMITIVECOLOR:
        return static_cast<CMilPrimitiveColorDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_GAUSSIANBLUREFFECT:
    case TYPE_COLORMATRIXEFFECT:
    case TYPE_HUEROTATIONEFFECT:
    case TYPE_SATURATIONEFFECT:
    case TYPE_BRIGHTNESSEFFECT:
    case TYPE_SHADOWEFFECT:
    case TYPE_TURBULENCEEFFECT:
    case TYPE_FLOODEFFECT:
    case TYPE_ARITHMETICCOMPOSITEEFFECT:
    case TYPE_LINEARTRANSFEREFFECT:
    case TYPE_TABLETRANSFEREFFECT:
    case TYPE_COMPOSITEEFFECT:
    case TYPE_BLENDEFFECT:
    case TYPE_AFFINETRANSFORM2DEFFECT:
        return static_cast<CMilFilterEffectDuce *>(pTarget)->SetProperty(property, value);
    case TYPE_KEYFRAMEANIMATION:
        return static_cast<CMilKeyframeAnimationDuce *>(pTarget)->SetProperty(property, value);
    default:
        return TraceHR(E_INVALIDARG, 40921);
    }
}
}

// PORT10: 19041's ids of three classes' properties (each one's k_rgAnimDef, CVisual::SetProperty 0x1800D0950); the
// others kept 10240's.
UINT MilProperties::MapFrom19041(MIL_RESOURCE_TYPE type, UINT property)
{
    if (type == TYPE_VISUAL)
    {
        switch (property)
        {
        case 24: return MilAnimatedProperty::VisualWidth;
        case 25: return MilAnimatedProperty::VisualHeight;
        case 26: return MilAnimatedProperty::VisualOpacity;
        case 28: return MilAnimatedProperty::VisualOffset;
        case 29: return MilAnimatedProperty::VisualSize;
        case 30: return MilAnimatedProperty::VisualRelativeOffset;
        case 31: return MilAnimatedProperty::VisualRelativeSize;
        case 32: return MilAnimatedProperty::VisualRelativeOffsetX;
        case 33: return MilAnimatedProperty::VisualRelativeOffsetY;
        case 35: return MilAnimatedProperty::VisualRelativeWidth;
        case 36: return MilAnimatedProperty::VisualRelativeHeight;
        case 38: return MilAnimatedProperty::VisualVisible;
        default: return property;
        }
    }
    if (type == TYPE_RECTANGLEGEOMETRY)
    {
        if (property >= 1 && property <= 3)
            return MilAnimatedProperty::RectangleTrimStart + property - 1;
        if (property == 19)
            return MilAnimatedProperty::RectangleCornerRadius;
        return property >= 4 && property <= 15 ? property - 4 : property;
    }
    if (type == TYPE_COMPONENTTRANSFORM3D)
    {
        switch (property)
        {
        case 15: return MilAnimatedProperty::ComponentRotationAngleInRadians;
        case 16: return MilAnimatedProperty::ComponentRotationAngle;
        case 20: return MilAnimatedProperty::ComponentMatrix;
        case 21: return MilAnimatedProperty::ComponentCenter;
        case 22: return MilAnimatedProperty::ComponentAnchorPoint;
        case 23: return MilAnimatedProperty::ComponentOffset;
        case 24: return MilAnimatedProperty::ComponentOrientation;
        case 25: return MilAnimatedProperty::ComponentRotationAxis;
        case 26: return MilAnimatedProperty::ComponentScale;
        default: return property;
        }
    }
    return property;
}

// 10240's virtual CResource::SetProperty (vtable +80) by the target's type. The visual, the 3D transform of components,
// the manipulation transform, the rectangle geometry and the property bag take typed values; the others floats, and refuse any other type, as
// 10240's do (a manipulation transform takes vector3s only, CManipulationTransform::SetProperty 0x18007F070).
HRESULT MilProperties::Set(CMilSlaveResource *pTarget, MIL_RESOURCE_TYPE type, UINT property, UINT valueType,
                           const float *pValue)
{
    if (type != TYPE_VISUAL)
    {
        if (CMilNode *pNode = pTarget->GetMilNode())
            return pNode->SetProperty(property, valueType, pValue);
    }
    switch (type)
    {
    case TYPE_VISUAL:
        return static_cast<CMilVisual *>(pTarget)->SetProperty(property, valueType, pValue);
    case TYPE_COMPONENTTRANSFORM3D:
        return static_cast<CMilComponentTransform3DDuce *>(pTarget)->SetProperty(property, valueType, pValue);
    case TYPE_COMPONENTTRANSFORM2D:
        return static_cast<CMilComponentTransform2DDuce *>(pTarget)->SetProperty(property, valueType, pValue);
    case TYPE_RECTANGLEGEOMETRY:
        return static_cast<CMilRectangleGeometryDuce *>(pTarget)->SetProperty(property, valueType, pValue);
    case TYPE_SURFACEBRUSH:
        return static_cast<CMilSurfaceBrushDuce *>(pTarget)->SetProperty(property, valueType, pValue);
    case TYPE_NINEGRIDBRUSH:
        return static_cast<CMilNineGridBrushDuce *>(pTarget)->SetProperty(property, valueType, pValue);
    case TYPE_COLORBRUSH:
        return static_cast<CMilColorBrushDuce *>(pTarget)->SetProperty(property, valueType, pValue);
    case TYPE_MANIPULATIONTRANSFORM:
        return static_cast<CMilManipulationTransformDuce *>(pTarget)->SetProperty(property, valueType, pValue);
    case TYPE_PROPERTYBAG:
        return static_cast<CMilPropertyBagDuce *>(pTarget)->SetProperty(property, valueType, pValue);
    case TYPE_NATURALANIMATION:
        return static_cast<CMilNaturalAnimationDuce *>(pTarget)->SetProperty(property, valueType, pValue);
    case TYPE_INTERACTIONTRACKER:
        return static_cast<CMilInteractionTrackerDuce *>(pTarget)->SetProperty(property, valueType, pValue);
    }
    if (valueType != MilExpressionType::Scalar)
        return TraceHR(E_INVALIDARG, 44021);
    return SetFloat(pTarget, type, property, *pValue);
}

// 10240's IExpressionSource::GetSourcePropertyValue (its vtable +24), by the source's type: the classes 10240's
// HrFindInterface gives the interface for (CVisual, CComponentTransform3D, CTranslateTransform3D, CRotateTransform3D,
// CManipulationTransform, CRectangleGeometry, CPropertyBagBase). Expressions are not sources: 10240's CBaseExpression
// answers HrFindInterface with E_NOINTERFACE, so a reference to one fails.
HRESULT MilProperties::Get(CMilSlaveResource *pSource, MIL_RESOURCE_TYPE type, UINT property, CMilExpressionValue *pValue)
{
    if (type != TYPE_VISUAL)
    {
        if (CMilNode *pNode = pSource->GetMilNode())
            return pNode->GetProperty(property, pValue);
    }
    switch (type)
    {
    case TYPE_VISUAL:
        return static_cast<CMilVisual *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_COMPONENTTRANSFORM3D:
        return static_cast<CMilComponentTransform3DDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_COMPONENTTRANSFORM2D:
        return static_cast<CMilComponentTransform2DDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_SURFACEBRUSH:
        return static_cast<CMilSurfaceBrushDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_NINEGRIDBRUSH:
        return static_cast<CMilNineGridBrushDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_COLORBRUSH:
        return static_cast<CMilColorBrushDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_TRANSLATETRANSFORM3D:
        return static_cast<CMilTranslateTransform3DDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_ROTATETRANSFORM3D:
        return static_cast<CMilRotateTransform3DDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_MANIPULATIONTRANSFORM:
        return static_cast<CMilManipulationTransformDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_RECTANGLEGEOMETRY:
        return static_cast<CMilRectangleGeometryDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_PROPERTYBAG:
        return static_cast<CMilPropertyBagDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_KEYFRAMEANIMATION:
        return static_cast<CMilKeyframeAnimationDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_NATURALANIMATION:
        return static_cast<CMilNaturalAnimationDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_INTERACTIONTRACKER:
        return static_cast<CMilInteractionTrackerDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_INTERACTIONSOURCE:
        return static_cast<CMilInteractionSourceDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    case TYPE_HOVERPOINTERSOURCE:
        return static_cast<CMilHoverPointerSourceDuce *>(pSource)->GetSourcePropertyValue(property, pValue);
    default:
        return TraceHR(E_INVALIDARG, 44022);
    }
}
