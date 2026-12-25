# CMilSlaveHandleTable

**Base:** `CMILRefCountBase` (vtable 0x7FF4E1756D0) · **Embeds:** `HANDLE_TABLE` at `+0x10` (16-byte entries) · **Size:** 0x48 bytes
(72; OpenDWM's 0x50; `Alloc`, not cleared, in `CMilServerChannel::Create`) · **Source:** `export/classes/CMilSlaveHandleTable.c` (13 functions, 365
lines) · **Re-implemented:** `src/CMilSlaveHandleTable.h/.cpp` (layer 4)

## Purpose
The server handle table of one channel: the client's handles (the same numbers) to the resources created for them. Every command that
names a handle resolves it here (`GetResource(handle, type)`).

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | AddRef, Release, deleting destructor |
| +0x08 | LONG | refcount | |
| +0x10 | HANDLE_TABLE | `m_table` | |
| +0x30 | CComposition * | `m_pComposition` | written by `CComposition::ProcessCommandBatch` for each batch; the resource factory gets it |
| +0x38 | LIST_ENTRY | `m_cyclicResources` | the `CMilCyclicResourceListEntry` links of the group resources |
| +0x48 | bool | `m_fHasExpressions` | OpenDWM: an expression of the channel was registered: its batches may change what expressions read (`CMilExpressionManager.md`) |

Entry (`HANDLE_ENTRY`, 16 bytes): `{DWORD type; DWORD; CMilSlaveResource *pResource}` (a reference).

## Methods

| Address | Method | Behaviour |
|---|---|---|
| 0x7FF4E0FF48C | `CMilSlaveHandleTable()` | `HANDLE_TABLE(16)`, composition NULL, empty list |
| 0x7FF4E118A00 | `~CMilSlaveHandleTable()` | `ReleaseHandleTableEntries(NULL)`, `BreakLinksForCyclicResources()` |
| 0x7FF4E0DAC60 | `GetResource(h, type)` | the resource when the handle is valid and `resource->IsOfType(type)` (vtable +0x30); no reference |
| 0x7FF4E0DAE58 | `GetObjectType(h)` | the entry's type (0 when invalid) |
| 0x7FF4E0DAEC8 | `GetEntry(h)` | the entry when valid |
| 0x7FF4E0DBAA4 | `DeleteHandle(h)` | releases the resource and frees the entry; `E_HANDLE` (no trace) when the handle is not in use |
| 0x7FF4E0DC330 | `AllocateEntryAtHandle(h, type, &entry)` | `AssignEntry(h, type)`, the resource slot cleared |
| 0x7FF4E0DC5A0 | `InitializeHandle(h, resource)` | stores and AddRefs the resource (`E_HANDLE` for an unused entry) |
| 0x7FF4E0DC4C4 | `CreateEmptyResource(comp, ch, cmd, &resource)` | `CHANNEL_CREATERESOURCE`: types 0x18 / 0x19 through `AllocateAndCreateHWndTarget` (71); others `AllocateEntryAtHandle` (50) and `CResourceFactory::Create` (57). Then the resource's `Initialize` (vtable +0x28, 79) and `InitializeHandle` (80). `*resource` gets the factory's reference. On failure the entry (non-HWND path) and the resource go |
| 0x7FF4E1025B0 | `AllocateAndCreateHWndTarget(comp, ch, cmd, &resource)` | the type depends on the composition's marshal type (+0x198): 0x18 stays 0x18, or 0x1A for marshal type 4; 0x19 stays 0x19 up to marshal type 2, else 0x1B. Entry (512), factory (519) |
| 0x7FF4E0E1A14 | `DuplicateHandle(ch, h, target, hDup)` | an entry in the target channel's table at `hDup` with this entry's type (345), sharing (AddRef) the resource; a missing source entry or resource is `E_POINTER` (354, 355) |
| 0x7FF4E1188C0 | `ReleaseHandleTableEntries(comp)` | every entry with a resource: through `comp->ReleaseResource(this, h, resource, true)` (which detaches window render targets and window nodes), or without a composition directly. Returns whether there were any |
| 0x7FF4E118A40 | `BreakLinksForCyclicResources()` | takes each list entry (self-linking it), and on its resource: AddRef, `UnRegisterNotifiers` (vtable +0x38), `NotifyOnChanged(0)`, Release |

## Tests
`ServerEndToEnd_*` (create, duplicate, release and type checks through the server channel; resources are placeholders until layer 5).
