# CDWMOffScreenSwapChain

OpenDWM's swap chain for a remote session's display (`../../docs/rdp-plan.md` step 3). Windows 7's dwmcore has none:
a remote session there was composed by the client (`CMilTsTransport`). It follows 10240's dwmcore class of the same
name (`0x18008A494` `Create`, `0x18008B2FC` `InitForGdiBlt`, `0x18008ACB4` `PresentInternalExport`, `0x18008B0EC`
`CopyFromTexture`), on Windows 7's D3D10.1 device layer. `src/CDWMOffScreenSwapChain.h/.cpp`.

## How a remote display composes

| Where | What |
|---|---|
| `CDisplaySet::EnumerateDevices` | A display device whose string is the build's remote display driver (`platform/RemoteDisplay.cpp`: Windows 7's "RDPDD Chained DD", 10240's and 19041-19045's "RDPUDD Chained DD") is a display like the others: it no longer sets the set's remote/mirror or non-WDDM flags, opens no D3DKMT adapter, and is marked `CDisplay::m_fRemoteOutput` (+0x0AC, padding in the original). Any other remote, mirror or non-WDDM display still keeps the set from composing. |
| `CDisplaySet::ArrangeDXAdapters` | The remote display takes the LUID of the adapter whose output shows it (the console's adapter, `../../docs/rdp-plan.md` step 1), so the device, the caps and the tier are that adapter's. |
| `CDisplay::ReadRemoteMode` | The mode: rdsdwmdr's `DwmIndirectOutput` (60 Hz, BGRA, progressive) with GDI's size and depth (`EnumDisplaySettingsW`), no rotation. Below 32 bpp: `MILERR_DISPLAYSTATEINVALID`. |
| `CD3DDeviceLevel1::CreateSwapChain` | A window-less chain for a remote display is this class. |
| `CHwDisplayRenderTarget::Present` | Before each present, the frame's invalid rectangles (`m_pInvalid`, what Desktop Duplication copies too) go to `CSwapChainBase::SetDirtyRects`. |
| `CHwDisplayRenderTarget::WaitForVBlank` | `CSwapChainBase::WaitForVBlank` first; this chain's is rdsdwmdr's sync tick, and the device's output is not used. |
| `RemoteOutput` (`src/RemoteOutput.cpp`) | Loads `rdsdwmdr.dll` from dwmcore's own folder on first use (never System32's, which is Windows'); `SetForTests` stands in for its exports. |
| `RemoteOutput::OpenRenderAdapter` | The adapter that renders a display: the one behind its DC, except for two. PORT10: an indirect display's DC opens the IddCx adapter, which renders nothing, so it too gets its DXGI output's adapter (`../../docs/rdp-plan.md` §8.4; logs `adapters: <name> is indirect`). The remote display's DC has no adapter, so where dwmcore opens a display's adapter from its DC (`KernelFrame`'s token thread adapters on 10240, `CMilSurfaceManager::InitializePresentHistory`) the remote display gets the adapter whose DXGI output has its name, opened as Windows 7's and 10240's dxgi.dll open their adapters: each present `GUID_DISPLAY_DEVICE_ARRIVAL` interface (setupapi, delay-loaded) through `D3DKMTOpenAdapterFromDeviceName`, kept when its LUID matches. Windows 7 has no `D3DKMTOpenAdapterFromLuid`, which 10240's first version used. Without it the frame path had no adapter and the session stayed black (`../../docs/rdp-plan.md` step 5). A remote session's GDI content needs nothing more: Windows 7's win32k gives it section-backed surfaces (redirection style 1) and `DirtySprite` messages (`bSpDwmNotifyDirty`), which dwmredir hands to the local dwmcore as `NotifyDirty`. |

## The chain

- **`Create(manager, device, desc, device name, out)`**: the description's size, format (B8G8R8A8 or B8G8R8X8 only:
  the section is a 32 bpp DIB) and buffer count (1, or 2 for the full-screen flip of flags 0x400 and 8, whose second
  buffer is the front buffer); `E_INVALIDARG` otherwise.
- **`InitBuffers`**: the buffers (default usage, render target, shader resource when `DXGI_USAGE_SHADER_INPUT`), a
  staging texture (CPU read), a section of 4 × width × height bytes mapped here, and rdsdwmdr's surface
  (`DwmIndirectCreate`: a duplicate of the section's handle, the display's device name, width, and minus the height:
  top-down rows, as the textures have).
- **`SetDirtyRects`**: kept until the present (a failure to keep them makes the next present send everything).
- **`PresentInternal`**: `DXGI_PRESENT_TEST` only says whether the chain still works. The first present sends the whole
  buffer; then the kept rectangles, or none for `DXGI_PRESENT_DO_NOT_SEQUENCE` (what `CHwDisplayRenderTarget::Present`
  asks for when nothing changed). Each rectangle, clipped to the buffer, is copied to the front buffer (two buffers)
  and through the staging texture to the section's rows; then `UpdateSurface(region of the rectangles, no moves)`, or
  `UpdateSurface(NULL)` with none, so that rdsdwmdr's counts are the presents'. No vertical blank is waited for.
- **`WaitForVBlank`**: `WaitForUpdateSync`. **`GetFrameStatisticsInternal`**: rdsdwmdr's statistics, its tick's QPC
  time standing for the GPU's too (as in 10240). **`GetLastPresentCountInternal`**: `GetLastUpdateCount`.
- **`ReleaseD3DResourcesInternal`** and the destructor release everything, rdsdwmdr's surface included (a new chain
  makes another); afterwards presents and statistics fail with `DXGI_ERROR_DEVICE_REMOVED`, the wait with
  `MILERR_NO_HARDWARE_DEVICE`.

The buffer's contents persist between presents (the chain owns it), so the renderer's incremental drawing and its
front-to-back copies (`CHwFullScreenRenderTarget::CopyFrontToBackBuffer`, for the flip flags) work unchanged.

`InitBuffers` logs `remote: off-screen chain <cx>x<cy>, <n> buffers, for <device>` (dwmcore.log, 10240), and the frame
path `frames: remote display <device>: its adapter <LUID>, open <status>`.

Tests: `tests/RemoteOutputTests.cpp` (WARP device, fake rdsdwmdr surface; `Remote_OpenAdapterOfTheOutput` on the
machine's own displays).

## Open

- Run in a remote session of the 10240 VM since 2026-11-28 (`../../docs/rdp-plan.md` step 5): composed, reconnects
  and a new client size rebuild the chain. Windows 7: step 6.
- The staging readback stalls on the GPU every present; fine for a remote session's rates (guess), to be measured.
