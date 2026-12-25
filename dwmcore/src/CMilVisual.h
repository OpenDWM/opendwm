#pragma once

// docs/CMilVisual.md: a node of the composition tree. A visual has an offset, an optional transform, clip, opacity and
// colour transform, render options and parameters, its content (CMilSlaveRenderData) and its children, which it holds
// references on. Every change marks the visual and its ancestors dirty (PropagateFlags) for the render pass.

#include "CMilNotifier.h"
#include "CMilSlaveResource.h"
#include "IGraphNode.h"
#include "TMilRect.h"
#include "CMILMatrix.h"

class CContentBounder;
class CGraphWalker;
class COcclusionContext;
class CDrawingContext;
class CDirtyRegion2;
class CMilCompositionBrushDuce;
class CMilGeometryDuce;
class CMilSlaveRenderData;
class CMilTransformDuce;
class CMilTransform3DDuce;
class CMilVisualGroupDuce;
class CMilVisualReferenceControllerDuce;
struct CMilVisualTransformLinks;
struct CMilScheduleRecord;
class CMilFilterEffectDuce;
struct CMilExpressionValue;

// The dirty bits of the render pass (+0x48).
namespace MilVisualDirtyFlags
{
    enum Enum
    {
        SubtreeDirty = 0x01,        // the visual or a descendant needs a walk (PropagateFlags' first argument)
        DescendantChanged = 0x02,   // set on the ancestors of a visual whose look changed
        Changed = 0x04,             // the visual's own look changed (second argument); drops the additional rects
        AdditionalDirty = 0x10,     // the additional dirty rects grew (third argument)
        HasEffect20 = 0x20,         // (guess) set by the render pass; a removed child's rect is inflated by 7
        HasEffect40 = 0x40,         // (guess) same
    };
}

// +0x49.
namespace MilVisualFlags
{
    enum Enum
    {
        ColorTransformRoot = 0x02,
        HasContextualizedOpacity = 0x04,
        RenderForCapture = 0x08,
    };
}

// PORT10: OpenDWM (docs/accent-plan.md §10): where a visual draws a window's backdrop (19041's host backdrop brush,
// CMilWindowBackdropBrushDuce), as the pre-compute walk finds it, like m_dirtyFlags' blur bits (0x20, 0x40).
namespace MilVisualBackdropFlags
{
    enum Enum
    {
        Content = 0x01,     // its content
        Subtree = 0x02,     // a child's content or a child's subtree
    };
}

// OpenDWM's visual modes that Windows 7's render options have no room for (docs/dcomp-plan.md D4; milcore.h's
// MILCMD_VISUAL_SETMODES; interpolation and composite mode go into the render options): each as the visual set it, or
// c_inheritMode for the parent's, and the one in force, the visual's or the nearest ancestor's (0 above the root: layer,
// visible, FlattenEffect), as the pre-compute walk last saw it (UpdateEffectiveModes), as 10240 keeps its transform mode.
struct MilVisualModes
{
    static const BYTE c_inheritMode = 0xFF;

    BYTE opacityMode;                   // MilVisualOpacityMode
    BYTE backfaceVisibility;            // MilVisualBackfaceVisibility
    BYTE transformMode;                 // MilVisualTransformMode
    BYTE effectiveOpacityMode;
    BYTE effectiveBackfaceVisibility;
    BYTE effectiveTransformMode;
};
static_assert(sizeof(MilVisualModes) == 6, "MilVisualModes layout");

// OpenDWM's border mode (docs/dcomp-plan.md D7c-edges; 10240's CVisual +204), in the byte after m_options: the mode the
// visual set (MilVisualBorderMode, or c_inherit for the parent's) and the one in force (soft above the root), as
// MilVisualModes keeps the others.
struct MilVisualBorderModes
{
    static const BYTE c_inherit = 0xF;

    BYTE own : 4;
    BYTE effective : 4;
};
static_assert(sizeof(MilVisualBorderModes) == 1, "MilVisualBorderModes layout");

// OpenDWM's visual options (docs/dcomp-plan.md D7b; VISUAL_SETOPTIONS), 10240's CVisual +90 bits 0x04 and 0x10.
namespace MilVisualOptions
{
    enum Enum : BYTE
    {
        TransparentForInput = 0x01,     // the compositor's hit test passes over the visual (D6-input)
        PixelSnapping = 0x02,           // the local transform's translation is rounded to whole units (GetWalkOffset)
        HeatMap = 0x04,                 // VISUAL_SETHEATMAPMODE: primitive groups below draw in m_heatMapColor (10240's
                                        // +90 bit 0x01)
        RedrawRegions = 0x08,           // VISUAL_SETREDRAWREGIONMODE: the frame's redrawn rectangles over it are shown
                                        // (10240's +89 bit 0x80)
        Hidden = 0x10,                  // 19041's VISUAL_SETVISIBLE (0x1B2): visual and subtree not rendered
    };
}

// OpenDWM's visual layout (docs/dcomp-plan.md §8 5a), as 10240's CVisual keeps it (+104..+152) and computes it
// (CVisual::ComputeLayoutSize 0x180028430): the visual's offset with its z, its relative offset and relative size
// (fractions of its parent's layout size), its size, and its layout size, size + relative size × the parent's layout
// size, at least 0. The offset the walkers apply (CMilVisual +0x90) is offset + relative offset × the parent's layout
// size. Everything starts at 0, which Windows 7's senders never change except the offset: their visuals keep the
// offset they set.
struct MilVisualLayout
{
    float offsetX, offsetY, offsetZ;            // +0x00 VISUAL_SETOFFSET
    float relativeOffsetX, relativeOffsetY;     // +0x0C VISUAL_SETRELATIVEOFFSET
    float width, height;                        // +0x14 VISUAL_SETSIZE
    float relativeWidth, relativeHeight;        // +0x1C VISUAL_SETRELATIVESIZE
    float layoutWidth, layoutHeight;            // +0x24 computed (UpdateLayout)
};
static_assert(sizeof(MilVisualLayout) == 0x2C, "MilVisualLayout layout");

class CMilVisual : public CMilSlaveResource, public IGraphNode
{
public:
    explicit CMilVisual(CComposition *pComposition);
    ~CMilVisual() override;

    // Vtable {for CMilSlaveResource} 0x7FF4E176980.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                                       // +0x30
    BOOL OnChanged(NotificationEventArgs::Flags flags) override;                                // +0x40
    virtual HRESULT ProcessSetContent(const CMilSlaveHandleTable *pTable,
                                      const MILCMD_VISUAL_SETCONTENT *pCmd);                    // +0x48
    virtual HRESULT ProcessRemoveAllChildren(const CMilSlaveHandleTable *pTable,
                                             const MILCMD_VISUAL_REMOVEALLCHILDREN *pCmd);      // +0x50
    virtual HRESULT ProcessRemoveChild(const CMilSlaveHandleTable *pTable,
                                       const MILCMD_VISUAL_REMOVECHILD *pCmd);                  // +0x58
    virtual HRESULT ProcessInsertChildAt(const CMilSlaveHandleTable *pTable,
                                         const MILCMD_VISUAL_INSERTCHILDAT *pCmd);              // +0x60
    virtual HRESULT ProcessSetColorTransform(CMilSlaveHandleTable *pTable,
                                             const MILCMD_VISUAL_SETCOLORTRANSFORM *pCmd);      // +0x68
    virtual void SetZ(int z);                                                                   // +0x70
    virtual bool IsRenderForCapture() const;                                                    // +0x78
    virtual HRESULT GetContentBounds(CContentBounder *pBounder, CMilRectF *prcBounds, bool *pfFlag);  // +0x80
    virtual HRESULT CollectOcclusion(COcclusionContext *pContext);                              // +0x88
    virtual HRESULT RenderContent(CDrawingContext *pContext);                                   // +0x90
    virtual HRESULT CollectAdditionalDirtyRegion(CDirtyRegion2 *pRegion,
                                                 const CMatrix<CoordinateSpace::LocalRenderingHPC,
                                                               CoordinateSpace::PageInPixels> *pMatrix,
                                                 MilBitmapInterpolationMode::Enum interpolationMode,
                                                 const CRectF<CoordinateSpace::PageInPixels> *prcClip); // +0x98

public:
    // IGraphNode (+0x20, vtable 0x7FF4E17A448).
    UINT GetChildrenCount() const override;
    IGraphNode *GetChildAt(UINT index) override;
    bool EnterNode() override;
    void LeaveNode() override;
    bool CanEnterNode() const override;

    // The commands the dispatcher calls directly.
    HRESULT ProcessSetOffset(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETOFFSET *pCmd);
    HRESULT ProcessSetTransform(const CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETTRANSFORM *pCmd);
    HRESULT ProcessSetClip(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETCLIP *pCmd);
    HRESULT ProcessSetAlpha(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETALPHA *pCmd);
    HRESULT ProcessSetRenderOptions(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETRENDEROPTIONS *pCmd);
    HRESULT ProcessAddRenderParameter(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_ADDRENDERPARAMETER *pCmd);
    HRESULT ProcessRemoveRenderParameter(CMilSlaveHandleTable *pTable,
                                         const MILCMD_VISUAL_REMOVERENDERPARAMETER *pCmd);
    HRESULT ProcessSetContextualizedOpacity(CMilSlaveHandleTable *pTable,
                                            const MILCMD_VISUAL_SETCONTEXTUALIZEDOPACITY *pCmd);
    HRESULT ProcessSetColorTransformRoot(CMilSlaveHandleTable *pTable,
                                         const MILCMD_VISUAL_SETCOLORTRANSFORMROOT *pCmd);
    HRESULT ProcessSetRenderForCapture(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETRENDERFORCAPTURE *pCmd);
    // OpenDWM's own commands.
    HRESULT ProcessSetSize(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETSIZE *pCmd);
    HRESULT ProcessSetRelativeOffset(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETRELATIVEOFFSET *pCmd);
    HRESULT ProcessSetRelativeSize(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETRELATIVESIZE *pCmd);
    HRESULT ProcessSetEffect(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETEFFECT *pCmd);
    HRESULT ProcessSetModes(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETMODES *pCmd);
    HRESULT ProcessSetModesToDefault(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETMODESTODEFAULT *pCmd);
    // OpenDWM: 10240's 0xB3 and NOTIFICATIONRESOURCE_SETCALLBACKID of a visual (docs/dcomp-plan.md D7e4).
    HRESULT ProcessSetPropertyChangeMask(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETPROPERTYCHANGEMASK *pCmd);
    HRESULT ProcessSetCallbackId(IMilServerChannel *pChannel, const MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID *pCmd);
    // OpenDWM: 10240's VISUAL_SETOPACITY and VISUAL_SETOPTIONS (docs/dcomp-plan.md D7b).
    HRESULT ProcessSetOpacity(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETOPACITY *pCmd);
    HRESULT ProcessSetOptions(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETOPTIONS *pCmd);
    HRESULT ProcessSetHeatMapMode(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETHEATMAPMODE *pCmd);
    HRESULT ProcessSetRedrawRegionMode(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETREDRAWREGIONMODE *pCmd);
    HRESULT ProcessSetVisible(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETVISIBLE *pCmd);
    HRESULT ProcessSetBrush(CMilSlaveHandleTable *pTable, const MILCMD_SPRITEVISUAL_SETBRUSH *pCmd);
    HRESULT ProcessSetWindowBackgroundTreatment(CMilSlaveHandleTable *pTable,
                                                const MILCMD_VISUAL_SETWINDOWBACKGROUNDTREATMENT *pCmd);
    bool HasWindowBackgroundTreatment() const { return m_pBackgroundTreatment != nullptr; }
    CMilNode *GetMilNode() override;
    HRESULT RenderUnlitContent(CDrawingContext *pContext);
    // Whether its effect's opacity goes to what it draws (CDrawingContext::GetContentOpacity) rather than to a layer.
    bool HasMultiplyOpacity() const;
    // Whether its content draws with CDrawingContext::GetContentOpacity (Windows 7's contents do not).
    bool DrawsWithContentOpacity() const;
    UINT GetNodeKind() const;                           // MilNodeSlots::Visual's
    void PrepareClipForLayout() const;
    // OpenDWM (D7b): the offset the walkers apply after the visual's transform: m_offsetX, m_offsetY, moved by pixel
    // snapping so that the local transform's translation is whole units.
    void GetWalkOffset(float *pX, float *pY) const;
    HRESULT ProcessAttachToSharedVisual(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_ATTACHTOSHAREDVISUAL *pCmd);
    HRESULT ProcessDetachFromSharedVisual(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_DETACHFROMSHAREDVISUAL *pCmd);
    HRESULT ProcessSetTransformParent(CMilSlaveHandleTable *pTable, const MILCMD_VISUAL_SETTRANSFORMPARENT *pCmd);

    // PORT10: OpenDWM (docs/dcomp-plan.md §10, "D5c, the All apps letters"; 19041 CTransformParentPreComputeHelper):
    // 10240's ancestor-only transform parent and 19041's general in-tree transform parent (byte +12 != 0, via
    // CVisualReferenceController). The visual is placed in its transform parent's world space while keeping its tree
    // parent's clip, opacity, and z-order. The walkers push GetTransformParentCorrection's matrix (M_to * M_from^-1
    // relative to the lowest common ancestor of m_pParent and m_pTransformParent) before the visual's offset and
    // transform. False when no correction applies (no transform parent, ancestor-only not on path, orphan, cycle,
    // intermediate filter/projective transform, or non-invertible chain).
    void SetTransformParent(CMilVisual *pTransformParent);
    bool HasTransformParent() const { return m_pTransformParent != nullptr; }
    bool GetTransformParentCorrection(const CGraphWalker *pWalker, CMILMatrix *pCorrection) const;
    bool IsTransformParentChainDirty() const;
    HRESULT AttachReferenceController(CMilVisualReferenceControllerDuce *pRef);
    void DetachReferenceController(CMilVisualReferenceControllerDuce *pRef);

    // PORT10: OpenDWM (docs/dcomp-plan.md D4). What the walkers apply, as 10240's CVisual::CalcEffectiveTransform
    // (0x18002B870) composes it: point · effect · transform · offset · parent. The offset has a z (m_layout.offsetZ); the
    // transform is VISUAL_SETTRANSFORM's, 2D or 3D, after the effect's 3D transform. The walkers push the offset, the
    // transform, the clip, then the effect's 3D transform: the clip is not turned with the effect, as Windows' DWM draws it
    // (10240 and 19045). A Windows 7 visual has neither a z nor a 3D transform, and the walkers push its offset and 2D
    // transform as Windows 7 does.
    bool HasOffset() const;
    bool HasTransform() const;
    // Whether a 3D transform is involved, the visual's own or its effect's.
    bool HasTransform3D() const;
    // The effect's 3D transform times the visual's own; the visual's own (2D or 3D); the effect's (its depth flattened
    // unless the transform mode keeps it). The identity for one the visual does not have.
    HRESULT GetTransform3D(CMILMatrix *pMatrix) const;
    HRESULT GetOwnTransform3D(CMILMatrix *pMatrix) const;
    HRESULT GetEffectTransform3D(CMILMatrix *pMatrix) const;
    // The offset as a matrix, for an offset with a z (pushed projectively; Windows 7's 2D offset push has no z).
    void GetOffset3D(CMILMatrix *pMatrix) const;
    // The opacity: the visual's times its effect group's. Windows 7's visuals get m_alpha as it is.
    double GetRenderOpacity() const;
    // The part of it that makes the subtree transparent as a whole: all but the visual's own (m_opacity).
    double GetLayerOpacity() const;
    // The effect's 3D transform: the effect itself when it is one, an effect group's, or nullptr.
    CMilSlaveResource *GetEffectTransform() const;
    // OpenDWM (D4, D7d; docs/FilterEffects.md): the visual's filter effect, or nullptr. GetLocalToRoot: the visual's
    // space to its tree root's, as the walkers compose it (each visual's effect, transform and offset), false when a
    // perspective is involved. GetFilterBounds: *prc, the visual's drawing and its children's in its space (the
    // pre-compute walk's inner bounds, which it keeps in m_rcFilterInput), becomes the bounds of its filter effect's
    // output there, the effect evaluated in effect space (device pixels at the root's scale); empty when the effect
    // cannot be drawn (it draws nothing).
    const CMilFilterEffectDuce *GetFilterEffect() const;
    // OpenDWM (docs/LayerEffects.md): the shadow behind the content of a visual that is no layer visual, or nullptr; the
    // visual a redirect visual shows, or nullptr.
    const CMilNode *GetDropShadow() const;
    CMilVisual *GetRedirectedVisual() const;
    // PORT10: OpenDWM (docs/accent-plan.md §10): whether the content is a brush that draws its window's backdrop.
    bool HasWindowBackdropContent() const;
    bool GetLocalToRoot(CMILMatrix *pMatrix) const;
    void GetFilterBounds(CMilRectF *prc);
    // OpenDWM (D4's visual modes): the modes in force from the visual's own or its parent's (the pre-compute walk);
    // whether its subtree's back faces are those turned against it (CDrawingContext::IsBackface).
    void UpdateEffectiveModes();
    bool IsFacingReference() const;
    // OpenDWM (D7c-edges): whether the primitives of this visual's content draw aliased (its border mode in force).
    bool HasHardBorders() const { return m_borderModes.effective == MilVisualBorderMode::Hard; }
    // OpenDWM (D4's dirty regions): part of a content changed, rc in its space. Each visual that shows it redraws that
    // part (AddAdditionalDirtyRects); every other resource that depends on it hears of a change. An empty rc: nothing.
    static void InvalidateContentRect(CMilSlaveResource *pContent, const MilRectF &rc);

    void SetOffset(float x, float y, float z = 0.0f);
    void SetSize(float width, float height);
    void SetRelativeOffset(float x, float y);
    void SetRelativeSize(float width, float height);
    void UpdateLayout();
    // OpenDWM: an animation's value (docs/CMilAnimationDuce.md): the offset, size, opacity, relative offset or size by
    // 10240's property id (MilAnimatedProperty).
    HRESULT SetProperty(UINT property, float value);
    // OpenDWM: a typed value (docs/MilProperties.md): a float as above, the offset as a vector3, the size as a vector2.
    HRESULT SetProperty(UINT property, UINT valueType, const float *pValue);
    // OpenDWM: an expression's read (docs/MilProperties.md): the opacity, the offset, the size.
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;
    void SetOpacity(float opacity);
    HRESULT SetClip(CMilGeometryDuce *pClip);
    HRESULT AddAdditionalDirtyRects(const MilRectF *prc);
    HRESULT AddRenderParameter(const MilVisualRenderParameter *pParameter);
    HRESULT RemoveRenderParameter(const MilVisualRenderParameter *pParameter);
    HRESULT RegisterVisualGroup(CMilVisualGroupDuce *pGroup);
    HRESULT UnregisterVisualGroup(CMilVisualGroupDuce *pGroup);
    MilVisualRenderParameter *FindRenderParameter(MilVisualRenderParameterType::Enum type, UINT *pIndex) const;
    // 0x7FF4E0B43F4 CMilVisual::GetParent
    CMilVisual *GetParent() { return m_pParent; }

    static void PropagateFlags(CMilVisual *pVisual, BOOL fSubtree, BOOL fChanged, BOOL fAdditional);

protected:
    void NotifyVisualTreeListeners();
    // 0x7FF4E0DB680 CMilVisual::SetParent
    void SetParent(CMilVisual *pParent) { m_pParent = pParent; }

public:
    HRESULT SetContent(CMilSlaveResource *pContent);
    HRESULT InsertChildAt(CMilVisual *pChild, UINT index);
    HRESULT RemoveChild(CMilVisual *pChild);
    HRESULT RemoveChildAndInvalidate(CMilVisual *pChild);

protected:
    void RemoveAllChildren();
    void FreeAdditionalDirtyRects();

private:
    void UnregisterVisualGroups();
    bool UpdateLayoutOffset();
    void UpdateLayoutSize();

public:
    CComposition *m_pComposition;                       // +0x28
    CMilScheduleRecord *m_pScheduleRecord;              // +0x30
    CMilRectF m_rcBounds;                               // +0x38 written by the render pass
    BYTE m_dirtyFlags;                                  // +0x48 MilVisualDirtyFlags
    BYTE m_visualFlags;                                 // +0x49 MilVisualFlags
    BYTE m_backdropFlags;                               // +0x4A OpenDWM: MilVisualBackdropFlags (padding in the original)
    mutable bool m_fSpotLit;                            // +0x4B OpenDWM: drawn in a spot light (docs/Lighting.md)
    DWORD m_renderOptions;                              // +0x4C
    BYTE m_fInSubgraph;                                 // +0x50 the drawing walk is in its subgraph
    float m_opacity;                                    // +0x54 OpenDWM: VISUAL_SETOPACITY's (padding in the original)
    CMilSlaveResource *m_pColorTransform;               // +0x58 a colour transform value
    CMilTransformDuce *m_pTransform;                    // +0x60
    CMilGeometryDuce *m_pClip;                          // +0x68
    double m_alpha;                                     // +0x70
    CMilSlaveResource *m_pContent;                      // +0x78 render data; PORT10: or OpenDWM's primitive group
    CMilVisual *m_pParent;                              // +0x80 no reference
    CPtrArray<CMilVisual> m_children;                   // +0x88 a reference on each
    float m_offsetX;                                    // +0x90 the offset the walkers apply (MilVisualLayout)
    float m_offsetY;                                    // +0x94
    int m_z;                                            // +0x98 the occlusion order (SetZ)
    DynArray<MilRectF, 0> *m_pAdditionalDirtyRects;     // +0xA0 at most 4, the rects of removed children
    DynArray<MilVisualRenderParameter, 0> m_renderParameters;   // +0xA8
    DynArray<CMilVisualGroupDuce *, 0> m_visualGroups;  // +0xC8 no references
    MilVisualLayout m_layout;                           // +0xE8 OpenDWM
    // OpenDWM (docs/dcomp-plan.md D2c): a 3D transform VISUAL_SETTRANSFORM set (then m_pTransform is nullptr), the
    // effect VISUAL_SETEFFECT set (an effect group or a 3D transform); both registered.
    CMilTransform3DDuce *m_pTransform3D;                // +0x118
    CMilSlaveResource *m_pEffect;                       // +0x120
    MilVisualModes m_modes;                             // +0x128 OpenDWM (D4)
    BYTE m_options;                                     // +0x12E OpenDWM (D7b): MilVisualOptions
    MilVisualBorderModes m_borderModes;                 // +0x12F OpenDWM (D7c-edges)
    // OpenDWM (D5c, 19041 non-ancestor): the resolved transform parent (weak pointer, cleared by target's destructor),
    // and lazily allocated links (the registered CVisualReferenceController, transform children, and controllers
    // weakly referencing this visual).
    CMilVisual *m_pTransformParent;                     // +0x130
    CMilVisualTransformLinks *m_pTransformLinks;        // +0x138
    // OpenDWM (D7b): VISUAL_SETHEATMAPMODE's colour (10240's +384), a D2D colour (sRGB, not premultiplied).
    D3DCOLORVALUE m_heatMapColor;                       // +0x140
    // OpenDWM (D7d): the drawing of a visual with a filter effect and its children's, in its space, before the effect:
    // the input bounds of its effect's graph (GetFilterBounds, CDrawingContext's effect layers).
    CMilRectF m_rcFilterInput;                          // +0x150
    // OpenDWM (D7e4): 10240's CPropertyChangeResource (type 93): the application's callback, and the properties whose
    // changes it is told of (bit n: property n; 24 the offset, 25 the size).
    CMilNotifier m_notifier;                            // +0x160
    UINT m_propertyChangeMask;                          // +0x170
    bool m_fTransformParentAllowNonAncestor;            // +0x174 19041 VISUAL_SETTRANSFORMPARENT byte +12 != 0
    // OpenDWM (docs/accent-plan.md §10): 19041's VISUAL_SETWINDOWBACKGROUNDTREATMENT (0x1B3); registered notifier.
    // Captures this visual's backdrop for descendant window-backdrop brushes (e.g. XAML popup acrylic).
    CMilCompositionBrushDuce *m_pBackgroundTreatment;   // +0x178
    // OpenDWM (docs/CMilNode.md): what 19041's layer, shape, redirect and sprite visuals add, made at its first use.
    CMilNode *m_pNode;                                  // +0x180
};
static_assert(offsetof(CMilVisual, m_pComposition) == 0x28, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_dirtyFlags) == 0x48, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_renderOptions) == 0x4C, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_pColorTransform) == 0x58, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_children) == 0x88, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_z) == 0x98, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_renderParameters) == 0xA8, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_visualGroups) == 0xC8, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_layout) == 0xE8, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_pTransform3D) == 0x118, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_options) == 0x12E, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_borderModes) == 0x12F, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_pTransformParent) == 0x130, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_heatMapColor) == 0x140, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_rcFilterInput) == 0x150, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_notifier) == 0x160, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_propertyChangeMask) == 0x170, "CMilVisual layout");
static_assert(offsetof(CMilVisual, m_pBackgroundTreatment) == 0x178, "CMilVisual layout");
static_assert(sizeof(CMilVisual) == 0x188, "CMilVisual layout");    // the original's is 0xE8

// 0x7FF4E14DFC0 UnmarshalResourceArray<CMilVisual> (the CMilSlaveResource instance's body).
inline HRESULT UnmarshalResourceArray(const BYTE *&pbData, UINT &cbData, UINT cbArray, MIL_RESOURCE_TYPE type,
                                      __int64 unused, UINT &cResources, CMilVisual **&ppVisuals,
                                      CMilSlaveHandleTable *pTable, bool fAllowNull)
{
    CMilSlaveResource **ppResources;
    HRESULT hr = UnmarshalResourceArray(pbData, cbData, cbArray, type, unused, cResources, ppResources, pTable,
                                        fAllowNull);
    ppVisuals = reinterpret_cast<CMilVisual **>(ppResources);
    return hr;
}
