# CWindowManager

**Base:** `CMILRefCountBase` (refcounted, vtable `CWindowManager::vftable`) · **Implements:** none · **Size:** 0xB8 in the original; ours adds the hwnd bitmaps at +0xB8. Created by `CWindowManager::Create(CPartitionManager *, CWindowManager **)` (0x7FF4E100ED4) and stored in the composition (`comp+0xC0`, read as `*(comp+192)` by `CWindowNode`).
**Source:** export/classes/CWindowManager.c (20 functions); the artifact `__int64,CWindowManager` (1 function: the sprite-table comparator, documented below). Related: `CWindowNode.md`, `CMilGdiSpriteBitmap` (not in this group), `CWindowRenderTarget` (group 2/4), `CMilVisual.md`.

## Purpose
The per-composition registry that links **redirected windows** to their sprites and render targets:
- **Window associations** (`CMILWindowAssociationMapEntry`): one entry per **host key** (the node's `+0x110` value, the window's identity from dwmredir). Each entry holds the window node (`CWindowNode`) and a list of render targets (`CPtrArrayBase` at entry +0x10). `AddWindowNode` / `RemoveWindowNode` connect a node to the window render target of its entry (`MakeConnection` / `BreakConnection`).
- **Sprite table**: an RTL generic table (`CGenericTableMap<unsigned __int64, CWindowManager::SPRITEENTRY>`, at +0x58) mapping the GDI **sprite key** (the node's `+0x118`) to the node that shows it. `UpdateSpriteNode` inserts or deletes entries; `DirtySprite` finds the node's sprite (`CMilGdiSpriteBitmap`) and notifies it.
- **Hosting node**: the node that hosts the desktop window content (`SetHostingWindowNode`, held in +0xB0 with `SafeReplaceInterface`); `FindHostedWindowManager` finds the window manager that hosts a given node.
- **Window targets**: the list of `CWindowRenderTarget`s (+0x30) that the manager has to update (`AddWindowTarget`, `RemoveWindowTarget`, `SetRootWindowTarget`, `SetDesktopTarget`).
- **Partition dependencies**: `UpdateDependentPartitions(comp)`.

Lifetime: one manager per composition (or per partition manager, `Create` takes the `CPartitionManager`). Threads: the composition (render) thread; commands arrive through `CWindowNode` (`WindowManagerAddRemove`, `UpdateSpriteHandle`, `Detach`).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x0F | `CMILRefCountBase` | base | refcount, vptr |
| +0x10 | `DynArrayImpl<0>` (0x20 B) | m_entries | `CMILWindowAssociationMapEntry*` array (8-byte elements): data +0x10, cap +0x24, count +0x28 (sorted by key, see `AddEntry`) |
| +0x30 | `DynArrayImpl<0>` (0x20 B) | m_windowTargets | `CWindowRenderTarget*` array: data +0x30, cap +0x44, count +0x48 |
| +0x58 | `_RTL_GENERIC_TABLE` (0x48 B) | m_spriteTable | sprite key → `SPRITEENTRY` (16 bytes: `{QWORD spriteKey; CWindowNode *node}`), compared with `CGenericTableMap<unsigned __int64, CWindowManager::SPRITEENTRY>::CompareTableData` |
| +0xA0 | `CSlaveHWndRenderTarget*` | m_pDesktopTarget | the desktop target (`SetDesktopTarget`, 0x7FF4E0FE804: AddRef'd, the previous one released); `CComposition::GetDesktopTargetNoAddRef` reads it (the host's when this one has none) |
| +0xB0 | `CWindowNode*` | m_hostingNode | the hosting window node (`SetHostingWindowNode`, `SafeReplaceInterface`) |
| +0xB8 | `DynArray<CMilHwndBitmapDuce *>` | m_hwndBitmaps | OpenDWM: the hwnd bitmaps, no references (below) |

## CMILWindowAssociationMapEntry (entry object, allocated per host key)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `QWORD` | m_key | the node's `+0x110` host key (`AddWindowNode`: `*v5 = node->+0x110`) |
| +0x08 | `CWindowNode*` | m_node | the window node (`v5[1] = node`) |
| +0x10 | `CPtrArrayBase` | m_targets | window render targets connected to the node (`CPtrArrayBase::Clear` at creation) |

## Methods
### 0x7FF4E100F54 `CWindowManager()` / 0x7FF4E100ED4 `Create(CPartitionManager *pm, CWindowManager **out)`
The ctor initialises the refcount base, the vptr, the two `DynArrayImpl<0>` (+0x10, +0x30) and the sprite RTL table (`RtlInitializeGenericTable(+0x58, CompareTableData, AllocTableData, FreeTableData, NULL)`). `Create` allocates it (failure → `E_OUTOFMEMORY`), constructs it and returns it through `out` (the partition manager is recorded for `UpdateDependentPartitions`).

### 0x7FF4E0E1D38 `AddWindowNode(CWindowNode *node)`
1. `FindEntry(node.+0x110, &entry)`: if an entry exists:
   - if the entry's connection flags (`entry+0x10` flags, the bit-1 check) say it is already connected, nothing else is done;
   - else (`entry.node == NULL`): `MakeConnection(this, node, rt)` for the entry's target `rt` (failure → `DoStackCapture`, return error).
2. If no entry: `entry = Alloc(…)`, `entry.key = node.+0x110`, `entry.node = node`, `CPtrArrayBase::Clear(entry+0x10)`, `AddEntry(entry)` (sorted insert into `m_entries`; failure → `DoStackCapture(hr, 0x101)`).
3. Errors `DoStackCapture(…, line not traced)`; return HRESULT.

### 0x7FF4E0F1294 `RemoveWindowNode(CWindowNode *node)`: the inverse: finds the entry by key, `BreakConnection(node, rt)` for each connected target, then `RemoveEntry(key)` (0x7FF4E0F1330) when the entry is empty.

### OpenDWM: hwnd bitmaps (`CMilHwndBitmapDuce.md`)
10240's `AddHwndBitmap` (0x1800E8E7C) and `RemoveHwndBitmap` (0x1800E908C), which keep the bitmaps in the association
entries; ours keeps them in `m_hwndBitmaps`. `AddHwndBitmap` lists a bitmap once and gives it its window's node (the
entry's), or none. `AddWindowNode` gives the node to the bitmaps of its window (`ShowInHwndBitmaps`), and
`RemoveWindowNode` takes it from those that show it. `RemoveHwndBitmap` (the bitmap's destructor) drops it from the list.

### 0x7FF4E144924 `MakeConnection(CWindowNode *node, CWindowRenderTarget *rt)` (private)
When `node.+0x128` (`m_pWindowRT`) is not yet set:
1. If `node.+0x288 == 1` (the create flag): `rt->EnsureCachedVisualImage()`; else `rt->RefreshBackground()` (failures → `DoStackCapture`, return).
2. If `rt.+0x88` (the RT's visual, `rt[17]`): `RegisterNotifier(node, rt[17])` (the node depends on the target's visual).
3. `CMilVisual::InsertChildAt(node, rt[8], 0)` (the target's visual becomes the first child of the node).
4. If `node.+0x248` (DX clip) is set: `rt->SetClip(clip)`.
5. `rt->SetOffset(node.rcContent.left - node.rcClient.left, node.rcContent.top - node.rcClient.top)` (the same offset `CWindowNode::ProcessSetBounds` uses).
6. Back-links: `rt[15] = node`; `node.+0x128 = rt`; append `rt` to `m_windowTargets` (`AddMultipleAndSet`, overflow lines 0xB0/0xBB style).

### 0x7FF4E144AC0 `BreakConnection(node, rt)`: the inverse of `MakeConnection` (removes the child, clears the back-links, removes `rt` from `m_windowTargets`).

### 0x7FF4E0DB434 `UpdateSpriteNode(CComposition *comp, UINT64 spriteKey, CWindowNode *node)`
1. If `comp.+0x198 (DWORD) == 4`: nothing (composition state 4 suppresses sprite updates, guess).
2. `entry = RtlLookupElementGenericTable(m_spriteTable, &spriteKey)`.
3. If `node != NULL` and no entry: `CreateSpriteEntry(spriteKey, node)` (inserts `{key, node}`; failure → `E_OUTOFMEMORY`, `DoStackCapture(hr, 0x224)`; the caller logs `0x175`).
4. If `node == NULL` and an entry exists: `RtlDeleteElementGenericTable(m_spriteTable, entry)`.
Errors: `DoStackCapture(hr, 0x175)`.

### 0x7FF4E0DB490 `FindEntry(UINT64 key, CMILWindowAssociationMapEntry **out)`: linear search of `m_entries` for `entry.key == key`; `*out` = the entry or NULL; returns `S_OK`/`S_FALSE`-like (negative when absent).
### 0x7FF4E0C7B90 `AddEntry(entry)`: appends to `m_entries` (`AddMultipleAndSet` on growth), count+1; overflow → `DoStackCapture(hr, line not traced)`.
### 0x7FF4E0F1330 `RemoveEntry(UINT64 key)`: removes the entry with that key (shift and count-1), frees the entry.

### 0x7FF4E1447F8 `DirtySprite(CComposition *comp, CMilSlaveHandleTable *handles, UINT64 spriteKey, UINT64 rect?)`
`entry = RtlLookupElementGenericTable(m_spriteTable, spriteKey)`; if found: the node → its sprite (`node.+0x1A8`) → `CMilGdiSpriteBitmap::NotifyDirty(sprite, handles, 3, rect)` (failure → `DoStackCapture(hr, 0x159)`). Used when dwmredir reports a GDI sprite change.

### 0x7FF4E14486C `FindHostedWindowManager(CWindowManager **out)`: returns the window manager that hosts the desktop (the one whose `m_hostingNode` is set), walking the partition managers.
### 0x7FF4E144BE0 `SetHostingWindowNode(CWindowNode *node)`: `SafeReplaceInterface(&m_hostingNode, node)` (AddRef the new, Release the old).
### 0x7FF4E144BD0 `SetRootWindowTarget(CWindowRenderTarget *rt)`, 0x7FF4E14C44C `AddWindowTarget(rt)` (0x7FF4E1444C4) and `RemoveWindowTarget(rt)` (0x7FF4E144698): maintain `m_windowTargets`.
### 0x7FF4E0FE804 `SetDesktopTarget(CSlaveHWndRenderTarget *rt)`: records the desktop target (for the root window target).
### 0x7FF4E0C14E0 `UpdateDependentPartitions(CComposition *comp)`: refreshes the partition dependencies of the windows (the partition scheduler, group 6-8).
### 0x7FF4E11A014 `~CWindowManager()`: releases the entries, the sprite table (`RtlDeleteAllElements` / free), the hosting node, the target list; `CMILRefCountBase` base dtor.

## Artifact: CGenericTableMap<unsigned __int64, CWindowManager::SPRITEENTRY>::CompareTableData (0x7FF4E0B4404)
The comparator of the sprite table: `CompareTableData(table, a, b)` compares the QWORD keys `*a` and `*b`: returns `GenericLessThan` (0) when `*a < *b`, `GenericEqual` (2) when equal, `GenericGreaterThan` (1) otherwise (`result = (*a == *b) + 1` when `*a ≥ *b`).

## Constants
- Composition state values read by `UpdateSpriteNode`: `comp+0x198 == 4` (suppression, guess).
- Sprite entry size 16 bytes (`{QWORD key, CWindowNode *node}`), association entry layout above.
- Errors: `E_OUTOFMEMORY` (`0x8007000E`, lines 0x224, line not traced), `DoStackCapture` lines 0x101, 0x159, 0x175, (not traced), `0x80070057`-style invalid arguments (not traced).

## Relationships
- Users: `CWindowNode` (`WindowManagerAddRemove`, `ProcessUpdateSpriteHandle`, `Detach`), `CComposition` (owns the manager, `comp+0xC0`), dwmredir via the sprite commands.
- Uses: `CWindowRenderTarget` (`EnsureCachedVisualImage`, `RefreshBackground`, `SetClip`, `SetOffset`), `CMilVisual::InsertChildAt`, `CMilSlaveResource::RegisterNotifier`, `CMilGdiSpriteBitmap::NotifyDirty`, the RTL generic table APIs, `DynArrayImpl<0>`.

## Open questions
1. RESOLVED: 0xB8. Layer 5 has a stub (`src/CWindowManager.h`): creation, the desktop target, `FindHostedWindowManager` (fails) and `DirtySprite`.
2. The `CMILWindowAssociationMapEntry` flag word (the bit-1 "connected" check in `AddWindowNode`) and the allocation size of an entry (not recovered).
3. `CreateSpriteEntry` callers and the composition state values (the `comp+0x198` checks) belong to the composition docs; confirm the meaning of state 4.
4. `FindHostedWindowManager` walks the partition managers; the walk order and what is returned when none hosts the desktop were not traced.

## Re-implementation (layer 10)

`src/CWindowManager.{h,cpp}`: `CMILWindowAssociationMapEntry`, the sprite table (`SPRITEENTRY`), `MakeConnection` / `BreakConnection`. `+0x50` is the
partition manager, `+0xA8` the root window target and `+0xB0` the hosting node. `SafeReplaceInterface` (0x7FF4E144BF0) is a local template.
