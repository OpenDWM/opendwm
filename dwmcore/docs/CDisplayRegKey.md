# CDisplayRegKey

**Base:** none · **Implements:** none · **Size:** 0x10 bytes (`BOOL` valid flag at +0x00, `HKEY` at +0x08), a stack helper
**Source:** export/classes/CDisplayRegKey.c (5 functions)

## Purpose
Tiny RAII wrapper for reading the per-display settings that dwmcore keeps in the registry under `Software\Microsoft\Avalon.Graphics`. It opens a key read-only (`KEY_QUERY_VALUE`), reads DWORD and string values, and closes the key in the destructor. Used by `CDisplay` (memory size and driver list) and `CDisplaySet` (gamma level, pixel structure, ClearType level, text contrast). It never writes.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `BYTE` | m_valid | 1 when the key was opened |
| +0x08 | `HKEY` | m_hKey | the opened key (valid when m_valid) |

## Vtable
None.

## Methods
- `CDisplayRegKey(WCHAR const *path)` (0x7FF4E0F8DB8): `RegOpenKeyExW(HKEY_LOCAL_MACHINE, path, 0, KEY_QUERY_VALUE, &m_hKey)`; `m_valid = (status == ERROR_SUCCESS)`.
- `CDisplayRegKey(HKEY root, WCHAR const *path)` (0x7FF4E0F95D4): opens `root\Software\Microsoft\Avalon.Graphics` (`KEY_QUERY_VALUE`), finds the **last** `\`-separated component of `path`, opens it under the Avalon key, closes the Avalon key, and sets `m_valid` on success. Called with `HKEY_LOCAL_MACHINE` or `HKEY_CURRENT_USER` as root and the display's key path.
- `ReadDWORD(WCHAR const *name, DWORD *out)` (0x7FF4E0F8F30): `RegQueryValueExW(m_hKey, name, NULL, NULL, &v, &size=4)`; succeeds only when the returned size is 4; writes `*out`. Returns true on success.
- `ReadString(WCHAR const *name, DWORD cbBuf, WCHAR *out)` (0x7FF4E0F8DF8): `RegQueryValueExW` into a buffer of `cbBuf` bytes; accepts only `REG_SZ` (1) or `REG_MULTI_SZ` (7); NUL-terminates the string. Returns false otherwise. The original writes the terminator over the last character stored (before the buffer for an empty value); ours goes after it, inside the buffer.
- `~CDisplayRegKey()` (0x7FF4E0F911C): if valid, `RegCloseKey`; clears m_valid.

## Registry values used by dwmcore (through this class)
| Key | Value | Type | Read by |
|---|---|---|---|
| HKLM `Software\Microsoft\Avalon.Graphics\<display key tail>` | `PixelStructure` | DWORD | `CDisplaySet::ReadIndividualDisplaySettings` |
| HKLM (same) | `GammaLevel` | DWORD | same |
| HKCU (same) | `ClearTypeLevel` | DWORD | same |
| HKCU (same) | `TextContrastLevel` | DWORD (clamped to 6) | same |
| HKLM `<display device key path>` (the device's `DeviceKey` from character 18 on) | `HardwareInformation.MemorySize` | DWORD | `CDisplay` ctor |
| HKLM (same) | `InstalledDisplayDrivers` | REG_SZ, 0x208 bytes | `CDisplay` ctor |

## Constants
| Value | Meaning |
|---|---|
| 1 (`KEY_QUERY_VALUE`) | access right |
| 1 / 7 | `REG_SZ` / `REG_MULTI_SZ` accepted by `ReadString` |
| 520 (0x208) | string buffer size for `InstalledDisplayDrivers` |

## Relationships
Used by `CDisplay` and `CDisplaySet`. No other class in this group.

## Open questions
1. The `HKEY_CURRENT_USER` reads (`ClearTypeLevel`, `TextContrastLevel`) in `ReadIndividualDisplaySettings` (0x7FF4E0F8488) use the same display-key tail; confirm the root per call in the asm, since the decompiled call passes `HKEY_CURRENT_USER` as a constant.
