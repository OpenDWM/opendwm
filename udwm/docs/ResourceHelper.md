# ResourceHelper

**Base:** none (static helper class, no instances) · **Implements:** none · **Size:** n/a
**Source:** `../shared/dll/udwm/export/classes/ResourceHelper.c` (5 functions)

## Purpose
`ResourceHelper` is a set of static "create or update this geometry/double resource" helpers. Each one takes a pointer to a `CResource*` slot owned by the caller, creates the dwmcore resource on the desktop-manager channel if the slot is empty, otherwise reuses the existing resource (same handle), and sends one fixed-layout MIL command that defines or updates it. They are the only place udwm builds these particular command layouts, so the layouts documented below are the reference for the rewrite.

Common channel: every resource here is created on `CDesktopManager::s_pDesktopManagerInstance->m_pChannel`, i.e. `*(MIL_CHANNEL**)((char*)desktop + 0x20)` (`*((QWORD*)s_pDesktopManagerInstance + 4)` in the pseudocode).

Common pattern (sound for `CreateGeometryFromHRGN` and `CreateCombinedGeometry`, see the caveat for the other two):
- `*io` is the caller's reference. If it is non-null the helper takes its own `AddRef` on it and updates in place.
- On success the helper leaves exactly one reference in `*io`.
- Errors are reported with `MilInstrumentationCheckHR(5, 0, 0, hr, line)` and returned unchanged.

## Field layout
Not applicable (no instance data).

## Vtable
None.

## Methods

### `static HRESULT ResourceHelper::CreateGeometryFromHRGN(HRGN hrgn, CResource** io)` — 0x7FF72FA8F6C
Creates or updates a geometry (MIL type 0x2E = 46) whose content is the region `hrgn`.
```c
CBaseObject *g = *io;  buf = NULL;  RGNDATA *rgn = (RGNDATA*)&zeroHdr;   // zeroHdr: 4-byte DWORD, nCount reads as 0
if (g) g->AddRef();                                                    // existing: local +1
else {
    hr = CResource::Create(46, desktop->channel, &g);                  // failure: Instr line 0x9A (154)
    if (hr < 0) goto done;
}
if (hrgn) {                                                            // real region
    SetLastError(0);
    n = GetRegionData(hrgn, 0, NULL);
    if (n == 0) { hr = Win32ToHR(GetLastError()); Instr(159); goto done; }
    buf = GpMalloc(0, n);  if (!buf) { hr = E_OUTOFMEMORY; Instr(162); goto done; }
    memset(buf, 0, n);
    SetLastError(0);
    if (!GetRegionData(hrgn, n, buf)) { hr = Win32ToHR(GetLastError()); Instr(170); goto done; }
    rgn = buf;
}
hr = UpdateGeometryFromRegionData(g->m_pChannel, rgn, g->m_hResource);   // failure: Instr 177 (0xB1)
if (hr >= 0) {
    if (*io) Release(*io);                                             // *io == g when it pre-existed
    *io = g;  g->AddRef();                                             // net: *io owns one ref
}
done:
if (g) Release(g);                                                     // drop the local ref
if (buf) GpFree(buf);
return hr;
```
- `hrgn == NULL` produces an empty geometry (RGNDATA with nCount = 0, zero bound).
- `Win32ToHR(e)` = `(e > 0) ? (0x80070000 | (e & 0xFFFF)) : e`, and if the result is still `>= 0` it is replaced by `0x88980003` (-2003304445). This fallback is what the original does; it means a zero GetLastError still yields a failure code.
- Ownership is balanced in both the create and the update case (checked by hand): create gives count 1 → AddRef → Release local → 1 in `*io`; update: AddRef, Release old `*io` (same object), AddRef, Release local → unchanged.

### `static HRESULT ResourceHelper::CreateRectangleGeometry(int x, int y, int w, int h, CResource** io)` — 0x7FF72FB5250
Creates or updates a rectangle geometry (MIL type 0x2C = 44). Call sites pass `(x, y, width, height)` with width/height clamped to >= 0 (e.g. `CTopLevelWindow.c:3709`, `CLivePreview.c:2300`, `CThumbnailVisual.c:463`).
```c
CResource *g = *io;                                // NO AddRef on a pre-existing object (see caveat)
if (!g) { hr = CResource::Create(44, desktop->channel, &g); if (hr<0) { Instr(0x46=70); return hr; } }
struct RectGeomCmd {                               // 0x2C = 44 bytes
    DWORD op;        // +0x00 = 136 (0x88)
    DWORD handle;    // +0x04  written by CResource::Send
    double x;        // +0x08  (double)x
    double y;        // +0x10  (double)y
    double w;        // +0x18  (double)w
    double h;        // +0x20  (double)h
    DWORD zero;      // +0x28  = 0
};
hr = CResource::Send(g, &cmd, 0x2C);               // failure: Instr 0x53 (83)
if (hr >= 0) { *io = g; g = NULL; }                // transfer
if (g) Release(g);
return hr;
```
Caveat (probable bug in the original, verify in IDA): when `*io` already held an object, no reference was taken, yet the failure path still calls `Release(g)`. That drops the caller's reference while `*io` still points at the object.

### `static HRESULT ResourceHelper::CreateCombinedGeometry(const CResource* a, const CResource* b, MilCombineMode mode, CResource** io)` — 0x7FF72FBE078
Creates or updates a combined geometry (MIL type 0x2D = 45) = combination of two geometries referenced by their handles.
```c
CBaseObject *g = *io;
if (g) g->AddRef(); else { hr = CResource::Create(45, desktop->channel, &g); if (hr<0) { Instr(0x75=117); goto done; } }
struct CombineCmd {                                // 0x14 = 20 bytes
    DWORD op;        // +0x00 = 137 (0x89)
    DWORD handle;    // +0x04  written by Send
    DWORD mode;      // +0x08  = 1  (the pseudocode sets the constant 1 and never reads the 'mode' parameter; see open questions)
    DWORD hA;        // +0x0C  a ? a->m_hResource (+0x18) : 0
    DWORD hB;        // +0x10  b ? b->m_hResource (+0x18) : 0
};
hr = CResource::Send(g, &cmd, 0x14);               // failure: Instr 0x7F (127)
if (hr >= 0) { if (*io) Release(*io); *io = g; g->AddRef(); }
done: if (g) Release(g);
return hr;
```
Only call site: `CTopLevelWindow.c:3789`, with `mode = 1LL`.

### `static HRESULT ResourceHelper::CreateOrUpdateDouble(double value, CResource** io)` — 0x7FF72FD9888
Creates or updates a "double" resource (MIL type 0x1C = 28) that holds one scalar. Only caller in the project: `CFlip3D`, storing into the slot `(CResource**)this + 58` (`this+0x1D0`), `CFlip3D.c:1732` and `:1954`.
```c
double v = value;
if (fabs((float)value) < 0.0000011920929f) v = 0.0;               // snap tiny values to 0
if (fabs((float)v - 1.0f) < 0.0000011920929f) v = 1.0;            // snap values near 1 to 1 (uses the snapped v)
CBaseObject *g = *io;                                              // NO AddRef (same caveat as above)
if (!g) { hr = CResource::Create(28, desktop->channel, &g); if (hr<0) { Instr(0x24=36); goto done; } }
struct DoubleCmd { DWORD op; /* = 18 (0x12) */ DWORD handle; double value; };   // 16 bytes
hr = CResource::Send(g, &cmd, 0x10);                               // failure: Instr 0x2A (42)
if (hr >= 0) { *io = g; g = NULL; }
done: if (g) Release(g);                                           // same caveat as CreateRectangleGeometry
return hr;
```
Note the `if (hr < 0)` branch of the `Send` result logs instrumentation only in the failure case. For `Create` failure the code jumps to the release tail with `g` set to whatever `Create` wrote (NULL).

## Constants, strings, registry values, messages
- MIL resource types used: 0x1C (28, double), 0x2C (44, rectangle geometry), 0x2D (45, combined geometry), 0x2E (46, geometry from region).
- MIL command opcodes written here: 0x88 (136) rectangle geometry (44 bytes); 0x89 (137) combined geometry (20 bytes); 0x12 (18) double (16 bytes). `UpdateGeometryFromRegionData` (in `_global.c`) writes 0x8A (138), a path-geometry update; its `0x12` is a payload flags field, not an opcode (see `Globals.md`).
- Epsilon constant `0.0000011920929` (= 1.1920929e-6, float literal) in `CreateOrUpdateDouble` for snapping.
- HRESULTs: `E_OUTOFMEMORY` 0x8007000E; `0x88980003` (-2003304445) fallback when a Win32 error maps to a non-negative value.
- Instrumentation source lines (second-to-last argument): 36, 42, 70, 83, 117, 127, 154, 159, 162, 170, 177.
- No registry values, no strings.

## Relationships
- Calls: `CResource::Create`, `CResource::Send`, `CBaseObject::AddRef/Release`, `UpdateGeometryFromRegionData` (`_global.c`), `GetRegionData`/`SetLastError`/`GetLastError` (KERNEL32, GDI32 region API), `GpMalloc`/`GpFree` (`_global.c`, process heap).
- Reads `CDesktopManager::s_pDesktopManagerInstance` (channel at +0x20).
- Called from `CTopLevelWindow` (HRGN and rectangle geometries for window frame/clip), `CLivePreview` (clip/thumbnail geometries), `CThumbnailVisual`, `CFlip3D` (animated double).

## Re-implementation notes
- The helper functions have no state. Keep them as `static` free functions in a `ResourceHelper` namespace/class with the same names.
- The three AddRef/Release conventions differ. Reproduce the original exactly, or fix the two no-AddRef paths (`CreateRectangleGeometry`, `CreateOrUpdateDouble`) by taking a reference first (the same as the other two helpers). The fix is recommended but changes behaviour only on the failure path.
- `CreateGeometryFromHRGN` must always call `SetLastError(0)` before each `GetRegionData` (the code relies on GetLastError being fresh).
- Command structs must be exactly the sizes given (44, 20, 16 bytes) and zero the padding (`memset`) before filling.
- The `Win32ToHR` mapping plus the `0x88980003` fallback is required to match the failure codes the callers expect.

## Open questions
None open.

Resolved:
- ~~`CreateCombinedGeometry`'s `mode`~~ resolved: `r8d` (the `MilCombineMode::Enum` argument) is never saved and is reused as a pointer register (0x7FF72FBE0AB); the command's mode is the constant 1 (`mov [rsp+var_30], 1`, 0x7FF72FBE11F). The only caller (`CTopLevelWindow::UpdateClientBlur`) passes 1, so this is an LTCG specialization; `/src` sends the argument.
- ~~`CreateRectangleGeometry` doubles~~ resolved from dwmcore: `CMilRectangleGeometryDuce::ProcessUpdate` copies them to `+0x30` and `GetShapeDataCore` reads them as a `MilPointAndSizeD` (x, y, width, height); the DWORD at `+0x28` is the handle of an optional rectangle animation (udwm sends 0).
- ~~Opcode 0x12 reused~~ resolved: in `UpdateGeometryFromRegionData` the `0x12` isn't an opcode but the `MilPathGeometry` Flags field inside the payload of command 0x8A. Only the double-update command uses 0x12 as an opcode.
- ~~`0x88980003` from `CheckGUIHandleQuota`~~ resolved: a failure code, returned only on GDI failure paths (see `Globals.md`).
