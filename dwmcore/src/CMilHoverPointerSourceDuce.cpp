// docs/CMilInteractionDuce.md (OpenDWM; 19041's CHoverPointerSource)

#include "CMilHoverPointerSourceDuce.h"

#include "CComposition.h"
#include "WPF.h"

HoverPoint::HoverPoint(CComposition *pComposition) : m_cRef(1), m_pComposition(pComposition)
{
    InitializeSRWLock(&m_lock);
    m_rgPoint[0] = m_rgPoint[1] = 0.0f;
}

void HoverPoint::Release()
{
    if (!InterlockedDecrement(&m_cRef))
    {
        this->~HoverPoint();
        WPF::g_pProcessHeap->Free(this);
    }
}

void HoverPoint::Close()
{
    AcquireSRWLockExclusive(&m_lock);
    m_pComposition = nullptr;
    ReleaseSRWLockExclusive(&m_lock);
}

// 19041's CHoverPointerSource::PushHoverPointer (0x1800AA1D0), which posts the point to the composition thread.
void HoverPoint::Set(float x, float y)
{
    AcquireSRWLockExclusive(&m_lock);
    if (m_rgPoint[0] != x || m_rgPoint[1] != y)
    {
        m_rgPoint[0] = x;
        m_rgPoint[1] = y;
        if (m_pComposition)
        {
            m_pComposition->GetExpressionManager()->SetChanged();
            m_pComposition->ScheduleCompositionPass();
        }
    }
    ReleaseSRWLockExclusive(&m_lock);
}

void HoverPoint::Get(float *pPoint)
{
    AcquireSRWLockShared(&m_lock);
    pPoint[0] = m_rgPoint[0];
    pPoint[1] = m_rgPoint[1];
    ReleaseSRWLockShared(&m_lock);
}

CMilHoverPointerSourceDuce::CMilHoverPointerSourceDuce(CComposition *pComposition)
    : m_pPoint(HeapNew<HoverPoint>(pComposition))
{
}

CMilHoverPointerSourceDuce::~CMilHoverPointerSourceDuce()
{
    if (m_pPoint)
    {
        m_pPoint->Close();
        m_pPoint->Release();
    }
}

bool CMilHoverPointerSourceDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_HOVERPOINTERSOURCE;
}

HRESULT CMilHoverPointerSourceDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    if (property != MilAnimatedProperty::HoverPoint)
        return TraceHR(E_INVALIDARG, 45065);
    float rgPoint[2] = {};
    if (m_pPoint)
        m_pPoint->Get(rgPoint);
    pValue->Set(MilExpressionType::Vector2, rgPoint);
    return S_OK;
}
