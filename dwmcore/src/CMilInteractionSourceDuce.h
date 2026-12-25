#pragma once

// docs/CMilInteractionTrackerDuce.md: a user's manipulation of an interaction's visual as a tracker takes it (type
// 0x4F4F, commands 0x4FA3 and 0x4FA4), 19041's CManipulation: what the application made of its movement
// (VisualInteractionSource's modifiers), and the movement of the frame, which its expressions read. Not in the original.

#include "CMilExpressionValue.h"
#include "CMilSlaveResource.h"
#include "platform/InteractionInput.h"

class CMilConditionalExpressionDuce;

class CMilInteractionSourceDuce : public CMilSlaveResource
{
public:
    explicit CMilInteractionSourceDuce(CComposition *pComposition);
    ~CMilInteractionSourceDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessSetModifiers(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTIONSOURCE_SETMODIFIERS *pCmd);
    HRESULT ProcessSetSettings(CMilSlaveHandleTable *pTable, const MILCMD_INTERACTIONSOURCE_SETSETTINGS *pCmd);

    // MilProperties: CManipulation::GetProperty (0x1801D3D60).
    HRESULT GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const;

    // A contact comes.
    void Begin();
    // A frame's movement, in the visual's space; none.
    void SetMotion(const InteractionInput::Motion &motion);
    void ClearMotion();

    CMilConditionalExpressionDuce *m_rgpCenter[2];      // references
    CMilConditionalExpressionDuce *m_rgpDelta[3];       // references: TrackerMotion::Axis's
    bool m_rgfInertia[3];
    UINT m_rgChaining[3];
    InteractionInput::Motion m_motion;
    // Of a contact that comes from a visual in this one: what the tracker moved of its movement, x, y and the scale
    // (CMilInteractionTrackerDuce::ShareContact).
    float m_rgChained[3];
    bool m_rgfMovesLast[3];                             // the contact's velocity on the axis is this one's

private:
    float m_rgPosition[2];                              // since the contact began
    float m_scale;
};
