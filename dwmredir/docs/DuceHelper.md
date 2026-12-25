# DuceHelper

Every sentence dwmredir can say to dwmcore. A class of static methods with no state and no vtable: each formats one to three commands on a channel. `src/DuceHelper.h`, `src/DuceHelper.cpp`, the protocol in `src/milcore.h`. Source file of the original: `d:\w7rtm\windows\dwm\dwm\redir\ducehelper.cpp`.

## Rules every method follows

- **A null handle is an assert, not a refusal.** `AssertW(NULL, "<expression>", "DuceHelper::<method>", <file>, <line>)`, and the command goes out anyway with a handle of 0. The check is in the message argument, and the expression argument is null. `AssertW` is a break into a debugger, so the command goes out only if the debugger answers `g` (`Globals.md` section 4).
- **Failures are logged and returned.** `MilInstrumentationCheckHR(5, NULL, 0, hr, line)`, the line being the original's. Two methods pass an expected-codes list instead (below). `ReleaseResource`, `CreateResource` and `AddRefResource` check nothing.
- **A created handle is not released on failure,** except by `CreateOrUpdateGeometryFromRegionData`. The `*_Create` methods return the failure with the handle left on the channel, and the output untouched: no caller can release it, so a failed create leaks one handle until the channel goes. Behaviour to keep.
- **The output is written only when everything worked.**
- **Remote channels.** `IsCrossMachineChannel` is `MilChannel_GetMarshalType` giving 4. A failed query counts as local, whatever it left in the type. Three behaviours follow, in the table under "Remote": `skip` sends nothing and returns `S_OK`; `E_UNEXPECTED` is `0x8000FFFF` with a check, at the line given; `sends` does not ask. The test comes before the assert unless the table says otherwise.
- **Commands with pointers.** `0x5D`, `0x60` and `0x61` carry pointers into the sender's frame, followed by `MilComposition_SyncFlush`, which is what makes them safe: the command runs before the frame goes. `(guess)` If the flush fails, the partition can still run the command later against a dead frame. Kept.

## Layouts

All in `src/milcore.h`, from `../dwmcore/src/milcore.h`, `#pragma pack(4)`, with `static_assert`s on every size. dwmcore's sizes were checked against each sender here, and the differential test compares the bytes. This binary settles names dwmcore's copy left open:

| Field | Was | Now, from the sender |
|---|---|---|
| `MILCMD_WINDOWNODE_NOTIFYDXUPDATE +0x24` | `reserved24` | `flags`, the `TMILFlagsEnum<SharedDisplaySurface::FlagsEnum>` argument |
| `MILCMD_WINDOWNODE_NOTIFYDXIMMEDIATEUPDATE +0x14` | `reserved14[8]` | `luidAdapter` |
| `MILCMD_WINDOWNODE_NOTIFYDXIMMEDIATEUPDATE +0x38` | `reserved38` | `processToken` |
| `MILCMD_VISUAL_SETRENDEROPTIONS +0x10` | `option10`, "udwm never sets it" | `compositingMode`, selected by flag `0x20`. This method is dwmredir's only sender of it |

Argument names `bufferState` and `processToken` of the two notify commands are dwmcore's, and the callers in layer 7 will confirm them. `Transport_AsyncFlush`'s `tokenId` and `flushId` come from the command's fields.

## Methods

Size is the command, with the opcode and handle. Lines are hex. "Check" is the send's check; "Assert" the null handle's.

### Resources

| Address | Method | Commands | Check | Notes |
|---|---|---|---|---|
| `0x7FF7198173C` | `IsCrossMachineChannel` | | | |
| `0x7FF71984C00` | `CreateResource` | `MilResource_CreateOrAddRefOnChannel` | | Tail jump |
| `0x7FF7198AB74` | `AddRefResource` | The same with `TYPE_NULL`, on a copy of the handle | | |
| `0x7FF71982C8C` | `ReleaseResource` | `MilResource_ReleaseOnChannel(…, NULL)` | | Tail jump |
| `0x7FF71988664` | `CreateTranslateTransform` | Type `0x28`, then `133`, 32 bytes | `6B8`, `6C4`, assert `6BB` | The animation handles stay 0 |
| `0x7FF71985D34` | `CreateOrUpdateGeometryFromRegionData` | Type `0x2E` if `*ph` is 0, then the geometry | `768`, `770` | Releases what it created when the update fails |
| `0x7FF71985DCC` | `UpdateGeometryFromRegionData` (free function) | `138`, below | `29`, `2A`, `39`, `45`, `5F`, `67`, `6B`, `73` | |

### `UpdateGeometryFromRegionData`

Region data becomes a `MILCMD_PATHGEOMETRY` of `0x30 + 0x68 * nCount` bytes, sent with `MilChannel_BeginCommand`, one `AppendCommandData` for the geometry and three per rectangle, and `EndCommand`.

| Block | Bytes | Content |
|---|---|---|
| `MILCMD_PATHGEOMETRY` | 16 | `fillRule` 0, `cbPathData` |
| `MilPathGeometry` | `0x30` | Flags `0x12` (`BoundsValid`, `IsRegionData`), `rcBound` as doubles, `nCount`. The last 4 bytes are stack garbage in the original, zero in ours |
| `MilPathFigure` | `0x28` | `BackSize` 0 for the first and `0x68` after, flags `0x1C` (`IsClosed`, `IsFillable`, `IsRectangleData`), `Count` 1, `Size` `0x68`, start at left and top, `OffsetToLastSegment` `0x28`. The last 4 bytes: as above |
| `MilSegment` | 16 | `PolyLine`, `Count` 3 |
| Points | `0x30` | (right, top), (right, bottom), (left, bottom) |

Two overflow checks go first, both `0x80070216`: `0x68 * nCount` above 32 bits (line `29`, from `nCount` 41,297,763), and adding the header (line `2A`, at exactly 41,297,762). A failure inside the loop stops the loop, and `EndCommand` still runs, for a command dwmcore then sees as short: `BeginCommand` promised more bytes than came. `EndCommand`'s failure counts only if nothing failed before. Only a failed `BeginCommand` skips it. The count is read again on every turn.

### Partition and transport

| Address | Method | Op | Size | Check | Remote |
|---|---|---|---|---|---|
| `0x7FF719869B8` | `Composition_RegisterForNotifications` | 5 | 8 | `5C` | sends |
| `0x7FF71987050` | `Composition_LockMemoryAllocations` | 7 | 8 | `9C` | skip |
| `0x7FF7198945C` | `Composition_SetTuningScheme` | 8 | 12 | `B9` | skip |
| `0x7FF719894D8` | `Composition_SetCurrentMmTask` | 6 | 148 | `81` | skip |
| `0x7FF7198CF9C` | `Transport_AsyncFlush` | 4 | 12 | `84A` | sends |
| (ours) | `Composition_ForceRender` | `0x4F50` | 4 | `40092` | skip |

`Composition_SetCurrentMmTask` sends zeros for a null task, and clears the task's handle (`+0x88`, 8 bytes) in the copy.

`Composition_ForceRender` (PROTOCOL 1.5, OpenDWM's `MilCmdPartitionForceRender`, no resource; 10240's
`Composition_ForceRender(channel, 0, 1)`): dwmcore renders all of the desktop's next frame
(`CMilWindowManager::RenderDesktopForDDA`).

### Render target

| Address | Method | Op | Size | Check | Assert |
|---|---|---|---|---|---|
| `0x7FF71988164` | `CompositionTarget_CaptureBits` | 73 | 36 | `4F2`, `4F7` | `4E6` |
| `0x7FF71992858` | `CompositionTarget_RecreateDisplaySet` | 68 | 8 | `521` | none |

`CompositionTarget_CaptureBits` goes through `MilChannel_SendSyncCommand` with a 60-byte `MIL_MESSAGE`. A reply of class 2 writes the format (`uParam`), the section and the capture's `hr`; the method still returns the send's result, so **the caller must read that `hr`**. Another class is `0x88980403`, with nothing written. `*pFormat` is both input and output.

Expected-codes lists, flags 5, so these codes take no stack capture:
- `CompositionTarget_CaptureBits`, 12 entries: `0x8007000E` **twice**, `0x80070008`, `0x800705AA`, `0x800705AF`, `0xD000009A`, `0xD000012D`, `0xD0000017`, `0xD0000044`, `0x88980416`, `0x88980413`, `0x88980421`. A function static in the original, `0x7FF7199C920`, its first entry in `.data` and the rest built on the first call (bit 0 of `dword_7FF7199C060`). Ours is a constant.
- `CompositionTarget_RecreateDisplaySet`, one entry: `0x88980416`. `0x7FF71999034`.

### Visuals

| Address | Method | Op | Size | Check | Assert |
|---|---|---|---|---|---|
| `0x7FF71987AD8` | `Visual_SetTransform` | 29 | 12 | `5AB` | `5A6` |
| `0x7FF719887F8` | `Visual_InsertChildAt` | 36 | 16 | `55A` | `554` |
| `0x7FF71988B20` | `Visual_RemoveChild` | 35 | 12 | `575` | `570` |
| `0x7FF719928C0` | `Visual_SetCompositingMode` | 32 | 28 | `5C7` | `5C1` |

### Window nodes

| Address | Method | Op | Size | Check | Assert | Remote |
|---|---|---|---|---|---|---|
| `0x7FF71984F90` | `WindowNode_Create` | type `0x13`, 43 | 28 | `615`, `61F` | `618`, `nodeCmd.Handle` | sends |
| `0x7FF71983BAC` | `WindowNode_Detach` | 44 | 8 | `63A` | `636` | sends |
| `0x7FF71987A34` | `WindowNode_SetBounds` | 46 | 56 | `659` | `652` | sends |
| `0x7FF71983910` | `WindowNode_UpdateSpriteHandle` | 48 | 16 | `674` | `66F` | sends |
| `0x7FF719879C8` | `WindowNode_SetSpriteImage` | 50 | 12 | `130` | `12A`, `hWindowNode` | sends |
| `0x7FF71984D94` | `WindowNode_SetDxImage` | 51 | 12 | `D9` | `CE`, `hWindowNode`, **before** the channel test | skip |
| `0x7FF71992740` | `WindowNode_SetLogicalSurfaceImage` | 52 | 12 | `48D` | `48B` | sends |
| `0x7FF719892D0` | `WindowNode_SetDxFlipModelSurface` | 62 | 12 | `4A7` | `4A4` | sends |
| `0x7FF71984AB0` | `WindowNode_SetSpriteClip` | 53 | 16 | `116` | `10F`, `hWindowNode` | sends |
| `0x7FF71984CE0` | `WindowNode_SetDxClip` | 54 | 12 | `F9` | `EE`, `hWindowNode` | sends |
| `0x7FF7198B680` | `WindowNode_SetDxAlpha` | 61 | 12 | `46D` | `46A` | `E_UNEXPECTED`, `472` |
| `0x7FF71984B30` | `WindowNode_SetAlphaMargins` | 56 | 24 | `158` | `145`, `hWindowNode` | sends |
| `0x7FF71986D08` | `WindowNode_SetComposeOnce` | 57 | 12 | `41B` | `418` | sends |
| `0x7FF7198CC44` | `WindowNode_CopyCompositorOwnedResources` | 58 | 12 | `436` | `433` | sends |
| `0x7FF71988508` | `WindowNode_NotifyVisRgnUpdate` | 60 | 8 | `44F` | `44D` | sends |
| `0x7FF719927CC` | `WindowNode_ProtectContent` | 63 | 12 | `4C1` | `4BE` | sends |
| `0x7FF71992568` | `WindowNode_FlushDxUpdates` | 45 | 8 | `384` | `382` | `E_UNEXPECTED`, `389` |
| `0x7FF7198A078` | `WindowNode_NotifyDxUpdate` | 49 | 64 | `3BF` | `3AE` | `E_UNEXPECTED`, `3C4` |
| `0x7FF71992610` | `WindowNode_NotifyDxImmediateUpdate` | 64 | 60 | `3F8` | `3E8` | `E_UNEXPECTED`, `3FD` |

Null margins in `WindowNode_SetAlphaMargins` send zeros. In `WindowNode_SetSpriteClip` the arguments and the fields are in opposite orders: `hClip` is `+0x0C`, the flag `+0x08`.

### GDI sprite bitmaps, and the DX surface made of one

| Address | Method | Op | Check | Assert |
|---|---|---|---|---|
| `0x7FF71985B78` | `WindowRedirection_GdiSpriteBitmap_Create` | type `0x38`, 87, 88, 89 | `174`, `17E`, `187`, `18E` (and `1E0` inside) | `176` |
| `0x7FF7198511C` | `WindowRedirection_GdiSpriteBitmap_UpdateMargins` | 88, 24 bytes | `1E0` | `1D9` |
| `0x7FF7198C74C` | `WindowRedirection_GdiSpriteBitmap_NotifyDirty` | 91, 20 bytes | `209` | `202`, `CmdNotifyDirty.Handle` |
| `0x7FF71992400` | `DxRedirectedSurface_Create` | type `0x38`, 87, 88, 89 | `334`, `33C`, `341`, `348` | `335` |

**`DxRedirectedSurface` is not a resource type.** It is a `TYPE_GDISPRITEBITMAP` built with a null sprite: the same three commands, `hSection` 0 and the `HLSURF` at `+0x10`. A failed margins update reports twice, in the inner method and at the outer line. `MARGINS` by value travels by pointer on x64.

### Flip chains and flip model surfaces

| Address | Method | Op | Size | Check | Assert | Remote |
|---|---|---|---|---|---|---|
| `0x7FF7198AE04` | `WindowRedirection_FlipChain_Create` | type `0x37`, 95, 92 | 20 | `1AE`, `1B2`, `1BC` | `1B0` | `E_UNEXPECTED`, `1C4` |
| `0x7FF7198996C` | `WindowRedirection_FlipChain_UpdateMargins` | 95 | 24 | `226` | `21D`, **before** the channel test | `E_UNEXPECTED`, `22B` |
| `0x7FF7198B378` | `…_InitializeSharedHandleDataObjects` | 93, flush | 64 | `2F6`, `2F8`, `301` | none | `E_UNEXPECTED`, `2FD` |
| `0x7FF7198B998` | `…_RequestSharedHandle` | 94 | 28 | `24C` | `247` | `E_UNEXPECTED`, `251` |
| `0x7FF71992050` | `…_SetPresentParameters` | 96, flush | 64 | `271`, `273` | `26C` | `E_UNEXPECTED`, `279` |
| `0x7FF7199218C` | `…_GetCompositionTimingInfo` | 97, flush | 24 | `2A2`, `2A4` | `29E` | `E_UNEXPECTED`, `2A9` |
| `0x7FF71992280` | `…_ModifyFrameDuration` | 98 | 16 | `2CB` | `2C7` | `E_UNEXPECTED`, `2D0` |
| `0x7FF71992354` | `FlipChain_ResetSourceFrameCounters` | 99 | 8 | `31B` | `319` | `E_UNEXPECTED`, `320` |
| `0x7FF7198902C` | `DxFlipModelSurface_Create` | type `0x39`, 100 | 16 | `361`, `367` | `362` | sends |

- `WindowRedirection_FlipChain_Create`: the margins go out **before** the create command, on a resource that has no size yet.
- The three flushing methods treat the command's own result differently. `InitializeSharedHandleDataObjects` checks it (line `301`, even on a remote channel, where it is still 0) and returns it if it failed. `SetPresentParameters` and `GetCompositionTimingInfo` return it unchecked and unchanged, so a positive success code passes through. All three ignore it when the send or the flush failed.
- `SetPresentParameters` sends the parameters as given, and rewrites `cBuffer` after a good flush. `InitializeSharedHandleDataObjects`'s `pReader`, `pCounters` and `ppSharedReader` go out as they are.

## Relationships

Called by `CMilWindowContext`, `CMilWindowManager` and `CDxSharedHandleManager`. Calls only the nine imports of `src/milcore.h`, and the instrumentation.

**Not every command goes through here.** `CMilWindowContext` sends two itself: `55` `MILCMD_WINDOWNODE_SETSOURCEMODIFICATIONS` and `47` `MILCMD_WINDOWNODE_ADDDIRTYREGION`, the remote case of `DirtySprite`. Their structs are in `src/milcore.h`, and they are tested with their callers in layer 6. `MilResource_DuplicateHandle` is called directly by its callers, and `MilComposition_SyncFlush` by `CDxSharedHandleManager` and `CMilWindowManager`.

## Open questions

- The names of `SharedDisplaySurface::FlagsEnum`'s bits, with their users in layer 7.
- The names of `MilWindowTargetCachingMode`'s two values are `(guess)`. Only the numbers matter.
