#pragma once

// docs/CMilNode.md: OpenDWM's table-driven state of a 19041 Windows.UI.Composition resource: animatable values, plain
// settings, references to other resources and arrays, each at a slot its type's schema names. The resources that only
// hold state (shapes, gradient stops, shadows, lights) are nodes (CMilNodeDuce); brushes, geometries and visuals with
// state of this kind hold one. Not in the original.

#include "CMilSlaveResource.h"
#include "milcore.h"

struct CMilExpressionValue;

// An animatable property: 19041's property id, its value's type (MilExpressionType) and its first float slot.
struct MilNodeProperty
{
    UINT id;
    UINT valueType;
    UINT iFloat;
};

struct MilNodeSchema
{
    static const UINT c_cMaxFloats = 32;
    static const UINT c_cMaxUInts = 8;
    static const UINT c_cMaxReferences = 4;
    static const UINT c_cMaxArrays = 3;

    MIL_RESOURCE_TYPE type;
    MIL_RESOURCE_TYPE baseType;                         // TYPE_NULL: none
    MilNodeProperty rgProperties[20];                   // valueType None: no more
    float rgFloats[c_cMaxFloats];                       // the defaults
    UINT rgUInts[c_cMaxUInts];
    MIL_RESOURCE_TYPE rgReferenceTypes[c_cMaxReferences];   // TYPE_NULL: no such slot
    MIL_RESOURCE_TYPE rgArrayTypes[c_cMaxArrays];       // resources of the type, or TYPE_NULL: bytes

    static const MilNodeSchema *Find(MIL_RESOURCE_TYPE type);
};

// The slots of each schema (MilNodeSchemas.cpp has the 19041 command and property each comes from).
namespace MilNodeSlots
{
namespace GradientStop { enum { Offset = 0, Color = 1 }; }
namespace Gradient                                      // both gradient brushes
{
enum { Start = 0, End = 2 };                            // floats of a linear one
enum { Center = 0, Radius = 2, OriginOffset = 4 };      // floats of a radial one
enum { ExtendMode = 0, InterpolationSpace = 1, MappingMode = 2 };
enum { Transform = 0 };
enum { Stops = 0 };
}
namespace Geometry                                      // an ellipse, a line, a path
{
enum { TrimStart = 0, TrimEnd = 1, TrimOffset = 2 };
enum { Center = 3, Radius = 5 };
enum { Start = 3, End = 5 };
enum { PathData = 0 };                                  // array
}
namespace Shape
{
enum { DashOffset = 0, MiterLimit = 1, Thickness = 2 };
enum { NonScalingStroke = 0, DashCap = 1, StartCap = 2, EndCap = 3, LineJoin = 4 };
enum { Transform = 0, Geometry = 1, Fill = 2, Stroke = 3 };
enum { Dashes = 0 };                                    // a sprite shape's array
enum { Shapes = 0 };                                    // a container shape's
}
namespace ViewBox
{
enum { Offset = 0, Size = 2, HorizontalAlignment = 4, VerticalAlignment = 5 };
enum { Stretch = 0 };
}
namespace VisualSurface
{
enum { SourceOffset = 0, SourceSize = 2, RealizationSize = 4 };
enum { RealizationSizeProperty = 0x100 };               // not an animatable property of 19041's
enum { StretchMode = 0, Frozen = 1 };
enum { SourceVisual = 0 };
}
namespace ProxyGeometry { enum { ViewBox = 0 }; }
namespace DropShadow
{
enum { BlurRadius = 0, Color = 1, Offset = 5, Opacity = 8 };
enum { SourcePolicy = 0 };
enum { Mask = 0 };
}
namespace ShadowCaster { enum { AncestorClip = 0, Brush = 1, Visual = 2, Mask = 3 }; }
namespace ShadowReceiver
{
enum { DrawOrder = 0 };
enum { Mask = 0, Visual = 1 };
}
namespace ShadowScene
{
enum { MaxBlur = 0, MinBlur = 1, BlurMultiplier = 2, MaxOpacity = 3, MinOpacity = 4, OpacityFalloff = 5 };
enum { Light = 0 };
enum { Casters = 0, Receivers = 1 };
}
namespace Light
{
enum
{
    Color = 0, Intensity = 4,                           // the ambient, distant and point lights'
    Offset = 5, Direction = 8, Attenuation = 11, Cutoff = 14,
    OuterColor = 16, OuterIntensity = 20, InnerAngle = 21, OuterAngle = 22,
};
enum { Enabled = 0 };
enum { CoordinateSpace = 0 };
enum { Targets = 0, Exclusions = 1 };
}
namespace Visual                                        // what 19041's visual classes add to CVisual
{
// Lit, Receives: a light, or a receiver of projected shadows, named it (CMilNode).
enum { Kind = 0, Flattening = 1, AutomaticBounds = 2, Lit = 3, Receives = 4 };
enum { KindNone = 0, KindLayer = 1, KindShape = 2, KindRedirect = 3 };  // of Kind
enum { Shadow = 0, Effect = 1, ViewBox = 2, Source = 3 };
enum { Shapes = 0, SharedLights = 1, ExcludedSharedLights = 2 };
}
}

class CMilNode
{
public:
    // The defaults of the schema; the references' and arrays' notifiers are pOwner's.
    void Init(const MilNodeSchema &schema, CMilSlaveResource *pOwner);
    void UnRegisterNotifiers();

    // 19041's property ids. E_INVALIDARG for one the type lacks, or a value of another type.
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    HRESULT GetProperty(UINT property, CMilExpressionValue *pValue) const;

    // The commands on slots (milcore.h, MilCmdResourceSetUInt and following). A handle to a resource the decoder did not
    // create, or of a type the slot does not take, is taken as none.
    HRESULT ProcessSetUInt(const MILCMD_RESOURCE_SETUINT *pCmd);
    HRESULT ProcessSetReference(CMilSlaveHandleTable *pTable, const MILCMD_RESOURCE_SETREFERENCE *pCmd);
    HRESULT ProcessSetArray(CMilSlaveHandleTable *pTable, const MILCMD_RESOURCE_SETARRAY *pCmd, const void *pvData,
                            UINT cbData);

    const float *Floats(UINT slot) const { return &m_rgFloats[slot]; }
    float Float(UINT slot) const { return m_rgFloats[slot]; }
    UINT UInt(UINT slot) const { return m_rgUInts[slot]; }
    CMilSlaveResource *Reference(UINT slot) const { return m_rgpReferences[slot]; }
    UINT ArrayCount(UINT slot) const { return m_rgArrays[slot].c; }         // resources, or bytes
    CMilSlaveResource *ArrayResource(UINT slot, UINT i) const { return m_rgArrays[slot].ppResources[i]; }
    const BYTE *ArrayBytes(UINT slot) const { return m_rgArrays[slot].pb; }
    const MilNodeSchema &GetSchema() const { return *m_pSchema; }

private:
    struct Array
    {
        UINT c;
        union
        {
            CMilSlaveResource **ppResources;            // registered
            BYTE *pb;
        };
    };

    const MilNodeProperty *FindProperty(UINT id) const;
    void ClearArray(UINT slot);
    void Changed();

    const MilNodeSchema *m_pSchema;
    CMilSlaveResource *m_pOwner;
    float m_rgFloats[MilNodeSchema::c_cMaxFloats];
    UINT m_rgUInts[MilNodeSchema::c_cMaxUInts];
    CMilSlaveResource *m_rgpReferences[MilNodeSchema::c_cMaxReferences];    // registered
    Array m_rgArrays[MilNodeSchema::c_cMaxArrays];
};

// A resource that is its node.
class CMilNodeDuce : public CMilSlaveResource
{
public:
    explicit CMilNodeDuce(const MilNodeSchema *pSchema) { m_node.Init(*pSchema, this); }
    ~CMilNodeDuce() override { m_node.UnRegisterNotifiers(); }

    bool IsOfType(MIL_RESOURCE_TYPE type) const override
    {
        return type == m_node.GetSchema().type || (type != TYPE_NULL && type == m_node.GetSchema().baseType);
    }
    void UnRegisterNotifiers() override { m_node.UnRegisterNotifiers(); }
    CMilNode *GetMilNode() override { return &m_node; }
    // A light depends on the visuals it names; what they do is no change of its own (CMilNode::Changed).
    BOOL OnChanged(NotificationEventArgs::Flags) override { return !IsOfType(TYPE_COMPOSITIONLIGHT); }

    CMilNode m_node;
};
