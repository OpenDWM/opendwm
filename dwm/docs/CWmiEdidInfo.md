# CWmiEdidInfo

Tells SQM what the primary monitor is. `CDwmAppHost::VerifyDisplayModesViaGDI` makes one on the stack for the primary device, only when `WinSqmIsOptedIn_CachedInDwm` is true, and ignores the result. So it has no effect on composition, and on most systems it never runs. No fields, no base class, no vtable.

`/src`: `CWmiEdidInfo.h`, `CWmiEdidInfo.cpp`.

## CMonitorDescription

0x1A0 bytes on `RecordEdidInfo`'s stack. A class in the original, with nothing of it left but the name in two signatures.

| Offset | Type | Name | From |
|---|---|---|---|
| +0x000 | `WCHAR[200]` | `szInstanceName` | `GetWmiInstanceId` |
| +0x190 | `DWORD` | `dwImageWidthCm` | `MaxHorizontalImageSize` |
| +0x194 | `DWORD` | `dwImageHeightCm` | `MaxVerticalImageSize` |
| +0x198 | `DWORD` | `dwActiveWidth` | `HorizontalActivePixels` of the preferred mode |
| +0x19C | `DWORD` | `dwActiveHeight` | `VerticalActivePixels` of the preferred mode |

## WMI blocks

| Class (guess, from the GUID's fields) | GUID | Least size | Read |
|---|---|---|---|
| `WmiMonitorListedSupportedSourceModes` | `{6DC76655-063C-4524-A862-B8410C26281B}` | 60 | `WORD` count at +0, `WORD` preferred index at +2, 0x38-byte modes from +4. In a mode, +0x14 and +0x16 are the active pixels |
| `WmiMonitorBasicDisplayParams` | `{9831B7E6-09AC-491F-8D07-3C3D649D8240}` | 11 | Bytes +1 and +2, the image size in cm |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| `0x100002EB8` | `RecordEdidInfo(pszDevice, dwWidth, dwHeight, dwLogPixels)` | See below |
| `0x100007198` | `GetWmiInstanceId(pszDeviceId, pszInstanceId, cch)` | `\\?\DISPLAY#DELA06F#5&1a2b&0&UID256#{e6f07b5f-...}` to `DISPLAY\DELA06F\5&1A2B&0&UID256_0`: after the last backslash, up to the last `#`, each `#` to a backslash, `_0` added, upper case. With no backslash, or no `#` after it, S_OK with the output untouched. A copy fails at 200 characters, lines `0x51`, `0x58`. `wcsncpy_s` failure is `E_FAIL`, line `0x7C`, and cannot happen with these sizes. `StringCchCatW`, line `0x75`. `_wcsupr_s`'s result is ignored |
| `0x1000076B0` | `GetPnPId(pszDeviceId, pszPnPId, cch)` | Seven characters from index 12, the id after `\\?\DISPLAY#`. Under 20 characters: `E_FAIL`, line `0xAE`. Copy lines `0xA4`, `0xB7`. There is no check of the prefix: any long string gives seven of its characters |
| `0x100007428` | `GetEdidModes(pMonitor)` | First block. Preferred index not under the count: zero pixels, S_OK. Lines `0x102`, `0x103` |
| `0x100007000` | `GetEdidBasicDisplayParams(pMonitor)` | Second block. Lines `0xDA`, `0xDB` |
| `0x1000073B0` | `CalculateDPI(dWidthInches, dHeightInches, dwWidth, dwHeight)` | Diagonal pixels over diagonal inches, truncated. 0 for a zero diagonal. The sum of the squares wraps at 32 bits, as above 46,340 pixels on a side, and is then converted from 64 bits, so it stays positive (Hex-Rays shows `(int)`, which is wrong: the asm is `cvtsi2sd xmm0, rax`). The result is `cvttsd2si rax`, cut to a `DWORD`. Calls msvcrt's `sqrt`, kept by `#pragma function` |

The `cch` arguments of the two string functions are built in as 200 in the original. `/src` keeps them, and passes 200.

`RecordEdidInfo`:

1. `EnumDisplayDevicesW(pszDevice, 0, &device, EDD_GET_DEVICE_INTERFACE_NAME)`, which gives the monitor. Failure: S_OK, nothing recorded.
2. The monitor must be active and attached (`StateFlags` bits 0 and 1), or nothing is recorded.
3. No id, or one that starts with `\\?\DISPLAY#Default_Monitor#` in any case: no EDID. The record is still written, with zeros and `(null)`. The Windows 7 VM is this case.
4. Otherwise `GetWmiInstanceId` (line `0x16B`), `GetEdidModes` (`0x16E`), `GetEdidBasicDisplayParams` (`0x171`), `GetPnPId` (`0x178`). The first failure ends it, with no record.
5. The diagonal is in cm, times 100 over 254, then `CalculateDPI`.
6. `WinSqmAddToStreamEx(nullptr, 0xD03, 10, entries, 0)`.
7. `0x80070005`, `0x80071068`, `0x80071069` and `0x8007106F` become S_OK. Any other failure is returned, and the caller ignores it.

The id's length is measured with a limit of 200 although `DeviceID` holds 128: a full `DeviceID` runs on into `DeviceKey`, inside the structure. `/src` keeps this, and the test `Diff_RecordEdidInfo` needs it.

## The SQM record

Data point `0xD03`. Each entry is `SQM_STREAM_ENTRY_EX`: `0x10` at +0, the type at +4 (1 number, 2 string), the value at +8. It is not `SQM_STREAM_ENTRY`, which has the type at +0. What the `0x10` means is a guess.

| Index | Value | With no EDID |
|---|---|---|
| 0 | Preferred mode's width | 0 |
| 1 | Preferred mode's height | 0 |
| 2 | Current width, from `dwWidth` | |
| 3 | Current height, from `dwHeight` | |
| 4 | Calculated DPI | 0 |
| 5 | `dmLogPixels` | |
| 6 | Image height, cm | 0 |
| 7 | Image width, cm | 0 |
| 8 | PnP id, or `(null)` | `(null)` |
| 9 | `CDwmAppHost::s_fProcessingModeChange` | |

## Open questions

None that matter. Field names of `CMonitorDescription` are ours. See `dwm.md` section 10, "Looked at", for two reads that are not checked.
