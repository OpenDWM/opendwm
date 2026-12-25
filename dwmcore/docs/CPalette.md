# CPalette
**Base:** `CMILCOMBase` (primary, +0x00) with views: `IMILPalette` [+0x48], `IWICPalette` [+0x50 family], `CMTALock` [+0x40 family, lock views at `this-64` / `this-72`], `IDWMPixelFormat`-style view · **Implements:** `IMILPalette`, `IWICPalette`, `IUnknown` · **Size:** 1120 bytes (0x460; from `CBitmap::SetPalette`: `g_pProcessHeap->Alloc(1120)`, `CBitmap.c` error 0x181 = 385)
**Source:** export/classes/CPalette.c (23 functions; 1096 lines)

**Coverage note:** the storage layout, the predefined palette setup (`InitializePredefined(MilBitmapPaletteType, int)`), the view arithmetic, the `GetType` / `GetColorCount` / `GetColors` / `HrGetGUID` accessors and the `IsGrayscale` / `IsBlackWhite` / `HasAlpha` queries were read in part; `InitializeWithMedianCut`, `InsertUniqueColors`, `InitializeCustom`, `InitializeFromBitmap` (two overloads, about 300 lines each) and `InitializeFromPalette` were only located and are summarised by name.

## Purpose
A **colour palette** for indexed pixel formats (up to 256 entries of 4 bytes each, `D3DCOLORVALUE`-free `BGRA` DWORDs). A bitmap's palette (`CBitmap+0xD8`, `CBitmap::SetPalette`/`CopyPalette`) and the palette a `CFormatConverter` builds for an indexed destination are both `CPalette`s. The palette can be:
- **predefined**: one of the WIC/MIL palette types (black and white, 4/8-colour, 16/256 greyscale, the web-safe-like sets) from the `rgPaletteAttributes` table (`InitializePredefined`);
- **custom**: supplied by the client (`InitializeCustom`, `InitializeFromPalette`);
- **generated** from pixels: median cut (`InitializeWithMedianCut`, uses `CColorReduceMC`) or by collecting the distinct colours of a bitmap (`InitializeFromBitmap`, `InsertUniqueColors`).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (CMILCOMBase) | |
| +0x08 | `UINT` | m_cRef | COM refcount |
| +0x10 | `UINT[256]` | m_colors | palette entries, 4 bytes each (`0xAARRGGBB`-style DWORD; see `GetColors`) |
| +0x410 (DWORD index 260) | `UINT` | m_count | number of valid entries; set by predefined init from the attribute table |
| +0x414 (DWORD index 261) | `UINT` | m_type | `MilBitmapPaletteType` (0 custom, 1 black/white, 2.. predefined; `InitializePredefined` stores `v4` here) |
| +0x418.. | | (flags) | `HasAlpha`/`IsGrayscale`/`IsBlackWhite` results cached here (not decoded) |
| +0x448 (approximate) | `IMILPalette`/`IWICPalette` views and `CMTALock` | | the view arithmetic in the decompile (`this-8`, `this-64`, `this-72`, `this-80`) places the lock at +0x40 of the MIL view |

## Vtable
`CPalette::vftable{for CMILCOMBase}` (primary), `{for IPalette}` (`0x7FF4E17E050`, slots: `InitializePredefined`, `InitializeCustom`, `GetType`, `GetColorCount`, `GetColors`, ...), `{for IWICPalette}` (`0x7FF4E183520`: `QueryInterface` thunk adjustor{80}, `AddRef`, `Release`, `InitializePredefined(WICBitmapPaletteType, int)` `0x7FF4E1634B4`, `InitializeCustom` thunk), `{for CMTALock}` (`0x7FF4E183510`: deleting destructor thunk, adjustor{16}).

## Methods (read)
### 0x7FF4E163060 `CPalette(void)` (ctor)
Initialises the base and the lock; `m_count = 0`; `m_type = 0` (custom, empty).

### 0x7FF4E163108 `~CPalette(void)`
Restores the views; `CMTALock` dtor; `CMILCOMBase` dtor.

### 0x7FF4E163524 `HRESULT InitializePredefined(MilBitmapPaletteType type, int hasAlpha)` (IMILPalette view)
```
if (type < 2 || type > 12) return E_INVALIDARG (0x80070057)        // the valid predefined range
attrs = rgPaletteAttributes[type]: { count (+0), bits (+4), format (+8) }     // 3 DWORDs per type
alpha_ok = !(type in {2, 8, 9, 10, 11, 12})                       // these types never carry alpha
memset(m_colors, 0, 0x400); m_count = 0; m_type = type             // (decompile: a1[260]=0, a1[261]=type)
switch (type) { ... fill m_colors with the predefined colour set (grey ramps, colour cube, black/white) ...}
m_count = attrs.count (or the count the switch produced)
```
Also `InitializePredefined(WICBitmapPaletteType, int)` (0x7FF4E1634B4) is the WIC overload: it takes the lock and forwards to the MIL one with the type mapped by value (`WICBitmapPaletteType` numbers equal the MIL ones for the predefined range).

### 0x7FF4E163850 `InitializeCustom(UINT *colors, UINT count)`
Copies `count` colours into `m_colors` (not read; `m_type = 0`).

### 0x7FF4E163158 `InitializeWithMedianCut(IMILBitmapLock *lock, ColorPalette const *, UINT count)` (summary)
Builds a palette of at most `count` colours from the locked pixels with `CColorReduceMC` (`CColorReduceMC.md`): histogram of 5-bit channels, median-cut box splitting, box means as entries. Not read in full.

### 0x7FF4E163450 `InsertUniqueColors(UINT const *colors, UINT n, UINT max)` (summary)
Appends the colours not yet in the palette up to `max` entries (dedupe by linear search). Not read in full.

### 0x7FF4E163918 / 0x7FF4E163B14 `InitializeFromBitmap(IWICBitmapSource *, UINT, int)` / `InitializeFromBitmap(IMILBitmapSource *, UINT, int)` (summary)
Read the bitmap's pixels through `CopyPixels` into a temporary, collect the distinct colours (`InsertUniqueColors`) and, if there are more than `count`, switch to median cut. Not read in full.

### 0x7FF4E163E60 / 0x7FF4E163F24 `InitializeFromPalette(IWICPalette *)` / `(IMILPalette *)` (summary)
Copy the entries and the type of another palette (`GetColors`, `GetType`).

### 0x7FF4E16400C `GetType(WICBitmapPaletteType *)` and 0x7FF4E164098 `GetType(MilBitmapPaletteType *)`
`*out = m_type`.

### 0x7FF4E16410C `GetColorCount(UINT *out)`
`*out = m_count`.

### 0x7FF4E164180 `GetColors(UINT count, UINT *colors, UINT *actual)`
Copies `min(count, m_count)` entries to `colors` (`actual` receives the number copied); `E_INVALIDARG` if `colors` is NULL.

### 0x7FF4E164230 `HrGetGUID(GUID *out)` and 0x7FF4E164250 `HrFindInterface(REFIID, void **)`
GUID: the palette's identity GUID (a per-type constant, not decoded). `HrFindInterface` answers the palette views (`IMILPalette`, `IWICPalette`, `IPalette`) and `E_NOINTERFACE` otherwise.

### 0x7FF4E1642D8 / 0x7FF4E16435C `IsGrayscale(int *out)` / `IsGrayscale(void)`, 0x7FF4E16439C / 0x7FF4E164420 `IsBlackWhite`, 0x7FF4E16444C / 0x7FF4E1644D0 `HasAlpha`
Scan the entries (`m_colors`, `m_count`): grayscale = R == G == B for all entries; black-and-white = only 0x000000 and 0xFFFFFF; `HasAlpha` = any entry with alpha < 255 (not decoded in detail). The `(int*)` overloads return the result through the out pointer with S_OK; the `void` overloads return the flag directly.

## Constants
- `rgPaletteAttributes` (global table, 3 DWORDs per palette type, indexed by `type * 3`): not decoded in this pass; read it from the binary (`peek.py` on the symbol) before the re-implementation.
- Valid predefined types: 2..12 (`InitializePredefined`).
- Palette storage: 256 entries (0x400 bytes) at `+0x10`.
- `DoStackCapture` line references: 385 (0x181, allocation in `CBitmap::SetPalette`).
- `E_INVALIDARG` `0x80070057`.

## Relationships
- Owned by `CBitmap` (`+0xD8`, `CBitmap.md`) and by `CFormatConverter` (`CFormatConverter.md`) for indexed outputs.
- Built by `CColorReduceMC` (median cut) and by the predefined tables; read by `CBitmap::CopyPalette` and `CFormatConverter::CopyPalette`.

## Open questions
1. The predefined palette tables and `rgPaletteAttributes`: read the binary (the switch body was not decoded; the colour cube and grey ramps need the exact values).
2. The median-cut, `InsertUniqueColors` and `InitializeFromBitmap` bodies (about 1000 lines together) need a second pass.
3. The exact offset of the lock views (`this-64`, `this-72`, `this-80`) differs per view; confirm with `vtables.txt`.
