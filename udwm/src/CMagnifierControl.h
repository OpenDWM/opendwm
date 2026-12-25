#pragma once

#include "CBaseObject.h"
#include "CGenericTableMap.h"
#include "DwmMessages.h"
#include "dwmredir.h"

class CFullScreenMagnifier;
class CMagnifier;
class CResource;
class CVisual;
class CWindowData;

// docs/CMagnifierControl.md: the magnifier API (full-screen and windowed magnifiers), driven by the DWMCMD
// 0x40000047..0x4000004F messages. Keeps one CMagnifier per magnifier window.
class CMagnifierControl : public CBaseObject
{
public:
    // The table's element: the window and the magnifier it holds a reference to.
    struct MagnifierTableElement
    {
        HWND hwnd;
        CMagnifier *pMagnifier;
    };

    static HRESULT Create(MIL_CHANNEL__ *pChannel, CResource *pRenderTarget, CVisual *pDesktopVisual,
                          CVisual *pMagWindowVisual, CMagnifierControl **ppControl);
    static CWindowData *FindWindowByHandle(HWND hwnd);

    HRESULT SetRenderTarget(CResource *pRenderTarget);
    HRESULT OnMagnifierApiMessage(DWMCMD cmd, const void *pv, UINT cb, bool fRemote);
    HRESULT OnMagnifierSyncApiMessage(DWMCMD cmd, void *pv, UINT cb, bool fRemote, DWORD dwProcessId,
                                      const _REMOTE_PORT_VIEW *pView, LONG *pResult, UINT *pcbReply);

    CVisual *GetMagRootVisual() const { return m_pMagRootVisual; }

protected:
    CMagnifierControl(MIL_CHANNEL__ *pChannel, CResource *pRenderTarget, CVisual *pDesktopVisual,
                      CVisual *pMagWindowVisual);
    ~CMagnifierControl() override;
    HRESULT Initialize();
    HRESULT LookupAndValidateMagnifier(ULONGLONG hwnd, CMagnifier **ppMagnifier);
    HRESULT OnMagnifierCreate(HWND hwnd, int flags);
    HRESULT OnMagnifierDestroy(HWND hwnd);
    HRESULT RenderAndCommit();

    template <typename T, typename... Args> friend T *HeapNew(Args... args);

public:
    MIL_CHANNEL__ *m_pChannel;              // +0x10
    CResource *m_pRenderTarget;             // +0x18
    CVisual *m_pDesktopVisual;              // +0x20 CDesktopManager's colour root
    CVisual *m_pMagRootVisual;              // +0x28
    CVisual *m_pMagWindowVisual;            // +0x30 CDesktopManager's scene root, rendered by every magnifier
    CFullScreenMagnifier *m_pFullScreen;    // +0x38
    RTL_GENERIC_TABLE m_magnifiers;         // +0x40 MagnifierTableElement by HWND
};
static_assert(offsetof(CMagnifierControl, m_pMagRootVisual) == 0x28, "CMagnifierControl layout");
static_assert(offsetof(CMagnifierControl, m_magnifiers) == 0x40, "CMagnifierControl layout");
static_assert(sizeof(CMagnifierControl) == 0x88, "CMagnifierControl layout");

// The magnifier DWMCMDs (CWindowList dispatches the ranges in DwmMessages.h).
enum : UINT
{
    DWMCMD_MAGNIFIER_CREATE                 = 0x40000047,
    DWMCMD_MAGNIFIER_DESTROY                = 0x40000048,
    DWMCMD_MAGNIFIER_SETCOLOREFFECT         = 0x40000049,
    DWMCMD_MAGNIFIER_SETWINDOWFILTERLIST    = 0x4000004A,
    DWMCMD_MAGNIFIER_SETRENDERTARGETTEXTURES = 0x4000004B,
    DWMCMD_MAGNIFIER_CAPTURERTBITS          = 0x4000004C,   // sync
    DWMCMD_MAGNIFIER_CAPTURERTBITSREPLY     = 0x4000004D,
    DWMCMD_MAGNIFIER_SETDESKTOPCOLOREFFECT  = 0x4000004E,
    DWMCMD_MAGNIFIER_SETDESKTOPFACTOR       = 0x4000004F,
};
