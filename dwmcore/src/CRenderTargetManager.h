#pragma once

// docs/CRenderTargetManager.md: the composition's render targets (a reference on each); the desktop target is the
// HWND target created with flag 0x10. The frame methods (layer 6) go to the targets.

#include "CMILRefCountBase.h"
#include "DynArray.h"

class CComposition;
class CRenderTarget;
class CSlaveHWndRenderTarget;

class CRenderTargetManager : public CMILRefCountBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT Create(CComposition *pComposition, CRenderTargetManager **ppManager);

    HRESULT AddRenderTarget(CRenderTarget *pTarget);
    void RemoveRenderTarget(CRenderTarget *pTarget);
    void ReleaseTargets();
    CSlaveHWndRenderTarget *GetDesktopRenderTarget();   // AddRef'd

    bool ForceNewDisplayState();
    HRESULT CheckDeviceState();
    HRESULT WaitForVBlank();
    HRESULT Render(bool *pfPresent);
    HRESULT Present();
    void AdvanceFrame();
    void DestroyReleasedVideoMemoryResources();
    void TryReleaseNonResidentVideoMemoryResources();
    HRESULT ReleaseTargetsForDisplayChange();
    HRESULT NotifyInvalidDisplaySet();

    static bool IsFailedFrame(HRESULT hrRender, UINT cDisplays);

private:
    HRESULT HandleRenderErrors(HRESULT hr);
    HRESULT HandlePresentErrors(HRESULT hr);

protected:
    explicit CRenderTargetManager(CComposition *pComposition);
    ~CRenderTargetManager() override;

public:
    CComposition *m_pComposition;               // +0x10
    DynArray<CRenderTarget *, 1> m_targets;     // +0x18 the desktop target first
    UINT m_frame;                               // +0x38 AdvanceFrame
    UINT m_cFailedFrames;                       // +0x3C frames in a row with a rendering failure (at most 5)
};
static_assert(offsetof(CRenderTargetManager, m_targets) == 0x18, "CRenderTargetManager layout");
static_assert(sizeof(CRenderTargetManager) == 0x40, "CRenderTargetManager layout");
