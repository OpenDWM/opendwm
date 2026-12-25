# CHwShaderCacheNode

**Base:** `DynArrayImpl<1>` (the children array, data at +0x00) · **Implements:** none · **Size:** 104 bytes (0x68, `WPF::g_pProcessHeap->Alloc(104)` in `GetChildNode`)
**Source:** `export/classes/CHwShaderCacheNode.c` (3 functions, 173 lines)

## Purpose
A `CHwShaderCacheNode` is one **node of the shader-cache trie** (`CHwShaderCache.md`). It stores the colour-source item it represents (its kind and its 32-byte parameter block), an array of child nodes (one per distinct next item), and, at a leaf, the `CHwPipelineShader` built for the pipeline that ends there. The node is created on the first lookup that reaches it and is destroyed with the cache.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `CHwShaderCacheNode**` | m_children (data) | DynArray data pointer (the children array; element = 8-byte pointer) |
| +0x14 | `DWORD` | m_childCapacity | DynArray capacity (index 5) |
| +0x18 | `DWORD` | m_childCount | DynArray count (index 6) |
| +0x24 | `DWORD` | m_itemKind | item kind (copied from the item at item+4 in the constructor; index 9) |
| +0x30..+0x4F | `DWORD[8]` | m_itemParams | item parameters (the item's DWORDs at +16..+47 are copied here: `memcpy(this+48, item+16, 32)`) |
| +0x50 | `DWORD` | m_itemFlag | item DWORD at item+48 (index 20) |
| +0x58 | `CHwPipelineShader*` | m_shader | leaf only: the shader for the pipeline ending here (index 22 in the code, via the QWORD at +88, see `CHwShaderCache.md` open question 1) |
| +0x60 | `DWORD` | m_cachedHr | leaf only: last failure HRESULT (index 24) |

The constructor zeroes everything except the three copied fields. The item fields it reads are: `item+4` (kind), `item+48` (flag), `item+16..+47` (parameters).

## Methods

### CHwShaderCacheNode(const HwPipelineItem &item) `0x7FF4E0FACB8`
`DynArray` constructed empty; zeroes the cache fields; `m_itemKind = item.kind (item+4)`; `m_itemFlag = item+48`; copies the 32 bytes at `item+16` to `this+48`.

### GetChildNode(const HwPipelineItem &item, CHwShaderCacheNode **child) `0x7FF4E0C08C8`
Searches the children for one whose `m_itemKind == item.kind` and `m_itemFlag == item.flag` and whose 32-byte parameter block equals `item+16..+47` (the comparison loops over the four DWORDs of each, the first with the offset `(v11 - (a2+16))`, then the second block). A match returns it. Otherwise it creates a child (`CHwShaderCacheNode(item)`, 104 bytes, errors 0x60 (96) and 0x62 (98)), appends it to the children array (grow through `DynArrayImpl<0>::AddMultipleAndSet`, errors 0xB0 (176), 0xBB (187)), and returns it. On a failed append the new node is destroyed.

### ~CHwShaderCacheNode() `0x7FF4E117DC8`
Releases the cached shader (`+0x58`, vtbl +0x08) if set. Recursively destroys every child (the child's destructor, then `WPF::g_pProcessHeap->vtbl[+0x20]` free) and destroys the children array.

## Constants
- Item layout used by the lookup: `item+4` (kind, DWORD), `item+16..+47` (32-byte parameter block), `item+48` (flag, DWORD); item size 56 bytes.
- DoStackCapture lines: 96, 98, 176, 187.

## Relationships
- Created and destroyed by `CHwShaderCache` (`CHwShaderCache.md`): roots from `Init`, children from `GetChildNode`. The leaf's shader comes from `CHwShaderCache::GetHwShader`.
- Items are the `ShaderPipelineItem` records of `CHwPipelineBuilder` / `CHwShaderPipelineBuilder` (group 6).

## Open questions
1. The item fields used as the node key (`item+4`, `item+16..+47`, `item+48`) must match the `CalcShaderDefinitionHash` fields (dwmcore.md §19): the hash uses the eight DWORDs of the item, so the key here covers the same record. Confirm the 56-byte record layout from `CHwShaderPipelineBuilder`.
2. The leaf fields (`+0x58`, `+0x60`) are not in the constructor; they are set by `GetHwShader` through the decompiler's absolute addresses (see `CHwShaderCache.md`).

## Re-implementation (layer 7b)
`src/CHwShaderCacheNode.h/.cpp`.

- 0x68 bytes: the children `DynArray` +0x00, the item key +0x20 (0x38 bytes), the shader +0x58, the build result +0x60.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
