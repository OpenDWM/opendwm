#pragma once

#include "udwm.h"

class CAnimatedGlassSheet;
class CRippleEffect;
class CWindowData;
struct MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION;

// docs/CWindowArrangementTransition.md: the Aero Snap transition. While a window is dragged to a snap position,
// a glass sheet under it grows from the grab point to the target rectangle and a ripple plays over it.
class CWindowArrangementTransition
{
public:
    CWindowArrangementTransition();
    ~CWindowArrangementTransition();

    HRESULT OnWindowArrangementStart(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage);
    HRESULT OnWindowArrangementContinue(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage);
    HRESULT OnWindowArrangementEnd(const MILCMD_DWM_WINDOWARRANGEMENTNOTIFICATION *pMessage);
    HRESULT OnWindowDestroyed();

private:
    HRESULT EnsureAnimationObjects();
    bool ShouldShowTransition(CWindowData *pWindowData);

public:
    CAnimatedGlassSheet *m_pSheet;  // +0x00
    CRippleEffect *m_pRipple;       // +0x08
    HWND m_hwnd;                    // +0x10 the window being arranged
    BYTE m_fActive;                 // +0x18 between a shown start and the end
};
static_assert(offsetof(CWindowArrangementTransition, m_hwnd) == 0x10, "CWindowArrangementTransition layout");
static_assert(sizeof(CWindowArrangementTransition) == 0x20, "CWindowArrangementTransition layout");
