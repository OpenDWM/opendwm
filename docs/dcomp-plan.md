# Plan: DirectComposition on OpenDWM

**Status: in use** on 10240 and 19041-19045. Start, Settings, Action Center, Task View, Alt+Tab, the sign-in and lock
screens, UWP and Win32 DirectComposition applications draw under OpenDWM. D1-D3, D5a-D5c and D7a-D7e are done; what is
left (D5d, D7f-D7h) has no known sender on the 10240 VM (§6). §1-§10 are 10240's; §11 is what 19041 adds beyond its shell
(done 2026-12-23), and `win10-19041-plan.md` §3 P4 the shell. Open items: `open.md`. The unabridged logs are
`dcomp-plan.md` and `dcomp19041-plan.md` (§11's) in `../../opendwm-backups/2026-12-23-plans/`.

Addresses are 10240 image-base addresses of the module named with them (dwmcore `0x18…`, dwmredir `0x18…`, win32kbase
and win32kfull `0x1C…`); in §11, 19041's.

## 1. Goal and non-goals

**Goal.** With OpenDWM as the session's DWM, DirectComposition (DComp) content is composed as under Windows' own: the
UWP/XAML shell, UWP applications, and Win32 applications that use DComp. DComp clients never block on our DWM, and it
leaks nothing per DComp frame.

**Non-goals.** Rewriting dwmcore's Windows 7 renderer; DComp on Windows 7, which has none (the decoder is inert there);
HDR, stereo, overlays and direct flip, which are optimisations.

## 2. How 10240 implements DirectComposition

### 2.1 The pieces

```
app: dcomp.dll ──NtDComposition* (one system call per property)──► win32kbase DirectComposition
                                                                   CApplicationChannel + marshalers
app: DXGI swap chain / IDCompositionSurface ──composition surface + tokens──► win32kbase CCompositionSurface
app: CreateTargetForHwnd ──NtUserCreateDCompositionHwndTarget──► win32k ──LPC 0x40000044──► dwmredir
                                                                   │
DWM: dwmcore ◄── per frame: BeginFrame, GetConnectionBatch (MILCMD batches of every channel),
                 GetFrameSurfaceUpdates, GetFrameLegacyTokens, … render … ConfirmFrame, RetireFrame
DWM: udwm, dwmredir ──own MIL channels are kernel "DWM channels" too (SubmitDWMBatch)──► same ordered stream
```

The kernel is the broker. Applications never talk to the DWM directly: they set resource properties with system
calls, the kernel keeps a marshaled copy of each resource, and at commit time builds a batch of **dwmcore commands** for
the DWM. So the stream the DWM receives is already in dwmcore's own command language, MIL, the descendant of the one our
Windows 7 dwmcore speaks.

### 2.2 The client side (dcomp.dll → kernel)

10240's client API is per-property: win32kbase exports `NtDCompositionCreateResource`, `SetResource{Float,Integer,
Handle,Buffer,Reference,ReferenceArray,Animation}Property`, `AddVisualChild`, `RemoveVisualChild`,
`ReplaceVisualChildren`, `CommitChannel`, `WaitForChannel`, `SetChannelCommitCompletionEvent`, `OpenSharedResource`,
`AddCrossDeviceVisualChild`, … (96 composition system calls in all, with the token-manager, surface and input ones;
there is no batch-buffer call on this build).
Each lands in `DirectComposition::CApplicationChannel` (win32kbase, e.g. `SetResourceFloatProperty` `0x1C00292DC`),
which updates a marshaler (`CVisualMarshaler`, `CScaleTransformMarshaler`, …) and puts it on the channel's updated list.

### 2.3 The kernel: channels, marshalers, batches

- **Resource types.** `CApplicationChannel::CreateInternalResource` (`0x1C00277C4`) builds a marshaler by type (80
  marshaler classes, with the shared and base ones): transforms 2D/3D and groups, clips, a dozen D2D-style effects
  (Gaussian blur, saturation, colour matrix, shadow, …) and effect groups, `CVisualMarshaler` (type **31**),
  animations, keyframe animations, expressions, property bags, composition-surface bitmaps, hwnd bitmaps, primitive
  groups and colours, YCbCr surfaces, shared sections, snapshots, interactions and manipulation transforms,
  desktop/render/analog targets, ink.
- **Batches.** At commit, `CApplicationChannel::BuildBatch` (`0x1C0028724`) emits, in this order: callback id,
  telemetry, binding removals, deletions, creations, shared-section updates, updates, binding removals, binding adds,
  deletions. Each marshaler writes its own commands (`CVisualMarshaler::EmitOffset` `0x1C0022FC8`, `EmitInsertChildren`
  `0x1C00230BC`, `EmitRelativeSize` `0x1C0022E48`, …).
- **The command format is MIL's**, framed exactly as on Windows 7 (`dwmcore/docs/dwmcore.md` §5): items of
  `{DWORD itemSize; DWORD opcode; DWORD handle; payload}`. Opcodes and payloads are 10240's: `VISUAL_SETOFFSET` is
  `0x27` with three doubles (x, y, z; Windows 7: `0x1C`, two doubles), `VISUAL_INSERTCHILDAT` is `0x34` (Windows 7
  `0x24`), `VISUAL_SETRELATIVESIZE` `0x2A` (Windows 7 has none). 10240's dispatcher (`CComposition::ProcessCommandBatch`
  dwmcore `0x18004D980`) takes opcodes up to `0xFB`; Windows 7's up to `0x8D` (123 of them).
- **Memory.** Batches live in per-connection shared-memory pools (`CBatchSharedMemoryPool`); the kernel maps a view
  into the DWM (`MmMapViewOfSection` in `CConnection::RetrieveBatches` `0x1C0057120`) and unmaps it at `ConfirmFrame`.
- **Back-pressure.** While the DWM runs, a batch goes back to its application when the DWM confirms the frame that
  retrieved it
  (`NtDCompositionConfirmFrame` `0x1C000D7F0`: `NotifyBatchProcessed`, push to the channel's returned list, release its
  semaphore). Channels that closed are destroyed there too.

### 2.4 The DWM's connection and frame cycle

10240 dwmcore, in frame order:

1. **Connection.** `CKernelTransport::Create` (`0x1800942F4`): an auto-reset event, then
   `NtDCompositionCreateConnection(event, &handle)`. The kernel sets the event when batches arrive (Qd5).
2. **BeginFrame.** `CCrossThreadComposition::OnBeginComposition` (`0x1800219F0`):
   `NtDCompositionBeginFrame(connection, COMPOSITION_FRAME_INFO, &frameId)`.
3. **Batches.** `CCrossThreadComposition::PreRender` (`0x1800212F0`): `NtDCompositionGetConnectionBatch(connection,
   &frameId, &list)` returns a linked list of 40-byte `UCE_RDP_HEADER`s (`{type, size = 40, next @+8, channel @+16,
   data @+24, cbData @+32}`), each handled by `CComposition::ProcessPartitionCommand` (`0x18004FFA0`):

   | Type | Meaning | 10240 handler |
   |---|---|---|
   | 5 | channel opened (id) | `CComposition::OpenChannel` `0x18004C0FC`: a `CChannelContext` with its own resource table |
   | 6 | channel closed (id) | `CComposition::CloseChannel` `0x18004BFCC` |
   | 7 | an application channel's batch: MIL commands in the mapped pool | `ProcessDataOnChannel` `0x18004FDD8` → `ProcessCommandBatch` |
   | 8 | a DWM channel's batch: the user-mode batch object the DWM submitted | `ProcessCommandBatch` per data block |

4. **Legacy tokens** (GDI redirection, `GetFrameLegacyTokens`), the part our token adapter already does.
5. **Surface updates.** `NtDCompositionGetFrameSurfaceUpdates(&frameId, &count, &more)` fills 264-byte
   `CSM_SURFACE_UPDATE` records; each goes to its `CCompositionSurfaceInfo::ProcessSurfaceUpdate` (`0x180070748`) (§2.7).
6. **Animations and expressions** are evaluated for the frame time (`PreRender`: `CAnimation::UpdateAnimateValues`,
   `CBaseExpression::CalculateValue`), then the render targets pre-render, render and present.
7. **Confirm.** `CComposition::ProcessPostPresent` (`0x18004CB20`): `NtDCompositionConfirmFrame` (batches go back to the
   applications, §2.3). Then, in step 8, a frame that was presented is retired; one that was not is discarded
   (`NtDCompositionDiscardFrame`; the tapes, §10).
8. **Retire.** `CPartitionVerticalBlankScheduler::RetireFrame` (`0x1800531B0`): `NtDCompositionRetireFrame(connection,
   &frameId, &stats)` with 32 bytes of present statistics (present count, present and sync refresh counts, sync QPC
   time): the source of the applications' `GetFrameStatistics`.

### 2.5 The DWM's own channels go through the kernel too

On 10240, udwm's and dwmredir's MIL channels are kernel **DWM channels**: `CConnection::CreateKernelChannel`
(`0x180092EEC`) calls `NtDCompositionCreateDwmChannel`, and `CChannel::Commit` (`0x18006C444`) calls
`NtDCompositionSubmitDWMBatch(channel, batch)`. The batch comes back as a type-8 header in the frame's list. So the
DWM's commands and every application's are processed in **one order chosen by the kernel**; a DWM command that refers
to an application's resource can never overtake the application's creation of it.

### 2.6 HWND targets, end to end

1. The app: `IDCompositionDevice::CreateTargetForHwnd(hwnd, topmost)` → win32kfull `NtUserCreateDCompositionHwndTarget`
   (`0x1C00DE5E0`): `CreateSharedSystemVisualObject`, `AttachWindowCompositionTarget`, and a handle to that shared
   **system visual** for the app, which dcomp opens as its target's root.
2. win32kbase `CHwndTargetProp::SetSystemVisual` (`0x1C0006A50`): `CompositionObject::OpenDwmHandle` opens a handle to
   the same object **in the DWM's process**, and `DwmAsyncCreateDCompositionHwndTarget` (`0x1C0006B30`) sends
   **`0x40000044`** on the DWM's port, 24 bytes: `+4` HWND (8), `+0xC` topmost (4), `+0x10` that handle (8).
   `0x40000045` (16 bytes: `+4` HWND, `+0xC` topmost) destroys it. `CHwndTargetProp::ReNotifyDwm` sends it again later
   (guess: for a DWM that starts after the target was made).
3. dwmredir (`CWindowManager::ProcessKernelOnlyAsyncLpc` `0x180004CF0`, case at `0x18000564A`) →
   `CWindowContext::CreateDCompositionHwndTarget` (`0x180006938`):
   - ensures the window's node;
   - `NtDCompositionReferenceSharedResourceOnDwmChannel(dwmChannel, handle, 31, &channelId, &resource)` (win32kbase
     `0x1C001B590`: DWM only; checks the object's type is the one asked for; returns the owning channel and the handle
     in it; adds a system-resource reference to the DWM channel's next batch, (guess) so that the visual outlives the
     app's release while the DWM holds it);
   - `MilResource_DuplicateHandleOnTarget(channelId, resource, 31, own channel, &h)` brings the visual into dwmredir's
     channel;
   - `VISUAL_SETRELATIVESIZE(h, 1.0, 1.0)` (`0x2A`, the constant at `0x180006A1F`), then
     `Visual_InsertChildAt(node visual, h, index)`: index 0 for the bottom target, after the child-window visuals (and
     the bottom target) for the topmost one;
   - the clip from the window region or visible region (`CreateHwndTargetClip` `0x180009DB0`) and the offset
     (`RefreshHwndTargetOffset` `0x18000A3A8`); commit; `CloseHandle(handle)`.
   (guess, to confirm with tapes) The app's own root visual reaches the system visual through the kernel's duplicated
   visuals (`CApplicationChannel::CreateAndAddDuplicatedVisual` `0x1C0026A20`, `LookupSystemVisualForParent`
   `0x1C0027450`) and the stream's duplicate-handle commands (dwmcore `Channel_DuplicateHandleOnTarget` `0x18004C3B4`,
   `OnSource` `0x18004C438`).

### 2.7 Composition surfaces

DXGI swap chains for composition and `IDCompositionSurface`s are kernel composition surfaces. A present or an `EndDraw`
queues a token; the DWM gets it in the frame's surface updates (§2.4 step 5).
`CCompositionSurfaceInfo::CBindInfo` asks dcomp's NONAME helpers for the buffers:
`OpenCompositionSurfaceSwapChainHandleInfo` (#507), `OpenCompositionSurfaceSectionInfo` (#506, system memory),
`OpenCompositionSurfaceDirtyRegion` (#509), `QueryCompositionSurfaceBinding` (#503), `QueryCompositionSurfaceRenderingRealization`
(#508: the buffer a surface shows now, when its bitmap has none, D2g), `ValidateCompositionSurfaceHandle`
(#500); and a GPU fence (`OpenGPUFence`, `SignalGpuFenceInFrame` #515).
**The buffers are NT handles.** `CDxHandleBitmapRealization` opens them with `CD3DDeviceLevel1::OpenSharedTexture`
(`0x18006517C`) → `ID3D11Device1::OpenSharedResource1` (vtable `+384`). 10240's dwmcore is D3D11 and D2D; ours is
D3D10.1, whose `OpenSharedResource` refuses an NT handle. But a D3D10.1 device after Windows 7 is a D3D11 device
(§10): it answers `QueryInterface` for `ID3D11Device1`, which opens the handle, and the texture is an
`ID3D10Texture2D` too (§5.5, Qd1).

### 2.8 Time, input, and DWM content in app trees

- **Animations** (`CAnimation`, `CKeyframeAnimation`, `CExpression`, `Components::Animations::*`) are evaluated by the DWM
  every frame. (guess) XAML's independent animations (Start's open and close, progress rings) are DComp animations, so
  without the DWM's evaluation they freeze.
- **Input:** §10, "D5c".
- **The other direction.** `RegisterSharedThumbnailVisual` (`0x40000050`, dwmredir), win32kbase
  `NtDCompositionRegisterThumbnailVisual`/`RegisterVirtualDesktopVisual`, dwmapi's `DwmpCreateShared*Visual`: the DWM
  builds a visual that the shell's DComp tree shows (Alt+Tab, Task View). `CHwndBitmapMarshaler`: a window's redirected
  content as DComp content.

## 3. What the kernel expects of a DWM

Found before D1; why `KernelFrame` runs the whole cycle.

- **Batches come back only through `ConfirmFrame`.** `GetConnectionBatch` moves them to the connection's retrieved list,
  and `DiscardFrame` returns only what is still on the frame. Each unreturned batch keeps a 4 KB section mapped in our
  process until its client's quota runs out, and then the client blocks (Qd6).
- **Someone must wait on the connection's event**, or a commit alone does not wake a frame (Qd5).
- **Some port messages carry a handle opened in our process:** `0x40000044` at `+0x10`, `0x40000050` at `+81`,
  `0x40000051` at `+20`. Whoever drops one closes it.
- udwm and dwmredir use Windows 7's in-process channels. dwmcore has one kernel DWM channel, for the targets'
  references and for the batches that must keep the kernel's order (`dwmcore/docs/CCrossThreadComposition.md`).

## 4. Architecture: a bridge

**Decision (user, 2026-11-15): dwmcore's platform layer decodes the kernel's stream, without state of its own, into
OpenDWM's MIL commands.** Windows 7's renderer draws them, so there is one scene for z-order, Peek, Flip3D and
thumbnails. Rejected: porting 10240's engine beside Windows 7's (no scene shared by both), an island compositor per
target (a flat texture: latency, no cross-tree effects), and a bridge with shadow state that projects what Windows 7
lacks into Windows 7's properties.

**Decision (user, 2026-11-14): 10240's extensions are kept.** Where 10240 extends a Windows 7 command, OpenDWM's command
gets the field too, and the extended form is its only form. 10240's renumbering is not an extension: OpenDWM keeps
Windows 7's numbers and adds its own from `0x4F00`.

## 5. Design

### 5.1 Components

In `dwmcore/src/platform/`, inert on Windows 7 and on builds without a table:

- **`KernelFrame`**: the frame cycle of §2.4, the DWM channel, and the connection's event.
- **`DCompDecoder`**: knows no build and keeps no state per resource. It opens one server channel per kernel channel on
  the desktop composition and rewrites each command by the build's table. The kernel's handles are channel-local and
  serve as ours unchanged.
- **`DComp10240.inl`**, **`DComp19041.inl`**: header types and offsets, and per opcode its size rule, OpenDWM's opcode and
  the field moves. Checked against `docs/dcompmap*.md`, which `tools/win10/dcompmap.py` generates.
- **`DCompSurfaces`**: the kernel side of composition surfaces (§5.5).
- **`Tokens10240`**: the legacy tokens only.

What the commands set lives in dwmcore's resources (`src/`), part of OpenDWM's command language on every build.

### 5.2 Order inside our frame

1. At the start of the pass: `BeginFrame`, `GetConnectionBatch`, and the batches decoded in the kernel's order, before
   our own clients' batches. A graft whose visual the kernel has not created yet waits until it has.
2. Surface updates and legacy tokens, then animations, expressions and layout.
3. After present: `ConfirmFrame`, then `RetireFrame` at the vblank. A frame with nothing presented: `ConfirmFrame`, then
   `DiscardFrame`.

### 5.3 Decoding

| 10240 | OpenDWM |
|---|---|
| visual offset (x, y, z) | `VISUAL_SETOFFSET`, extended with z |
| visual size, relative offset, relative size | OpenDWM commands; dwmcore computes the layout. Their defaults (0) change nothing |
| transforms | Windows 7's types; rotate, skew and 3D scale as OpenDWM types |
| 3D transform | `VISUAL_SETTRANSFORM`, extended to take 3D types |
| clips | rectangle geometries with corner radii, clip groups |
| effect groups, filter effects, animations, expressions, keyframes, triggers, property bags | OpenDWM resources; dwmcore evaluates them each frame |
| composition surface bitmaps, shared sections, primitive groups | OpenDWM resources, a visual's content through `VISUAL_SETCONTENT` |

The whole list is `dwmcore/docs/dwmcore.md` §5.

### 5.4 Contract changes between our modules

1. **dwm.exe → dwmredir:** `0x4F000011` CreateDCompTarget `{HWND, topmost, HANDLE}` and `0x4F000012` DestroyDCompTarget.
2. **dwmredir → dwmcore:** `WINDOWNODE_ATTACHDCOMPTARGET`, `WINDOWNODE_DETACHDCOMPTARGET` and
   `WINDOWNODE_SETDCOMPTARGETCLIP`. They are commands, not an export, because they are ordered with the node's lifetime
   and the kernel references must be made on the frame thread. dwmcore sizes each target to the client area. A window
   without a redirection bitmap keeps its rectangles, not its 0×0 surface's.
3. **dwmredir → udwm:** `IDwmRedirectionClient::RegisterSharedThumbnailVisual` and `RegisterSharedVirtualDesktopVisual`.
4. **dwmapi ↔ dwm.exe:** OpenDWM protocol 1.1 (`protocol.md`).
5. **OpenDWM's MIL language.** An extended command has one form, laid out as if designed today. New properties are new
   commands whose defaults leave existing visuals unchanged. Where a command grows, every sender sends the neutral value
   (z = 0). State sits where it belongs in the class.

### 5.5 Surfaces and the D3D device

- **The buffers are opened on dwmcore's own D3D10.1 device.** After Windows 7 it is a D3D11 device too: it answers
  `QueryInterface` for `ID3D11Device1`, whose `OpenSharedResource1` takes the NT handles, and the texture is an
  `ID3D10Texture2D`. No second device, no copies (Qd1).
- Each surface holds the device its buffers are open on and opens them again when that device is lost.
- A buffer of another adapter (a WARP client) is opened on that adapter's device and read back across devices.
- An update's GPU fence is the client's buffer release, and goes back within the frame.
- Moving dwmcore to D3D11 is not needed for any of this.

### 5.6 Statistics

DComp clients pace themselves on `BeginFrame`'s frame info (`+0` last vsync, `+8` frame time, `+20` composition rate) and
on `RetireFrame`'s statistics. Both come from the vblank scheduler's frame record.

### 5.7 Tests

- Tapes of Windows' own DWM (`shared/tapes10/d1`-`d4`) must decode with no unknown opcode, wrong size, unresolved handle
  or failed check.
- `tools/win10/dcompprobe` against golden images, `dcompsuite` cell by cell against Windows' own DWM.
- Host tests per resource. `dwmcore_audit` covers the bindings.

## 6. Phases

### D0. Ground truth: done

1. `docs/dcompmap.md`, every opcode and resource type.
2. The recorder keeps DComp frames and port messages in one tape (`tools/win10/tape10/`; `dcomptape.py` reads it).
3. `workload_dcomp.ps1`'s steps and `dcompprobe` (a scene of solid colours; `--commits N`); golden image
   `d4.02.probe.png`.

### D1. The frame protocol: done

`KernelFrame` runs the full cycle and answers `PARTITION_SYNCHRONIZE`. **D1's exit** is
`vm_takeover.ps1 -Workload dcomp`: 10,000 commits without blocking, and flat handles, views and private bytes over a
10-minute soak.

### D2. Static content, hwnd targets, surfaces: done

- **D2a. Visual layout:** offset with z, size, relative offset and size.
- **D2b. The decoder** and its offline tape test.
- **D2c. Effect groups, 3D transforms.** 10240's order: effect, transform, offset, parent.
- **D2d. XAML's content:** shared sections and primitive groups.
- **D2e. Composition surfaces** and swap chains.
- **D2f. Hwnd targets** (§5.4 items 1 and 2).
- **D2g. Pixels** on the VM, and each target clipped to the visible region of its window's client area.
- **D2h. Targets on child windows:** the child's node hangs under its visual ancestor's node ("connected windows",
  `dwmredir/docs/dwmredir.md`), and DComp content counts as DX content for udwm, so Flip3D and Peek draw the window's
  tree.

### D3. Time: done

Animations as 10240's `CAnimation` evaluates them (`dwmcore/docs/CMilAnimationDuce.md`), and their time events and
handoff values sent to applications through CoreMessaging (§8 decision 6).

### D4. Effects and 3D: done

- **Visual modes** (`VISUAL_SETMODES`): interpolation, border, composite, opacity, backface, transform mode.
- **3D:** the walk keeps the 4x4, scaled so that w = 1 at the visual's origin. A visual whose w varies over its plane is
  drawn into an intermediate and then as a projected quad through Windows 7's 3D mesh path.
- **Exact clips** through Windows 7's layers.

### D5. DWM content in app trees, input

- **D5a. Shared thumbnail visuals: done.** dwmapi #147 makes a shared visual on the application's device and registers it
  through the kernel; `0x40000050` becomes `0x4F000013`, and udwm's thumbnail goes under the application's visual
  (`VISUAL_ATTACHTOSHAREDVISUAL`). Alt+Tab and Task View use it. Not done: desktop thumbnails (flag 1) and 10240's new
  thumbnail properties.
- **D5b. Virtual-desktop visuals: done** (#163, #164; `0x4F000015`, `0x4F000016`; udwm's `CVirtualDesktopThumbnail`).
- **D5c. Input: closed on evidence** (user, 2026-11-20). On 10240 win32k keeps input on its own thread when the DWM does
  not take it, and mouse, wheel and touch reach every UWP window. The interaction commands stay dropped, their sink
  handles closed.
- **D5d. Open:** the shell's desktop render targets, applications' hwnd bitmaps (`CreateSurfaceFromHwnd` is done),
  cross-device visuals.

### D6. Later builds

Another build is a `DComp<build>.inl` and its audited bindings.

**D6-input: the compositor's input, for the builds that have it.** Needed by `InteractionTracker` (14393 on) and by
`DCompositionAttachMouseWheelToHwnd`/`...DragToHwnd`. Its steps: (1) the input thread, which must give input back
whenever the DWM stops; (2) a hit test over the DComp trees; (3) interactions and sinks as resources; (4)
`InteractionTracker`'s state machine; (5) sinks that route to windows; (6) probes. On 19041 it is done:
§11, `win10-19041-plan.md` §6.

### D7. Everything the kernel emits

- **D7a. Transforms and clips: done.** 2D rotate and skew, `ComponentTransform3D`, clip transforms, clip groups.
- **D7b. Visual commands: done.** Opacity, options (pixel snapping), heat maps, redraw regions.
- **D7c. Primitive groups: done.** Colour resources, `Primitive`, the samplers' interpolation and extend modes.
  - **D7c-edges: done.** Edge flags, clamp rectangles and border modes as a mesh of our own through Windows 7's pipeline
    (`dwmcore/docs/PrimitiveMesh.md`).
- **D7d. Filter effects: done**, as a graph drawn with dwmcore's own shaders (`dwmcore/docs/FilterEffects.md`).
- **D7e. The rest of the animation system: done** in host tests. Nothing on the 10240 VM sends it but through dcomp's
  private interface; 19041's XAML does.
  - **D7e1.** Typed values, scalars, triggers, property bags. **D7e2.** Expressions. **D7e3.** Keyframe animations.
    **D7e4.** State and property-change notifications.
- **D7f. Compiled effects: open** (98/99: `0xB5`-`0xB7`, `0xBD`). 10240 runs them as pixel shaders of its own, which
  D7d's pass could draw.
- **D7g. Content: open.** Snapshots (87), YCbCr surfaces (86), ink (97).
- **D7h. Targets: open.** Desktop render targets (37-39), analog render targets (40).

## 7. Answers to D0's questions

- **Qd1. D3D10.1 opens NT-handle shared textures** on 10240, hardware and WARP (`d3dprobe/ntshared.cpp`).
- **Qd2. A target's system visual** belongs to the kernel's system channel (channel 1). The kernel duplicates it into the
  application's channel with `CHANNEL_DUPLICATEHANDLEONTARGET` (0x15), where the application inserts its root under it.
  A system visual's handle is reused once its window is gone.
- **Qd3. A window without a redirection bitmap** gets CreateSprite and UpdateSprite like any other, with redirection
  style 0 and a 0×0 surface.
- **Qd4. A DWM that starts later gets every existing target again** (`ReNotifyDwm`), each with a new handle.
- **Qd5. The partition thread waits on the connection's event** beside its other handles.
- **Qd6. A channel has no limit on batches in flight.** It makes new 4 KB pools until one cannot be allocated, then waits
  without a timeout for a returned batch.
- **Qd7. Census of the shell on 10240:** no D2D effects, expressions or keyframe animations; animations everywhere, some
  3D. Content is primitive groups over composition surfaces and shared sections. Clips are rectangles.
- **Qd8. Two client calls wait on the DWM.** `WaitForChannel`, until its batches return, without a timeout; `SyncWait`,
  up to 2 s, for the event in `PARTITION_SYNCHRONIZE` (0x11), which the DWM sets and closes.

## 8. Decisions (the user)

1. **Architecture A**, the bridge (§4).
2. **The same D3D device** (§5.5).
3. **OpenDWM port messages and window-node MIL commands** for targets (§5.4).
4. **First targets:** Settings and Start.
5. **How far extensions reach:**
   - **5a. dwmcore owns every DComp property**; between the kernel and dwmcore there is only a decoder without state.
   - **5b. A kernel port message is extended when a feature needs one of its fields**, not before, and that form is then
     its only one.
6. **Applications' notifications:** (a) dwmcore hosts CoreMessaging's `System\CompositionEngine` as 10240's does
   (2026-11-17). Without it, XAML never ends a storyboard and Start's tiles stay off screen. The session runs on a thread
   of its own with a Win32 message loop.

## 9. Risks

- Windows 7's MIL cannot express everything: then a feature gets an OpenDWM resource type, whose defaults change nothing
  Windows 7 shows.
- Mistakes in the frame protocol leave kernel state behind. Takeovers go through `vm_takeover.ps1` or `dwmswitch`.

## 10. Findings log

What was learned that the class docs do not say. Fixed bugs are here only when their cause can come back.

### 2026-11-14, D3D10.1 and NT handles

`ID3D10Device1::OpenSharedResource` refuses an NT handle, but after Windows 7 the D3D10.1 device is a D3D11 device too
(§5.5). dwmcore's device is `SINGLETHREADED`; `CD3DDeviceLevel1::Enter`/`Leave` cover the D3D11 interfaces as well.

### 2026-11-15, D0: the command map and the tapes

- **The map** (`docs/dcompmap.md`): 238 opcodes handled, 120 of them emitted by the kernel. A name shared with Windows 7
  is not a mapping: 10240's `RECTRESOURCE` is floats, Windows 7's doubles. Three handlers are folded bodies under another
  class's name.
- **The frame, from the tapes:** BeginFrame, GetConnectionBatch, GetFrameLegacyTokens, GetFrameSurfaceUpdates,
  ConfirmFrame, then RetireFrame when presented or DiscardFrame when not. ConfirmFrame returns *every* batch the
  connection retrieved, so batches are read before it. At most two frames are open.
- **The VM runs serviced binaries**, newer than those in `shared/`. The command language did not change with them.
- **Recording needs Windows' own DWM and dwmapi**, and so far a guest restart after.

### 2026-11-15, D1: batches carry handles of the DWM's process

`SHAREDSECTION` 0xFB, `COMPOSITIONSURFACEBITMAP` 0x90 and `INTERACTION_SETINPUTSINK` 0xA5 each carry a handle at `+12`.
Whoever drops one closes it (`rgOwned` in the build's table).

### 2026-11-15, D1's exit on the VM

Commits and soak pass: 10,000 commits in 9-10 ms (Windows' own DWM: 8 ms), flat handles and memory. The failed reverts
seen then were our port race, fixed 2026-11-21 (`win10-plan.md` §6).

### 2026-11-16, D2a-D2f

- **Layout** (10240's `ComputeLayoutSize` `0x180028430`): size + relative size × the parent's layout size, at least 0;
  offset + relative offset × the parent's layout size.
- **Defaults differ:** 10240's transforms start at the identity, Windows 7's at zero until an update, and clients create
  transforms they never update. The table names each type's first command.
- **Two commands got 10240's meaning:** inserting a child that has a parent moves it, and removing a visual that is not a
  child does nothing.
- **A primitive group's content** is D2D's compositor buffer, which XAML writes into a shared section
  (`dwmcore/docs/CMilPrimitiveGroupDuce.md`). The D0 tapes hold the commands only, not the sections.
- **Each surface update's dirty region is an `HRGN` in our process**, which the reader deletes.

### 2026-11-16, D2g

- **A diagnostic:** `reg add HKLM\SOFTWARE\OpenDWM /v DumpDComp /t REG_DWORD /d <n> /f` (elevated) makes dwmcore write
  every target's decoded tree into `dwmcore.log` at its next frame (`dwmcore/src/platform/DCompDump.*`).
- **XAML's drawing:** text is a colour through a glyph mask; a flat colour is a surface state with a singular matrix over
  an atlas's white texel; the texel is multiplied by the layer's colour.
- **SearchUI's window sits above Start**, clipped to its window region (the search box). Targets need that clip.
- **The atlases:** a surface presented before our DWM started gets no frame update. The DWM asks for its buffer
  (`QueryCompositionSurfaceRenderingRealization`, dcomp #508) when a bitmap names a surface that shows nothing.

### 2026-11-16, D3: animations, and Start's tiles

XAML ends a storyboard only when the DWM sends the animation's time event; then it removes the bindings and sets the
exact final values. Without it, Start's tiles stayed 48,522 pixels down (dcomp.dll rounds times to 1/1024 s).

### 2026-11-17, D3, the notifications on the VM

CoreMessaging flushes only from a thread with a **Win32 message loop**. On the composition thread, or on a thread without
such a loop, the messages were counted as sent and never left. An application started before our DWM attaches again after
a restart, but the animations it began before keep their state.

### 2026-11-17, D2h: targets on child windows

- Internet Explorer's page is a target on a child window. 10240 hangs the child's node under its *visual ancestor*: the
  nearest window above that is top-level or has a node.
- Flip3D and the minimize animation draw the client area from the GDI bitmap unless the window has DX content, so targets
  count as DX content. A peek's clone gets views of the targets.

### 2026-11-17, D1 and D2 against 10240

A review of the code. Rules that came of it:

1. **Confirm after every present, occluded or not**, or `WaitForChannel` holds its client while the desktop is occluded.
2. **Submit the DWM channel's batch after a reference** (#1006, with a null batch), or the kernel never lets the reference
   go.
3. **Find a surface's buffer by its realization's index and adapter LUID**, and bind again when no buffer has them.
4. **Every fence goes back within its frame** (`SignalGpuFenceInFrame`, #515), or on the GPU's timeline for a taken
   update.
5. **Clip each target to the visible region of the window's client area** (`GetWindowRgnEx` flags `0x13`, plus 4 for the
   bottom target of a `WS_CLIPCHILDREN` window, plus 8 with `WS_CLIPSIBLINGS`).

### 2026-11-17, D4 in code

- **Windows 7's rasterizer takes no curve:** it draws a Bezier as a line to its first control point. Rounded corners are
  polylines.
- **Windows 7's blend table draws `SourceAdd` as a copy.** Fixed when the state is made (`dwmcore.md` §16.40).
- A swap chain's alpha mode "unspecified" or "ignore" draws opaque.

### 2026-11-18, D4: Windows 7's 3D broken after DComp content

A plane in perspective left its world, view and projection matrices in the drawing context, and window animations and
Flip3D went through them. **Borrowed Windows 7 machinery must put shared state back**; test Windows 7 features drawn after
DComp content (`Render_PerspectiveLeaves3DState`).

### 2026-11-18, D5a in code: shared thumbnail visuals

- 10240's `DwmpCreateSharedThumbnailVisual` (#147) makes the visual on the caller's desktop device partner interface;
  only a `DCompositionCreateDevice2` device's visuals answer `IDCompositionVisual2`.
- The visual's creation reaches the DWM in the frame *after* `0x40000050`, so the attachment waits.
- The scene renders each shared thumbnail as a root of its own, after the desktop's.

### 2026-11-20, D5a in the shell

- **`STATUS_UNSUCCESSFUL` from a registration means no DWM is registered.** The probes that failed on 2026-11-18 ran after
  our DWM had died; the kernel was not at fault.
- twinui asks each window's size first (#162, `0x40000023`); without an answer it registers nothing.
- **10240 posts `0x327` for a new shared thumbnail only once its visual holds its representation.** Windows 7's rule posts
  it at once, and twinui then makes the thumbnail anew, forever. Shared thumbnails follow 10240's rule,
  `DwmRegisterThumbnail`'s keep Windows 7's.
- The kernel reuses visual handles, so an attachment follows its channel and handle every frame.

### 2026-11-20, D5b: virtual-desktop visuals

10240 takes the window list's windows that are not excluded from live preview and are in the included list, or else are
not cloaked and not in the excluded one, each looked up by its visible owner while it is not `WS_EX_APPWINDOW`. Ours does
the same without z-bands (`udwm/docs/`, `CVirtualDesktopThumbnail`).

### 2026-11-20, D5c: input

- A DWM that calls `NtCompositionInputThread` becomes the session's delegated input thread, and win32k then asks it to
  hit-test windows whose target has an input sink. Ours never calls it on 10240, so win32k keeps input on its raw input
  thread and hit-tests windows, skipping those with a sink.
- Measured: clicks, the wheel and injected touch work in Task View, Settings and Start; a touch drag pans a XAML page
  live, with DirectManipulation in the application's process.
- **Reopen it** if SearchUI's content does not take clicks where it lies over another window, or if panning is left to
  the DWM.

### 2026-11-20, D5c, the All apps letters

`VISUAL_SETTRANSFORMPARENT` (0x2C) places a visual in the space of an *ancestor* other than its parent. The decoder had
dropped it, so Start's rows sat 36 px low and did not scroll. Not kept: a transform parent above a visual drawn through an
intermediate, or a chain that cannot be inverted (`dwmcore/docs/CMilVisual.md`).

### 2026-11-20, Settings after a restart of our DWM

A `CD3DResource` does not reference its device, and the device's destructor destroys its resources. Surfaces bound before
the target's first frame lost their buffers with the temporary device. Each surface now holds its device, and after each
frame's updates `RecoverLostBuffers` asks the kernel again for those whose device was lost.

### 2026-11-20, The DirectComposition Effects sample and Start's account picture

- The sample needed 10240's 3D scale (type 26), which no tape has.
- Start's account picture is a surface through a mask, both with their own mapping. Windows 7's pipeline has no shader for
  that, so it is drawn in two passes through an intermediate.

### 2026-11-20, Where the DWM input thread matters

From public documentation: on 10240 nothing documented needs the DWM to process input. DirectComposition is write-only,
DirectManipulation runs a thread of its own in the application, and so does DirectInk. Compositor input starts with
`InteractionTracker` in 14393 (D6-input).

### 2026-11-21, D7a

The decoder's rows must be in opcode order for its binary search; `Platform_DCompRowsInOrder` checks it. Component
transforms, clip transforms and clip groups have no public client on 10240: host tests only.

### 2026-11-21, D7b

- A Win32 client reaches heat maps and redraw regions, but not a visual's opacity or options, which come from XAML and
  Windows.UI.Composition.
- 10240 rounds a pixel-snapping visual's local translation to whole units, halves up.

### 2026-11-21, D7c

No 10240 client sends colour resources, primitives, or wrap and mirror sampling: host tests only. Windows 7's sampler
table has clamp and wrap only, so dwmcore adds mirrored samplers of its own.

### 2026-11-21, D7d

- **Decision (user): dwmcore's own shaders** rather than Direct2D on its device: one renderer, one device-state model, and
  the pass that D7f needs anyway.
- The formulas are Direct2D's documentation's. Where its images repeat another effect's or contradict the defaults, the
  reading is marked (guess) in the code. Turbulence is SVG 1.1's `feTurbulence`.
- Against Direct2D: identical, but for the blur (within 3 at its soft edge) and the shadow (within 6). Ours is the exact
  kernel; Direct2D's is optimized.

### 2026-11-25, `PARTITION_FORCERENDER` (0x05)

The kernel sends it when a Desktop Duplication client arrives. dwmcore renders all of its next frame.

### 2026-12-03, a WARP client's buffers

- A texture opens only on its own adapter's device. A realization's `+16` is the buffer's adapter LUID, not a key, so
  dialogs that explorer draws on WARP were white.
- An adapter without outputs has no target to end its frames, so `AdvanceBufferDevices` does, or released textures stay.
- Such an adapter's WDDM version is read by its LUID, or its device is capped at feature level 9.3 and textures at 4096.

### 2026-12-04, D7c-edges

- Edge flags are per edge: both halves (3) ramp the coverage over one device pixel, one half alone moves the edge by half
  a pixel, and 0 is aliased in place. Hard borders clear the flags.
- A clamp rectangle clamps the texture coordinates per vertex, unless it is exactly (0, 0, 1, 1).
- A clip's edges follow the border mode too (§11.4). Not read: the state flags 0x01, 0x02, 0x20.

### 2026-12-05, dcompsuite

- OpenDWM against 10240's own DWM, 241 cells: 217 same, 15 close (edge pixels), 4 dynamic, 5 differ. All five are
  10240's own (guess) defects: blend modes with a turned source drawn in strips. Left as they are.
- **Rules of Windows' DWM found by it:** a tree that sets no border mode is hard; an inherited composite mode arrives as
  value 5 with its flag set; a visual's clip applies before its effect group's 3D transform; the composite effect's IN
  modes leave the destination out when the source's bounds do not contain it.
- **Windows 7 bugs fixed on the way:** a layer's restore changed the target's alpha, so overlapping layers compounded;
  `Ensure3DState` culled back faces in every mode but 2.
- **The token thread must take every DXGI adapter**, the Basic Render Driver included. Otherwise the kernel holds a WARP
  client's commit, waiting for a token nobody takes.

### 2026-12-07, D7e

- Expressions, keyframe animations, property bags and their notifications are Windows.UI.Composition's, which on 10240
  needs a capability no installed application has: host tests only.
- **Triggers and scalars have a Win32 path:** dcomp's device answers a private interface
  (`IDCompositionDesktopDevicePartner3`) without a check. dcompsuite's page 7 uses it and matches 10240.
- `ANIMATION_APPEND` (0x79) is out: the kernel never emits it.
- 10240 crashes on an unknown trigger; ours fails the command.

### 2026-12-12, D7e2-D7e4

Expressions are computed after the animations each frame, each at most once a pass; a cycle reads the property as it
stands. Differences from 10240 are deliberate and listed in `dwmcore/docs/CMilBaseExpressionDuce.md` and
`CMilKeyframeAnimationDuce.md`.

## 11. Build 19041: the rest of its DirectComposition

Done 2026-12-23 (build 158, on both Windows 10 VMs), except what the user left out (§11.2) and the commands in §11.5.
`win10-19041-plan.md` P4 covered what the shell uses; this covers the rest of `dcompmap-19041.md`. The classes are in
`dwmcore/docs/`, the commands and types in `dwmcore.md` §5.

### 11.1 The measure

- `tools/win10/wucsuite/wucsuite.cpp` shows each feature an application can reach through Windows.UI.Composition in a cell
  of its own. A cell passes when its mean difference from Windows' own DWM (19045) is at most one level of
  255.
- `wucinput.cpp` (same folder) moves interaction trackers with an injected wheel and touch and logs what the application
  hears. Run it in the VM only.
- Chaining among nested trackers has no host test; the `nest` cases cover it.
- References and run scripts: `shared/wucsuite/` (`kit/`: the scripts read the references from `kit/wuc/`: copy them there first).

### 11.2 Scope

**Done:** gradients, visual surfaces, masks and nine-grids; effect graphs; vector graphics; shadows and layers; lights;
keyframe, natural and conditional animations; interaction trackers; hover pointer sources.

**Left out (the user, 2026-12-22, for now):**

- screen capture (`Windows.Graphics.Capture`; types 16/17, 0x20-0x2B);
- 3D scenes (`Windows.UI.Composition.Scenes`; types 157-166) and their mipmap surfaces (type 35, 0x57/0x58);
- what no public API reaches: `CAnimationTrigger`, `CInjectionAnimation`, `CVisualCapture`, `CSnapshot`, `CParticle*`,
  text, cursor and ink visuals, sky boxes and cube maps, the stereo, low-colour and protected-content flags.

**Not planned:** telemetry; holographic displays, remote applications' targets, `CDDisplay*`; commands that only the
DWM's own modules send.

### 11.3 Design

- **A brush image** is an intermediate that `CDrawingContext` draws in effect space (`dwmcore/docs/FilterEffects.md`).
  Masks, effect graphs, shadows, layer effects and lights are passes over such images.
- **Shapes** become an antialiased coverage bitmap (`VectorShape.cpp`), because Windows 7's tessellator fills without
  antialiasing. Direct2D, bound at run time, widens strokes.
- **A user's input:** the manipulation thread (`platform/MitInput.cpp`) gives each interaction's contacts and wheel to its
  `InteractionInput`, whose recognizer is Windows' own (ninput). Once a frame
  `CMilInteractionTrackerDuce::TakeAllInput` shares them among the nested trackers.

### 11.4 Findings

#### 2026-12-23, results against Windows

- **wucsuite:** 281 of 290 cells pass. The others:

  | Cell | Why |
  |---|---|
  | `rad.absolute.wrap`, `rad.alpha`, `lin.shape.fill` | a batching bug of Windows' own |
  | `backdrop.blur` | on purpose: the Acrylic rule |
  | `blur.soft`, `blur.hard`, `chain.tint.acrylic` | small (1.6-2.6 levels), **not explained** |
  | `redirect.shadow` | Windows cuts the shadow off at the right and the bottom |
  | `perspective` (lights) | a defect of Windows': 19041 drops w when it makes a plane's normal. Ours is lit rightly |

- **wucinput:** 42 of 46 `wheel`, `touch` and `nest.wheel` cases and 16 of 23 `nest.touch` and `nest.both` cases have
  Windows' form. The rest are the differences below, except `nest.both.up.back`, which was **not looked at closely**.
- **`hoverprobe`:** the pointer's position is Windows' at all seven places.
- **10240** (dcompsuite): 62 cells the same, 8 close, none differs.

#### 2026-12-23, drawing and input rules

- Clip edges are antialiased only for a clip that is not upright, unless the borders are hard.
- A visual surface or redirect visual draws its source as a root: with its clip and effects, without its offset,
  transform and opacity. Windows' root has hard borders, ours soft.
- 19041 does not clamp between linked effects. Ours keeps half floats between them.
- ninput takes no new configuration while a contact is down (`0x8000000E`), so `InteractionInput` resets, configures again
  and replays the contact's first frame.

#### 2026-12-22, rules measured

- **Touch and pen reached no window at all on 19041:** win32k starts its touch targeting from the window the DWM's hit test
  names, and ours named none. Fixed in `udwm/src/platform/MitHitTest.cpp`.
- **`INTERACTION_CREATIONCOMMAND` (0xCB)** carries the application's process id, not an id of the interaction.
- **Chaining, wheel:** the inner tracker keeps a notch until it is at its limit, then the next one out gets it.
- **Chaining, touch:** the inner tracker moves to its limit and the outer one takes the rest. On the way back the outer one
  returns first. With rails on, only a movement along the axis chains.
- **Opacity of a group and hidden back faces** follow a rule of both 10240 and 19041, so 10240's picture changed too.

#### 2026-12-22, where ours differs on purpose

- `// BUG FIX`: a second binding of trackers' ends, animations past a limit, and the wheel's duration near a limit.
- `bind.animation.other`.
- No prediction of a contact's movement: Windows' content ends 4-5 pixels further on a flick.
- A contact that comes down during inertia drags on; Windows ignores that drag.
- `nest.both.pinch`: Windows' outer tracker loses movement while its threads hand over; ours does not.
- `shape.container`: Windows draws a turned plain rectangle without antialiasing.

Small, left as they are: a window hears one "move" less while two fingers pinch, and no "up" when a contact is taken from
it at an inner tracker's limit.

### 11.5 Commands without an implementation

| Commands | What they are | Now |
|---|---|---|
| 0x147 | whether a property set's changes are traced | ignored by a row |
| 0xC7, 0xCD, 0x102, 0x104, 0x19F | no output prediction, interaction flags, injected and edge manipulations, context overrides | ignored by rows |
| 0x162-0x165 | only type 101, `CLocalAppRenderTarget`, which nothing creates | not planned |
| 0x15B-0x15D, 0x161 | remote applications' targets | not planned |
| 0x204, 0x205 | composition text | left out (§11.2) |
| 0x160 | screen capture | left out (§11.2) |
| 0x170 | a scene's meshes | left out (§11.2) |
| 0x195, 0x198, 0x1AE | low colour, protected content, stereo | left out (§11.2) |
| 0x81, 0x87, 0x88, 0xD9, 0xF2-0xF5, 0x19B, 0x1CB | reached only through Test, Private or Partner interfaces | left out (§11.2) |
| 0x02 | the kernel never sends it | not planned |
| 0x35 | `APPLICATIONCHANNEL_BUILDBATCH`, the channel's own | not decoded |
