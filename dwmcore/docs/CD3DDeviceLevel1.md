# CD3DDeviceLevel1

**Base:** `CMILPoolResource` (→ `CMILRefCountBase`), constructed at `this+0` · **Implements:** `CMILRefCountBase` (AddRef/Release) · **Size:** 0x15E0 bytes (5600) (from `CD3DDeviceLevel1::Create`: `WPF::g_pProcessHeap->Alloc(5600)`, 0x7FF4E10359C)
**Vtable:** `0x7FF4E1758A0` (AddRef `0x7FF4E0B103C`, Release `CMILPoolResource::Release` `0x7FF4E0B4710`, scalar deleting dtor `0x7FF4E118044`)
**Source:** `export/classes/CD3DDeviceLevel1.c` (49 functions, 2,215 lines)

## Purpose
`CD3DDeviceLevel1` is the wrapper around one `ID3D10Device1` (Direct3D 10.1, feature level 10.0 or 10.1, plus an optional level-9-style fallback) and its DXGI adapter. It is the hardware-side root object of the composition engine:
- it owns the D3D device handle and the DXGI enumeration/adapter used to create swap chains and read output timing;
- it owns the resource manager (`CD3DResourceManager`, embedded at +0x14C0), the glyph bank (`CD3DGlyphBank`, +0x1540), the render-state manager (`CHwRenderStateManager`, through `CD3DRenderState` at +0x0F98), the 2-D surface-to-clip matrix, and the two dynamic buffers used by `DrawPrimitiveUP` and the indexed path;
- it embeds the two `CHwTVertexBuffer` objects (V2 at +0x1368, V8 at +0x1408, see `CHwTVertexBuffer.md`) and the two legacy `CD3DVertexBuffer` objects (+0x12B8, +0x1308);
- it records which texture formats the adapter supports (table at +0x121C..+0x123C) and caches per-format render-target test results (+0x1240..+0x127F).

Created by `CD3DDeviceLevel1::Create` (by the device manager, group 6 `CD3DDeviceManager`), which allocates the object, runs the constructor and then `Init`. A device is owned by `CD3DDeviceManager` / `CD3DDeviceTable`, and shared by all render targets on that adapter. The device is marked unusable (lost) through `MarkUnusable`, which the device manager and the table react to. Lifetime ends in the destructor (called from the last Release).

Threading: `Enter`/`Leave` implement a re-entrant lock (`+0x1188` count, `+0x118C` owner thread id). Most public methods are called with the lock held, and `IsProtected` checks it. The composition thread is the normal caller.

Error handling convention used throughout the class. After a D3D call returns `DXGI_ERROR_DRIVER_INTERNAL_ERROR` (`0x887A0020`, `-2005270496`), the caller (1) stores `0x8898008D` (`-2003304307`, the "device unusable" code) into `+0x1284` (last error), and (2) on the first occurrence (`+0x1282 == 0`) calls `CD3DRegistryDatabase::HandleAdapterUnexpectedError(LUID at +0x11C0)` and sets `+0x1282 = 1`. Most device methods run the same tail, and they all loop on `CD3DResourceManager::FreeSomeVideoMemory(hr)` for out-of-memory retries (`do { hr = call(); } while (FreeSomeVideoMemory(hr));`).

## Field layout
Byte offsets from the device object. The code writes most fields as `*((_QWORD*)this + N)` (offset `8N`) or `*((_DWORD*)this + N)` (offset `4N`); the offsets below are the byte values.

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x0000 | vptr | | `0x7FF4E1758A0` (the device vtable; the base is `CMILPoolResource`) |
| +0x0008 | `IMILPoolManager*` | m_pPoolManager | constructor argument; `MarkUnusable` calls its vtbl +8 (`UnusableNotification`) |
| +0x0018 | `CHwSurfaceRenderTargetSharedData` | m_sharedRT | embedded; `InitStateObjects` creates the state objects and writes the input layouts at `+0x0B70 + 8i` |
| +0x0B70, +0x0B78, +0x0B80, +0x0B88 | `ID3D10InputLayout*` | m_inputLayouts[0..3] | 0 = XYZDUV2, 1 = XYZDUV6, 2 = XYZDUV8, 3 = XYZWDUV8 (see CHwTVertexBuffer.md) |
| +0x0F98 | `CD3DRenderState` (first member: `CHwRenderStateManager*`) | m_renderState | embedded at +0x0F98; `CD3DRenderState::Init` stores the render-state manager here. Device code reads `rsm = *(dev+0x0F98)` |
| +0x1190 | `ID3D10Device1*` | m_pD3DDevice | AddRef in `Init`, Release in the destructor |
| +0x1198 | object* | m_pRTState | current render-target state (`rt+160`), AddRef/Release on change |
| +0x11A0 | `CD3DSurface*` | m_pRenderTarget | current render target (`SetRenderTarget` compares with it) |
| +0x11A8 | `CDXGIEnumeration*` | m_pEnumeration | AddRef in `Init`; `+16` = IDXGIFactory, `+24` = DWM swap-chain factory, `+32` = output timing source |
| +0x11B0 | `CDXGIAdapterLimited*` | m_pAdapter | AddRef in `Init` |
| +0x11B8 | `LUID` | m_adapterLuid | copied from `adapter+328` |
| +0x11C0 | `CDirect3DCaps` | m_caps | embedded (see CDirect3DCaps.md). Its first 8 bytes are the LUID passed to `HandleAdapterUnexpectedError` |
| +0x11D4 | `DWORD` | m_featureLevel (guess) | compared with `0xA000` (D3D10_0) in `ReadTexture` |
| +0x11EC, +0x11F0 | `DWORD` ×2 | m_maxTexWidth, m_maxTexHeight | `CreateSwapChain` refuses larger buffers |
| +0x120C, +0x1210 | `DWORD` ×2 | m_capFlag1, m_capFlag2 | tier inputs (set by caps) |
| +0x1218 | `DWORD` | m_accelerationTier | 4 if flag1 && flag2, 5 if !flag1 && flag2, else 2 |
| +0x121C | `DWORD` | m_fmt61 | R8_UNORM if supported, else 0 |
| +0x1220 | `DWORD` | m_fmt28 | R8G8B8A8_UNORM (required) |
| +0x1228 | `DWORD` | m_fmt87 | B8G8R8A8_UNORM (required) |
| +0x122C | `DWORD` | m_fmt88 | B8G8R8X8_UNORM (required) |
| +0x1230 | `DWORD` | m_fmt24 | R10G10B10A2_UNORM, else `m_fmtHalf` |
| +0x1234 | `DWORD` | m_fmtHalf | R16G16B16A16_FLOAT (10) if supported, else `m_fmtHighPrec` (or 87 if that is 0) |
| +0x1238 | `DWORD` | m_fmt11 | R16G16B16A16_UNORM (11), else `m_fmtHighPrec` |
| +0x123C | `DWORD` | m_fmtHighPrec | R32G32B32A32_FLOAT (2) if supported, else 0 (then set to 10 or 87) |
| +0x1240 .. +0x127F | `{HRESULT status, UINT support}` ×8 | m_rtFormatStatus | 8-byte entries: +0x1240 format 28, +0x1248 format 88, +0x1250 format 87, +0x1260 format 24, +0x1268 format 11, +0x1270 format 10, +0x1278 format 2 (+0x1258 unused). Initialised to `0x88982F0C` |
| +0x1280 | `BYTE` | m_inScene | `BeginScene` sets 1, `EndScene` clears |
| +0x1281 | `BYTE` | m_unusable | set by `MarkUnusable` |
| +0x1282 | `BYTE` | m_adapterErrorReported | 1 after `HandleAdapterUnexpectedError` |
| +0x1284 | `DWORD` | m_lastError | HRESULT; `0x8898008D` after a device error. `CheckDeviceState` reads it |
| +0x1288, +0x128C | `DWORD` ×2 | m_rtWidth, m_rtHeight | render-target size; `SetRenderTarget` copies a 0x2C-byte descriptor from `rt+100` into +0x1288..+0x12B3 |
| +0x1328 .. +0x1367 | `float[4][4]` | m_surfaceToClip | 2-D clip matrix (see `SetSurfaceToClippingMatrix`) |
| +0x1368 | `CHwTVertexBuffer<CD3DVertexXYZDUV2>` | m_vbV2 | vptr `CHwVertexBuffer` at +0x1368; `Builder*` at +0x1390 (= this+40); ITS (`ITriangleSink`) at +0x1398; ILS (`ILineSink`) at +0x13A0; accumulators: triangles base +0x13A8, strip base +0x13C8, lines base +0x13E8 (each a DynArrayImpl<1>, 0x20-byte elements); `DynArrayImpl<0>` at +0x1370 |
| +0x1408 | `CHwTVertexBuffer<CD3DVertexXYZDUV8>` | m_vbV8 | vptr at +0x1408; `Builder*` at +0x1430; ITS at +0x1438; ILS at +0x1440; accumulators: triangles +0x1448, strip +0x1468, lines +0x1488 (0x50-byte elements); `DynArrayImpl<0>` at +0x1410 |
| +0x12B8 | `CD3DVertexBuffer` (stride 0x20) | m_legacyVB32 | vptr `CD3DVertexBufferDUV6` (as the code sets it) |
| +0x1308 | `CD3DVertexBuffer` (stride 0x40) | m_legacyVB64 | same vptr |
| +0x14A8 | `CHwD3DIndexBuffer*` | m_pDynIndexBuffer | created in `Init`, size 0x1D4C6 (120,006 bytes) |
| +0x14B0 | `CHwD3DVertexBuffer*` | m_pDynVertexBuffer | created in `Init`, size 0x9C420 (640,032 bytes). `DrawPrimitiveUP` chunk size = `(VB+92)/stride` |
| +0x14C0 | `CD3DResourceManager` | m_resMgr | embedded (offset 5312) |
| +0x1540 | `CD3DGlyphBank` | m_glyphBank | embedded (offset 5440) |
| +0x1570 .. +0x15A8 | `(ptr, DWORD)` ×4 | m_mediaCounters | zeroed in the ctor; used only with `g_pMediaControl` (offsets 5488..5544) |
| +0x15C0 | `DWORD` | m_mediaPrims | `g_pMediaControl` primitive counter (offset 5568) |
| +0x15C4 | `DWORD` | m_mediaTris | `g_pMediaControl` triangle counter (offset 5572) |
| +0x15C8 | `DWORD` | m_frameId | `AdvanceFrame` stores here (offset 5576) |
| +0x15CC | `BYTE` | m_tryReleaseDone | offset 5580 |
| +0x15CD | `BYTE` | m_timingInitialised | offset 5581 |
| +0x15CE | `BYTE` | m_timingOk | offset 5582; `WaitForVBlank` result |

The object is 5600 bytes (0x15E0). **OpenDWM** (D7d): 0x1690, with `m_pFilterEffectShaders` (+0x1670, a reference or
nullptr: the filter-effect shaders, `CHwFilterEffectShaders.md`, made by `GetFilterEffectShaders` on the first effect
drawn on the device, trace 42231, released by the destructor) after D7c's `m_rgpOpenDwmSamplerStates` (+0x15E0, 18 sampler
states) after the original's fields: the samplers of a mirrored axis, which DirectComposition's extend modes need and
`g_pSamplerModes` lacks (point and linear, clamp / wrap / mirror per axis, as Windows 7's samplers but for their
addresses), made by `InitOpenDwmSamplerStates` after `InitSharedData` (trace 41991, 41992) and released by the
destructor. `GetSamplerState(mode)` serves Windows 7's table below `SamplerModeType::OpenDwmFirst` (8) and these from
it. (D2D has no bordered extend mode; WARP refuses a bordered sampler of this description, so there is none.)

## Vtable
`0x7FF4E1758A0`: slot 0 `CMILRefCountBase::AddRef` (`0x7FF4E0B103C`); slot 1 `CMILPoolResource::Release` (`0x7FF4E0B4710`); slot 2 `CD3DDeviceLevel1::~` scalar deleting (`0x7FF4E118044`). No further virtuals are declared on this vtable (the pool-manager callbacks are on `CD3DDeviceManager`/`CD3DResourceManager`).

## Methods

### Enter() `0x7FF4E0B30F8`
`++this->enterCount (+0x1188)`; `this->lockThread (+0x118C) = GetCurrentThreadId()`.

### Leave() `0x7FF4E0B3CE4`
`if (enterCount-- == 1) lockThread = 0`.

### IsProtected(bool a) `0x7FF4E11B2A8`
Returns 1 if `!a` or `lockThread == GetCurrentThreadId()`, else 0.

### CheckDeviceState(CSwapChainBase *sc) `0x7FF4E0B3B24`
`hr = m_lastError (+0x1284)`. If `hr >= 0`, `hr = sc->CheckPresentState()` (error line 0xE53 on failure). If `hr == 0x087A0001` (DXGI_STATUS_OCCLUDED) or `0x087A0009`: if `sc+128 != 0` the result is `S_OK`. Otherwise `TranslateDXGIorD3DErrorInContext(hr, 1, &hr)`, and if the translated value is `0x8898008D`, `MarkUnusable(false)`. Also emits an MIL event (`Template_xq`) when the event is enabled.

### SetRenderTarget(CD3DSurface *rt) `0x7FF4E0BA4A8`
If `rt == m_pRenderTarget` nothing happens. Otherwise: `EndScene` if in-scene. If `rt != 0`: copy the 0x2C-byte descriptor from `rt+100` to `device+0x1288`; `m_pRTState = rt->+160` (AddRef, release old); if the RSM's render-target-state array is "dirty" (`rsm+152 == 1`) and differs from the new array (`{m_pRTState}`), `ForceSetRenderTargets(rsm, state)` is called; set `m_pRenderTarget = rt`; `SetViewport(rsm, {0, 0, w, h})` (w,h from +0x1288/+0x128C); `SetSurfaceToClippingMatrix({0,0,w,h})`; `BeginScene`. If `rt == 0`: `ForceSetRenderTargets(rsm, empty)` (same dirty check), `m_pRenderTarget = 0`, release `m_pRTState`.

### SetTexture(ulong slot, CD3DTexture *tex) `0x7FF4E0BF030`
If `tex == 0`: `rsm+16 → vtbl+32 (slot, 1, &null)`. Else: `ResourceManager::Use(tex)` (LRU touch), `tex->GetD3DSurfaceLevel(0, &surf)` (error line 0xA45, returns the failure), `srv = surf+152`, `if (g_LockAndReadCopyOfTexture) ReadTexture(tex->+80)`, then `rsm+16 → vtbl+32 (slot, 1, &srv)`. Error `DXGI_ERROR_DRIVER_INTERNAL_ERROR` maps as in the convention above.

### SetClipRect(const MilRectL *r) `0x7FF4E0BF1E0`
Intersects the rectangle with the current render-target bounds `(0, 0, +0x1288, +0x128C)` (`IntersectRectT`). Empty result: returns `0x08980001` (a WGX empty-clip status, name not confirmed). Else: if it differs from the RSM's current scissor (`rsm+256`/`rsm+264` 8-byte pair) → `ForceSetScissorRect(rsm, rect)`. Returns 0.

### GetClipRect() `0x7FF4E0D5320`
Returns the RSM's current scissor rectangle (`rsm+256`, 16 bytes) as `MilPointAndSizeL`.

### DrawPrimitiveUP(topology, const void *data, uint count, uint stride) `0x7FF4E0BF3B4`
Chunks the call to the dynamic VB capacity: `maxVerts = (device+0x14B0)->+92 / stride` (the VB size). `CalcNumPrimitives(topology, count)` must succeed. For each chunk `n = min(remaining, maxVerts)`: TRIANGLELIST → `n = 3*(n/3)`; LINELIST → `n -= n&1`; TRIANGLESTRIP → if not the last chunk, `n` vertices are sent and the next chunk starts `n-2` vertices later (overlap of two). Each chunk → `DrawPrimitiveUPInternal`. On failure `DoStackCapture(hr, 0xDB2)`.

### DrawPrimitiveUPInternal(topology, data, count, stride) `0x7FF4E0BF490`
`dyn = device+0x14B0`. `CHwD3DVertexBuffer::Lock(dyn, count, stride, &p, &firstVertex)`; failure → `DXGI_ERROR_DRIVER_INTERNAL_ERROR` mapping, line 0xDF1. `memcpy(p, data, stride*count)`; `Unlock(dyn, count)`. If the RSM's stream source (`rsm+208`, `+216`, `+220`) differs from `dyn+104`, `+112`, `+116`: `ForceSetStreamSource(rsm, dyn+104)`. Then `ID3D10Device::IASetPrimitiveTopology(topology)` (vtbl +144) and `ID3D10Device::Draw(count, firstVertex)` (vtbl +72). When `g_pMediaControl` is set: `+0x15C0 += count`, `+0x15C4 += CalcNumPrimitives(topology, count)`.

### DrawIndexedTriangleList(uint baseVertex, uint startIndex, uint triCount) `0x7FF4E0D3ED0`
`IASetPrimitiveTopology(TRIANGLELIST)` (vtbl+144, value 4), `ID3D10Device::DrawIndexed(3*triCount, startIndex, baseVertex)` (vtbl +64). Media counters update when `g_pMediaControl`. Returns 0.

### DrawTriangleList(uint firstVertex, int triCount) `0x7FF4E1567A4`
`IASetPrimitiveTopology(TRIANGLELIST)`, `Draw(3*triCount, firstVertex)`. Media counters update.

### FlushBufferStrip(CD3DVertexBuffer *vb) `0x7FF4E0D52D0`
`DrawPrimitiveUP(TRIANGLESTRIP, vb->+8 (data), vb->+16 (count), vb->+20 (stride))`. Error line 0xAB5 and the usual DXGI mapping.

### CopySurfaceRect(CD3DSurface *dst, const RECT *srcRect, CD3DSurface *src, const POINT *dstPoint) `0x7FF4E0C13E0`
Calls `ID3D10Device::CopySubresourceRegion(dst->+88 (resource), 0, dstX, dstY, 0, src->+88, 0, &box)` (vtbl +256). The box is `{left, top, 0, right, bottom, 1}` from `srcRect`, or the whole surface when null. When `g_LockAndReadCopyOfTexture`, `ReadTexture` runs on both resources.

### UpdateSubresource(ID3D10Resource *res, const RECT *rect, const void *data, uint rowPitch, int depthPitch) `0x7FF4E0C637C`
`ID3D10Device::UpdateSubresource(res, 0, box{left, top, 0, right, bottom, 1}, data, rowPitch, 0x502C_3F97 (constant passed, see open question 9))` (vtbl +272). No return value.

### SetSurfaceToClippingMatrix(const MilPointAndSizeL *vp) `0x7FF4E0CA038`
`D2DMatrixIdentity(this+0x1328)`. With `w = vp.w`, `h = vp.h`, `x = vp.x`, `y = vp.y`, `s = 0.5`: `m11 = 2/w`, `m41 = (x - s) * (2/w) + ... + 1/w` (the half-pixel and origin correction), `m22 = -2/h`, `m42 = (1 - (y - s)*(-2/h)) + 1/h`. Result stored at `this+0x1328..0x1367`, then `Define2DTransforms(rsm, matrix)`. In short: the 2-D clip matrix maps pixel `(x, y)` of the viewport to clip space with a half-pixel offset.

### SetD3DTexture(ulong slot, ID3D10ShaderResourceView *srv) `0x7FF4E0CA7AC`
`rsm+16 → vtbl+32 (slot 0?, 1, &srv)` — passes slot `0`, count 1 (the call uses start slot 0; the `a2` argument is ignored). See the open question.

### SetD3DTexture(ulong slot, CD3DSurface *surf) `0x7FF4E0D5290`
Same as above with `surf->+152` (the SRV) or null.

### Set3DTransforms(...) `0x7FF4E0EB510`
Forwards to `CHwRenderStateManager::Define3DTransforms(rsm)`.

### WaitForVBlank(uint) `0x7FF4E0C1AF8`
If the timing is not initialised (`+0x15CD` == 0): sets it, `QueryPerformanceFrequency`, `QueryPerformanceCounter` (failure → `0x80070000 | GetLastError`, lines 3745/3746/3757/3791 etc.). Then `IDXGIOutput::WaitForVBlank` (the output is `CDXGIEnumeration+32`, the enumeration's cached output at `+344`; vtbl +80). The elapsed time is measured with QPC; `timingOk = (1000*ticks)/freq < 75 ms`. If the wait took 75 ms or more, the device is marked bad (returns `0x8898008D`). If `timingOk` was previously false, the wait returns `0x8898008D` immediately (line 0xEC3). Error mapping via the usual convention.

### Present(CSwapChainBase *sc, const RECT *src, const RECT *dst, HWND, const RGNDATA *, uint syncFlags, uint flags) `0x7FF4E0C2D74`
1. If `+0x1284 < 0`, `MarkUnusable(false)` and return the error (line 2289).
2. `CD3DGlyphBank::CollectGarbage(glyphBank)`.
3. If `g_pMediaControl`: copy the media counters into the control block (`CMediaControl::GetDataPtr`), reset `+0x15C0`, `+0x15C4`, `g_dwTextureUpdatesPerFrame`, `g_lPixelsFilledPerFrame` (interlocked exchange 0).
4. If in scene: `EndScene`. Call `PresentWithD3D(sc, hwnd, syncFlags, flags, &presented)` (error line 2378). If in scene before the call: `BeginScene`.

### PresentWithD3D(sc, src, dst, hwnd, rgn, syncFlags, flags, bool *presented) `0x7FF4E0C2E54`
`*presented = 0`. Loop: `hr = CSwapChainBase::Present(sc, flags, syncFlags)`; retry while `FreeSomeVideoMemory(hr)`.
- `E_FAIL` (`0x80004005`) or `DXGI_ERROR_DRIVER_INTERNAL_ERROR` (`0x887A0020`): `HandleAdapterUnexpectedError` (once) and return `DXGI_ERROR_DEVICE_REMOVED` (`0x887A0005`), line 0x9A8, or `E_FAIL` if the window is gone (`hwnd` invalid, `0x80070578`). Hmm: specifically: if `hwnd == 0 || IsWindow(hwnd)`: report and return `0x887A0005`; else return `0x80070578` (ERROR_INVALID_WINDOW_HANDLE).
- `E_INVALIDARG` (`0x80070057`): returns `0x8898008E` (line 2492).
- `0x087A0001` (occluded): if `sc+128 == 0` it returns the value, else `S_OK`.
- `0`: `*presented = 1`.
- Other negative: line 2496.
Afterwards `TranslateDXGIorD3DErrorInContext(hr, 1, &hr)`. If `hr < 0` and `m_pRenderTarget != 0`: `SetRenderTarget(0)`. If `hr == 0x8898008D`: `MarkUnusable(false)`.

### AdvanceFrame(uint frameId) `0x7FF4E0C3658`
If `frameId != +0x15C8` (frame id): store it, clear the TryRelease byte (`+0x15CC = 0`), `CD3DResourceManager::EndFrame`, `DestroyReleasedResourcesFromLastFrame`, `DestroyResources(0)`. OpenDWM: before `EndFrame`, `ReleaseUnusedTextures`.

### OpenDWM: TrimMemory()
One pass of returning unused memory at rest (`CPartitionManager::WaitForWork`); true while textures are kept.
- `ReleaseUnusedTextures`: the destination textures (layers) and the blur's accumulation textures unused for 4 seconds
  (`c_msUnusedTexture`). Without a frame for as long, the recycled textures too (else they are counted in frames,
  `CD3DResourceManager.md`). The pixel shader's texture slots are emptied, since a bound texture is not destroyed.
- What the last frames released is destroyed. The original does that in the next `AdvanceFrame`, which at rest never comes:
  a full-screen target stayed for as long as nothing was drawn.
- An event query (`m_pTrimQuery` +0x1680), `Flush` and, from Windows 8.1, `IDXGIDevice3::Trim`. The runtime and the driver
  keep the memory of destroyed textures and give it back a step at each fence. Measured with 200 textures made and
  released (private bytes; before, after each pass): VMware's adapter 35.7, 26.7, 21.9, 17.0, 12.0 MB; a physical card
  200, 124, 56 MB, where doing nothing leaves 200. A pass takes 0.1 ms and 0.4-4 ms. Without the query VMware's stops at
  26.7.

### GetSupportedTextureFormat(DXGI_FORMAT, DXGI_FORMAT ?, bool, bool, DXGI_FORMAT *out) `0x7FF4E0C4664`
Maps a requested format class onto the best supported format using the table of +0x121C..+0x123C: `case 2` (RGBA32F request) → high-precision (+0x123C) when `a3 == R32G32B32A32_FLOAT`, half (+0x1234) for R16G16B16A16_FLOAT or R10G10B10A2, else 8-bit (+0x122C or +0x1228 depending on `a4`); `case 10` and `case 24`: similar; `case 87`/`88` → +0x1228/+0x122C; the default branch is `HasAlphaChannel(format) ? +0x1228 : +0x122C` when `!a4`. Always returns 0 and stores the result in `*out`. (Full table in code 0x7FF4E0C4664.) OpenDWM: A8 stays A8 (XAML's masks, `CMilPrimitiveGroupDuce.md`).

### CreateTexture(D3D10_TEXTURE2D_DESC *desc, D3D10_SUBRESOURCE_DATA *init, ID3D10Texture2D **out, void **sharedHandle) `0x7FF4E0DD3FC`
If `sharedHandle && *sharedHandle`: `ID3D10Device1::OpenSharedResource(*sharedHandle, IID_ID3D10Texture2D, out)` (vtbl +760) and fill `desc` from `GetDesc`. Else: `CreateTexture2D(desc, init, out)` (vtbl +584) in a loop, retry while `FreeSomeVideoMemory(hr)`. If `sharedHandle` was requested: `QueryInterface(IDXGIResource)` then `GetSharedHandle` (IDXGIResource vtbl +64). Error lines 1693, 1700, 1702, 1712, 1724.

### CreateLockableTexture(const D3D10_TEXTURE2D_DESC *desc, CD3DLockableTexture **out) `0x7FF4E1564CC`
`CreateTexture2D(desc, NULL, &tex)` (retry on memory); `CD3DLockableTexture::Create(resMgr, tex, out)`. Errors 1776, 1784.

### CreateSysMemSurface(uint width, uint height, DXGI_FORMAT, void *?, CD3DSurface **out) `0x7FF4E1565C0`
Builds `D3D10_TEXTURE2D_DESC { Width, Height, MipLevels=1, ArraySize=1, Format, SampleDesc={1,0}, Usage=D3D10_USAGE_DYNAMIC (2), BindFlags=D3D10_BIND_SHADER_RESOURCE (8), CPUAccessFlags=D3D10_CPU_ACCESS_WRITE (0x10000), MiscFlags=0 }` and calls `CD3DSurface::Create(resMgr, &desc, NULL, out)`. Error 0x741.

### ReadTexture(ID3D10Texture2D *tex) `0x7FF4E156690`
Debug aid (enabled by `g_LockAndReadCopyOfTexture`). If `device+0x11D4 (= 4564) >= 0xA000` (feature level 10.0 or higher) and the texture format is 8 bits (`desc.Format == 8`? the code checks `v12 != 8` = `desc.Usage`/`BindFlags` field 8; see open question 8), return immediately. Otherwise: `CreateTexture2D(desc with Usage = STAGING (3), CPUAccessFlags = READ (0x20000))` → `CopyResource(staging, tex)` (vtbl +264) → `staging->Map(0, D3D10_MAP_READ (1))` (vtbl +80) → **`__debugbreak()`** → `Unmap(0)` (vtbl +88). Errors 2584, 2588. **Important: the binary contains an unconditional `int 3` between Map and Unmap; a re-implementation must not reproduce it (see open question 1).**

### CreatePixelShader(const DWORD *bytecode, size_t len, ID3D10PixelShader **out) `0x7FF4E0FAB00`
`ID3D10Device1::CreatePixelShader` (vtbl +656), retry on memory, error 0xBC2. Mapping for `DXGI_ERROR_DRIVER_INTERNAL_ERROR` as in the convention.

### CreateVertexShader(const DWORD *bytecode, size_t len, ID3D10VertexShader **out) `0x7FF4E0FAB98`
`CreateVertexShader` (vtbl +632), retry on memory, error 0xB9E.

### CreateSwapChain(DXGI_SWAP_CHAIN_DESC *desc, const CDisplay *display, CSwapChainBase **out) `0x7FF4E0FC780`
Checks `desc.BufferDesc.Width <= +0x11EC` and `Height <= +0x11F0` (else `E_OUTOFMEMORY` line 1451). If the device is not usable (`+0x1284 < 0`) error line 1438.
- With `OutputWindow` set (windowed): `IDXGIFactory::CreateSwapChain(device, desc, &dxgiSC)` (`enum+16`, vtbl +80, retry on memory).
- Without a window: `IDXGIDevice` → `GetAdapter` (vtbl +56) → loop `EnumOutputs(i)` (adapter vtbl +56) until the output whose `GetDesc().Monitor` matches `display+16` (`display`'s monitor handle); `DWM swap-chain factory` at `enum+24` → vtbl +24 (`CreateSwapChain` for composition) → `IDXGISwapChainDWM` (`dwmSC`).
- If the swap chain is a DWM chain (`dwmSC != 0`): `GetSize` (`dwmSC` vtbl +80) and compare with the requested size; `CDWMSwapChain::Create(resMgr, dwmSC, bufferCount, &out, LUID (display+700), display+712 (int), …)`. Else `CStandardSwapChain::Create(resMgr, dxgiSC, bufferCount, &out)` (line 0x63A).
- Errors: 1438, 1451, 1470, 1472, 1492, 1507, 1530, 1544, 1549, 1630 (`CDWMSwapChain::Create`), 0x63A.
- Mismatched sizes → `142213127` (0x087A0007, DXGI status; name not confirmed).
- Cleans up interfaces at exit. `MarkUnusable(false)` on `0x8898008D`.
- OpenDWM: without a window, a remote display (`CDisplay::IsRemoteOutput`) gets a `CDWMOffScreenSwapChain`
  (`docs/CDWMOffScreenSwapChain.md`).

### ReleaseUseOfRenderTarget(CD3DSurface *rt) `0x7FF4E0FDC3C`
If `rt == m_pRenderTarget` → `SetRenderTarget(0)`.

### Create(const GUID &adapterGuid, ID3D10Device1 *dev, CDXGIEnumeration *enum, CDXGIAdapterLimited *adapter, IMILPoolManager *pool, CD3DDeviceLevel1 **out) `0x7FF4E10359C`
Allocates 5600 bytes from `WPF::g_pProcessHeap` (vtbl +16) and runs the constructor. `Init(dev, enum, adapter)`. On failure releases the object (`Release(1)` on the constructed object) and returns the error (lines 194 `E_OUTOFMEMORY`, 199 Init failure).

### Init(ID3D10Device1 *dev, CDXGIEnumeration *enum, CDXGIAdapterLimited *adapter) `0x7FF4E10364C`
1. `m_pEnumeration = enum` (AddRef), `m_pAdapter = adapter` (AddRef), `m_adapterLuid = adapter+328`.
2. `CDirect3DCaps::Initialize(m_caps, adapterLuid, dev)`. On failure `DoStackCapture(hr, 421)`… (see the code).
3. Tier: `m_accelerationTier = (flag1155 && flag1156) ? 4 : (!flag1155 && flag1156) ? 5 : 2` (`+0x1218`).
4. `Enter()`.
5. `CD3DResourceManager::Init(resMgr, device)`.
6. `m_pD3DDevice = dev` (AddRef).
7. If `ShouldSkipDriverCheck()` or `CheckBadDeviceDrivers(LUID)` succeeds: `GatherSupportedTextureFormats(dev)` (error 562, 574, 595); `CMILResourceIndex::AcquireIndex(this+24)`; `CD3DRenderState::Init(this+0x0F98, device, dev)` (error 437); `CHwSurfaceRenderTargetSharedData::InitSharedData(this+24, device)` (442); `CD3DGlyphBank::Init(this+5440, device, resMgr)` (447); `CHwD3DIndexBuffer::Create(resMgr, device, 0x1D4C6, &this+5288)` (495); `CHwD3DVertexBuffer::Create(resMgr, device, 0x9C420, &this+5296)` (500); `TestLevel1Device()` (503).
8. `Leave()`. On failure, `m_pD3DDevice` is released.
9. `DynArrayImpl` and buffer setup for the TVBs is done by the constructor (see Field layout).
Returns 0 or the first failure. `DXGI_ERROR_DRIVER_INTERNAL_ERROR` maps to `0x8898008D` with `HandleAdapterUnexpectedError`.

### TestLevel1Device() `0x7FF4E103B64`
`HwCaps::CheckDeviceLevel1(this+0x11C0 (caps), caps2?)`. On failure: `DoStackCapture(hr, 0x3CE)` and `CD3DRegistryDatabase::DisableAdapter(LUID)`. (The function's parameter in the decompilation is spurious; it takes only the caps.) See `HwCaps.md`.

### TestRenderTargetFormat(DXGI_FORMAT f, TargetFormatTestStatus *s) `0x7FF4E103C84`
`CheckFormatSupport(f, &s->support)` (ID3D10Device vtbl +720, slot 90). On failure: `s->status = 0x88982F0C` ("not usable"). On success the original sets `s->status = 0` whatever the support (`bts ecx,14` where a test of the bit was meant). Ours tests `D3D10_FORMAT_SUPPORT_RENDER_TARGET`: a format without it has the status `WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT`.

### GatherSupportedTextureFormats(ID3D10Device *dev) `0x7FF4E104068`
`CheckFormatSupport` (vtbl +720) with the D3D10_FORMAT_SUPPORT_TEXTURE2D flag (0x20) test:
- 61 (R8_UNORM): optional → +0x121C.
- 28 (R8G8B8A8_UNORM): required → +0x1220; failure `hr = 0x88980040` (`-2003292288`), line 562.
- 87 (B8G8R8A8_UNORM): required → +0x1224 (line 574).
- 88 (B8G8R8X8_UNORM): required → +0x122C (line 595).
- 2 (R32G32B32A32_FLOAT), 10 (R16G16B16A16_FLOAT), 11 (R16G16B16A16_UNORM), 24 (R10G10B10A2_UNORM): optional; the fallbacks are chosen as in `GetSupportedTextureFormat`.

### CheckBadDeviceDrivers(LUID) `0x7FF4E104240`
Compares the adapter descriptor's vendor/device pair at `adapter+288` with `0x0000256200008086` (vendor `0x8086` Intel, device `0x2562`). A match returns `E_FAIL` (`0x80004005`, line 0x4E2). Used as a driver blacklist.

### Constructor `CD3DDeviceLevel1(const GUID &, IMILPoolManager *)` `0x7FF4E104640`
Constructs the base `CMILPoolResource(this, pool)`, `CHwSurfaceRenderTargetSharedData(this+24)`, `CD3DRenderState(this+3992)`, `CDirect3DCaps(this+4544)`; sets the vptr; `CD3DVertexBuffer(this+4792, 0x20)` and `(this+4872, 0x40)` (vptr `CD3DVertexBufferDUV6`); the V2 TVB at +0x1368 (vptr `CHwTVertexBuffer<V2>{CHwVertexBuffer}` at +0x1368, `{ITriangleSink}` at +0x1398, `{ILineSink}` at +0x13A0; builder pointer +0x1388 = 0; three `DynArrayImpl<1>` with element size 0x20 at +0x13A0+0x40, +0x60, +0x80); the V8 TVB at +0x1408 (vptr at +0x1408, ITS +0x1430, ILS +0x1438, builder +0x1428 = 0, three `DynArrayImpl<1>` with element size 0x50 at +0x1448, +0x1468, +0x1488); `CD3DResourceManager(this+5312)`; zero the resource counters; `m_mediaCounters = 0`; `m_adapterLuid` etc.; `m_inScene = 0`, `m_adapterErrorReported = 0`, `m_lastError = 0` (sets the field at `+1185` = `0`, not the sentinel); `m_rtFormatStatus[k] = 0x88982F0C` (8 entries); `m_surfaceToClip = identity`; the index and vertex buffer pointers = 0; `+5580 = 0` (TryRelease done), `+5582 = 1` (timing ok).

### TryReleaseNonResidentVideoMemoryResources() `0x7FF4E1171C4`
If `+5580 == 0`: `CD3DResourceManager::TryReleaseNonResidentVideoMemoryResources(resMgr)`, set `+5580 = 1`.

### QueryResourceResidency(ID3D10Resource *res, DXGI_RESIDENCY *out) `0x7FF4E11739C`
`QueryInterface(IID_IDXGIDevice)` on the D3D device (`GUID_54ec77fa...`), `QueryInterface(IID_IDXGIResource-ish GUID_035f3ab4...)` on the resource, then `IDXGIDevice::QueryResourceResidency(&res, out, 1)` (vtbl +72). Errors 3910, 3916, 3922.

### MarkUnusable(bool a) `0x7FF4E11B3AC`
`m_lastError (+0x1284) = 0x8898008D`. If `+0x1281 == 0 && IsProtected(a)`: `+0x1281 = 1`, call the pool manager's `UnusableNotification(this)` (`m_pPoolManager->vtbl+8`), remove this device from `CD3DDeviceTable` (`GetD3DDeviceTable()->RemoveDeviceFromTable(m_pD3DDevice)`), `CD3DResourceManager::DestroyAllResources`.

### CreateLockableTexture(...) `0x7FF4E1564CC` and CreateSysMemSurface `0x7FF4E1565C0`: see above.

### Destructor `0x7FF4E118084`
Clears the vptr, `Enter()`; releases the current RT state (`+0x1198`); `m_pRenderTarget = 0`; `ID3D10Device::OMSetRenderTargets(1, NULL, NULL)` (vtbl +192, slot 24) to unbind; releases the IB and VB (vtbl +8); `CD3DResourceManager::DestroyAllResources`; releases `m_pD3DDevice` (vtbl +16), `m_pEnumeration` (+8), `m_pAdapter` (+8); destroys the glyph bank, resource manager, eight DynArrayImpl<1> (the TVB accumulators and the legacy arrays), the two legacy `CD3DVertexBuffer`s, `CMILPoolResource`, `CD3DRenderState`, and the shared RT data.

## Constants
- HRESULTs: `0x887A0020` DXGI_ERROR_DRIVER_INTERNAL_ERROR (`-2005270496`, the "adapter error" trigger); `0x887A0005` DXGI_ERROR_DEVICE_REMOVED (`-2005270523`); `0x8898008D` (`-2003304307`) = device unusable (WGX code, name unverified; the device's own marker); `0x8898008E` (`-2003304306`) = mapped from `E_INVALIDARG` in PresentWithD3D; `0x88982F0C` (`-2003292404`) = render-target test "not usable" sentinel; `0x88980003` (`-2003304445`) = generic WGX failure; `0x087A0001` DXGI_STATUS_OCCLUDED (`142213121`); `0x087A0009` (`142213129`, DXGI status, name unverified); `0x087A0007` (`142213127`, DXGI status, name unverified); `0x08980001` (`144179201`, empty clip, WGX; name unverified); `0x80004005` E_FAIL; `0x80070057` E_INVALIDARG; `0x8007000E` E_OUTOFMEMORY; `0x80070578` ERROR_INVALID_WINDOW_HANDLE; `0x80004001` E_NOTIMPL; `0x88980040` (`-2003292288`, required-format failure).
- Feature level constant `0xA000` (D3D_FEATURE_LEVEL_10_0) tested in `ReadTexture` (`device+4564`).
- Texture sizes: index buffer `0x1D4C6` (120006) bytes; vertex buffer `0x9C420` (640032) bytes; `0x20`/`0x40` legacy strides; `0x20000` = `D3D10_CPU_ACCESS_READ`; `0x10000` = `D3D10_CPU_ACCESS_WRITE`; `8` = `D3D10_BIND_SHADER_RESOURCE`; `3` = `D3D10_USAGE_STAGING`; `2` = `D3D10_USAGE_DYNAMIC`.
- DXGI formats used: 2 R32G32B32A32_FLOAT, 10 R16G16B16A16_FLOAT, 11 R16G16B16A16_UNORM, 24 R10G10B10A2_UNORM, 28 R8G8B8A8_UNORM, 61 R8_UNORM, 87 B8G8R8A8_UNORM, 88 B8G8R8X8_UNORM.
- `D3D10_FORMAT_SUPPORT_TEXTURE2D` = `0x20`; `D3D10_FORMAT_SUPPORT_RENDER_TARGET` = `0x4000` (`TestRenderTargetFormat`).
- D3D10 primitive topologies: TRIANGLELIST 4, TRIANGLESTRIP 5, LINELIST 2.
- ID3D10Device vtable offsets used: +8/DrawIndexed(64), +9/Draw(72), +10/...?; CopyResource +264 (33), CopySubresourceRegion +256 (32), UpdateSubresource +272 (34), ClearRenderTargetView +280 (35), OMSetRenderTargets +192 (24), IASetPrimitiveTopology +144 (18), CheckFormatSupport +720 (90), OpenSharedResource +760 (95), CreateTexture2D +584 (73), CreateVertexShader +632 (79), CreatePixelShader +656 (82), CreateInputLayout +624 (78), CreateBlendState +664 (83, shared data), CreateRasterizerState +680 (85, shared data), CreateSamplerState +688 (86, shared data), +192 (24), Device1 +192 with arg 1 (dtor). CheckFormatSupport at +720 is slot 90.
- IDXGIDevice: GetAdapter +56 (7), QueryResourceResidency +72 (9). IDXGIAdapter: EnumOutputs +56 (7). IDXGIOutput: GetDesc +56 (7), WaitForVBlank +80 (10). IDXGIFactory: CreateSwapChain +80 (10). IDXGIResource: GetSharedHandle +64 (8).
- `g_LockAndReadCopyOfTexture` (`0x7FF4E18CE7C`, int): debug switch; `g_pMediaControl` (`0x7FF4E189118`): perf counters; `g_dwTextureUpdatesPerFrame` (`0x7FF4E19532C`), `g_lPixelsFilledPerFrame` (`0x7FF4E195328`).

## Relationships
- Owned by `CD3DDeviceManager` (create, enumerate, unused/unusable notifications) and `CD3DDeviceTable` (`GetD3DDeviceForAdapter`, `RemoveDeviceFromTable`).
- Uses `CD3DResourceManager` (embedded: texture/surface lifetime and video-memory pressure), `CD3DGlyphBank`, `CHwRenderStateManager` (via `CD3DRenderState`), `CHwSurfaceRenderTargetSharedData` (states and input layouts), `CHwD3DVertexBuffer`/`CHwD3DIndexBuffer` (dynamic buffers), `CHwTVertexBuffer<T>` (embedded), `CDirect3DCaps`/`HwCaps`/`CD3DRegistryDatabase` (caps and blacklist), `CDXGIEnumeration`/`CDXGIAdapterLimited` (DXGI), `CStandardSwapChain` and `CDWMSwapChain` (created in `CreateSwapChain`), `CSwapChainBase` (`Present`, `CheckPresentState`), `CD3DSurface`, `CD3DTexture`, `CD3DLockableTexture`, `CD3DVertexBuffer`, `CMediaControl` (perf), `CMILResourceIndex`.
- Used by: the HW render targets (`CHwSurfaceRenderTarget` and friends), the pipeline (`CHwPipeline`, `CHw3DGeometryRenderer`, the glyph painter), and the `CHwTVertexBuffer` builders.

## Open questions
1. **`ReadTexture` debug break** (`0x7FF4E156690`, asm near the `Map`/`Unmap` calls: `int 3` between vtbl +80 and +88). The function is only reached when `g_LockAndReadCopyOfTexture` is set, so the break is a debug aid left in the binary. Decide whether the re-implementation keeps the copy-and-map path (without the break) or drops the path.
2. Resolved: `TestRenderTargetFormat`'s RT-support test, always true in the original, is a real test in ours.
3. **`GetRenderTargetFormatTestEntry`** maps formats to +0x1240..+0x127F (2 → +0x1280?, 10 → +0x1278, 11 → +0x1270, 24 → +0x1260, 28 → +0x1240, 87 → +0x1250, 88 → +0x1248). Check the exact slot offsets with `fn.py 7FF4E0EF67C asm`; the code uses `device+4672+8k`.
4. **`SetD3DTexture(ulong, ID3D10ShaderResourceView*)`** (`0x7FF4E0CA7AC`) passes start slot 0 and ignores its `ulong` argument. Check the call sites: the slot argument may be dropped by LTCG.
5. **`SetRenderTarget` dirty flag `rsm+152`** (`0x7FF4E0BA4A8`): meaning of `*((DWORD*)rsm+38) == 1`.
6. **`UpdateSubresource` depth-pitch argument** is the constant `1346458199` (`0x502C_3F97`). For 2-D data it is ignored; confirm.
7. **`CheckDeviceState` treats `0x087A0009` as "occluded"**; confirm the status name (DXGI_STATUS_MODE_CHANGE_IN_PROGRESS?) on Windows 7.
8. **`ReadTexture` condition** `v12 != 8`: the check reads `D3D10_TEXTURE2D_DESC.BindFlags` (+32) or `CPUAccessFlags`; confirm the field from the asm.
9. **`CD3DDeviceLevel1::Create` is `static`** but takes the object pointer from `WPF::g_pProcessHeap`. Confirm the heap wrapper's alloc signature (`vtbl+16`).
10. **Tier values 2, 4, 5** (`device+0x1218`): meaning of each tier and where flags 1155/1156 are set (probably `CDirect3DCaps::Initialize`). See `GraphicsAccelerationTier.md`.
11. **`+0x1370` / `+0x1410` `DynArrayImpl<0>`**: their element type and use are unknown; they sit between the device fields and the TVBs.
12. **`DrawPrimitiveUP` chunking**: for TRIANGLESTRIP the code uses `n-2` overlap; confirm the non-final chunk rule (whether the last strip chunk starts at `v7 - 2`).

## Re-implementation (layer 7a)
`src/CD3DDeviceLevel1.h/.cpp` · tests: Device_WarpInit, Device_WarpClearDrawReadBack, Device_VertexBuilderDraws, Device_HardwareManager, Diff_DeviceMethods (`GetSupportedTextureFormat`, `SetSurfaceToClippingMatrix` bit-exact).

The field comments and `static_assert`s in `src/CD3DDeviceLevel1.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- Layout: `CMILPoolResource` at +0 (vptr, refcount, pool), `CHwSurfaceRenderTargetSharedData` at +0x18 (0xF80), `CD3DRenderState` at +0xF98 (0x1F0), then the own fields from +0x1188 (`m_cEntered`, owner thread, `ID3D10Device1` +0x1190, current RTV +0x1198 and surface +0x11A0, enumeration +0x11A8, adapter +0x11B0, LUID +0x11B8, caps +0x11C0, tier +0x1218, the texture formats +0x121C..+0x123C, the render-target format tests +0x1240, flags +0x1280..+0x1282, device state +0x1284, the target description +0x1288, scratch vertex buffers +0x12B8 / +0x1308 (0x30 unused bytes at +0x12D8), surface-to-clip +0x1328, the vertex accumulators +0x1368 / +0x1408, dynamic index/vertex buffers +0x14A8 / +0x14B0, resource manager +0x14C0, glyph bank +0x1540, media counters +0x15C0, frame number +0x15C8, flags +0x15CC..+0x15CE, key GUID +0x15D0). Size 0x15E0, 16-byte aligned.
- HRESULTs: the format-test sentinel `0x88982F0C` is `WINCODEC_ERR_NOTINITIALIZED`; the required-format failure is `WINCODEC_ERR_UNSUPPORTEDPIXELFORMAT` (`0x88982F80`; `Init` does not look at it); the unusable-device code `0x8898008D` is `MILERR_NO_HARDWARE_DEVICE`; `0x08980001` is the clipped-to-empty success code (`WGXHR_CLIPPEDTOEMPTY`, `src/D3DHelpers.h`).
- `CopySurfaceRect(pSource, const RECT *prcSource, pDest, const POINT *pptDest)`: the parameter order is source, rectangle, destination, point (the first pass had the surfaces swapped).
- The render-target format test always passes for any format `CheckFormatSupport` knows (kept, answer 6-x). `ReadTexture`'s `int 3` is dropped (answer 6-1). `CreateSwapChain` is `STUB (layer 8)`; `Present(..., dwPresentFlags, uSyncInterval)` calls `IDXGISwapChain::Present(uSyncInterval, dwPresentFlags)`.
- The binary always binds texture stage 0 and passes `0x50415257` as a depth pitch (both LTCG-specialised); `/src` honours the stage.
