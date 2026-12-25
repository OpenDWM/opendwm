# Globals

Free functions and globals of rdsdwmdr (`src/Globals.cpp`, `src/Exports.cpp`, `src/dllmain.cpp`).

## 1. Exports

`DwmIndirectCreate` (#1, `0x180001D90`), `DwmIndirectOutput` (#2, `0x180001C00`), `DwmIndirectSetDebugFlag` (#3,
`0x180001BE0`): `docs/rdsdwmdr.md` §2. The original's names are C++ (`?DwmIndirectCreate@@YAJU_DWMIndirectCreateContext@@...`)
exported under plain names; ours are `extern "C"`.

## 2. `g_uiDwmDirectRenderingFlags` (`0x18000E768`)

Bit 0: every copied rectangle and move is outlined in the display (`DWMIndirect::DrawDebugRegion`, `CopyInTarget`).
`DwmIndirectSetDebugFlag(nonzero)` sets it; every new surface replaces the whole value with the registry's
`DwmDirectRenderingFlags` when that value exists.

## 3. `ReadRegistryUINT` (`0x180001E7C`)

A DWORD of `HKLM\SYSTEM\CurrentControlSet\Control\Terminal Server\WinStations` (`KEY_READ`): the key is opened for each
value. A missing value leaves the output alone; the result is `S_OK` unless the key cannot be opened. The original's
first parameter is never read, and null name or output pointers fail with `E_POINTER` (no caller passes them).

## 4. The driver's side

- `GetRDPMirrorDeviceName` (`0x180009F84`): the first `EnumDisplayDevicesW(NULL, i)` whose `DeviceString` is "RDPUDD
  Chained DD" (10240's and 19041-19045's remote display driver), its `DeviceName` copied (`StringCchCopyW`: a name that
  does not fit is cut, `0x8007007A`); `E_UNEXPECTED` (`0x8000FFFF`) when there is none. Used only where the build has
  frame escapes.
- `SendToDisplayDriverEx` (`0x180009E00`): `docs/rdsdwmdr.md` §3.

## 5. `DrawRectangleToDC` (`0x180003D7C`)

Selects the pen, `Polyline` of the closed rectangle (left-top, right-top, right-bottom, left-bottom, left-top), then
hatching lines every 15 pixels from the left or top edge (exclusive of both edges): vertical lines (`MoveToEx(x, top)`,
`LineTo(x, bottom)`) unless the hatch argument is 1, horizontal lines (`MoveToEx(left, y)`, `LineTo(right, y)`) unless
it is 0; then the previous object back.

## 6. `EnumerateOutputs` (`0x180001A84`)

The adapter's outputs in order; the first whose `DXGI_OUTPUT_DESC::DeviceName` equals the device gets the mode
(`docs/rdsdwmdr.md` §2, export #2) and `S_OK`; otherwise the last `EnumOutputs` result (`DXGI_ERROR_NOT_FOUND`).
`DwmIndirectOutput` asks each adapter in turn (`EnumAdapters1`, `GetDesc1`), passing over adapters whose outputs fail.

## 7. Entry point and memory

`_DllMainCRTStartup` (`0x18000A3C0`, msvcrt.lib's): the CRT's startup (the original's `g_Processor` initializer and its
atexit destructor `0x18000AF80`, which releases the driver IO), then `DllMain` (`0x180001888`), which registers and
unregisters the WPP providers. Ours has no static constructors or destructors and an empty `DllMain`.

`operator new` (`0x18000A0D8`) and `operator delete` (`0x18000A0CC`): msvcrt's `malloc` and `free`.
