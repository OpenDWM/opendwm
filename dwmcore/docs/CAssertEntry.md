# CAssertEntry

**Base:** none · **Size:** 8 bytes (`{ DWORD a; DWORD b; }`) · **Source:** `export/classes/CAssertEntry.c` (1 function, 9 lines)

## Purpose
A two-DWORD record used by the assert/instrumentation code: an entry of the static assert list that `MilInstrumentationCheckHR`
style helpers consult (the list is a table of `(hit count, flags)` pairs, one per instrumentation site). The constructor only
zeroes the two fields. (The meaning of the two fields is a guess: `{ count, flags }`; the users are in `_global`, group 1.)

## Methods

**0x7FF4E0DCB00 `CAssertEntry()`**: `this->a = 0; this->b = 0`.

## Open questions
1. Confirm the field meanings from the `MilInstrumentationCheckHR` users in `_global.c`.
