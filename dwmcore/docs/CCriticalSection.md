# CCriticalSection

**Base:** none (static helper) · **Size:** the wrapped `CRITICAL_SECTION` is 0x28 bytes (x64) · **Source:** `export/classes/CCriticalSection.c` (1 function, 25 lines)

## Purpose
Initialises a `CRITICAL_SECTION` with `InitializeCriticalSectionAndSpinCount(cs, 0)` and records success in the byte
that follows it. Every owner in group 2 uses this convention: a lock object is `CRITICAL_SECTION` followed by an
"initialised" byte at `cs + 0x28`, so a destructor can call `DeleteCriticalSection` only when `Init` ran. Examples:
`CMilChannel` (`+0x60` lock with flag at `+0x88`; `+0xD8` lock with flag at `+0x100`), `CMTALock` (`+0x08` lock with
flag at `+0x30`).

## Methods

**0x7FF4E0FA5A0 `CCriticalSection::Init(LPCRITICAL_SECTION cs)`**: `SetLastError(0)`; `InitializeCriticalSectionAndSpinCount(cs, 0)`.
On success writes `1` to the byte at `cs+0x28`, returns 0. On failure maps `GetLastError()` to an HRESULT (`0x80070000 | code`,
or the raw value if `<= 0`, or `0x88980003` WGXERR_WIN32ERROR when the result is not a failure), traces it (`DoStackCapture(hr, 0x44)`)
and returns it. The flag byte is left unchanged on failure.

## Relationships
Used by `CMilChannel::Initialize`, `CMilConnection::InitializeClientTransport`, `CMTALock`, `CMilChannel::Initialize`.
Destruction sites check the flag byte and call `DeleteCriticalSection`, then clear it.

## Open questions
None.
