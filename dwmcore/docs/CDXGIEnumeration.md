# CDXGIEnumeration

**Base:** `CMILRefCountBase` · **Implements:** none (COM-like refcount via `CMILRefCountBase::AddRef/Release`) · **Size:** not recovered from the ctor (the object holds the factory pointers at +0x10/+0x18 and the adapter array at +0x20; at least 0x40 bytes)
**Source:** export/classes/CDXGIEnumeration.c (5 functions)

## Purpose
dwmcore's DXGI enumeration: one object that holds a DXGI factory, a DWM factory interface, and the list of adapters (`CDXGIAdapterLimited`) in DXGI order. It is created the first time a display set is built (`CD3DModuleLoader::CreateD3DObjects` stores it in `CDisplayManager`'s `g_pDXGIEnumeration`), and it is released (and recreated) when the DXGI configuration changes (the `0x8898009D` path in `DeriveCurrentDisplaySet`) or when no display set uses it any more (`CDisplayManager::CheckInUse`). Other classes ask it for an adapter by LUID (`CDisplay::ReadGraphicsAccelerationCaps`, `MatchPnPId`, `CDisplaySet::ArrangeDXAdapters`).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CDXGIEnumeration::vftable` (vector deleting destructor, `CMILRefCountBase` slots) |
| +0x08..+0x0F | `CMILRefCountBase` count | | refcount (CMILRefCountBase) |
| +0x10 | `IDXGIFactory *` | m_pFactory | from `CreateDXGIFactory(IID_IDXGIFactory, &f)` (`GUID_7b7166ec_...`); released in the destructor (`Release`, vtable +0x10) |
| +0x18 | `IUnknown *` (DWM factory) | m_pFactoryDWM | `QueryInterface(GUID_713f394e_92ca_47e7_ab81_1159c2791e54)` on the factory. The GUID is the Windows 7 DWM-private factory interface (IDXGIFactoryDWM, `(guess from usage)`: the swap chains created later are `IDXGISwapChainDWM`). |
| +0x20 | `DynArrayImpl<0>` (0x20 bytes) | m_adapters | `CDXGIAdapterLimited *` array: data +0x20, inline pointer +0x28, inline capacity +0x30 (`(guess)` 0), capacity +0x34, count +0x38 |

## Vtable
`CDXGIEnumeration::vftable` (refcount from `CMILRefCountBase`); the only own virtual is the destructor (`vector deleting destructor`, `CDXGIEnumeration::vftable` slot +0x10). AddRef/Release are `CMILRefCountBase`'s.

## Methods

### 0x7FF4E100004 `CDXGIEnumeration(void)`
Calls `CMILRefCountBase::CMILRefCountBase` and initialises the adapter `DynArrayImpl<0>` (empty).

### 0x7FF4E0FF9F8 `static Create(CDXGIEnumeration **out)`
Allocates the object (the allocator is not confirmed in this pass), calls `InitDXGI()`; on failure the object is released and NULL is returned. Returns the HRESULT.

### 0x7FF4E0FFA7C `InitDXGI(void)` (private)
1. `CreateDXGIFactory(GUID_7b7166ec_21c7_44ae_b21a_c9ae321ae369 (IID_IDXGIFactory), &factory)`. If it returns `E_NOTIMPL` (0x80004001) the result is converted to `-2003304307` (0x8898008D, "DXGI not usable"). Failure -> `DoStackCapture(hr, 263)`.
2. `factory->QueryInterface(GUID_713f394e_92ca_47e7_ab81_1159c2791e54, &dwmFactory)`. Failure -> line 269.
3. Loop `i = 0, 1, ...`: `factory->EnumAdapters(i, &adapter)` (vtable slot 7). When it returns `DXGI_ERROR_NOT_FOUND` (0x887A0002) the loop ends:
   - stores `dwmFactory` at +0x18 and `factory` at +0x10 (the local references are released after storing; the stored ones are the references kept by the object).
4. For each adapter: `CDXGIAdapterLimited::Create(adapter, i, &wrapper)` (error line 288); append `wrapper` to m_adapters (grow via `DynArrayImpl<0>::AddMultipleAndSet`, failure line 290 / 187); release the local `adapter` reference.

### 0x7FF4E0F8998 `GetAdapterNoRefFromLuid(LUID, CDXGIAdapterLimited **out)`
Linear search over m_adapters comparing the adapter LUID (`adapter+0x148`, the LUID inside its `DXGI_ADAPTER_DESC`) with the argument. Returns the adapter **without** AddRef (the caller must not release it). Returns `E_INVALIDARG`-type failure when nothing matches (the exact code is not checked in this pass).

### 0x7FF4E11A188 `~CDXGIEnumeration(void)`
Releases the factory pointers (+0x18 and +0x10), destroys the adapter array (each adapter is released by `DynArrayImpl<1>::~`), then `CMILRefCountBase::~CMILRefCountBase`.

## Constants
| Value | Meaning |
|---|---|
| GUID_7b7166ec-21c7-44ae-b21a-c9ae321ae369 | `IID_IDXGIFactory` (DXGI 1.0) |
| GUID_713f394e-92ca-47e7-ab81-1159c2791e54 | DWM-private DXGI factory interface (name not recovered) |
| 0x887A0002 | `DXGI_ERROR_NOT_FOUND` (end of `EnumAdapters`) |
| 0x80004001 | `E_NOTIMPL` (converted to 0x8898008D) |
| 0x8898008D (-2003304307) | "DXGI not usable" (converted from E_NOTIMPL) |
| Stack-capture lines | 263, 269, 288, 290, 176/187 (append overflow) |

## Relationships
- Created by `CD3DModuleLoader::CreateD3DObjects` (other group) and held by `CDisplayManager` (`g_pDXGIEnumeration`).
- Owns: `CDXGIAdapterLimited` objects (one per DXGI adapter).
- Used by: `CDisplaySet::Init` (`ArrangeDXAdapters`, `ReadDisplayModes`, `ReadGraphicsAccelerationCaps`), `CDisplay::ReadGraphicsAccelerationCaps`, `CDisplay::MatchPnPId`, `CDisplay::ReadMode`.

## Open questions
1. The name of GUID_713f394e (IDXGIFactoryDWM is the expected name) is a guess; confirm against the DWM headers in the udwm/dwmredir binaries (search their imports/strings for the GUID).
2. The object size and the allocation call in `CDXGIEnumeration::Create` (0x7FF4E0FF9F8) were not confirmed.
3. `GetAdapterNoRefFromLuid` error code on no match (see its asm, 0x7FF4E0F8998).

## Re-implementation (layer 7a)
`src/CDXGIEnumeration.h/.cpp` · tests: Device_HardwareManager (skips when `IDXGIFactoryDWM` is missing).

The field comments and `static_assert`s in `src/CDXGIEnumeration.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- 0x40 bytes. `IDXGIFactoryDWM` is declared by us (`{713f394e-92ca-47e7-ab81-1159c2791e54}`, `CreateSwapChain` slot). The global `g_pDXGIEnumeration` (`0x7FF4E189098`) lives in `src/CDisplayManager.cpp`.
