# CCachedVisualImageBrushResource

**Base:** `CResource` (→ `CBaseObject`) · **Implements:** none · **Size:** 0x20 bytes (from `CCachedVisualImageBrushResource::Create`, `AllocClear(32)`)
**Source:** `../shared/dll/udwm/export/classes/CCachedVisualImageBrushResource.c` (2 functions)
**Vtable:** `0x7FF72FE3828` (one slot: `0x7FF72FACBBC`, vector deleting destructor)

## Purpose
A MIL image brush (resource type 52, 0x34) whose content is a "cached visual image" description: the 0x94-byte cmd 141
record (`MILCMD_IMAGEBRUSH`, `udwm.md` section 5). The LivePreview code (CLivePreview.c:2363 and :2467) creates these for its thumbnail/cached
brushes. Its destructor clears the brush on the channel by sending the same command with a zero payload.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CCachedVisualImageBrushResource::vftable` @ 0x7FF72FE3828 |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | MIL_CHANNEL* | m_pChannel | CResource |
| +0x18 | DWORD | m_hResource | CResource: MIL handle (type 52) |
| +0x1C | 4 bytes | (padding) | |

No members beyond CResource.

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FACBBC | `virtual CCachedVisualImageBrushResource::\`vector deleting destructor'(uint)` |

The vtable has this one slot only; the next qword is `CSecondaryWindowRepresentation::vftable`.

## Methods
### `static HRESULT CCachedVisualImageBrushResource::Create(MIL_RESOURCE_TYPE type, MIL_CHANNEL *ch, CCachedVisualImageBrushResource **out)` — 0x7FF72FADBCC
1. If `out == NULL`: E_INVALIDARG (`-2147024809`), logged at 0x36.
2. `AllocClear(32)`; `CResource::CResource(obj)` (0x7FF72FA2CCC); vptr = `CCachedVisualImageBrushResource::vftable`. Allocation failure: E_OUTOFMEMORY, logged at 0x39.
3. `CResource::Initialize(obj, 52, ch)`. Failure logged at 0x3B, object Released.
4. On success `*out = obj`.

The `type` argument (`a1`) is not used by the body. The resource type is hard-coded to 52.

### `virtual ~CCachedVisualImageBrushResource()` — 0x7FF72FACBFC
1. vptr = `CCachedVisualImageBrushResource::vftable`.
2. Build a zeroed 0x94-byte buffer with `[0] = 141` (cmd 141), zeros elsewhere (`memset(buf+4, 0, 0x90)`).
3. `CResource::Send(this, buf, 0x94)` (the call sends the record and writes the handle into `buf[1]`).
4. `CResource::~CResource(this)` (sends nothing further; releases the MIL handle via `MilResource_ReleaseOnChannel`).

## Constants, strings, registry values, messages
- Resource type 52 (0x34).
- Command 141 (0x8D), payload 0x94 bytes total (0x90 after the command word).
- Error lines 0x36, 0x39, 0x3B.

## Relationships
- Created by `CLivePreview` (CLivePreview.c:2363, :2467) with type 52 and the channel of the live-preview visual.
- Its record format is the one written by `CBitmapSource::CreateOrUpdateImageBrush` (plain CResource type 52) and `CDrawNineGridInstruction::Initialize`.
- Base class behaviour: `CResource` (see CResource.md).

## Re-implementation notes
- Keep the zeroing destructor. It is what clears the brush on the dwmcore side when the cached visual is released.
- The binary ignores the `type` argument and always uses 52 (every caller passes 52); `/src` honours it.

## Open questions
None open.

Resolved:
1. ~~Should `CBitmapSource::CreateOrUpdateImageBrush` use this class too?~~ resolved: no. The original creates a plain `CResource` there (type 0x34), and only `CLivePreview` creates this class. The difference is only the clearing send in the destructor, which drops the brush's references to the visual/bitmap handles inside dwmcore even while the brush handle itself is still referenced elsewhere. `/src` follows the original split.
2. ~~Unnamed vtable slots~~ resolved: there are none. `peek.py` on 0x7FF72FE3828 shows one slot (the deleting destructor, 0x7FF72FACBBC), directly followed by `CSecondaryWindowRepresentation::vftable` at 0x7FF72FE3830.
