# CHwConstantMilColorFColorSource
**Base:** `CHwConstantColorSource` (whole base; see `CHwConstantColorSource.md`) · **Implements:** as the base · **Size:** the base size (0x30); the colour is the base's colour block at +0x28
**Source:** export/classes/CHwConstantMilColorFColorSource.c (1 function)

## Purpose
A constant colour source whose colour is given directly as a MIL colour (`MilColorF`, a `D3DCOLORVALUE`-compatible 16-byte float colour) at construction. It is the solid-colour variant used by the MIL-side solid brush path; the only subclass method is `GetColor`, which returns the colour stored in the base colour block.

## Methods
### 0x7FF4E0EC09C `void GetColor(D3DCOLORVALUE &out)` (virtual, base slot 12)
`out = *(D3DCOLORVALUE*)(this + 0x28)` (16 bytes; the decompile copies `this+40`).

## Field layout
No fields of its own; the colour is `CHwConstantColorSource::m_color` at `+0x28` (see `CHwConstantColorSource.md`).

## Relationships
- Derived from `CHwConstantColorSource`. Its `GetColor` is the one used by `SendShaderData` / `SendVertexMapping` / `IsOpaque` of the base (through the virtual slot 12).

## Open questions
1. The constructor that stores the colour is not in this file (it is the base constructor plus a store by the caller); find the caller that creates this subclass (search `CHwConstantMilColorFColorSource::`).

## Re-implementation (layer 7b)
See CHwConstantColorSource.md: 0x38 bytes, colour +0x28.
