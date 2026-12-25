#include "CButton.h"
#include "CBitmapSource.h"
#include "CDesktopManager.h"
#include "CMeshButton.h"
#include "Globals.h"
#include "UdwmEtw.h"

// 0x7FF72FB207C CButton::CButton
CButton::CButton()
{
    m_stateBits |= CBUTTON_ENABLED;
}

// 0x7FF72FBB814 CButton::~CButton
CButton::~CButton()
{
    DeactivateTimeline(&m_pCrossfade);
    if (m_pMeshA)
        m_pMeshA->DisconnectFromParent();
    ReleaseInterface(m_pGlow);
    ReleaseInterface(m_pMeshA);
    ReleaseInterface(m_pMeshB);
    m_images.ReleaseContents(true);
    m_centeredImages.ReleaseContents(true);
}

// 0x7FF72FB1E50 CButton::Initialize
// Mesh B sits below mesh A and fills the button.
HRESULT CButton::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CMesh2DVisual::Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x3A);
        return hr;
    }
    hr = CMeshButton::Create(pChannel, &m_pMeshA);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x3C);
        return hr;
    }
    hr = CMeshButton::Create(pChannel, &m_pMeshB);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x3D);
        return hr;
    }
    hr = AddMeshImage(m_pMeshB);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x43);
        return hr;
    }
    hr = AddMeshImage(m_pMeshA);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x44);
        return hr;
    }

    MARGINS fill = {};
    m_pMeshB->SetInsetFromParent(fill);
    return hr;
}

// 0x7FF72FA93F0 CButton::ValidateVisual
HRESULT CButton::ValidateVisual()
{
    if (m_dirtyFlags & CBUTTON_DIRTY_CROSSFADE)
    {
        if (!(m_dirtyFlags & CBUTTON_DIRTY_REDRAW))
            UpdateCrossfade();
        m_dirtyFlags &= ~CBUTTON_DIRTY_CROSSFADE;
    }

    HRESULT hr;
    if (m_dirtyFlags & CBUTTON_DIRTY_REDRAW)
    {
        hr = RedrawVisual();
        if (FAILED(hr))
        {
            MilTrace(hr, 0xE4);
            return hr;
        }
        m_dirtyFlags &= ~CBUTTON_DIRTY_REDRAW;
    }

    hr = CVisual::ValidateVisual();
    if (FAILED(hr))
        MilTrace(hr, 0xE8);
    return hr;
}

// 0x7FF72FA9960 CButton::RedrawVisual
// Picks the state from the mouse and enable bits. Hover changes on an enabled button cross-fade: mesh A shows the
// new state, mesh B the previous one. Mesh A lives in the button's own mesh while it cross-fades or shows
// hover/pressed, and in the parent's (the frame) mesh otherwise. When a change happens during a fade, mesh B now
// shows the state that was fading in, so it starts from the incoming value and mesh A from the outgoing one.
HRESULT CButton::RedrawVisual()
{
    ButtonStates previous = m_state;
    if (!(m_stateBits & CBUTTON_ENABLED))
        m_state = Disabled;
    else if (m_stateBits & CBUTTON_HOVER)
        m_state = (m_stateBits & CBUTTON_PRESSED) ? Pressed : Hover;
    else
        m_state = Normal;

    HRESULT hr = DrawStateW(m_pMeshA, m_state);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x14D);
        return hr;
    }

    bool fAnimate = (m_state == Normal && previous == Hover) || (m_state == Hover && previous == Normal);
    CMesh2DVisual *pMesh = (fAnimate || (m_state != Normal && m_state != Disabled))
                           ? static_cast<CMesh2DVisual *>(this) : static_cast<CMesh2DVisual *>(m_pParent);
    if (pMesh != m_pMeshA->m_pOwner)
    {
        m_pMeshA->DisconnectFromParent();
        hr = pMesh->AddMeshImage(m_pMeshA);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x164);
            return hr;
        }
        UpdateMeshPositionAndSize();
    }

    if (fAnimate)
    {
        if (!m_pCrossfade || m_pCrossfade->IsFinished())
        {
            m_opacityB = 1.0f;
        }
        else
        {
            float incoming, outgoing;
            ComputeFadeValues(&incoming, &outgoing);
            m_opacityB = incoming;
            m_opacityA = outgoing;
        }
        m_pMeshA->SetOpacity(m_opacityA);
        m_pMeshB->SetOpacity(m_opacityB);

        hr = DrawStateW(m_pMeshB, previous);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x17A);
            return hr;
        }
        hr = ActivateTimeline(&m_pCrossfade, (double)0.16f, 0.0f, 1.0f, 0);
        if (FAILED(hr))
            MilTrace(hr, 0x17C);
    }
    else
    {
        DeactivateTimeline(&m_pCrossfade);
        hr = DrawStateW(m_pMeshB, Blank);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x189);
            return hr;
        }
        m_pMeshA->SetOpacity(1.0f);
        m_pMeshB->SetOpacity(0.0f);
    }
    return hr;
}

// 0x7FF72FA9A60 CButton::DrawStateW
// A ghosted (hung) window's buttons always show the hover images. Hover and pressed bring the button to the
// front and add the glow when drop shadows are on.
HRESULT CButton::DrawStateW(CMeshButton *pMesh, ButtonStates state)
{
    CBitmapSource *pImage = nullptr;
    CBitmapSource *pCentered = nullptr;
    CBitmapSource *pGlow = nullptr;
    HRESULT hr = S_OK;

    if (state != Blank && m_images.GetCount() >= 4)
    {
        UINT index = (m_stateBits & CBUTTON_GHOST) ? Hover : state;
        pImage = m_images[index];
        if (m_centeredImages.GetCount() >= 4)
            pCentered = m_centeredImages[index];
    }

    if ((state == Hover || state == Pressed) && m_pGlow && CDesktopManager::s_pDesktopManagerInstance->m_fDropShadow)
    {
        hr = MoveToFront();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1C0);
            return hr;
        }
        pGlow = m_pGlow;
    }

    pMesh->SetBitmapSource(pImage);
    pMesh->SetCenteredImage(pCentered);
    pMesh->SetGlowImage(pGlow);
    pMesh->SetReverseRTLMirror((m_stateBits & CBUTTON_REVERSEMIRROR) != 0);
    return hr;
}

// 0x7FF72FA9C44 CButton::SetEnabled
void CButton::SetEnabled(bool fEnabled)
{
    if (((m_stateBits & CBUTTON_ENABLED) != 0) != fEnabled)
    {
        m_stateBits ^= CBUTTON_ENABLED;
        SetDirtyFlags(CBUTTON_DIRTY_REDRAW);
    }
}

// 0x7FF72FA9C68 CButton::SetVisualStates
HRESULT CButton::SetVisualStates(const CBitmapSourceArray &images, const CBitmapSourceArray &centeredImages,
                                 CBitmapSource *pGlow)
{
    HRESULT hr = S_OK;
    bool fChanged = false;

    if (!(m_images == images))
    {
        hr = m_images.CopyAndAddRef(images);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x60);
            return hr;
        }
        fChanged = true;
    }
    if (!(m_centeredImages == centeredImages))
    {
        hr = m_centeredImages.CopyAndAddRef(centeredImages);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x66);
            return hr;
        }
        fChanged = true;
    }
    if (m_pGlow != pGlow)
    {
        ReplaceInterface(m_pGlow, pGlow);
        fChanged = true;
    }

    if (fChanged)
        SetDirtyFlags(CBUTTON_DIRTY_REDRAW);
    return hr;
}

// 0x7FF72FB178C CButton::UpdateMeshPositionAndSize
// Mesh A covers the button: at the origin inside the button's own mesh, at the button's offset in the parent's.
void CButton::UpdateMeshPositionAndSize()
{
    m_pMeshA->SetSize(m_size);
    POINT ptOrigin = { 0, 0 };
    m_pMeshA->SetOffset(m_pMeshA->m_pOwner == this ? ptOrigin : m_offset);
}

// 0x7FF72FB17CC CButton::UpdateLayout
HRESULT CButton::UpdateLayout()
{
    HRESULT hr = CMesh2DVisual::UpdateLayout();
    if (FAILED(hr))
        MilTrace(hr, 0xF7);
    else
        UpdateMeshPositionAndSize();
    return hr;
}

// 0x7FF72FB1804 CButton::UpdateOffset
HRESULT CButton::UpdateOffset()
{
    HRESULT hr = CVisual::UpdateOffset();
    if (FAILED(hr))
        MilTrace(hr, 0x108);
    else
        UpdateMeshPositionAndSize();
    return hr;
}

// 0x7FF72FBD950 CButton::OnMouseLeftButton
void CButton::OnMouseLeftButton(bool fDown)
{
    if (((m_stateBits & CBUTTON_PRESSED) != 0) != fDown)
    {
        m_stateBits ^= CBUTTON_PRESSED;
        SetDirtyFlags(CBUTTON_DIRTY_REDRAW);
    }
}

// 0x7FF72FBD978 CButton::OnMouseLeave
// Also drops the pressed and capture bits.
void CButton::OnMouseLeave()
{
    m_stateBits &= 0xF1;
    SetDirtyFlags(CBUTTON_DIRTY_REDRAW);
}

// 0x7FF72FBDBD0 CButton::OnMouseEnter
void CButton::OnMouseEnter()
{
    m_stateBits |= CBUTTON_HOVER;
    SetDirtyFlags(CBUTTON_DIRTY_REDRAW);
}

// 0x7FF72FBDC00 CButton::SetMouseCapture
void CButton::SetMouseCapture(bool fCapture)
{
    if (((m_stateBits & CBUTTON_CAPTURE) != 0) != fCapture)
    {
        m_stateBits ^= CBUTTON_CAPTURE;
        SetDirtyFlags(CBUTTON_DIRTY_REDRAW);
    }
}

// 0x7FF72FC4DC4 CButton::SetReverseRTLMirror
void CButton::SetReverseRTLMirror(bool fReverse)
{
    if (((m_stateBits & CBUTTON_REVERSEMIRROR) != 0) != fReverse)
    {
        m_stateBits ^= CBUTTON_REVERSEMIRROR;
        SetDirtyFlags(CBUTTON_DIRTY_REDRAW);
    }
}

// 0x7FF72FD12A4 CButton::SetGhost
void CButton::SetGhost()
{
    m_stateBits |= CBUTTON_GHOST;
    SetDirtyFlags(CBUTTON_DIRTY_REDRAW);
}

// 0x7FF72FBDD68 CButton::ActivateTimeline
// Creates the timeline and registers for clock ticks. An existing (running) timeline is restarted with a zero
// duration, as in the original, which ends that fade at once.
HRESULT CButton::ActivateTimeline(CTimeline<float> **ppTimeline, double duration, float from, float to, int easing)
{
    EtwAnimationStart(UdwmAnimationCaptionButton);

    if (*ppTimeline)
    {
        (*ppTimeline)->Restart(0.0);
        return S_OK;
    }

    *ppTimeline = HeapNew<CTimeline<float>>(duration, from, to - from, easing);
    if (!*ppTimeline)
    {
        MilTrace(E_OUTOFMEMORY, 0x212);
        return E_OUTOFMEMORY;
    }
    CDesktopManager::RegisterForGlobalTimeChangeNotification(this);
    return S_OK;
}

// 0x7FF72FA7A6C CButton::DeactivateTimeline
void CButton::DeactivateTimeline(CTimeline<float> **ppTimeline)
{
    if (!*ppTimeline)
        return;

    EtwAnimationStop(UdwmAnimationCaptionButton);
    CDesktopManager::UnregisterForGlobalTimeChangeNotification(this);
    ReleaseInterface(*ppTimeline);
}

// 0x7FF72FBDEAC CButton::ComputeFadeValues
// The incoming image reaches full opacity at half time; the outgoing one fades over the whole time.
void CButton::ComputeFadeValues(float *pIncoming, float *pOutgoing)
{
    float t = m_pCrossfade->GetCurrentValue();
    float incoming = (1.0f - m_opacityA) * (t * 2.0f) + m_opacityA;
    *pIncoming = incoming;
    *pOutgoing = (1.0f - t) * m_opacityB;
    if (incoming > 1.0f)
        *pIncoming = 1.0f;
}

// 0x7FF72FBDF30 CButton::OnGlobalTimeUpdated
HRESULT CButton::OnGlobalTimeUpdated()
{
    SetDirtyFlags(CBUTTON_DIRTY_CROSSFADE);
    return S_OK;
}

// 0x7FF72FBDF68 CButton::UpdateCrossfade
// A finished fade is replaced by a redraw, which settles the meshes on the final state.
void CButton::UpdateCrossfade()
{
    if (m_pCrossfade->IsFinished())
    {
        DeactivateTimeline(&m_pCrossfade);
        SetDirtyFlags(CBUTTON_DIRTY_REDRAW);
    }
    else
    {
        float incoming, outgoing;
        ComputeFadeValues(&incoming, &outgoing);
        m_pMeshA->SetOpacity(incoming);
        m_pMeshB->SetOpacity(outgoing);
    }
}
