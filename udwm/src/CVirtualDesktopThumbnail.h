#pragma once

// PORT10: not in the original (docs/dcomp-plan.md D5b). A virtual desktop drawn in an application's DirectComposition
// tree: Task View's previews of the user's virtual desktops, which 10240's shell makes with dwmapi's
// DwmpCreateSharedVirtualDesktopVisual and fills with DwmpUpdateSharedVirtualDesktopVisual.
//
// 10240 (udwm CDCompVirtualDesktopThumbnailData 0x180076FC8, CVirtualDesktopThumbnail 0x180077818, CDesktopThumbnailBase
// 0x180097F74) clones each window's visual tree (CTopLevelWindow::CloneVisualTreeForLivePreview) and draws the clones
// through a cached visual image of the screen's part rcSource, at the size asked. Ours is made of Windows 7's parts: a
// thumbnail of each window (CThumbnailVisual, as DwmRegisterThumbnail's, from a CThumbnailData of its own that no table
// holds) at the window's place, under a root visual scaled from rcSource to that size and clipped to it, which goes under
// the application's shared visual as a shared thumbnail's does (dwmcore's VISUAL_ATTACHTOSHAREDVISUAL).
//
// The windows, bottom to top as the window list holds them (10240's CDesktopThumbnailBase::_SnapshotWindows 0x1800999E0
// and CVirtualDesktopThumbnail::v_ShouldIncludeInSnapshot 0x180099C20): shown (a top-level visual), visible, not
// minimized, not excluded from peek (10240: from live preview, as its shell's own windows are), and then those of the
// included list, or else those not cloaked and not in the excluded list. A window is looked up in the lists by its
// representative, as there: its visible owner while it is not WS_EX_APPWINDOW. The set is taken again at each update, as
// 10240's (UpdateWindowClones); a window's destruction takes it out at once (NotifyWindowDestruction 0x180098E90); the
// windows' content and size are live in between.

#include "udwm.h"
#include <dwmapi.h>
#include "DynArrayImpl.h"

class CResource;
class CThumbnailData;
class CVisual;
class CWindowData;

class CVirtualDesktopThumbnail
{
public:
    static HRESULT Create(LARGE_INTEGER id, CWindowData *pDestination, CVirtualDesktopThumbnail **ppThumbnail);
    ~CVirtualDesktopThumbnail();
    static void __cdecl operator delete(void *pv);

    // The root visual into, and out of, the shared visual hShared names (dwmcore takes the handle).
    HRESULT AttachToSharedVisual(HANDLE hShared);
    void DetachFromSharedVisual();
    // 10240's UpdateSharedVirtualDesktopVisual (udwm 0x18007A130): the lists, the screen's part and the size it is shown
    // at; then the windows of pWindows (CWindowList's list, bottom to top) are taken again. E_INVALIDARG when the
    // destination is not excluded from peek (10240's EnsureThumbnailVisual 0x180078270) or the parts are empty.
    HRESULT Update(CWindowData *const *ppIncluded, UINT cIncluded, CWindowData *const *ppExcluded, UINT cExcluded,
                   const RECT &rcSource, SIZE size, const LIST_ENTRY *pWindows);
    // DwmUpdateThumbnailProperties on its id: its visibility and opacity (the rest is the update's).
    HRESULT UpdateProperties(const DWM_THUMBNAIL_PROPERTIES &properties);
    void OnWindowDestroyed(CWindowData *pWindowData);
    HRESULT Render();

    UINT GetWindowCount() const { return m_windows.GetCount(); }
    CWindowData *GetWindow(UINT i) const;
    CVisual *GetRoot() const { return m_pRoot; }

    LARGE_INTEGER m_id;             // {the thumbnail's id, the application's process id}
    CWindowData *m_pDestination;    // the application's window (not referenced: its destruction drops this)

private:
    CVirtualDesktopThumbnail();
    template <typename T, typename... Args> friend T *HeapNew(Args... args);

    bool IsInSnapshot(CWindowData *pWindowData) const;
    HRESULT AddWindow(CWindowData *pWindowData);
    void RemoveWindow(UINT i);
    void ClearWindows();

    CVisual *m_pRoot;               // under the shared visual: scaled from rcSource to the size, clipped to rcSource
    CResource *m_pClip;             // TYPE_RECTANGLEGEOMETRY: (0, 0, rcSource's size)
    DynArray<CWindowData *> m_included;
    DynArray<CWindowData *> m_excluded;
    DynArray<CThumbnailData *> m_windows;   // bottom to top, each's visual a child of m_pRoot
    RECT m_rcSource;
    BYTE m_opacity;                 // DWM_TNP_OPACITY (255)
    bool m_fVisible;                // DWM_TNP_VISIBLE (true): hidden as opacity 0, the root having no parent of ours
};
