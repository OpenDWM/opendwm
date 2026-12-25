#pragma once

// docs/CMilHwndBitmapDuce.md: OpenDWM's hwnd bitmap (type 0x4F20, command 0x4F45), 10240's CHwndBitmap: a window as a
// visual's content (IDCompositionDesktopDevice::CreateSurfaceFromHwnd). Not in the original.

#include "CMilSlaveResource.h"
#include "TMilRect.h"

class CDrawingContext;
class CMilSlaveHandleTable;
class CWindowNode;
struct MILCMD_HWNDBITMAP;

class CMilHwndBitmapDuce : public CMilSlaveResource
{
public:
    explicit CMilHwndBitmapDuce(CComposition *pComposition)
        : m_pComposition(pComposition), m_hwnd(0), m_pNode(nullptr), m_fInUse(false)
    {
    }
    ~CMilHwndBitmapDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_HWNDBITMAP *pCmd);

    // The window's node at the content's origin: drawn, and its bounds (nothing while the window has no node).
    HRESULT Draw(CDrawingContext *pContext);
    HRESULT GetBounds(CMilRectF *prcBounds);

    // For the window manager, which keeps the node current as the window's nodes come and go.
    UINT64 GetHwnd() const { return m_hwnd; }
    CWindowNode *GetNode() const { return m_pNode; }
    HRESULT SetNode(CWindowNode *pNode);

private:
    CComposition *m_pComposition;
    UINT64 m_hwnd;
    CWindowNode *m_pNode;   // registered on (a reference), or nullptr
    bool m_fInUse;          // in Draw or GetBounds: a window that shows itself is not drawn inside itself
};
