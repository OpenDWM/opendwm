# CEffectList

**Base:** `CMILCOMBase` (at +0x08) · **Implements:** `IMILEffectList` (primary vtable `{for IMILEffectList}` @ 0x7FF4E1765E0; slots 0-2 QueryInterface/AddRef/Release, 3 Add, 4 AddWithResources, 5 Clear, 6 GetCount, 7 GetCLSID, 8 GetParameterSize, 9 GetParameters, 10 GetResourceCount, 11 GetResources, 12 GetParamRef, 13 GetResourcesNoAddRef, 14 GetTotalResourceCount, 15 GetResource, 16 ReplaceResource) and `IEffectInternal` through HrFindInterface · **Size:** not fixed here (at least 0x80 bytes: three DynArrays at +0x18, +0x38, +0x58); allocated by `MILCreateEffectList`
**Source:** export/classes/CEffectList.c (17 functions)

## Purpose
An ordered list of effects applied to a brush or a layer: each effect is a CLSID (for example `CLSID_MILEffectAlphaScale`
with one float, or `CLSID_MILEffectColorTransform` with a 100-byte colour transform) plus its parameter block and an
optional list of resource objects (for example a bitmap or a sub-render-target used by the effect). The drawing
context creates effect lists for opacity (`PushEffects`, `DrawBitmap` under the translucency debug flag), for layers
(`PushLayer`, `PopEffects`) and for realized brushes (`CBrushResourceRealizer::GetRealizedEffectsNoRef`). The realizers
read them back through the slots above when they swap meta intermediates. Render thread only.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | primary `IMILEffectList` vtable (the second interface, `IEffectInternal`, is found by HrFindInterface) |
| +0x08 | CMILCOMBase | m_base | refcount and handle |
| +0x18 | DynArrayImpl<0> (0x20 bytes) | m_descriptors | 32-byte effect descriptors; data at +0x18 ptr, capacity at +0x2C, count at +0x30 (`this[12]`) |
| +0x38 | DynArrayImpl<0> | m_params | parameter bytes (1 byte per element); count at +0x50 (`this[20]`), capacity +0x4C |
| +0x58 | DynArrayImpl<0> | m_resources | resource pointers (8 bytes each, AddRef'd); count at +0x70 (`this[28]`), capacity +0x6C |

Effect descriptor (32 bytes, index i at data + 32·i):
| Offset | Type | Notes |
|--------|------|-------|
| +0x00 | GUID (16 bytes) | the effect CLSID |
| +0x10 | uint32 | parameter size in bytes |
| +0x14 | uint32 | parameter offset into m_params |
| +0x18 | uint32 | resource count |
| +0x1C | uint32 | first resource index into m_resources |

## Vtable
Slots 3-16 are the IMILEffectList methods listed in the header of this document (0x7FF4E0D7820 Add ... 0x7FF4E1716F8 ReplaceResource).

## Methods
### 0x7FF4E0D846C CEffectList()
CMILCOMBase ctor; three empty DynArrays.

### 0x7FF4E0D8550 ~CEffectList()
Releases every resource in m_resources (vt[2] Release), then the three DynArrays and the base.

### 0x7FF4E0D8670 Clear()
Counts (effects, params, resources) set to 0 (the resource objects are released first, as in the destructor).

### 0x7FF4E0D7820 Add(GUID clsid, uint paramSize, const EffectParams *p)
`AddWithResources(clsid, paramSize, p, 0, NULL)`.

### 0x7FF4E0D7840 AddWithResources(GUID clsid, uint paramSize, const EffectParams *p, uint resourceCount, IUnknown **res)
1. Validates: `paramSize != 0` requires `p`; `resourceCount != 0` requires `res`; each resource must be non-NULL (E_INVALIDARG, line 197 / 204 → E_NOINTERFACE-like code -2147467261 path).
2. Builds a descriptor {clsid, paramSize, paramOffset = current params count, resourceCount, resourceStart = current resource count}.
3. Appends the descriptor (AddMultipleAndSet on the descriptor array when full, line 187 on failure, `E_OUTOFMEMORY` 0x8007000E at 176 for overflow).
4. Appends `paramSize` bytes of `p` to m_params and `resourceCount` pointers to m_resources; on any failure the descriptor count is rolled back.
5. AddRef's each appended resource.

### 0x7FF4E0D77EC GetCount(uint *out)
`*out = effect count`.

### 0x7FF4E0D7980 GetCLSID(uint i, GUID *out)
`*out = descriptor[i].clsid` (E_INVALIDARG 0x80070057 if i is out of range or out is NULL).

### 0x7FF4E0D79C0 GetParameterSize(uint i, uint *out)
`*out = descriptor[i].paramSize`.

### 0x7FF4E0D79FC GetParameters(uint i, uint size, EffectParams *out)
If `i` is valid, `size >= paramSize` and out is non-NULL: copies `paramSize` bytes from m_params at the descriptor's offset.

### 0x7FF4E0D7A54 GetResourceCount(uint i, uint *out)
`*out = descriptor[i].resourceCount`.

### 0x7FF4E171664 GetTotalResourceCount(uint *out)
`*out = m_resources count`.

### 0x7FF4E17156C GetResources(uint i, uint count, IUnknown **out)
If `count` equals the descriptor's resource count: copies the descriptor's resource pointers to out and AddRef's each.

### 0x7FF4E171638 GetResourcesNoAddRef(uint i, uint count, IUnknown **out)
Same copy without AddRef.

### 0x7FF4E1716A4 GetResource(uint index, IUnknown **out)
`*out = m_resources[index]` with AddRef (E_INVALIDARG when out of range).

### 0x7FF4E1716F8 ReplaceResource(uint index, IUnknown *res)
Replaces `m_resources[index]` (AddRef the new, Release the old). Used by the realizers to swap a meta intermediate for an internal bitmap (CImmediateBrushRealizer::ReplaceEffectMetaIntermedateWithInternalIntermediate).

### 0x7FF4E171618 GetParamRef(uint i, const void **out)
`*out = m_params + descriptor[i].paramOffset` (no copy).

### 0x7FF4E1714F0 HrFindInterface(GUID, void **out)
Answers `IEffectInternal` (`IID_IEffectInternal`) with the object pointer, and the primary `IMILEffectList` interface; anything else returns E_NOINTERFACE (0x80004002).

## Constants
- Descriptor size 32 bytes; resource pointer size 8 bytes; parameter element size 1.
- HRESULTs: E_INVALIDARG 0x80070057 (-2147024809 in the pseudocode), E_OUTOFMEMORY 0x8007000E (-2147024882, overflow code -2147024362 = 0x8007000E), E_NOINTERFACE 0x80004002 (2147500034 in the pseudocode).
- Line numbers: 176, 187, 197, 204 (AddWithResources).
- Known CLSIDs used with this class: `CLSID_MILEffectAlphaScale` (one float), `CLSID_MILEffectColorTransform` (100-byte colour transform).

## Relationships
- Created by `MILCreateEffectList` (group 7 factory). Used by CDrawingContext (PushEffects, PopEffects, DrawLayer, DrawBitmap), CBrushResourceRealizer, CImmediateBrushRealizer, CBlurEffect (the blur effect passes through the list).
- The `IEffectInternal` interface is the one realizers query for effect resources.

## Open questions
1. The vtable slot numbers 3-16 come from the vtables.txt list for `CEffectList::vftable {for IMILEffectList}` (0x7FF4E1765E0); the offsets in the pseudocode (+0x18 Add ... +0x80 ReplaceResource) match.
2. The meaning of the HRESULT -2147467261 (0x80004003, E_POINTER) in AddWithResources (line 204): it is returned when a resource pointer in `res` is NULL, so E_POINTER is the likely name. Confirm.
