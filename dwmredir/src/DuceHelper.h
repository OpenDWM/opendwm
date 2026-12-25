#pragma once

// docs/DuceHelper.md: every sentence dwmredir can say to dwmcore. No state: each method formats one to three commands. A
// handle of 0 is an assert, after which the command goes out all the same.

#include "milcore.h"

struct DWM_MMTASK;
struct SharedBufferDataDwm;
struct SharedBufferDataFlipChain;
struct _DWM_TIMING_INFO_EX;
template <typename T> class CMrowReader;

class DuceHelper
{
public:
    static bool IsCrossMachineChannel(MIL_CHANNEL__ *pChannel);

    // Resources
    static HRESULT CreateResource(MIL_CHANNEL__ *pChannel, MIL_RESOURCE_TYPE type, HMIL_RESOURCE *phResource);
    static HRESULT AddRefResource(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hResource);
    static HRESULT ReleaseResource(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hResource);
    static HRESULT CreateTranslateTransform(MIL_CHANNEL__ *pChannel, double x, double y, HMIL_RESOURCE *phTransform);
    static HRESULT CreateScaleTransform(MIL_CHANNEL__ *pChannel, double scale, HMIL_RESOURCE *phTransform);     // PORT10
    static HRESULT CreateOrUpdateGeometryFromRegionData(MIL_CHANNEL__ *pChannel, const RGNDATA *pData, HMIL_RESOURCE *phGeometry);

    // Partition and transport
    static HRESULT Composition_RegisterForNotifications(MIL_CHANNEL__ *pChannel, BOOL fRegister);
    static HRESULT Composition_LockMemoryAllocations(MIL_CHANNEL__ *pChannel, BOOL fLock);
    static HRESULT Composition_SetTuningScheme(MIL_CHANNEL__ *pChannel, TUNING_SCHEME scheme, bool fEnable);
    static HRESULT Composition_SetCurrentMmTask(MIL_CHANNEL__ *pChannel, const DWM_MMTASK *pTask);
    static HRESULT Composition_ForceRender(MIL_CHANNEL__ *pChannel);      // PORT10
    static HRESULT Transport_AsyncFlush(MIL_CHANNEL__ *pChannel, ULONG tokenId, UINT flushId);

    // Render target
    static HRESULT CompositionTarget_CaptureBits(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hTarget, int x, int y, int width,
                                                 int height, unsigned __int64 hSection, DXGI_FORMAT *pFormat, void **phSection,
                                                 LONG *phr);
    static HRESULT CompositionTarget_RecreateDisplaySet(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hTarget);

    // Visuals
    static HRESULT Visual_SetTransform(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, HMIL_RESOURCE hTransform);
    static HRESULT Visual_InsertChildAt(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, HMIL_RESOURCE hChild, UINT index);
    static HRESULT Visual_SetOffset(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, double x, double y);     // PORT10
    static HRESULT Visual_SetAlpha(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, double alpha);            // PORT10
    static HRESULT Visual_RemoveChild(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, HMIL_RESOURCE hChild);
    static HRESULT Visual_SetCompositingMode(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hVisual, MilCompositingMode::Enum mode,
                                             bool fLinear);

    // Window nodes
    static HRESULT WindowNode_Create(MIL_CHANNEL__ *pChannel, HSPRITE hSprite, HWND hwnd, MilWindowTargetCachingMode::Enum mode,
                                     HMIL_RESOURCE *phNode);
    static HRESULT WindowNode_Detach(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode);
    // PORT10: OpenDWM's DirectComposition hwnd targets (docs/dcomp-plan.md D2f).
    static HRESULT WindowNode_AttachDCompTarget(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, bool fTopmost, HANDLE hTarget);
    static HRESULT WindowNode_DetachDCompTarget(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, bool fTopmost);
    // PORT10: the targets' clip, a region in their space (nullptr: none; docs/dcomp-plan.md D2g).
    static HRESULT WindowNode_SetDCompTargetClip(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, bool fTopmost,
                                                 const RGNDATA *pData);
    // PORT10: OpenDWM's FlipEx content (docs/win10-plan.md section 4).
    static HRESULT WindowNode_SetCompositionSurface(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HANDLE hSurface);
    static HRESULT WindowNode_SetBounds(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, const RECT *prcWindow, const RECT *prcClient,
                                        const RECT *prcContent);
    static HRESULT WindowNode_UpdateSpriteHandle(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HSPRITE hSprite);
    static HRESULT WindowNode_SetSpriteImage(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hBitmap);
    static HRESULT WindowNode_SetDxImage(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hFlipChain);
    static HRESULT WindowNode_SetLogicalSurfaceImage(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hImage);
    static HRESULT WindowNode_SetDxFlipModelSurface(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hSurface);
    static HRESULT WindowNode_SetSpriteClip(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hClip, BOOL fUpdateFromWindow);
    static HRESULT WindowNode_SetDxClip(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hClip);
    static HRESULT WindowNode_SetDxAlpha(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, BOOL fAlpha);
    static HRESULT WindowNode_SetAlphaMargins(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, const MARGINS *pMargins);
    static HRESULT WindowNode_SetComposeOnce(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, BOOL fComposeOnce);
    static HRESULT WindowNode_CopyCompositorOwnedResources(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hSource);
    static HRESULT WindowNode_NotifyVisRgnUpdate(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode);
    static HRESULT WindowNode_ProtectContent(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, BOOL fProtect);
    static HRESULT WindowNode_FlushDxUpdates(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode);
    static HRESULT WindowNode_NotifyDxUpdate(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hFlipChain,
                                             unsigned __int64 token, LUID luidAdapter, void *hSurface, ULONG processToken,
                                             SharedDisplaySurfaceFlags flags, const RECT *prcDirty, int bufferState);
    static HRESULT WindowNode_NotifyDxImmediateUpdate(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hNode, HMIL_RESOURCE hFlipChain,
                                                      unsigned __int64 token, LUID luidAdapter, void *hSurface, ULONG processToken,
                                                      SharedDisplaySurfaceFlags flags, const RECT *prcDirty);

    // GDI sprite bitmaps, which DX redirected surfaces are too
    static HRESULT WindowRedirection_GdiSpriteBitmap_Create(MIL_CHANNEL__ *pChannel, HSPRITE hSprite, HLSURF hSurface,
                                                            const MARGINS &margins, DXGI_FORMAT format, HMIL_RESOURCE *phBitmap);
    static HRESULT WindowRedirection_GdiSpriteBitmap_UpdateMargins(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hBitmap,
                                                                   const MARGINS &margins);
    static HRESULT WindowRedirection_GdiSpriteBitmap_NotifyDirty(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hBitmap, ULONG flags,
                                                                 unsigned __int64 id);
    static HRESULT DxRedirectedSurface_Create(MIL_CHANNEL__ *pChannel, HLSURF hSurface, DXGI_FORMAT format, MARGINS margins,
                                              HMIL_RESOURCE *phSurface);

    // Flip chains and flip model surfaces
    static HRESULT WindowRedirection_FlipChain_Create(MIL_CHANNEL__ *pChannel, DXGI_FORMAT format, UINT width, UINT height,
                                                      const MARGINS &margins, HMIL_RESOURCE *phFlipChain);
    static HRESULT WindowRedirection_FlipChain_UpdateMargins(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain, const MARGINS &margins);
    static HRESULT WindowRedirection_FlipChain_InitializeSharedHandleDataObjects(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain,
                                                                                 SharedDisplaySurfaceFlags flags, RECT *prc,
                                                                                 CMrowReader<SharedBufferDataDwm> *pReader,
                                                                                 SharedBufferDataDwm *pCounters,
                                                                                 CMrowReader<SharedBufferDataFlipChain> **ppSharedReader);
    static HRESULT WindowRedirection_FlipChain_RequestSharedHandle(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain, LUID luidAdapter,
                                                                   HMONITOR hMonitor, SharedDisplaySurfaceFlags flags);
    static HRESULT WindowRedirection_FlipChain_SetPresentParameters(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain,
                                                                    DWM_PRESENT_PARAMETERS *pParameters);
    static HRESULT WindowRedirection_FlipChain_GetCompositionTimingInfo(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain,
                                                                        CMrowReader<_DWM_TIMING_INFO_EX> **ppReader);
    static HRESULT WindowRedirection_FlipChain_ModifyFrameDuration(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain, BOOL fRelative,
                                                                   int duration);
    static HRESULT FlipChain_ResetSourceFrameCounters(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hFlipChain);
    static HRESULT DxFlipModelSurface_Create(MIL_CHANNEL__ *pChannel, unsigned __int64 hSwapChain, HMIL_RESOURCE *phSurface);
};

// 0x7FF71985DCC UpdateGeometryFromRegionData
HRESULT UpdateGeometryFromRegionData(MIL_CHANNEL__ *const pChannel, const RGNDATA *pData, HMIL_RESOURCE hGeometry);
