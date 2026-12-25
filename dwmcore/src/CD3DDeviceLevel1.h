#pragma once

// docs/CD3DDeviceLevel1.md: one ID3D10Device1 and everything dwmcore keeps per device: the shared states and shaders
// (CHwSurfaceRenderTargetSharedData), the render-state cache (CD3DRenderState), the caps, the resource manager, the
// glyph bank, the two vertex accumulators and the dynamic vertex and index buffers. Owned by CD3DDeviceManager, which
// hands it to the HW render targets of its adapter.

#include "CMILPoolResource.h"
#include "CHwSurfaceRenderTargetSharedData.h"
#include "CD3DRenderState.h"
#include "CDirect3DCaps.h"
#include "CD3DVertexBuffer.h"
#include "CD3DResourceManager.h"
#include "CD3DGlyphBank.h"
#include "CHwTVertexBuffer.h"
#include "CHwRenderStateManager.h"
#include "D2DMatrix.h"
#include "D3DHelpers.h"
#include "TMilRect.h"
#include <d3d10_1.h>
#include <dxgi.h>

class CDXGIEnumeration;
class CDXGIAdapterLimited;
class CD3DSurface;
class CD3DTexture;
class CD3DLockableTexture;
class CSwapChainBase;
class CDisplay;
class CHwD3DIndexBuffer;
class CHwD3DVertexBuffer;
class CMILMatrix;
class CHwFilterEffectShaders;

class CD3DDeviceLevel1 : public CHwSurfaceRenderTargetSharedData, public CD3DRenderState, public CMILPoolResource
{
public:
    // The render-target format test of one format (CheckRenderTargetFormat).
    struct TargetFormatTestStatus
    {
        HRESULT hrStatus;           // +0x00 WINCODEC_ERR_NOTINITIALIZED until tested
        UINT uSupport;              // +0x04 D3D10_FORMAT_SUPPORT flags
    };

    // Vtable 0x7FF4E1758A0: AddRef, Release (CMILPoolResource), the deleting destructor.
    static HRESULT Create(const GUID &guidKey, ID3D10Device1 *pD3DDevice, CDXGIEnumeration *pEnumeration,
                          CDXGIAdapterLimited *pAdapter, IMILPoolManager *pPoolManager, CD3DDeviceLevel1 **ppDevice);

    // PORT10: a sampler state by its SamplerModeType: Windows 7's table, then OpenDWM's mirrored and bordered ones (D7c).
    ID3D10SamplerState *GetSamplerState(UINT mode) const
    {
        return mode < SamplerModeType::OpenDwmFirst ? CHwSurfaceRenderTargetSharedData::GetSamplerState(mode)
                                                    : m_rgpOpenDwmSamplerStates[mode - SamplerModeType::OpenDwmFirst];
    }

    // The device lock (re-entrant, the owning thread).
    void Enter();
    void Leave();
    bool IsProtected(bool fForceEntryConfirmation) const;

    HRESULT CheckDeviceState(CSwapChainBase *pSwapChain);
    void MarkUnusable(bool fMayBeMultithreadedCall);
    void AdvanceFrame(UINT uFrameNumber);
    void DestroyReleasedVideoMemoryResources();
    // OpenDWM: one pass of returning unused memory while nothing is drawn (CPartitionManager::WaitForWork). True while
    // textures wait for their next user.
    bool TrimMemory();
    void TryReleaseNonResidentVideoMemoryResources();
    HRESULT QueryResourceResidency(ID3D10Resource *pResource, DXGI_RESIDENCY *pResidency);

    // Targets, textures and states.
    void SetRenderTarget(CD3DSurface *pRenderTarget);
    void ReleaseUseOfRenderTarget(CD3DSurface *pRenderTarget);
    HRESULT SetTexture(DWORD dwStage, CD3DTexture *pTexture);
    void SetD3DTexture(DWORD dwStage, ID3D10ShaderResourceView *pShaderResourceView);
    void SetD3DTexture(DWORD dwStage, CD3DSurface *pSurface);
    HRESULT SetClipRect(const CMILSurfaceRect *prcClip);
    MilPointAndSizeL GetClipRect() const;
    void Set3DTransforms(const CMILMatrix *pWorld, const CMILMatrix *pView, const CMILMatrix *pProjection,
                         const D2DMatrix &homogeneousToDevice);
    HRESULT Clear(const D3DCOLORVALUE *pColor);

    // Drawing.
    HRESULT DrawPrimitiveUP(D3D10_PRIMITIVE_TOPOLOGY topology, const void *pvVertices, UINT cVertices, UINT cbVertex);
    HRESULT DrawIndexedTriangleList(UINT uBaseVertex, UINT uStartIndex, UINT cTriangles);
    void DrawTriangleList(UINT uStartVertex, UINT cTriangles);
    void CopySurfaceRect(CD3DSurface *pSource, const RECT *prcSource, CD3DSurface *pDestination,
                         const POINT *pptDestination);
    void UpdateSubresource(ID3D10Resource *pResource, const RECT *prc, const void *pvData, UINT cbRowPitch,
                           int cbDepthPitch);
    HRESULT Present(CSwapChainBase *pSwapChain, const CMILSurfaceRect *prcSource, const CMILSurfaceRect *prcDest,
                    HWND hwnd, const RGNDATA *pDirtyRegion, DWORD dwPresentFlags, UINT uSyncInterval);
    HRESULT WaitForVBlank(UINT uOutput);

    // Creation.
    HRESULT CreateTexture(D3D10_TEXTURE2D_DESC *pDesc, D3D10_SUBRESOURCE_DATA *pInitialData, ID3D10Texture2D **ppTexture,
                          void **ppSharedHandle);
    HRESULT CreateLockableTexture(const D3D10_TEXTURE2D_DESC *pDesc, CD3DLockableTexture **ppTexture);
    HRESULT CreateSysMemSurface(UINT uWidth, UINT uHeight, DXGI_FORMAT format, void *pvUnused, CD3DSurface **ppSurface);
    HRESULT CreatePixelShader(const DWORD *pdwBytecode, SIZE_T cbBytecode, ID3D10PixelShader **ppShader);
    HRESULT CreateVertexShader(const DWORD *pdwBytecode, SIZE_T cbBytecode, ID3D10VertexShader **ppShader);
    HRESULT CreateSwapChain(DXGI_SWAP_CHAIN_DESC *pDesc, const CDisplay *pDisplay, CSwapChainBase **ppSwapChain);

    // Formats.
    HRESULT GetSupportedTextureFormat(DXGI_FORMAT fmtBitmap, DXGI_FORMAT fmtTarget, bool fForceAlpha,
                                      bool fPreferAlpha, DXGI_FORMAT *pfmtTexture) const;
    HRESULT CheckRenderTargetFormat(DXGI_FORMAT format);

    HRESULT ReadTexture(ID3D10Texture2D *pTexture);
    // PORT10: OpenDWM's filter-effect shaders (docs/FilterEffects.md), made on first use; no reference is added.
    HRESULT GetFilterEffectShaders(CHwFilterEffectShaders **ppShaders);

    // Accessors (the original reads the fields directly).
    ID3D10Device1 *GetD3DDeviceNoRef() const { return m_pD3DDevice; }
    CD3DResourceManager *GetResourceManager() { return &m_resourceManager; }
    const CDirect3DCaps &GetCaps() const { return m_caps; }
    int GetTier() const { return m_tier; }
    const LUID &GetAdapterLuid() const { return m_luidAdapter; }
    CDXGIAdapterLimited *GetAdapterNoRef() const { return m_pAdapter; }
    CDXGIEnumeration *GetEnumerationNoRef() const { return m_pEnumeration; }
    const GUID &GetKey() const { return m_guidKey; }
    HRESULT GetDeviceState() const { return m_hrDeviceState; }
    CD3DSurface *GetCurrentRenderTargetNoRef() const { return m_pCurrentRenderTarget; }
    const D3D10_TEXTURE2D_DESC &GetRenderTargetDesc() const { return m_descRenderTarget; }
    CD3DGlyphBank *GetGlyphBank() { return &m_glyphBank; }
    CHwD3DVertexBuffer *GetDynamicVertexBuffer() const { return m_pDynamicVertexBuffer; }
    CHwD3DIndexBuffer *GetDynamicIndexBuffer() const { return m_pDynamicIndexBuffer; }
    CHwTVertexBuffer<CD3DVertexXYZDUV2> *GetVertexBufferXYZDUV2() { return &m_vbXYZDUV2; }
    CHwTVertexBuffer<CD3DVertexXYZDUV8> *GetVertexBufferXYZDUV8() { return &m_vbXYZDUV8; }
    const D2DMatrix &GetSurfaceToClippingMatrix() const { return m_matSurfaceToClip; }

    CD3DDeviceLevel1(const GUID &guidKey, IMILPoolManager *pPoolManager);     // use Create
    ~CD3DDeviceLevel1() override;

private:
    friend struct DeviceTestAccess;     // tests/Device*.cpp
    friend class CD3DGlyphRunPainter;   // the scratch vertex buffer and FlushBufferStrip

    HRESULT Init(ID3D10Device1 *pD3DDevice, CDXGIEnumeration *pEnumeration, CDXGIAdapterLimited *pAdapter);
    HRESULT TestLevel1Device();
    HRESULT TestRenderTargetFormat(DXGI_FORMAT format, TargetFormatTestStatus *pStatus);
    HRESULT GetRenderTargetFormatTestEntry(DXGI_FORMAT format, TargetFormatTestStatus **ppStatus);
    HRESULT GatherSupportedTextureFormats(ID3D10Device *pD3DDevice);
    HRESULT CheckBadDeviceDrivers(LUID luidAdapter);
    void BeginScene();
    void EndScene();
    void SetSurfaceToClippingMatrix(const MilPointAndSizeL *prcViewport);
    HRESULT DrawPrimitiveUPInternal(D3D10_PRIMITIVE_TOPOLOGY topology, const void *pvVertices, UINT cVertices,
                                    UINT cbVertex);
    HRESULT FlushBufferStrip(CD3DVertexBuffer *pBuffer);
    HRESULT PresentWithD3D(CSwapChainBase *pSwapChain, const CMILSurfaceRect *prcSource, const CMILSurfaceRect *prcDest,
                           HWND hwnd, const RGNDATA *pDirtyRegion, DWORD dwPresentFlags, UINT uSyncInterval,
                           bool *pfPresented);

    // The common tail of the D3D calls: a driver-internal error makes the device unusable and counts against the
    // adapter (once per device).
    HRESULT HandleDriverInternalError(HRESULT hr);
    void CountPrimitives(D3D10_PRIMITIVE_TOPOLOGY topology, UINT cVertices, UINT cPrimitivesVertices);
    static void AssertLayout();

    UINT m_cEntered;                                // +0x1188
    DWORD m_dwOwnerThread;                          // +0x118C
    ID3D10Device1 *m_pD3DDevice;                    // +0x1190
    ID3D10RenderTargetView *m_pCurrentRenderTargetView;     // +0x1198 the current target's view (AddRef'd)
    CD3DSurface *m_pCurrentRenderTarget;            // +0x11A0
    CDXGIEnumeration *m_pEnumeration;               // +0x11A8 AddRef'd
    CDXGIAdapterLimited *m_pAdapter;                // +0x11B0 AddRef'd
    LUID m_luidAdapter;                             // +0x11B8
    CDirect3DCaps m_caps;                           // +0x11C0
    int m_tier;                                     // +0x1218 2 (4 or 5 from caps that are always zero)
    DXGI_FORMAT m_fmtR8;                            // +0x121C R8_UNORM when it can be a texture, else 0
    DXGI_FORMAT m_fmtRGBA8;                         // +0x1220 R8G8B8A8_UNORM
    DXGI_FORMAT m_fmtReserved1224;                  // +0x1224 zeroed, not used
    DXGI_FORMAT m_fmtBGRA8;                         // +0x1228 B8G8R8A8_UNORM
    DXGI_FORMAT m_fmtBGRX8;                         // +0x122C B8G8R8X8_UNORM
    DXGI_FORMAT m_fmtRGB10A2;                       // +0x1230 R10G10B10A2_UNORM, else m_fmtRGBA16F
    DXGI_FORMAT m_fmtRGBA16F;                       // +0x1234 R16G16B16A16_FLOAT, else m_fmtRGBA32F, else BGRA8
    DXGI_FORMAT m_fmtRGBA16;                        // +0x1238 R16G16B16A16_UNORM, else m_fmtRGBA32F
    DXGI_FORMAT m_fmtRGBA32F;                       // +0x123C R32G32B32A32_FLOAT, else RGBA16F, else BGRA8
    TargetFormatTestStatus m_rgTargetFormatStatus[8];   // +0x1240 RGBA8, BGRX8, BGRA8, (unused), RGB10A2, RGBA16, RGBA16F, RGBA32F
    bool m_fInScene;                                // +0x1280
    bool m_fUnusable;                               // +0x1281 MarkUnusable ran
    bool m_fAdapterErrorReported;                   // +0x1282
    HRESULT m_hrDeviceState;                        // +0x1284 MILERR_NO_HARDWARE_DEVICE once unusable
    D3D10_TEXTURE2D_DESC m_descRenderTarget;        // +0x1288 the current target's description
    CD3DVertexBuffer m_vbScratch20;                 // +0x12B8 stride 0x20 (FlushBufferStrip)
    BYTE m_reserved12D8[0x30];                      // +0x12D8 not used by the binary
    CD3DVertexBuffer m_vbScratch40;                 // +0x1308 stride 0x40
    D2DMatrix m_matSurfaceToClip;                   // +0x1328
    CHwTVertexBuffer<CD3DVertexXYZDUV2> m_vbXYZDUV2;    // +0x1368
    CHwTVertexBuffer<CD3DVertexXYZDUV8> m_vbXYZDUV8;    // +0x1408
    CHwD3DIndexBuffer *m_pDynamicIndexBuffer;       // +0x14A8 120,006 bytes
    CHwD3DVertexBuffer *m_pDynamicVertexBuffer;     // +0x14B0 640,032 bytes
    CD3DResourceManager m_resourceManager;          // +0x14C0
    CD3DGlyphBank m_glyphBank;                      // +0x1540
    UINT m_cMediaVertices;                          // +0x15C0 g_pMediaControl counters of the frame
    UINT m_cMediaPrimitives;                        // +0x15C4
    UINT m_uFrameNumber;                            // +0x15C8 AdvanceFrame
    bool m_fTriedReleaseNonResident;                // +0x15CC this frame
    bool m_fVBlankTimingChecked;                    // +0x15CD WaitForVBlank's first call measured the wait
    bool m_fVBlankTimingOk;                         // +0x15CE the first wait took less than 75 ms
    GUID m_guidKey;                                 // +0x15D0 the device manager's key
    // PORT10: OpenDWM (D7c; not in the original, whose size is 0x15E0): the samplers of GetSamplerState past Windows 7's
    // table, made with the shared ones (InitOpenDwmSamplerStates).
    ID3D10SamplerState *m_rgpOpenDwmSamplerStates[c_cOpenDwmSamplerModes];  // +0x15E0
    // PORT10: OpenDWM (D7d): the filter-effect shaders (GetFilterEffectShaders), a reference, or nullptr.
    CHwFilterEffectShaders *m_pFilterEffectShaders;  // +0x1670
    DWORD m_dwLastFrame;                            // +0x1678 OpenDWM: GetTickCount at AdvanceFrame
    ID3D10Query *m_pTrimQuery;                      // +0x1680 OpenDWM: TrimMemory's, or nullptr

private:
    HRESULT InitOpenDwmSamplerStates();
    bool ReleaseUnusedTextures();
};

// The device's dynamic buffer sizes.
const UINT c_cbDynamicIndexBuffer = 0x1D4C6;
const UINT c_cbDynamicVertexBuffer = 0x9C420;

// Debug switches and per-frame statistics (Globals.md 8.3).
extern int g_LockAndReadCopyOfTexture;                  // 0x7FF4E18CE7C
extern int g_LockAndReadCopyOfSwapChainBuffers;         // 0x7FF4E18CE8C
extern int g_LockAndReadLayer;                          // 0x7FF4E18CE98
extern int g_LockAndReadFillPathSurface;                // 0x7FF4E18D680
extern volatile LONG g_lPixelsFilledPerFrame;           // 0x7FF4E195328
extern volatile LONG g_dwTextureUpdatesPerFrame;        // 0x7FF4E19532C
