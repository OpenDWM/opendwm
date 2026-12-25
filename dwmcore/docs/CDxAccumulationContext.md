# CDxAccumulationContext

**Base:** none (`PathGeometryData` embedded at +0x08) · **Implements:** none · **Size:** 0x120 bytes (288), from `CDxAccumulationContext::Create` (`Alloc(288)`, 0x7FF4E1144D8)
**Source:** export/classes/CDxAccumulationContext.c (8 functions)

## Purpose
Per-window state for the DirectX accumulation path of a redirected window (`CWindowNode`, group 3). A window that is
drawn through the DX redirection (`dwmredir` / the DX flip model) has a dirty region reported by the redirection
(`DwmGetDxRgn`) in window-surface coordinates. This object keeps the window's **DX clip shape** as a path geometry
(the region converted from an HRGN into a GDI+ style path, with its data pointer and point count), translates it into
the window's coordinate space (offset by the window's position minus the surface origin), and marks the owning visual
so the composition re-renders the content (`PropagateFlags`). It also computes which dirty index of the window's
parent set the window uses (`GetWindowDirtyIndex`, a bitmask allocation over the sibling windows that are also DX
windows). The dirty flags are read by the window's ValidateVisual.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | CWindowNode* | m_window | the owning window (back pointer, not AddRef'd) |
| +0x08 | PathGeometryData (embedded; its SetPathData method is used on this object) | m_clipPath | DX clip shape path bookkeeping |
| +0x100 | void* | m_pathData | current path point buffer (GpFree'd when replaced; pseudocode `this[32]`) |
| +0x108 | uint32 | m_pathCount | number of path points (pseudocode `this[66]`, byte offset 264 in the DWORD view) |
| +0x10C | byte | m_complete | path-complete flag (pseudocode `this+268`) |
| +0x118 | uint32 | m_dirtyIndex | cached window dirty index returned by GetWindowDirtyIndex (pseudocode `this[70]`, see open question 1) |
| +0x120 | - | (end) | 288 bytes |

Fields read on the owning CWindowNode (pseudocode indices of the window object): +0x110 (272) the redirected surface
whose region `DwmGetDxRgn` queries, +0x130/+0x134 (304/308) window position, +0x150/+0x154 (336/340) surface origin,
+0x298 (664) dirty byte set by UpdateDxClipShape and ValidateContent. The window's parent is found with
`CMilVisual::GetParent`.

## Methods
### 0x7FF4E114550 CDxAccumulationContext(CWindowNode *w)
`PathGeometryData()` at +8; m_window = w.

### 0x7FF4E11461C ~CDxAccumulationContext()
Frees the path data buffer (GpFree) if present.

### 0x7FF4E1144D8 Create(CWindowNode *w, CDxAccumulationContext **out) (static)
Allocates 288 bytes, constructs with w, returns through out. Failure: E_OUTOFMEMORY.

### 0x7FF4E112FC0 UpdateDxClipShape(bool includeSecondary)
1. If the window's DX surface (`window+272`) is NULL: nothing (returns S_OK).
2. `index = GetWindowDirtyIndex() (+32 if includeSecondary)`.
3. `DwmGetDxRgn(surface, index, &hrgn)`: if the call fails or the region is NULL: return.
4. `OffsetRgn(hrgn, window.+304 - window.+336, window.+308 - window.+340)` (translate from surface to window coordinates; errors checked with GetLastError).
5. The region is converted to a path (`GetRegionData` → rectangle list → path points, `v4`, count `v7`): if the path differs from the current one: `PathGeometryData::SetPathData(new path)`, free the old buffer, store the new pointer and count (m_pathCount); `window.+664 = 1` (dirty) and `CMilVisual::PropagateFlags(window, 1, 1, 0)`; the path-complete flag is cleared when the path or the window's surface demands it.
6. Releases the region (`DeleteObject`) and the region data buffer (process heap free).

### 0x7FF4E113050 GetWindowDirtyIndex()
Returns the cached index (`m_dirtyIndex`, +0x118) if the window's parent has not changed and fewer than 32 indices are used; otherwise computes a bitmask of the dirty indices used by sibling DX windows under the same parent (children of the parent that have `vt[6](19)` = IsOfType(19) = DX window, excluding this window), and returns the lowest free bit index (1..31); 64 when no bit is free.

### 0x7FF4E0B53B0 ProcessGdiUpdate(CWindowNode *w, bool secondary) (static)
Calls UpdateDxClipShape for the window (if it has a DX surface) and for each child of type 19 (IsOfType(19)) under it; errors stop the loop.

### 0x7FF4E113E80 ValidateContent()
If the content-valid byte (+0x10C in the pseudocode `this+268`) is clear: set it, set window.+664 = 1 and `PropagateFlags(window, 1, 1, 0)`.

### 0x7FF4E116D10 CopyDxClipShape(CDxAccumulationContext *src)
Copies src's path data (memcpy of `src.count` points) into this object, updates the count, copies the complete flag, sets the window's dirty byte and `PropagateFlags`.

## Constants
- DX dirty index range: 0..31 (secondary offset +32; 64 = no index).
- Structures: PathGeometryData (group 8), CMilVisual::PropagateFlags (group 3), GpFree / process heap.
- Windows APIs: DwmGetDxRgn (dwmapi), GetRegionData, OffsetRgn, DeleteObject, SetLastError/GetLastError.

## Relationships
- Owned by CWindowNode (group 3). Used by the DX flip model and the redirected window surface.
- Calls: PathGeometryData, CMilVisual::GetParent / PropagateFlags, DwmGetDxRgn (dwmcore import from dwmapi/win32k).

## Open questions
1. The exact layout of the class fields beyond the path (+0x118 for the cached dirty index is inferred from the pseudocode's index 70 = byte 280 (0x118)). Confirm in the asm of GetWindowDirtyIndex (0x7FF4E113050).
2. The meaning of "includeSecondary" (+32 dirty index) in UpdateDxClipShape: a second dirty set for the other buffer. Confirm the callers in CWindowNode.
3. `DwmGetDxRgn` is an import: check imports.txt for its module (dwmapi or the DWM kernel-side thunk).

## Re-implementation (layer 10)

`src/CDxAccumulationContext.{h,cpp}`: 288 bytes.
