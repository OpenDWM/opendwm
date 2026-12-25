#pragma once

#include "CBaseObject.h"
#include "CVisual.h"
#include "milcore.h"

class CResource;

// docs/CFullScreenMagnifier.md: the full-screen magnifier. Scales and offsets the desktop's colour-root visual
// and sets its colour transform: PORT10, the magnifier's colour effect after the colour filter.
class CFullScreenMagnifier : public CBaseObject
{
public:
    static HRESULT Create(MIL_CHANNEL__ *pChannel, CResource *pRenderTarget, CVisual *pDesktopVisual,
                          CFullScreenMagnifier **ppMagnifier);

    HRESULT SetRenderTarget(CResource *pRenderTarget);
    HRESULT OnSetDesktopColorEffect(const MilColorTransform &transform);
    HRESULT OnSetDesktopColorFilter(const MilColorTransform &transform);    // PORT10: not in the original
    HRESULT OnSetDesktopMagnificationFactor(double factor, int dx, int dy);

protected:
    CFullScreenMagnifier(MIL_CHANNEL__ *pChannel, CResource *pRenderTarget, CVisual *pDesktopVisual);
    ~CFullScreenMagnifier() override;
    HRESULT Initialize();
    HRESULT UpdateSettings(double factor, double dx, double dy);
    HRESULT UpdateColorTransform();     // PORT10: not in the original

    template <typename T, typename... Args> friend T *HeapNew(Args... args);

public:
    MIL_CHANNEL__ *m_pChannel;      // +0x10 not used
    CResource *m_pRenderTarget;     // +0x18 receives the clear colour
    CVisual *m_pDesktopVisual;      // +0x20 CDesktopManager's colour root
    double m_factor;                // +0x28
    double m_offsetX;               // +0x30
    double m_offsetY;               // +0x38
    // PORT10: not in the original, which gives the visual the effect at once.
    MilColorTransform m_colorEffect;    // the magnifier's (OnSetDesktopColorEffect)
    MilColorTransform m_colorFilter;    // the colour filter (OnSetDesktopColorFilter): identity on Windows 7
};
static_assert(offsetof(CFullScreenMagnifier, m_factor) == 0x28, "CFullScreenMagnifier layout");
static_assert(offsetof(CFullScreenMagnifier, m_colorEffect) == 0x40, "CFullScreenMagnifier layout");
