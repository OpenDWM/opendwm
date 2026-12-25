#pragma once

#include "CSecondaryWindowRepresentation.h"
#include "D2DMath.h"

class CFlip3D;
class CResource;
class CWindowData;

// docs/Flip3DWindow.md: one window in the Flip3D view. The elements live in CFlip3D's generic table (keyed by
// m_pWindowData) and are linked into its list (head = back, tail = front). Its SWR draws the window as a 3D model.
struct Flip3DWindow : public ISecondaryWindowRepresentationChangedListener
{
    Flip3DWindow();
    ~Flip3DWindow();

    HRESULT EnsureResources(bool fMirrored, CResource **ppModel);
    void OnOriginalRectUpdated(CFlip3D *pFlip3D, const CSecondaryWindowRepresentation *pSWR);
    HRESULT UpdateAlpha(const CFlip3D *pFlip3D, int index);
    HRESULT UpdateTransform();

    // ISecondaryWindowRepresentationChangedListener
    void OnSWRInvalidated(const CSecondaryWindowRepresentation *pSWR) override;
    void OnSizeChanged(const CSecondaryWindowRepresentation *pSWR) override;

    static Flip3DWindow *FromLink(LIST_ENTRY *pLink)
    {
        return pLink ? CONTAINING_RECORD(pLink, Flip3DWindow, m_link) : nullptr;
    }

    LIST_ENTRY m_link;                          // +0x08
    CWindowData *m_pWindowData;                 // +0x18 the table key
    MilPointAndSizeF m_rc2D;                    // +0x20 the window in the 2D (desktop) layout, in world units
    D2DVector3 m_pos;                           // +0x30 world position of the quad's corner
    D2DVector2 m_extent;                        // +0x3C the quad's size in world units
    D2DVector2 m_size;                          // +0x44 the normalized size in the 3D layout
    RECT m_rcMinimize;                          // +0x4C the taskbar button (minimized windows)
    int m_depth;                                // +0x5C 0 = front, -1, -2, ... towards the back
    CSecondaryWindowRepresentation *m_pSWR;     // +0x60
    BYTE m_fInView;                             // +0x68 among the frontmost m_cMaxVisible windows
    BYTE m_fMirrored;                           // +0x69 RTL
};
static_assert(offsetof(Flip3DWindow, m_link) == 0x08, "Flip3DWindow layout");
static_assert(offsetof(Flip3DWindow, m_pWindowData) == 0x18, "Flip3DWindow layout");
static_assert(offsetof(Flip3DWindow, m_pos) == 0x30, "Flip3DWindow layout");
static_assert(offsetof(Flip3DWindow, m_extent) == 0x3C, "Flip3DWindow layout");
static_assert(offsetof(Flip3DWindow, m_rcMinimize) == 0x4C, "Flip3DWindow layout");
static_assert(offsetof(Flip3DWindow, m_pSWR) == 0x60, "Flip3DWindow layout");
static_assert(sizeof(Flip3DWindow) == 0x70, "Flip3DWindow layout");
