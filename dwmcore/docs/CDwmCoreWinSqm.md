# CDwmCoreWinSqm

**Base:** none (static class; no instances) · **Source:** `src/CDwmCoreWinSqm.cpp`

## Purpose
WinSQM (Customer Experience Improvement) telemetry for dwmcore: the name and version of each active display driver, recorded into the process's default SQM
session. It has no effect on composition. `CSlaveHWndRenderTarget::HandleWindowErrors` calls it on `MILERR_NEED_RECREATE_AND_PRESENT`, when the user has opted in.

## Methods

**0x7FF4E1545C0 `RecordDisplayDriverName()`**: for each device of `EnumDisplayDevicesW(NULL, i, &dd, EDD_GET_DEVICE_INTERFACE_NAME)` with `DISPLAY_DEVICE_ACTIVE`
and without `DISPLAY_DEVICE_MIRRORING_DRIVER`:
1. Copies `DeviceString` (the name) and `DeviceKey`, and strips the `\Registry\Machine\` prefix from the key.
2. Opens `CDisplayRegKey` on it and reads `DriverVersion` (520 bytes). If that works the version is appended to the name without a separator; a name
   that no longer fits ends the device without a datapoint.
3. `WinSqmAddToStream(NULL, 0xD07, 1, &entry)`, with the entry `{DWORD 2 (a string), name or L"(null)"}`.

It does not stop at the first device: the first-pass text said so, but the loop runs on.

**0x7FF4E16C440 `WinSqmIsOptedIn_CachedInDwm()`** (free function): `WinSqmIsOptedIn()` once, the answer kept in `0x7FF4E195354`, with the flag `0x7FF4E195355`.

## Constants
Datapoint `0xD07`; `DISPLAY_DEVICEW` is 840 bytes; the name buffers are 260 `WCHAR`s.

## Relationships
`CDisplayRegKey`; `ntdll!WinSqmIsOptedIn`, `ntdll!WinSqmAddToStream`.
