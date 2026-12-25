// docs/CMilBaseExpressionDuce.md (OpenDWM; 10240's CBaseExpression)

#include "CMilBaseExpressionDuce.h"

#include "CComposition.h"
#include "CMilExpressionManager.h"
#include "CMilExpressionValueStack.h"
#include "CMilSlaveHandleTable.h"
#include "IMilServerChannel.h"
#include "Instrumentation.h"
#include "MilProperties.h"

#include <string.h>

namespace
{
namespace E = MilExpressionType;

// 10240's CBaseExpression::s_recursionLevel: expressions computing others, at most 16 deep.
UINT s_recursionLevel;

// The value's floats, zeros after them (10240's CExpressionValue::GetAsFloatArray 0x1801217B4).
void GetFloats(const CMilExpressionValue &value, float *pf)
{
    memset(pf, 0, 16 * sizeof(float));
    memcpy(pf, value.rgf, value.GetChannelCount() * sizeof(float));
}

// Bit for bit, a scalar too (CMilExpressionValue::operator== takes 0 for -0).
bool IsSameValue(const CMilExpressionValue &a, const CMilExpressionValue &b)
{
    return a.type == b.type && a.fValid == b.fValid && a.fQuaternion == b.fQuaternion &&
           memcmp(a.rgf, b.rgf, a.GetChannelCount() * sizeof(float)) == 0;
}
}

// 10240's CBaseExpression::CBaseExpression (0x18010DAB0): no value, and no frame computed.
CMilBaseExpressionDuce::CMilBaseExpressionDuce(CComposition *pComposition)
    : m_pComposition(pComposition), m_outputType(0), m_outputKind(0), m_computingFrame(~0ull), m_computedFrame(~0ull),
      m_pChannel(nullptr), m_fHasTarget(false), m_hTarget(0), m_property(0), m_fMask(false),
      m_pNextOfTarget(nullptr), m_state(0),
      m_fCounted(false), m_fInitialValueExpression(false), m_fInitialValuesSet(false)
{
    memset(&m_mask, 0, sizeof(m_mask));
}

// 10240's CBaseExpression::~CBaseExpression (0x18010DB08).
CMilBaseExpressionDuce::~CMilBaseExpressionDuce()
{
    SetCounted(false);
    if (m_fHasTarget)
        m_pComposition->GetExpressionManager()->UnregisterExpression(this);
    for (UINT i = 0; i < m_initialValueExpressions.GetCount(); ++i)
        m_initialValueExpressions[i]->Release();
    if (m_pChannel)
        m_pChannel->Release();
}

void CMilBaseExpressionDuce::SetCounted(bool fCounted)
{
    if (fCounted == m_fCounted)
        return;
    CMilExpressionManager *pManager = m_pComposition->GetExpressionManager();
    if (fCounted)
        pManager->AddPlaying();
    else
        pManager->RemovePlaying();
    m_fCounted = fCounted;
}

// 10240's CBaseExpression::IsOfType (0x18010DE80): types 89 and 92.
bool CMilBaseExpressionDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_BASEEXPRESSION || type == TYPE_NOTIFICATIONRESOURCE;
}

// 10240's CComposition::ResolveExpressionTargetReference and ResolveExpressionSourceReference: the handle in the table
// of the expression's channel. Whether the resource is a target or a source of the property, MilProperties decides.
HRESULT CMilBaseExpressionDuce::ResolveResource(UINT h, CMilSlaveResource **ppResource, MIL_RESOURCE_TYPE *pType) const
{
    CMilSlaveHandleTable *pTable = m_pChannel ? m_pChannel->GetChannelTable() : nullptr;
    MIL_RESOURCE_TYPE type = pTable ? pTable->GetObjectType(h) : TYPE_NULL;
    CMilSlaveResource *pResource = type != TYPE_NULL ? pTable->GetResource(h, type) : nullptr;
    if (!pResource)
        return TraceHR(E_INVALIDARG, 44301);
    *ppResource = pResource;
    *pType = type;
    return S_OK;
}

// 10240's CBaseExpression::CalculateValue (0x18010DBB8). A value it has that need not be computed again stays; else the
// worker's (10240 first reserves the stack by GetMaxStackCount; ours grows), or the target's own when the worker has
// none, which must be of the output's type. A failure leaves the stack as it was and the frame not computed.
HRESULT CMilBaseExpressionDuce::CalculateValue(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle)
{
    if (m_computedFrame == frame || m_fDetached)
        return S_OK;
    if (m_computingFrame == frame)
    {
        *pfCycle = true;
        return S_OK;
    }
    *pfCycle = false;
    UINT depth = pStack->GetDepth();
    UINT64 previous = m_computedFrame;
    m_computingFrame = frame;
    if (m_output.fValid && !MustRecomputeValue())
    {
        m_computedFrame = frame;
        return S_OK;
    }

    HRESULT hr;
    if (s_recursionLevel > 16)
    {
        hr = TraceHR(E_FAIL, 44302);
    }
    else
    {
        ++s_recursionLevel;
        hr = CalculateInitialValues(pStack, frame);
        if (SUCCEEDED(hr))
            hr = CalculateValueWorker(pStack, frame, pfCycle);
        if (FAILED(hr))
        {
            if (hr != E_INVALIDARG)
                TraceHR(hr, 44303);
        }
        else if (hr == S_FALSE)
        {
            CMilSlaveResource *pSource;
            MIL_RESOURCE_TYPE type;
            CMilExpressionValue value;
            hr = ResolveResource(m_hTarget, &pSource, &type);
            if (SUCCEEDED(hr))
                hr = MilProperties::Get(pSource, type, m_property, &value);
            // BUG FIX: 10240 takes the whole value, and fails with a mask.
            if (SUCCEEDED(hr))
                hr = ApplyTargetMask(&value);
            if (FAILED(hr))
                TraceHR(hr, 44304);
            else if (value.type != m_outputType)
                hr = TraceHR(E_INVALIDARG, 44305);
            else
                hr = TraceHR(pStack->Push(value), 44306);
        }
        if (SUCCEEDED(hr))
        {
            if (pStack->GetDepth() != depth + 1)
            {
                hr = TraceHR(E_FAIL, 44307);
            }
            else
            {
                CMilExpressionValue value = pStack->Top();
                if (!IsSameValue(value, m_output))
                    m_pComposition->GetExpressionManager()->SetChanged();
                hr = SetOutputValue(value);
                if (SUCCEEDED(hr))
                {
                    pStack->Pop();
                    m_computedFrame = frame;
                }
            }
        }
        --s_recursionLevel;
    }
    if (FAILED(hr))
    {
        pStack->SetDepth(depth);
        m_computingFrame = previous;
    }
    return hr;
}

// 10240's CBaseExpression::SetOutputValue (0x18010EAA8): kept (10240 also logs a change, and signals a named event,
// DwmExpression_SetValue_<id>, for its tests), and set on the target: the whole value as the output's type, or with a
// mask, the target's value with the mask's floats replaced by the value's, in order (a vector mask on a scalar or
// vector, a matrix mask on a matrix).
HRESULT CMilBaseExpressionDuce::SetOutputValue(const CMilExpressionValue &value)
{
    m_output = value;
    if (!m_fHasTarget)
        return S_OK;
    CMilSlaveResource *pTarget;
    MIL_RESOURCE_TYPE type;
    HRESULT hr = ResolveResource(m_hTarget, &pTarget, &type);
    if (FAILED(hr))
        return TraceHR(hr, 44308);
    if (!m_fMask || !m_mask.cIndices)
        return TraceHR(MilProperties::Set(pTarget, type, m_property, m_outputType, m_output.rgf), 44309);

    CMilExpressionValue current;
    hr = MilProperties::Get(pTarget, type, m_property, &current);
    if (FAILED(hr))
        return TraceHR(hr, 44310);
    if (m_mask.kind == MilExpressionMaskKind::Vector)
    {
        if (current.type != E::Scalar && current.type != E::Vector2 && current.type != E::Vector3 &&
            current.type != E::Vector4)
            return TraceHR(E_INVALIDARG, 44311);
    }
    else if (m_mask.kind == MilExpressionMaskKind::Matrix)
    {
        if (current.type != E::Matrix3x2 && current.type != E::Matrix4x4)
            return TraceHR(E_INVALIDARG, 44312);
    }
    else
    {
        return TraceHR(E_FAIL, 44313);
    }
    // BUG FIX: 10240 reads the value's floats past its 16 for a mask of more indices; ours fails.
    if (m_mask.cIndices > 16)
        return TraceHR(E_FAIL, 44314);
    float rgfCurrent[16], rgfOutput[16];
    GetFloats(current, rgfCurrent);
    GetFloats(m_output, rgfOutput);
    UINT cCurrent = current.GetChannelCount();
    for (UINT i = 0; i < m_mask.cIndices; ++i)
    {
        UINT index;
        hr = CMilExpressionValueStack::GetSwizzleIndex(reinterpret_cast<const BYTE *>(&m_mask), i, &index);
        if (FAILED(hr))
            return hr;
        if (index >= cCurrent || index >= 16)
            return TraceHR(E_FAIL, 44315);
        rgfCurrent[index] = rgfOutput[i];
    }
    return TraceHR(MilProperties::Set(pTarget, type, m_property, current.type, rgfCurrent), 44316);
}

// 10240's CBaseExpression::TryGetTargetValue (0x18010EF74): the target's property, as an expression source gives it.
bool CMilBaseExpressionDuce::TryGetTargetValue(CMilExpressionValue *pValue) const
{
    CMilSlaveResource *pTarget;
    MIL_RESOURCE_TYPE type;
    HRESULT hr = ResolveResource(m_hTarget, &pTarget, &type);
    if (SUCCEEDED(hr))
        hr = MilProperties::Get(pTarget, type, m_property, pValue);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 44317);
        return false;
    }
    return true;
}

// 19041 CExpressionValue::ApplyMaskToValue: extracts the masked subchannels of a target value.
HRESULT CMilBaseExpressionDuce::ApplyTargetMask(CMilExpressionValue *pValue) const
{
    if (!m_fMask || !m_mask.cIndices)
        return S_OK;
    if (m_mask.cIndices > 16)
        return TraceHR(E_FAIL, 44323);
    float rgfSrc[16], rgfDst[16];
    GetFloats(*pValue, rgfSrc);
    memset(rgfDst, 0, sizeof(rgfDst));
    UINT cSrc = pValue->GetChannelCount();
    for (UINT i = 0; i < m_mask.cIndices; ++i)
    {
        UINT index;
        HRESULT hr = CMilExpressionValueStack::GetSwizzleIndex(reinterpret_cast<const BYTE *>(&m_mask), i, &index);
        if (FAILED(hr))
            return hr;
        if (index >= cSrc || index >= 16)
            return TraceHR(E_FAIL, 44324);
        rgfDst[i] = rgfSrc[index];
    }
    UINT outType = m_outputType;
    if (!outType || GetExpressionTypeChannelCount(outType) != m_mask.cIndices)
    {
        static const UINT c_rgTypes[] = {0, E::Scalar, E::Vector2, E::Vector3, E::Vector4};
        if (m_mask.cIndices <= 4)
            outType = c_rgTypes[m_mask.cIndices];
        else if (m_mask.cIndices == 6)
            outType = E::Matrix3x2;
        else if (m_mask.cIndices == 16)
            outType = E::Matrix4x4;
        else
            return TraceHR(E_FAIL, 44327);
    }
    return pValue->Set(outType, rgfDst);
}

// 10240's CBaseExpression::SetChannelHandle (0x18010EA64).
HRESULT CMilBaseExpressionDuce::SetChannel(IMilServerChannel *pChannel)
{
    if (!m_pChannel)
    {
        pChannel->AddRef();
        m_pChannel = pChannel;
    }
    else if (m_pChannel != pChannel)
    {
        return TraceHR(E_INVALIDARG, 44318);
    }
    return S_OK;
}

// The state, and the application's message queued, when it has a callback (10240's CNotificationResource::ShouldNotify,
// then CExpressionManager::QueueAnimationStateChange 0x180102414).
HRESULT CMilBaseExpressionDuce::QueueStateChange(UINT event)
{
    m_state = event;
    if (!m_notifier.ShouldNotify())
        return S_OK;
    return TraceHR(m_pComposition->GetExpressionManager()->QueueAnimationStateChange(event, this), 44319);
}

// 10240's CBaseExpression::ProcessSetTarget (0x18010E878): without a target, the application is told at once (8, the
// binding broken, when it had one; else 16, no target). The mask keeps the low byte of its count, as 10240's does; a
// vector mask the low byte of its indices. One of another kind fails after the target is taken, unregistered.
HRESULT CMilBaseExpressionDuce::ProcessSetTarget(IMilServerChannel *pChannel, const MILCMD_BASEEXPRESSION_SETTARGET *pCmd)
{
    HRESULT hr;
    if (!pCmd->fHasTarget)
    {
        hr = NotifyAnimationStateChanged(m_fHasTarget ? MilExpressionEvent::BindingBroken : MilExpressionEvent::NoTarget);
        if (FAILED(hr))
            return TraceHR(hr, 44320);
    }
    CMilExpressionManager *pManager = m_pComposition->GetExpressionManager();
    if (m_fHasTarget)
        pManager->UnregisterExpression(this);
    m_fHasTarget = pCmd->fHasTarget != 0;
    m_hTarget = pCmd->hTarget;
    m_property = pCmd->property;
    hr = SetChannel(pChannel);
    if (FAILED(hr))
        return hr;
    m_fMask = false;
    memset(&m_mask, 0, sizeof(m_mask));
    if (pCmd->cMask)
    {
        m_mask.cIndices = static_cast<BYTE>(pCmd->cMask);
        if (pCmd->maskKind == MilExpressionMaskKind::Vector)
            m_mask.data = static_cast<BYTE>(pCmd->maskData);
        else if (pCmd->maskKind == MilExpressionMaskKind::Matrix)
            m_mask.data = pCmd->maskData;
        else
            return TraceHR(E_FAIL, 44321);
        m_mask.kind = pCmd->maskKind;
        m_fMask = true;
    }
    if (m_fHasTarget && !m_fInitialValueExpression)
    {
        hr = pManager->RegisterExpression(this);
        if (FAILED(hr))
            return TraceHR(hr, 44322);
    }
    return S_OK;
}

// 19041 CBaseExpression::ProcessSetTarget (0x180064994): outputType moved here from SETNODESINFO / SETKEYFRAMEDATA.
HRESULT CMilBaseExpressionDuce::ProcessSetTarget19041(IMilServerChannel *pChannel,
                                                      const MILCMD_BASEEXPRESSION_SETTARGET19041 *pCmd)
{
    if (pCmd->outputType)
    {
        m_outputType = pCmd->outputType;
        m_outputKind = pCmd->outputKind;
    }
    MILCMD_BASEEXPRESSION_SETTARGET base;
    base.type = MilCmdBaseExpressionSetTarget;
    base.handle = pCmd->handle;
    base.fHasTarget = pCmd->fHasTarget;
    base.hTarget = pCmd->hTarget;
    base.property = pCmd->property;
    base.maskData = pCmd->maskData;
    base.cMask = pCmd->cMask;
    base.maskKind = pCmd->maskKind;
    return ProcessSetTarget(pChannel, &base);
}

// 10240's CBaseExpression::ProcessSetBindingBroken (0x18010E7D0): no more values for the target, which it keeps; the
// application is told (8).
HRESULT CMilBaseExpressionDuce::ProcessSetBindingBroken(const MILCMD_BASEEXPRESSION_SETBINDINGBROKEN *pCmd)
{
    UNREFERENCED_PARAMETER(pCmd);
    if (!m_fHasTarget)
        return S_OK;
    m_pComposition->GetExpressionManager()->UnregisterExpression(this);
    return QueueStateChange(MilExpressionEvent::BindingBroken);
}

// 19041's CBaseExpression::SetExpressionArray (0x1801D0C90).
HRESULT CMilBaseExpressionDuce::AddExpressions(CMilSlaveHandleTable *pTable, UINT cExpressions, const void *pvData,
                                               UINT cbData, DynArray<CMilBaseExpressionDuce *, 0> *pExpressions)
{
    if (cExpressions > cbData / sizeof(HMIL_RESOURCE))
        return TraceHR(UCEERR_MALFORMEDPACKET, 44530);
    for (UINT i = 0; i < cExpressions; ++i)
    {
        HMIL_RESOURCE h;
        memcpy(&h, static_cast<const BYTE *>(pvData) + i * sizeof(h), sizeof(h));
        MIL_RESOURCE_TYPE type = pTable->GetObjectType(h);
        CMilSlaveResource *pResource = type != TYPE_NULL ? pTable->GetResource(h, type) : nullptr;
        if (!pResource || !pResource->IsOfType(TYPE_BASEEXPRESSION))
            return TraceHR(UCEERR_MALFORMEDPACKET, 44531);
        CMilBaseExpressionDuce *pExpression = static_cast<CMilBaseExpressionDuce *>(pResource);
        HRESULT hr = pExpressions->Add(pExpression);
        if (FAILED(hr))
            return TraceHR(hr, 44532);
        pExpression->AddRef();
    }
    return S_OK;
}

// 19041's CBaseExpression::ProcessAddInitialValueExpressions (0x1801DA288).
HRESULT CMilBaseExpressionDuce::ProcessAddInitialValueExpressions(
    CMilSlaveHandleTable *pTable, const MILCMD_BASEEXPRESSION_ADDINITIALVALUEEXPRESSIONS *pCmd, const void *pvData,
    UINT cbData)
{
    return TraceHR(AddExpressions(pTable, pCmd->cExpressions, pvData, cbData, &m_initialValueExpressions), 44920);
}

// 19041's command 0x19; the kernel sends it before the target.
HRESULT CMilBaseExpressionDuce::ProcessSetInitialValueExpression()
{
    m_fInitialValueExpression = true;
    return S_OK;
}

// The part of 19041's CBaseExpression::CalculateValue (0x180073980) before its worker.
HRESULT CMilBaseExpressionDuce::CalculateInitialValues(CMilExpressionValueStack *pStack, UINT64 frame)
{
    if (m_fInitialValuesSet)
        return S_OK;
    for (UINT i = 0; i < m_initialValueExpressions.GetCount(); ++i)
    {
        CMilBaseExpressionDuce *pExpression = m_initialValueExpressions[i];
        bool fCycle = false;
        HRESULT hr = pExpression->CalculateValue(pStack, frame, &fCycle);
        if (FAILED(hr))
            return TraceHR(hr, 44921);
        m_pComposition->GetExpressionManager()->UnregisterExpression(pExpression);
    }
    m_fInitialValuesSet = true;
    return S_OK;
}

// 10240's CNotificationResource::ProcessSetCallbackId (0x180111AA8).
HRESULT CMilBaseExpressionDuce::ProcessSetCallbackId(IMilServerChannel *pChannel,
                                                     const MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID *pCmd)
{
    m_notifier.SetCallbackId(pChannel, pCmd->callbackId);
    return S_OK;
}

// 19041's CInteractionTracker::StopCustomAnimation (0x1801CCB18), of the animation.
void CMilBaseExpressionDuce::Detach()
{
    m_fDetached = true;
    SetCounted(false);
}

// 19041's CConditionalExpression::CalculateConditionValue (0x1801BD344): the worker's value alone.
HRESULT CMilBaseExpressionDuce::CalculateDetached(CMilExpressionValueStack *pStack, UINT64 frame)
{
    if (m_computingFrame == frame && s_recursionLevel > 16)
        return TraceHR(E_FAIL, 44998);
    const UINT depth = pStack->GetDepth();
    bool fCycle = false;
    ++s_recursionLevel;
    HRESULT hr = CalculateValueWorker(pStack, frame, &fCycle);
    --s_recursionLevel;
    if (SUCCEEDED(hr) && pStack->GetDepth() != depth + 1)
        hr = E_FAIL;
    while (FAILED(hr) && pStack->GetDepth() > depth)
        pStack->Pop();
    return FAILED(hr) ? TraceHR(hr, 44999) : S_OK;
}

// 10240's CBaseExpression::NotifyAnimationStateChanged (0x18010E508): the event and the target's value; without one (no
// target, or one that gives none), 16 and a scalar 0. 10240 sends to the callback's address even without a callback
// (CoreUICallSend to address 0); ours sends only with one (CMilNotifier::Post).
HRESULT CMilBaseExpressionDuce::NotifyAnimationStateChanged(UINT event)
{
    static const float c_none = 0.0f;           // a path is no value
    CMilExpressionValue value;
    if ((event == MilExpressionEvent::BindingBroken && !m_fHasTarget) || event == MilExpressionEvent::NoTarget ||
        !(m_outputKind == MilExpressionKind::Path ? SUCCEEDED(value.Set(E::Scalar, &c_none))
                                                  : TryGetTargetValue(&value)))
    {
        event = MilExpressionEvent::NoTarget;
        value.Reset();
    }
    if (!value.GetChannelCount())
        return TraceHR(E_INVALIDARG, 44323);
    MIL_MESSAGE message;
    memset(&message, 0, sizeof(message));
    message.type = MilMessageClass::ExpressionStateChange;
    message.expressionStateChange.event = event;
    message.expressionStateChange.valueType = value.type;
    message.expressionStateChange.pValue = value.rgf;
    m_notifier.Post(&message);
    return S_OK;
}
