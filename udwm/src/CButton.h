#pragma once

#include "CMesh2DVisual.h"
#include "CBitmapSourceArray.h"
#include "CTimeline.h"

class CMeshButton;

// CButton dirty bits.
enum : DWORD
{
    CBUTTON_DIRTY_REDRAW    = 0x8000,
    CBUTTON_DIRTY_CROSSFADE = 0x10000,
};

// CButton::m_stateBits.
enum : BYTE
{
    CBUTTON_ENABLED         = 0x01,
    CBUTTON_HOVER           = 0x02,
    CBUTTON_PRESSED         = 0x04,
    CBUTTON_CAPTURE         = 0x08,
    CBUTTON_GHOST           = 0x10,
    CBUTTON_REVERSEMIRROR   = 0x20,
};

// docs/CButton.md: a caption button. Two mesh images cross-fade between the previous and the current state
// (0.16 s) when the hover state changes.
class CButton : public CMesh2DVisual
{
public:
    enum ButtonStates
    {
        Normal = 0,
        Hover = 1,
        Pressed = 2,
        Disabled = 3,
        Blank = 4,
    };

    HRESULT ValidateVisual() override;
    HRESULT UpdateLayout() override;
    void OnMouseEnter() override;
    void OnMouseLeave() override;
    void OnMouseLeftButton(bool fDown) override;
    HRESULT OnGlobalTimeUpdated() override;

    void SetEnabled(bool fEnabled);
    HRESULT SetVisualStates(const CBitmapSourceArray &images, const CBitmapSourceArray &centeredImages,
                            CBitmapSource *pGlow);
    void SetMouseCapture(bool fCapture);
    void SetReverseRTLMirror(bool fReverse);
    void SetGhost();

    HRESULT Initialize(MIL_CHANNEL__ *const pChannel) override;

protected:
    CButton();
    ~CButton() override;

    HRESULT UpdateOffset() override;

    HRESULT RedrawVisual();
    HRESULT DrawStateW(CMeshButton *pMesh, ButtonStates state);
    void UpdateMeshPositionAndSize();
    HRESULT ActivateTimeline(CTimeline<float> **ppTimeline, double duration, float from, float to, int easing);
    void DeactivateTimeline(CTimeline<float> **ppTimeline);
    void ComputeFadeValues(float *pIncoming, float *pOutgoing);
    void UpdateCrossfade();

    template <typename T, typename... Args> friend T *HeapNew(Args... args);

public:
    BYTE m_stateBits;                       // +0x108
    CMeshButton *m_pMeshA;                  // +0x110 the current state
    CMeshButton *m_pMeshB;                  // +0x118 the previous state, fading out
    CBitmapSourceArray m_images;            // +0x120 normal, hover, pressed, disabled
    CBitmapSourceArray m_centeredImages;    // +0x140 the glyph for each state
    CBitmapSource *m_pGlow;                 // +0x160
    ButtonStates m_state;                   // +0x168
    float m_opacityA;                       // +0x16C start of the incoming fade
    float m_opacityB;                       // +0x170 start of the outgoing fade
    CTimeline<float> *m_pCrossfade;         // +0x178
};
static_assert(offsetof(CButton, m_pMeshA) == 0x110, "CButton layout");
static_assert(offsetof(CButton, m_pGlow) == 0x160, "CButton layout");
static_assert(offsetof(CButton, m_pCrossfade) == 0x178, "CButton layout");
static_assert(sizeof(CButton) == 0x180, "CButton layout");
