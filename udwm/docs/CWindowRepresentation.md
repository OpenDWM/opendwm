# CWindowRepresentation

**Base:** none (plain value type) · **Implements:** none · **Size:** 0x10 bytes (16; 8-byte pointer plus DWORD kind, padded)
**Source:** `../shared/dll/udwm/export/classes/CWindowRepresentation.c` (1 function)

## Purpose
A small value that names "which window's visuals" a secondary representation draws. It is the pair (window, representation kind). `CSecondaryWindowRepresentation` embeds one at `+0x38` and reads it through `GetRepresentationWindowData()`. The actual lookup of the representation window is done by `CWindowData::GetRepresentationWindowData(kind)` (`CWindowData.c` line 771), which maps the kind to a window: kind 1 = the window itself; kind 2 = the object at `wd+0x130` (+0x18); kind 3 = the object at `wd+0x138` (+0x50). This class only forwards the call.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | CWindowData* | m_pWindowData | Window the representation is keyed on (the `CWindowData` the SWR was created for) |
| +0x08 | DWORD | m_kind | `WindowRepresentationType` value (1 = itself, 2 and 3 = derived windows). Read by `CWindowData::GetRepresentationWindowData` |
| +0x0C | | | padding |

## Vtable
None.

## Methods
### `CWindowData *CWindowRepresentation::GetRepresentationWindowData() const` — 0x7FF72FAD61C
```
return CWindowData::GetRepresentationWindowData(this->m_pWindowData, this->m_kind);
```
(`CWindowData::GetRepresentationWindowData(WindowRepresentationType)` at 0x7FF72FAD62C.) Returns the window whose top-level visual the representation should mirror.

## Constants, strings, registry values, messages
None in this class. The kind values are the `WindowRepresentationType` enum (see `CWindowData`).

## Relationships
- Embedded in `CSecondaryWindowRepresentation` at `+0x38` (kind DWORD at `+0x40`). `CSecondaryWindowRepresentation::OnRepresentationUpdated` compares the old and new values to decide whether the representation changed; `CWindowData::GetIdealWindowRepresentation(bool, CWindowRepresentation*)` fills it in.
- `CWindowData::GetIdealWindowRepresentationType()` supplies the kind (`CWindowData.c` line 520).

## Re-implementation notes
- Keep it as a POD `{ CWindowData* wd; DWORD kind; }` so it can be copied as 16 bytes, which the original does with `_mm_loadu_si128`.
- It does not own a reference to the window.

## Open questions
None open.

Resolved:
- ~~`WindowRepresentationType` values~~ resolved from use (`CWindowData.md`): 0 none, 1 live (TLW), 2 snapshot, 3 iconic. The enum's name is in the mangled symbols, its enumerator names are not; `/src` spells them by meaning.
