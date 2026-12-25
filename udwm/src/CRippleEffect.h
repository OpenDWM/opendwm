#pragma once

#include "CVisual.h"
#include "CTimeline.h"

class CBitmapSource;
class CImage;

// docs/CRippleEffect.md: Aero Snap's ripple at the grab point, a 12-frame flip-book from the theme (part 69).
class CRippleEffect : public CVisual
{
public:
    HRESULT ValidateVisual() override;                                          // 3
    HRESULT OnGlobalTimeUpdated() override;                                     // 12

    HRESULT Start(const POINT *ppt, float duration);
    HRESULT Stop();

    CRippleEffect();

protected:
    ~CRippleEffect() override;

    HRESULT Initialize(MIL_CHANNEL__ *const pChannel) override;                 // 1

    HRESULT RegisterGlobalTimer();
    HRESULT UnRegisterGlobalTimer();
    HRESULT UpdateTransition();

    template <typename T, typename... Args> friend T *HeapNew(Args... args);
    friend class CWindowArrangementTransition;     // creates and initializes it

public:
    POINT m_ptOrigin;                   // +0xE0 the ripple's centre
    SIZE m_sizeFrame;                   // +0xE8 frame 0's size, DPI-scaled
    float m_duration;                   // +0xF0
    CTimeline<float> *m_pTimeline;      // +0xF8 progress 0..1
    BYTE m_fTimerRegistered;            // +0x100
    CImage *m_pImage;                   // +0x108
    CBitmapSource *m_rgpFrames[12];     // +0x110
};
static_assert(offsetof(CRippleEffect, m_ptOrigin) == 0xE0, "CRippleEffect layout");
static_assert(offsetof(CRippleEffect, m_pTimeline) == 0xF8, "CRippleEffect layout");
static_assert(offsetof(CRippleEffect, m_pImage) == 0x108, "CRippleEffect layout");
static_assert(offsetof(CRippleEffect, m_rgpFrames) == 0x110, "CRippleEffect layout");
static_assert(sizeof(CRippleEffect) == 0x170, "CRippleEffect layout");
