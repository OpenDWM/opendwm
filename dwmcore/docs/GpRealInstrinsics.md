# GpRealInstrinsics

**Base:** none (static helper) · **Size:** n/a. **Source:** `export/classes/GpRealInstrinsics.c` (1 function, `Pow` `0x7FF4E1052A0`).

## Purpose
A thin wrapper over the C runtime's power function for the geometry code, so that the gradient and geometry code call one
name for `pow` (the same function as `msvcrt` `pow`, see the CRT imports in the binary).

## Method
- `static double Pow(double x, double y)` (the decompiled signature is `Pow(this, Y, a3)`; the first argument is the base in
  `xmm0`): returns `pow(x, y)` through the CRT (`pow_0`). No special cases are added here.

## Open questions
1. The decompiled signature carries an unused third argument (`a3`); the real call sites pass two doubles. Confirm with
   the callers (gradient and geometry code) if the exact arity matters for re-implementation.
