# CDwmWinSqm

**Base:** none · **Implements:** none · **Size:** 0xA38 bytes (inferred: the last field ends at +0xA38; the object is the single global `g_DwmWinSqmInstance` at `0x7FF72FE9140`, typed `class CDwmWinSqm` in `globals.txt`)
**Source:** `../shared/dll/udwm/export/classes/CDwmWinSqm.c` (16 functions; the globals and the object initialiser are in `_global.c`)

## Purpose
`CDwmWinSqm` collects Windows SQM (Customer Experience) telemetry for DWM window activity: how many windows exist, how many are minimised, the time-weighted average minimised fraction, the names of applications that create windows (two capped lists), and Flip3D use. It is a singleton. Its methods take `this`, but every call passes the address of the global object (`(CDwmWinSqm*)&g_DwmWinSqmInstance`, `g_DwmWinSqmInstance`), and the pseudocode reads the fields as globals, so the object is effectively a plain struct. Telemetry is only emitted when `WinSqmIsOptedIn_CachedInDwm()` is true (the callers in `CWindowList`, `CFlip3D` check it first).

Data is recorded through `ntdll!WinSqmAddToStream` (undocumented) and `ntdll!WinSqmIncrementDWORD` (undocumented), via the thunks `WinSqmAddToStream_0` / `WinSqmIncrementDWORD_0` in `_global.c`.

## Field layout (the object at `g_DwmWinSqmInstance`)
| Offset | Type | Global | Name | Notes |
|--------|------|--------|------|-------|
| +0x000 | `WCHAR[10][64]` (0x500) | `g_DwmWinSqmInstance` | appNamesA | ring of app-name strings for "class A" (flag bit 3 of the window); 63 chars + NUL each |
| +0x500 | `BYTE` | `byte_7FF72FE9640` | wrapA | becomes 1 after the first wrap of the ring |
| +0x504 | `DWORD` | `dword_7FF72FE9644` | countA | next slot index 0..9 |
| +0x508 | `WCHAR[10][64]` (0x500) | `unk_7FF72FE9648` (`word_…`) | appNamesB | ring for "class B" (the desktop-manager condition) |
| +0xA08 | `BYTE` | `byte_7FF72FE9B48` | wrapB | |
| +0xA0C | `DWORD` | `dword_7FF72FE9B4C` | countB | |
| +0xA10 | `DWORD` | `dword_7FF72FE9B50` | minimizedCount | number of minimised windows (++/-- from `WindowMinimized` / `MinimizedWindowRestored`, and from create/destroy when style has WS_MINIMIZE) |
| +0xA14 | `DWORD` | `dword_7FF72FE9B54` | windowCount | number of tracked top-level app windows |
| +0xA18 | `DWORD` | `dword_7FF72FE9B58` | eventCounter | gate: every 50th event triggers a ratio record |
| +0xA1C | `DWORD` | `dword_7FF72FE9B5C` | lastRecordTick | `GetTickCount` at the last ratio record; 0 = not yet set |
| +0xA20 | `DWORD` | `dword_7FF72FE9B60` | lastSampleTick | previous sample time used by `AdjustTimeScaledCount` (set to the new tick, see open questions) |
| +0xA28 | `double` | `qword_7FF72FE9B68` | accMinimized | Σ (dt × minimizedCount), reset at each ratio record |
| +0xA30 | `double` | `qword_7FF72FE9B70` | accWindows | Σ (dt × windowCount), reset at each ratio record |

Initialisation: `_dynamic_initializer_for__g_DwmWinSqmInstance__` (`_global.c` 0x7FF72FBA3FC) zeroes both 0x500-byte tables and clears the two wrap bytes. The other fields are zero from `.data`.

## Vtable
None.

## Methods

### `char CDwmWinSqm::TestCounter(void)` — 0x7FF72FAB018
```c
if (++eventCounter == 50) { eventCounter = 0; return 1; }
return 0;
```
Gate for `RecordMinimizedWndRatio`. Called once after each create/destroy/minimise/restore event.

### `void CDwmWinSqm::AdjustTimeScaledCount(void)` — 0x7FF72FAB038
Integrates the two counters over wall-clock time.
```c
DWORD now = GetTickCount();
DWORD prev;
if (lastRecordTick != 0) prev = lastSampleTick;
else { lastRecordTick = now; prev = now; }
DWORD dt = GetTickCountDifference(now, prev);
lastSampleTick = now;                                   // asm: now kept in r11d across the call (LTCG)
accMinimized += (double)(DWORD)(dt * minimizedCount);   // 32-bit product, zero-extended (unsigned) to double
accWindows   += (double)(DWORD)(dt * windowCount);
```
Note the integer product is 32-bit (`unsigned int * unsigned int`), so it wraps for large `dt`.

### `DWORD CDwmWinSqm::GetTickCountDifference(DWORD now, DWORD prev)` — 0x7FF72FAB0C8
```c
if (now < prev) return now - prev - 1;     // wrap case: one less than the modular difference (quirk, see open questions)
return now - prev;
```
`this` is unused.

### `bool CDwmWinSqm::IsTopLevelAppWindow(CWindowData* w)` — 0x7FF72FB1420
```c
if (!w->hwnd)                               return false;        // +0x28
if (w->hwnd == GetDesktopWindow())          return false;
if (!(w->exStyle & WS_EX_APPWINDOW) && (w->exStyle & (WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW))) return false;   // 0x40000 / 0x08000080
if (!w->p120 || !w->p20 || !(w->style & WS_VISIBLE) ||
    (!(w->exStyle & WS_EX_APPWINDOW) && w->p1A8))   return false;
return true;
```
Where `w->style` is the DWORD at +0x64 (bit 28 = WS_VISIBLE 0x10000000 checked), `w->exStyle` is the DWORD at +0x68. `p120` is the `CTopLevelWindow*` (+0x120; HideWindow/RestoreWindow use it), `p20` is an object pointer at +0x20 (role unknown), `p1A8` is a pointer at +0x1A8 (role unknown; non-null excludes windows without APPWINDOW).

### `void CDwmWinSqm::WindowCreated(CWindowData* w)` — 0x7FF72FB2320
```c
AdjustTimeScaledCount();
windowCount++;                                           // +0xA14
if (w->style & WS_MINIMIZE /*0x20000000, bit 29*/) minimizedCount++;   // +0xA10
WCHAR name[64] = {0}; WCHAR exe[261] = {0};
if (GetAppName(w, name, exe) >= 0) {                     // only succeeds (>= 0); truncated names are skipped
    if (w->flags1D0 & 8) {                               // +0x1D0 bit 3
        RingInsert(A, name);                             // ring A: RecordAppName(name, 3338) only if the name was new
    } else if ((DM->+0x320 > 0x78 || DM->+0x324 > 0x78) &&
               (DM->+0x318 & 2) &&
               (DM->+0x290 != 1.0 || DM->+0x298 != 1.0)) {  // DM = CDesktopManager::s_pDesktopManagerInstance
        RingInsert(B, name);                             // ring B: RecordAppName(name, 3346) only if the name was new
        WinSqmIncrementDWORD_0( /* args elided in pseudocode */ );   // unconditional in this branch
    }
}
if (TestCounter()) RecordMinimizedWndRatio();
```
Ring insert (both tables): `n = wrap ? 10 : count;` search slots `0..n-1` with `lstrcmpW`; if found nothing is written. If not found (or n == 0), copy the name into slot `count` (at most 63 characters + NUL), then `if (count >= 9) { count = 0; wrap = wrap ? wrap : 1; } else count++;`. So a ring of 10 names, first-come.

### `HRESULT CDwmWinSqm::GetAppName(CWindowData* w, WCHAR name[64], WCHAR exe[261])` — 0x7FF72FB24E0
```c
DWORD pid = 0;  HRESULT hr = E_FAIL;  // 0x80004005
GetWindowThreadProcessId(w->hwnd, &pid);
HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION /*0x1000*/, FALSE, pid);
if (h) {
    DWORD size = 260;
    if (QueryFullProcessImageNameW(h, 0, exe, &size)) {
        if (size < 0x105) exe[size] = 0;
        WCHAR *base = wcsrchr(exe, L'\\');
        if (base && (base - exe) < 0x103) {
            copy base+1 .. into name, at most 63 chars + NUL;
            hr = 0;                                                  // S_OK
            if (63 chars were copied and the string did not end) { name[63] = 0; hr = 0x8007007A; }  // ERROR_INSUFFICIENT_BUFFER
        }
    }
    CloseHandle(h);
}
return hr;
```
Caller passes `(w, name, 0x40, exe, 0x105)`; the pseudocode drops the last two arguments but the sizes are 64 and 261 WCHARs.

### `void CDwmWinSqm::RecordAppName(WCHAR* name, DWORD eventId)` — 0x7FF72FB3E30
```c
struct { int t0=2; const WCHAR* s0; int t1=2; const WCHAR* s1; int t2=2; const WCHAR* s2; } data;
s0 = (name && *name) ? name : L"(null)";
s1 = (local1 non-empty) ? local1 : L"(null)";   // local1 is never written in the pseudocode -> always "(null)"
s2 = (local2 non-empty) ? local2 : L"(null)";   // same
WinSqmAddToStream(NULL, eventId, 3 /*cEntries*/, (SQM_STREAM_ENTRY*)&data);   // asm: rcx=0, edx=id, r8d=3, r9=&data
```
So the record carries the executable name in entry 0 and two strings that are **always** `L"(null)"`. Confirmed in the asm: the function makes only three `memset` calls and the `WinSqmAddToStream` call, so nothing ever fills the two 64-WCHAR locals. The original source probably had code there that was compiled out. Reproduce the `(null)` strings.

### `void CDwmWinSqm::WindowDestroyed(CWindowData* w)` — 0x7FF72FBBCEC
```c
AdjustTimeScaledCount();
windowCount--;
if (w->style & WS_MINIMIZE) minimizedCount--;
if (TestCounter()) RecordMinimizedWndRatio();
```

### `void CDwmWinSqm::WindowMinimized(void)` — 0x7FF72FBF688
```c
AdjustTimeScaledCount();  minimizedCount++;  if (TestCounter()) RecordMinimizedWndRatio();
```

### `void CDwmWinSqm::MinimizedWindowRestored(void)` — 0x7FF72FBF784
```c
AdjustTimeScaledCount();  minimizedCount--;  if (TestCounter()) RecordMinimizedWndRatio();
```

### `void CDwmWinSqm::RecordMinimizedWndRatio(void)` — 0x7FF72FC4110
```c
DWORD now = GetTickCount();
int dt = GetTickCountDifference(now, lastRecordTick);     // unsigned; the pseudocode stores into int
if (dt) {
    int ratioA = (int)(float)(accMinimized / dt + 0.5);   // rounded average minimised count
    int ratioB = (int)(float)(accWindows   / dt + 0.5);   // rounded average window count
    SQM_STREAM_ENTRY e[2] = { {1 /*DWORD*/, ratioA}, {1, ratioB} };
    WinSqmAddToStream(NULL, 3332 /*0xD04*/, 2, e);        // asm 0x7FF72FC4160..0x7FF72FC41B6
}
lastRecordTick = now;  accMinimized = 0.0;  accWindows = 0.0;
```
Both ratios are sent (confirmed in the asm; Hex-Rays had folded the entry array into fake scalar arguments). The `+ 0.5` is a float (`__real@3f000000`).

### `void CDwmWinSqm::Flip3dInvoked(void)` — 0x7FF72FDC954
`WinSqmIncrementDWORD_0(0, 5642 /*0x160A*/, 1);`

## Constants, strings, registry values, messages
- Window style bits (read from CWindowData): `WS_MINIMIZE` 0x20000000 (bit 29 of +0x64), `WS_VISIBLE` 0x10000000 (bit 28 of +0x64); extended style at +0x68: `WS_EX_APPWINDOW` 0x00040000, `WS_EX_TOOLWINDOW` 0x00000080, `WS_EX_NOACTIVATE` 0x08000000 (checked as the mask 0x08000080).
- Desktop-manager fields read by `WindowCreated` (CDesktopManager `s_pDesktopManagerInstance`): `+0x290` double (scale X, compared with 1.0), `+0x298` double (scale Y), `+0x318` DWORD flags (bit 1 = 0x2), `+0x320` and `+0x324` DWORDs (compared with 0x78 = 120). (Names are guesses; the owning group documents CDesktopManager.)
- SQM event IDs: 3332 (0xD04, minimised-window ratio, 2 DWORD entries), 3338 (0xD0A, app name, class A), 3346 (0xD12, app name, class B), 5642 (0x160A, Flip3D invoked, `WinSqmIncrementDWORD`), 3347 (0xD13, `WinSqmIncrementDWORD` in `WindowCreated`); 4017 (0xFB1) is used by `CDesktopManager` (`WinSqmAddToStream_0(0, 4017, 1, data)`).
- Limits: 10 names per ring, 63 characters per name, 0x105 (261) WCHAR process path buffer, `PROCESS_QUERY_LIMITED_INFORMATION` 0x1000.
- HRESULTs: `E_FAIL` (0x80004005, initial value of `GetAppName`), `ERROR_INSUFFICIENT_BUFFER` 0x8007007A (name truncated).
- String: `L"(null)"` placeholder.

## Relationships
- Callers: `CWindowList` (`WindowCreated`, `WindowDestroyed`, `WindowMinimized`, `MinimizedWindowRestored`, `IsTopLevelAppWindow`; all guarded by `WinSqmIsOptedIn_CachedInDwm()`, `CWindowList.c:116, 1914-1918, 2249, 2624`), `CFlip3D` (`Flip3dInvoked`, `CFlip3D.c:671`).
- Reads `CWindowData` (style at +0x64, exStyle at +0x68, hwnd at +0x28, minimised state at +0x1D2 bit 6 is tested by the caller, `TopLevelWindow` pointer at +0x120, `CTopLevelWindow3D` at +0x128) and `CDesktopManager::s_pDesktopManagerInstance`.
- Uses the global `WinSqmIsOptedIn` (`_global.c`, cached in `byte_7FF72FE9089`).
- Imports: `GetTickCount`, `GetWindowThreadProcessId`, `OpenProcess`, `QueryFullProcessImageNameW`, `CloseHandle`, `GetDesktopWindow`, `lstrcmpW`, `wcsrchr`; ntdll `WinSqmAddToStream`, `WinSqmIncrementDWORD`.

## Re-implementation notes
- Keep the singleton as a static object of 0xA38 bytes with the field offsets above (`static_assert` the offsets of `minimizedCount`, `windowCount`, `accMinimized`). The rewrite can make `this` real rather than aliasing globals, as long as the layout is kept.
- `GetTickCountDifference`: the original subtracts 1 in the wrap branch (a one-tick error, `udwm.md` §16.9). `/src` returns the modular difference (`BUG FIX` comment).
- Ring A is filled for DPI-aware windows (`+0x1D0 & 8` = `WD0_DPIAWARE`), ring B for DPI-scaled windows above 120 DPI when DPI scaling is on (`+0x318 & 2` = `DWM_PREF_USE_DPI_SCALING`, `+0x320/+0x324` = DPI, `+0x290/+0x298` = scale).
- Integer product `dt * count` must stay 32-bit unsigned, then cast to `int`, then to double (overflow behaviour is part of the telemetry).
- `RecordAppName` sends the name in field 0 and `(null)` in fields 1 and 2 (matching the pseudocode).
- Telemetry must be gated by `WinSqmIsOptedIn_CachedInDwm()` at the call sites (not inside these methods).

## Open questions
None open.

Resolved:
- ~~`WinSqmIncrementDWORD` ID in `WindowCreated`~~ resolved (asm 0x7FF72FD0434): `WinSqmIncrementDWORD(NULL, 3347 /*0xD13*/, r12d)`, i.e. datapoint 3347, incremented by the value held in `r12d`.
- ~~`RecordAppName` placeholders~~ resolved: never written (confirmed in the asm), so always `(null)`.
- ~~`ratioB` sent?~~ resolved: yes, as the second entry of the same 3332 record.
- ~~`WinSqmAddToStream` arguments~~ resolved: `(HANDLE session = NULL, DWORD datapointId, DWORD cEntries, SQM_STREAM_ENTRY* entries)`, where an entry is 16 bytes `{DWORD type; DWORD pad; union {DWORD dw; LPCWSTR sz;}}`, type 1 = DWORD and type 2 = string. The "type 3" was the entry count. Hex-Rays shows extra fake arguments taken from the entry array.
- ~~`lastSampleTick`~~ confirmed: `= now`, held in `r11d` across `GetTickCountDifference` (0x7FF72FAB049/0x7FF72FAB06D).
- ~~Meaning of `p20` and `p1A8`~~ resolved: `CWindowData+0x20` is the sprite handle and `+0x1A8` the owner record, so owned windows without `WS_EX_APPWINDOW` are not app windows.
