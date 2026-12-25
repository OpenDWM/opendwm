#pragma once

// docs/CSlaveHWndRenderTarget.md: the render target of a window (udwm's desktop target, type 0x19, and HWND targets,
// type 0x18): owns the desktop render target and draws the root visual through a CDrawingContext (layer 9) each frame.

#include "CCaptureBitmap.h"
#include "CRenderTarget.h"
#include "CPtrArrayBase.h"
#include "DynArray.h"
#include <dxgiformat.h>
#include <dxgi.h>

class CBaseMatrix;
class CBitmap;
class CComposeTop;
class CDeviceDependentResource;
class CMILFactory;
class CMILMatrix;
class CMilGeometryDuce;
class CMilImageSource;
class IMilServerChannel;
struct IDesktopFullScreenInternal;
struct IMILRenderTargetHWND;
struct IRenderTargetInternal;

class CSlaveHWndRenderTarget : public CRenderTarget
{
public:
    explicit CSlaveHWndRenderTarget(CComposition *pComposition);
    ~CSlaveHWndRenderTarget() override;

    // Vtable 0x7FF4E176B90.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    HRESULT Render(bool *pfPresentNeeded) override;                                     // +0x48
    HRESULT Present() override;                                                         // +0x50
    HRESULT NotifyInvalidDisplaySet() override;                                         // +0x58
    HRESULT ProcessSetClearColor(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_SETCLEARCOLOR *pCmd) override;  // +0x68
    HRESULT ProcessInvalidate(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_INVALIDATE *pCmd, const void *pvData,
                              UINT cbData) override;                                    // +0x70
    HRESULT ProcessOp72(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_OP72 *pCmd) override  // +0x78 E_NOTIMPL
    {
        UNREFERENCED_PARAMETER(pTable);
        UNREFERENCED_PARAMETER(pCmd);
        return E_NOTIMPL;
    }
    HRESULT ProcessUpdateWindowSettings(CMilSlaveHandleTable *pTable,
                                        const MILCMD_TARGET_UPDATEWINDOWSETTINGS *pCmd) override;  // +0x80
    HRESULT InvalidateRect(RECT *prc) override;                                         // +0x88
    HRESULT ReleaseTargetForDisplayChange() override;                                   // +0x90

    void ProcessCreate(CMilSlaveHandleTable *pTable, const MILCMD_HWNDTARGET_CREATE *pCmd);
    HRESULT ProcessRecreateDisplaySet(CMilSlaveHandleTable *pTable, const MILCMD_HWNDTARGET_RECREATEDISPLAYSET *pCmd);

    HRESULT GetPixelFormat(DXGI_FORMAT *pFormat);
    HRESULT RegisterDeviceDependentResource(CDeviceDependentResource *pResource);
    void UnRegisterDeviceDependentResource(CDeviceDependentResource *pResource);
    HRESULT GetRenderInterface(bool fEnsure, IRenderTargetInternal **ppRenderTarget);

    bool IsDesktopTarget() const { return (m_createFlags & 0x10) != 0; }

    // The frame loop's calls (CRenderTargetManager, CComposition).
    bool ForceNewDisplayState();
    HRESULT CheckDeviceState();
    HRESULT WaitForVBlank();
    HRESULT GetPresentStatistics(UINT *pcDisplays, DXGI_FRAME_STATISTICS *pStats);
    HRESULT GetLastPresentCount(UINT *pcDisplays, UINT *pPresentCounts);
    HRESULT GetNumberOfDisplays(UINT *pcDisplays);
    void AdvanceFrame(UINT frame);
    void DestroyReleasedVideoMemoryResources();
    void TryReleaseNonResidentVideoMemoryResources();
    HRESULT CompleteCaptureResponse(IMilServerChannel *pChannel, const MilPointAndSizeL &rect, DXGI_FORMAT format,
                                    HRESULT *phrCapture);
    HRESULT CaptureResponseFailure(IMilServerChannel *pChannel, UINT reserved, HRESULT hr);
    HRESULT RenderForCapture(const CMilRectF *prc);
    HRESULT InvalidateOccludedRTs(HRESULT hr);
    bool KeepOnlyFullValidRealizations(CBitmap *pBitmap);
    HRESULT AddNewComposeTopContent(CMilImageSource *pSource, CMilGeometryDuce *pGeometry, const CMILMatrix &matrix);

private:
    void UpdateRenderTargetFlags(DWORD flags, bool fRelease);
    void SetNewUCETargetFlags(DWORD flags, bool fRelease);
    HRESULT InvalidateInternal(const RECT *prc);
    HRESULT InvalidateInternal(const MilRectF *prc);
    void ReleaseResources(bool fReleaseDeviceDependent);
    void ReleaseInternalSwapChainResources(bool fReleaseDeviceDependent);
    HRESULT EnsureRenderTargetInternal();
    HRESULT HandleWindowErrors(HRESULT hr);
    HRESULT SetupMonitorRotation(CMILFactory *pFactory, bool *pfRotated);
    bool CalculateMonitorRotationTransform(CBaseMatrix *pMatrix);
    HRESULT CalculateWindowRect();
    HRESULT UpdateWindowSettingsInternal();
    void SetScreenAccessDenied();

public:
    IMILRenderTargetHWND *m_pDesktopRT;         // +0x38
    IRenderTargetInternal *m_pRenderInterface;  // +0x40
    IDesktopFullScreenInternal *m_pFullScreen;  // +0x48 the desktop target's
    HWND m_hwnd;                                // +0x50
    float m_rcWindow[4];                        // +0x58 left, top, right, bottom of the window settings
    BOOL m_fRTL;                                // +0x68 (WPF isRTL)
    UINT m_windowLayerType;                     // +0x6C
    UINT m_transparencyMode;                    // +0x70
    DWORD m_createFlags;                        // +0x74 MilRTInitialization from the create command; 0x10 desktop
    DWORD m_rtFlags;                            // +0x78 the same without 0x10000 (UpdateRenderTargetFlags)
    D3DCOLORVALUE m_clearColor;                 // +0x7C
    D3DCOLORVALUE m_colorKey;                   // +0x8C
    float m_constantAlpha;                      // +0x9C
    UINT m_disableCookie;                       // +0xA0
    CPtrArray<CDeviceDependentResource> m_deviceDependentResources;    // +0xA8
    CMilRectF m_rcDirty;                        // +0xB0 the union of what was invalidated
    CComposeTop *m_pComposeTop;                 // +0xC0
    CMilRectF m_rcAccumulated;                  // +0xC8 what the next frame must also redraw
    DynArray<MilRectF> m_rgInvalidRects;        // +0xD8 inline storage of 8 x 16 bytes at +0xF8
    BYTE m_inlineF8[0x80];                      // +0xF8
    bool m_fFlag178;                            // +0x178 from the create command (+0x2C)
    bool m_fNeedsFullRender;                    // +0x179
    bool m_fWindowGone;                         // +0x17A
    bool m_fFullInvalid;                        // +0x17B
    bool m_fDirty;                              // +0x17C
    bool m_fHasAccumulatedRects;                // +0x17D
    bool m_fPresentNeeded;                      // +0x17E
    bool m_fRenderingEnabled;                   // +0x17F
    bool m_fScreenAccessDenied;                 // +0x180 cleared by ProcessInvalidate
    bool m_fIsChild;                            // +0x181
    bool m_fSettingsChanged;                    // +0x182
    bool m_fRecreateDisplaySet;                 // +0x183
    GUID m_guidKey;                             // +0x184 the composition (unaligned) then zeros
    MonitorRotationData m_rotation;             // +0x194
};
static_assert(offsetof(CSlaveHWndRenderTarget, m_hwnd) == 0x50, "CSlaveHWndRenderTarget layout");
static_assert(offsetof(CSlaveHWndRenderTarget, m_createFlags) == 0x74, "CSlaveHWndRenderTarget layout");
static_assert(offsetof(CSlaveHWndRenderTarget, m_clearColor) == 0x7C, "CSlaveHWndRenderTarget layout");
static_assert(offsetof(CSlaveHWndRenderTarget, m_disableCookie) == 0xA0, "CSlaveHWndRenderTarget layout");
static_assert(offsetof(CSlaveHWndRenderTarget, m_deviceDependentResources) == 0xA8, "CSlaveHWndRenderTarget layout");
static_assert(offsetof(CSlaveHWndRenderTarget, m_rgInvalidRects) == 0xD8, "CSlaveHWndRenderTarget layout");
static_assert(offsetof(CSlaveHWndRenderTarget, m_fFlag178) == 0x178, "CSlaveHWndRenderTarget layout");
static_assert(offsetof(CSlaveHWndRenderTarget, m_fRecreateDisplaySet) == 0x183, "CSlaveHWndRenderTarget layout");
static_assert(sizeof(CSlaveHWndRenderTarget) == 0x1A0, "CSlaveHWndRenderTarget layout");
