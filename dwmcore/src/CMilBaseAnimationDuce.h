#pragma once

// docs/CMilBaseAnimationDuce.md: OpenDWM's base animation (the abstract type 0x4F21), 10240's CBaseAnimation: a value
// bound to properties of resources (ANIMATION_ADDBINDING, _REMOVEBINDING), which the composition's frame sets while the
// object is registered with the composition. Animations (0x4F08) and scalars (0x4F22) are base animations. Not in the
// original.

#include "CMilSlaveResource.h"
#include "DynArray.h"

class CMilBaseAnimationDuce : public CMilSlaveResource
{
public:
    explicit CMilBaseAnimationDuce(CComposition *pComposition) : m_pComposition(pComposition) {}
    ~CMilBaseAnimationDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessAddBinding(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_ADDBINDING *pCmd);
    HRESULT ProcessRemoveBinding(CMilSlaveHandleTable *pTable, const MILCMD_ANIMATION_REMOVEBINDING *pCmd);

    // The composition's frame (CComposition::UpdateAnimations), while registered: the value into every bound property
    // (10240's IAnimationResource::UpdateAnimateValues).
    virtual void UpdateAnimateValues() = 0;
    // Whether the value still changes: the composition composes another frame while one does (IsAnimate).
    virtual bool IsAnimate() const = 0;

    struct Binding
    {
        CMilSlaveResource *pTarget;     // a reference
        UINT property;
        MIL_RESOURCE_TYPE type;         // the target's, from its handle
    };

protected:
    // 10240's vtable +96: a binding was added (a scalar sets its value at the next frame).
    virtual void OnAddBinding() {}
    // +104: the value is no longer set (an animation that ended). A binding removed from one that has not ended gets the
    // value once more first.
    virtual bool HasEnded() const { return false; }

    // Every bound property set to the value (MilProperties::Set); a property that refuses it is traced there.
    void SetBoundProperties(UINT valueType, const float *pValue);
    void RegisterAnimateResource();
    void UnregisterAnimateResource();
    void ReleaseBindings();

public:
    CComposition *m_pComposition;       // no reference
    DynArray<Binding, 0> m_bindings;
    bool m_fRegistered;                 // in the composition's animations
};
