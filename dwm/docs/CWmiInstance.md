# CWmiInstance

One WMI data block of one instance, opened by GUID and read as a `WNODE_SINGLE_INSTANCE`. A stack object of `CWmiEdidInfo`'s two readers, which is its only user. No base class, no vtable.

`/src`: `CWmiInstance.h`, `CWmiInstance.cpp`.

## Layout

Size 0x1B0 on the stack; the fields end at 0x1AC.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| +0x00 | `HANDLE` | `m_hBlock` | From `WmiOpenBlock`. `-1` when closed |
| +0x08 | `DWORD` | `m_cbBuffer` | Size of `m_pbBuffer` |
| +0x10 | `BYTE *` | `m_pbBuffer` | The last `WNODE_SINGLE_INSTANCE`. Kept and reused if the next one fits |
| +0x18 | `DWORD` | `m_dwVersion` | `WNODE_HEADER.Version` of the last read. Nothing reads it |
| +0x1C | `WCHAR[200]` | `m_szInstanceName` | |

**The buffer is msvcrt's, not `WPF::g_pProcessHeap`'s.** This is the one place in the binary that uses `operator new[]` and `operator delete[]`, imported as `??_U@YAPEAX_K@Z` and `??_V@YAXPEAX@Z`. The compiler turns any use of those two into the scalar operators, even an explicit call, so `/src` reaches them through `/alternatename`. Without it the imports change, and a test's replacement of `new[]` is never called.

## Methods

| Address | Method | Behaviour |
|---|---|---|
| `0x100006ED0` | constructor | Closed, empty, name zeroed |
| `0x100007138` | destructor | `Close`, by a jump |
| `0x100006F0C` | `Open(pszInstanceName, guid)` | S_OK at once if already open. Null name, or none terminated in `0x7FFFFFFF`: `E_INVALIDARG`, line `0xB2`. Over 200 characters: `E_UNEXPECTED`, line `0xB6`. Exactly 200 passes that test and fails the copy with `0x8007007A`, line `0xB9`. `WmiOpenBlock(guid, 1, &m_hBlock)`, access 1 being `WMIGUID_QUERY`, line `0xBB` |
| `0x100007140` | `Close()` | `WmiCloseBlock` if open, closed state, empty name, frees the buffer. Safe to repeat |
| `0x1000075A4` | `GetCore(ppData, cbData)` | See below. The original's `Get<T>` is inlined and passes `sizeof(T)` |

`GetCore`:

1. Closed: `E_FAIL`, line `0x58`.
2. `WmiQuerySingleInstanceW` with size 0 and no buffer. Anything but `ERROR_INSUFFICIENT_BUFFER` is returned, line `0x8E` if a failure.
3. Grows the buffer if needed. Failure: `E_OUTOFMEMORY`, line `0x69`, with `m_cbBuffer` 0.
4. Reads, with the size of the whole buffer. Line `0x75`.
5. Under 0x40 bytes read, the header of `WNODE_SINGLE_INSTANCE`: `E_UNEXPECTED`, line `0x7A`.
6. Under `cbData + DataBlockOffset`: `E_UNEXPECTED`, line `0x83`. The sum is 64-bit, so a huge offset cannot wrap.
7. Copies `Version`, and returns a pointer at `DataBlockOffset`.

Win32 results become HRESULTs with a signed test, `result <= 0 ? result : (WORD)result | 0x80070000`, so a negative value passes through.

## Expected codes

Checks go through `MilInstrumentationCheckHR(5, list, n, hr, line)`, whose list holds codes that leave no capture record.

| Function | List |
|---|---|
| `Open` | `0x80070005`, `0x80071068` |
| `GetCore` | `0x8007106F`, `0x80071068`, `0x80071069` |

`0x80071068` to `0x8007106F` are `ERROR_WMI_GUID_NOT_FOUND`, `ERROR_WMI_INSTANCE_NOT_FOUND`, and so on: a monitor without the data.

## Relationships

`CWmiEdidInfo::GetEdidModes` and `GetEdidBasicDisplayParams` each own one on the stack. `WmiOpenBlock`, `WmiCloseBlock` and `WmiQuerySingleInstanceW` are delay imports of ADVAPI32.

## Open questions

None. `m_dwVersion`'s name is a guess from what it holds; nothing uses it. The name `Get<T>` is a guess (the symbol is only `GetCore`).
