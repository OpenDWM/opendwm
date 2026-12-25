# CMTALock

**Base:** none · **Size:** 0x31+ bytes (vptr `+0x00`, critical section `+0x08..+0x2F`, flag `+0x30`) · **Source:** `export/classes/CMTALock.c` (5 functions, 47 lines)

## Purpose
A lock that is only real on multithreaded-apartment (MTA) threads. Constructed on a thread: if the thread is **not** in a
single-threaded apartment, it initialises its critical section; on STA threads `Enter` / `Leave` do nothing (the apartment
already serialises calls). Used around shared state that can be touched from COM callbacks.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | `CMTALock::vftable` | |
| +0x08 | CRITICAL_SECTION | lock | only initialised when the ctor's apartment test says MTA |
| +0x30 | BYTE | `m_fLockInitialized` | set to 1 by `CCriticalSection::Init` (byte after the CS); cleared in dtor |

## Vtable
`CMTALock::vftable` (`0x7FF4E17ADD0`) has one slot: the vector deleting destructor (`0x7FF4E16C478`, frees through the
process heap). `Enter` and `Leave` are not virtual. Object size 0x38.

## Methods

**0x7FF4E0B5E68 `CMTALock()`**: vptr; flag byte `+0x30 = 0`; `if (!IsSTApartment()) CCriticalSection::Init(this+0x08)`.

**0x7FF4E0B5E9C `IsSTApartment()`**: `CoGetObjectContext(IID_IComThreadingInfo, &p)`. If it succeeds,
`p->GetCurrentApartmentType(&t)` (vtable slot 3, `+0x18`); `t == 1` (`APTTYPE_MTA`) or `t == 2` (`APTTYPE_NA`) returns **0**.
Everything else (`APTTYPE_STA` 0, `APTTYPE_MAINSTA` 3, a failed call, no apartment at all) returns **1**. So the name is
right: the lock is real only on MTA and neutral threads. Releases `p`. `CoGetObjectContext` is the original's only
delay-loaded import (`ole32`).

**0x7FF4E0B5ED8 `~CMTALock()`**: vptr; if flag set, `DeleteCriticalSection(+0x08)` and clear the flag.

**0x7FF4E0BBD90 `Enter()`**: if flag set, `EnterCriticalSection(+0x08)`. **0x7FF4E0C0FC8 `Leave()`**: the matching `LeaveCriticalSection`.

## Relationships
Uses `CCriticalSection::Init` (`0x7FF4E0FA5A0`) and the COM apartment API (`ole32`: `CoGetObjectContext`).

## Open questions
None (the `APTTYPE` mapping was read from the asm).
