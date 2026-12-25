#pragma once

// docs/CWindowRenderTarget.md: a render target that draws into a redirected window's tree (types 0x1A, 0x1B): a small
// visual tree (root, content, the client's root) that the window manager hangs under the window's node, or a cached
// visual image of it.

#include "CRenderTarget.h"

class CMilCachedVisualImageDuce;
class CMilGeometryDuce;
class CMilSlaveRenderData;
class CWindowNode;

class CWindowRenderTarget : public CRenderTarget
{
public:
    explicit CWindowRenderTarget(CComposition *pComposition);
    ~CWindowRenderTarget() override;

    // Vtable 0x7FF4E176810.
    HRESULT Initialize() override;                                                      // +0x28
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    HRESULT Present() override                                                          // +0x50 E_NOTIMPL
    {
        return E_NOTIMPL;
    }
    HRESULT NotifyInvalidDisplaySet() override { return S_OK; }                         // +0x58
    HRESULT ProcessSetRoot(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_SETROOT *pCmd) override;  // +0x60
    HRESULT ProcessSetClearColor(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_SETCLEARCOLOR *pCmd) override;  // +0x68
    HRESULT ProcessInvalidate(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_INVALIDATE *pCmd, const void *pvData,
                              UINT cbData) override                                     // +0x70 S_OK
    {
        UNREFERENCED_PARAMETER(pTable);
        UNREFERENCED_PARAMETER(pCmd);
        UNREFERENCED_PARAMETER(pvData);
        UNREFERENCED_PARAMETER(cbData);
        return S_OK;
    }
    HRESULT ProcessOp72(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_OP72 *pCmd) override  // +0x78 S_OK
    {
        UNREFERENCED_PARAMETER(pTable);
        UNREFERENCED_PARAMETER(pCmd);
        return S_OK;
    }
    HRESULT ProcessUpdateWindowSettings(CMilSlaveHandleTable *pTable,
                                        const MILCMD_TARGET_UPDATEWINDOWSETTINGS *pCmd) override;  // +0x80
    HRESULT ReleaseTargetForDisplayChange() override { return E_UNEXPECTED; }           // +0x90

    // Vtable +0x48 Render is the base's E_NOTIMPL.

    HRESULT ProcessCreate(CMilSlaveHandleTable *pTable, const MILCMD_HWNDTARGET_CREATE *pCmd);

    HRESULT Detach();
    HRESULT SetClip(CMilGeometryDuce *pClip);
    void SetOffset(float x, float y);
    HRESULT EnsureCachedVisualImage();
    HRESULT RefreshBackground();

private:
    HRESULT CreateBackgroundRenderData(D3DCOLORVALUE color, UINT uWidth, UINT uHeight, CMilSlaveRenderData **ppRenderData);
    void UpdateCachedVisualImageDimensions();

public:
    UINT64 m_hwnd;                          // +0x38 the window; 1 for the hosted session's root
    CMilVisual *m_pRootVisual;              // +0x40 goes under the node, a reference
    CMilVisual *m_pContentVisual;           // +0x48 its child, a reference; offset and background
    CMilVisual *m_pClientRoot;              // +0x50 the client's visual, a reference
    CComposition *m_pCompositionRef;        // +0x58 a reference
    UINT m_width;                           // +0x60
    UINT m_height;                          // +0x64
    D3DCOLORVALUE m_clearColor;             // +0x68
    CWindowNode *m_pWindowNode;             // +0x78 connected by the window manager, no reference
    bool m_fAttached;                       // +0x80 in the window manager
    CMilCachedVisualImageDuce *m_pCachedVisualImage;    // +0x88
    float m_offsetX;                        // +0x90
    float m_offsetY;                        // +0x94
};
static_assert(offsetof(CWindowRenderTarget, m_hwnd) == 0x38, "CWindowRenderTarget layout");
static_assert(offsetof(CWindowRenderTarget, m_pCompositionRef) == 0x58, "CWindowRenderTarget layout");
static_assert(offsetof(CWindowRenderTarget, m_clearColor) == 0x68, "CWindowRenderTarget layout");
static_assert(offsetof(CWindowRenderTarget, m_pWindowNode) == 0x78, "CWindowRenderTarget layout");
static_assert(offsetof(CWindowRenderTarget, m_fAttached) == 0x80, "CWindowRenderTarget layout");
static_assert(sizeof(CWindowRenderTarget) == 0x98, "CWindowRenderTarget layout");
