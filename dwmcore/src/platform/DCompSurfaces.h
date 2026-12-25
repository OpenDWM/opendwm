#pragma once

// PORT10: the kernel side of DirectComposition's composition surfaces (docs/dcomp-plan.md §2.7, §5.1, §5.5; D2e).
//
// A DXGI swap chain for composition or an IDCompositionSurface is a kernel composition surface (win32kbase
// CCompositionSurface), named in the stream by COMPOSITIONSURFACEBITMAP with a handle of this process, and keyed by a
// LUID (ValidateCompositionSurfaceHandle). Its buffers are D3D textures the client shares by NT handle: a binding
// (QueryCompositionSurfaceBinding) says whether it is one buffer or a swap chain, and a swap chain's buffers come from
// OpenCompositionSurfaceSwapChainHandleInfo. Each frame's surface updates (NtDCompositionGetFrameSurfaceUpdates, read by
// KernelFrame) name the buffer a surface shows now. 10240's dwmcore keeps this in CCompositionSurfaceManager and
// CCompositionSurfaceInfo; here it is the platform layer's, read with the build's format (DCompStream::SurfaceFormat).
//
// A buffer is opened on dwmcore's own D3D10.1 device through ID3D11Device1::OpenSharedResource1 (Qd1, §5.5) and wrapped
// as a device bitmap (CBitmapOfDeviceBitmaps), as Windows 7's texture render target exposes its texture: the Windows 7
// pipeline draws it like any bitmap. The device is the desktop composition's (its key) on the adapter the buffer is on,
// which its realization names: the display's, or another (a WARP client's buffers are on the Basic Render Driver, whose
// device only opens them, AdvanceBufferDevices; the display's device draws them through system memory). Each surface
// holds it while its buffers are open (their textures do not, and go with it), and opens them again when it is lost
// (RecoverLostBuffers). OpenDWM's composition-surface bitmap (CMilCompositionSurfaceBitmapDuce) holds a surface and
// listens for its updates.
//
// An update's GPU fence (CSM_SURFACE_UPDATE +256) is the client's buffer release: as 10240's dwmcore, ours releases it on
// its GPU timeline when it takes the update and the swap chain's fence is open on its device (IDXGIDeviceDWM::
// ReleaseResources), and through the kernel otherwise (SignalGpuFenceInFrame). None was on the D0 tapes (the VM's driver
// gives none).
//
// Each update carries the buffer's attributes (D4): its alpha mode, and a swap chain's source rectangle, rotation and
// matrix (GetShownPart). When the update shows the same buffer with the same attributes, only its dirty region (and the
// rectangle a scroll filled) is redrawn; otherwise the listeners redraw it whole.
//
// Not kept: system-memory realizations, stereo and YUV buffers, direct flip, scroll copies (the scrolled rectangle is
// redrawn). Everything runs on the composition thread.

#include <windows.h>

#include "TMilRect.h"
#include "platform/DCompStream.h"

class CComposition;
class CMILMatrix;
class CMilCompositionSurfaceBitmapDuce;
struct IMILBitmapSource;

namespace DCompSurfaces
{
struct Surface;

// The surface hSurface names, a reference (Release). The handle stays the caller's. nullptr when this build has no
// composition surfaces or the handle is not one.
Surface *Resolve(HANDLE hSurface);
void AddRef(Surface *pSurface);
void Release(Surface *pSurface);

// The buffer the surface shows, as a bitmap; nullptr until an update showed one that could be opened.
IMILBitmapSource *GetBitmapNoRef(Surface *pSurface);

// How the shown buffer maps onto the surface (10240's CDxHandleBitmapRealization::GetTransform 0x180046F30, from the
// update's attributes): the part of the buffer shown (the source rectangle, else the whole buffer) and the transform from
// the buffer's pixels to the surface's space: that part moved to the origin, the rotation, the swap chain's matrix. An
// empty part when nothing is shown.
void GetShownPart(Surface *pSurface, CMilRectF *prcSource, CMILMatrix *pBufferToSurface);

// Whether the surface's buffers are a swap chain's (its binding's type; 10240's CCompositionSurfaceBitmap::IsSwapChain
// asks the shown realization).
bool IsSwapChain(Surface *pSurface);

// Whether the shown buffer's alpha means nothing (alpha mode unspecified or ignore), so that it is drawn opaque, as
// 10240's CCompositionSurfaceBitmap::IsOpaque (0x18000AAC0) takes it.
bool IsOpaque(Surface *pSurface);

// A surface that shows no buffer asks the kernel which one it shows now (10240's CCompositionSurfaceBitmap::
// EnsureBitmapRealization 0x180070E58 -> CCompositionSurfaceInfo::QueryRenderingRealization 0x1800705A4): the kernel
// sends a surface's buffer only in the updates of the frame it was presented in, so one presented before this DWM
// started, or before its surface was resolved again, would show nothing until its next present. The answer is applied
// as an update.
void EnsureShown(Surface *pSurface, CComposition *pComposition);

// The bitmaps told when the surface shows something new (CMilCompositionSurfaceBitmapDuce::OnSurfaceUpdated); no
// reference. A listener removes itself before it goes.
HRESULT AddListener(Surface *pSurface, CMilCompositionSurfaceBitmapDuce *pListener);
void RemoveListener(Surface *pSurface, CMilCompositionSurfaceBitmapDuce *pListener);

// A frame's surface updates (KernelFrame): cUpdates records of format.cbUpdate bytes, of the kernel frame frameId. Each
// record's dirty region is deleted and its fence released. pComposition: the desktop composition, whose device opens
// the buffers; nullptr: the records are only consumed.
void ProcessUpdates(CComposition *pComposition, const DCompStream::SurfaceFormat &format, const BYTE *pRecords,
                    UINT cUpdates, UINT64 frameId);

// Each frame (KernelFrame), after the updates: the surfaces whose buffers' device became unusable (a display change or a
// lost device destroys every resource of a device, these textures too) open them again on the composition's device, as
// EnsureShown does, and redraw. An update for such a surface binds again too.
void RecoverLostBuffers(CComposition *pComposition);

// Each frame (KernelFrame), after RecoverLostBuffers: the devices only buffers use (of an adapter without outputs, such as
// WARP's) end their frame, which no render target does for them, so that what was released on them (the buffers a binding
// dropped) is destroyed.
void AdvanceBufferDevices();

struct Counts
{
    UINT64 resolved, updates, unknownSurface, bindings, buffersOpened, failed, fences, fencesReleased, fencesOnGpu,
        unsupported, queried, recovered;
};
const Counts &GetCounts();
void LogCounts();

// Tests: every surface forgotten (they must have no references left), the counts reset.
void Reset();
}
