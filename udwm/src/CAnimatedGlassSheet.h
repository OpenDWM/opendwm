#pragma once

#include "CMesh2DVisual.h"
#include "CTimeline.h"

class CMeshImage;

// The transition dirty bit of the animated visuals (CAnimatedGlassSheet, CRippleEffect): set on every clock tick.
const DWORD VISUAL_DIRTY_TRANSITION = 0x4000;

// docs/CAnimatedGlassSheet.md: Aero Snap's glass sheet. A rounded glass rectangle drawn from the frame parts
// 15..26 around an environment-map image; its rectangle and opacity animate on the global clock.
class CAnimatedGlassSheet : public CMesh2DVisual
{
public:
    HRESULT ValidateVisual() override;                                          // 3
    HRESULT OnGlobalTimeUpdated() override;                                     // 12
    void Hide() override;                                                       // 13

    HRESULT StopAnimation();
    HRESULT StartRectAnimation(const RECT *prcFrom, const RECT *prcTo, float duration);
    HRESULT StartAlphaAnimation(float from, float to, float duration);
    HRESULT UpdateRectAnimation(const RECT *prcTo, float duration);
    HRESULT UpdateAlphaAnimation(float to, float duration);

    CAnimatedGlassSheet();

protected:
    ~CAnimatedGlassSheet() override;

    HRESULT Initialize(MIL_CHANNEL__ *const pChannel) override;                 // 1

    HRESULT RegisterGlobalTimer();
    HRESULT UnRegisterGlobalTimer();
    LONG ClampValue(LONG a, LONG b, LONG value);
    HRESULT UpdateTransition();
    void OnRectUpdated(const RECT *prc);
    void OnAlphaUpdated(float alpha);
    void OnEnvironmentMapUpdated(const RECT *prc);
    HRESULT AdjustTargetRect();
    void LayOutFrame(double scale);

    template <typename T, typename... Args> friend T *HeapNew(Args... args);
    friend class CWindowArrangementTransition;     // creates and initializes it

public:
    CMeshImage *m_rgpFrameImages[12];       // +0x108 frame parts 15..26
    CMeshImage *m_pEnvImage;                // +0x168 frame part 0, clipped to a round rect
    RECT m_rcFrom;                          // +0x170
    RECT m_rcTarget;                        // +0x180 as requested
    RECT m_rcAdjusted;                      // +0x190 what the animation lands on (AdjustTargetRect)
    CTimeline<float> *m_pRectTimeline;      // +0x1A0 progress 0..1
    float m_alphaFrom;                      // +0x1A8
    float m_alphaTo;                        // +0x1AC
    CTimeline<float> *m_pAlphaTimeline;     // +0x1B0
    MARGINS m_outerInsets;                  // +0x1B8 written by Initialize, not read
    MARGINS m_insets;                       // +0x1C8 the frame's thickness outside the sheet's rectangle
    BYTE m_fTimerRegistered;                // +0x1D8
    BYTE m_fMirrored;                       // +0x1D9 never set
    double m_scale;                         // +0x1E0 PORT10: LayOutFrame's
};
static_assert(offsetof(CAnimatedGlassSheet, m_rgpFrameImages) == 0x108, "CAnimatedGlassSheet layout");
static_assert(offsetof(CAnimatedGlassSheet, m_rcFrom) == 0x170, "CAnimatedGlassSheet layout");
static_assert(offsetof(CAnimatedGlassSheet, m_pRectTimeline) == 0x1A0, "CAnimatedGlassSheet layout");
static_assert(offsetof(CAnimatedGlassSheet, m_pAlphaTimeline) == 0x1B0, "CAnimatedGlassSheet layout");
static_assert(offsetof(CAnimatedGlassSheet, m_insets) == 0x1C8, "CAnimatedGlassSheet layout");
static_assert(offsetof(CAnimatedGlassSheet, m_fTimerRegistered) == 0x1D8, "CAnimatedGlassSheet layout");
static_assert(sizeof(CAnimatedGlassSheet) == 0x1E8, "CAnimatedGlassSheet layout");
