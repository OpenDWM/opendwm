# D2DVector2

**Base:** none (plain value type) · **Implements:** none · **Size:** 8 bytes (`float x` @ +0x00, `float y` @ +0x04)
**Source:** `../shared/dll/udwm/export/classes/D2DVector2.c` (5 functions)

## Purpose
A 2-component float vector used for 2D positions, offsets and scale factors in udwm (window/visual positions, Flip3D tile offsets, mesh coordinates, `D3DXVec2TransformCoord` results). It has no vtable and no hidden state; the operators are plain member functions with the usual `this` pointer. Field access is `((float*)v)[0]` for x and `[1]` for y.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `float` | x | |
| +0x04 | `float` | y | |

## Vtable
None.

## Methods
All functions use single-precision arithmetic (no double promotion), except `operator/=`, which computes the reciprocal in double and then rounds it to float.

### `D2DVector2& D2DVector2::operator+=(const D2DVector2& rhs)` — 0x7FF72FDF560
```c
this->x += rhs.x;  this->y += rhs.y;  return this;
```

### `D2DVector2& D2DVector2::operator*=(float s)` — 0x7FF72FDF590
```c
this->x *= s;  this->y *= s;  return this;
```

### `D2DVector2& D2DVector2::operator/=(float s)` — 0x7FF72FDF5B0
```c
float r = (float)(1.0 / s);
this->x = r * this->x;  this->y = r * this->y;  return this;
```
Used by `D3DXVec2TransformCoord` (`_global.c` 0x7FF72FBD5D4), which calls `D2DVector2::operator/=` to divide by `w` when `|w - 1| > 1.1920929e-7` (the call arguments are missing in the pseudocode; the divisor is the transformed `w`).

### `D2DVector2 D2DVector2::operator+(const D2DVector2& rhs) const` — 0x7FF72FDF5DC
```c
out.x = this->x + rhs.x;  out.y = this->y + rhs.y;  return &out;
```
Pseudocode signature: `float* operator+(float *this, float *out, float *rhs)`; the result is returned as the `out` pointer. Callers dereference the returned pointer as a `QWORD` (`CFlip3D.c:2423`), so this is the sret-style convention of this build (see Open questions).

### `D2DVector2 D2DVector2::operator*(float s) const` — 0x7FF72FDF604
```c
out.x = s * this->x;  out.y = s * this->y;  return &out;       // same sret-style return as operator+
```

## Constants, strings, registry values, messages
None. The reciprocal in `operator/=` uses the double constant 1.0; the `D3DXVec2TransformCoord` threshold is `0.0000011920929` (=1.1920929e-6 float literal) and is in `_global.c`.

## Relationships
- **Used by:** `Flip3DWindow` (`operator+=`, `Flip3DWindow.c:164`), `CFlip3D` (`operator*` / `operator+` on D2DVector2 members at offsets +40 and +60 of a Flip3D-side object, `CFlip3D.c:2421-2423`; `operator*=` at `CFlip3D.c:2837-2838`), `CTopLevelWindow`/`CVisual` (via `D3DXVec2TransformCoord`, `_global.c`), `GetMonitorToWorldTransform` (`_global.c`, which writes the x/y pair of two D2DVector2 outputs).
- **Related types:** `D2DVector3` (12 bytes, `D2DVector3.md`), `D2DMatrix` (16 floats, row-major; in `_global.c`), `D2DQuaternion` (4 floats, in `_global.c`).

## Re-implementation notes
- Use a plain struct `{ float x, y; }` with `static_assert(sizeof == 8)`. Value-returning `operator+` and `operator*` are safe in C++; the original's sret-style return is an ABI detail, not a semantic one.
- Keep `operator/=` computing `1.0/s` in double before the float multiply, to match rounding bit-for-bit where it matters (`D3DXVec2TransformCoord` output).
- Do not add an epsilon or NaN check in the operators; the original has none.

## Open questions
None open.

Resolved:
- ~~Return convention~~ resolved (asm): MSVC x64 **member** functions that return a user-defined type always use a hidden return pointer, even for 8-byte structs. `this` is in `rcx`, the result buffer in `rdx`, operands in `r8`/`xmm2`, and `rax` = the result pointer (e.g. `D2DVector2::operator+` 0x7FF72FDF5DC, `D2DVector3::operator+` 0x7FF72FDF94C). Writing ordinary `D2DVector2 operator+(const D2DVector2&) const` in C++ reproduces this exactly.
- ~~`operator/=` in `D3DXVec2TransformCoord`~~ resolved (asm 0x7FF72FBD5D4): `out.xy = (x*m11 + y*m21 + m41, x*m12 + y*m22 + m42)` is stored first, then `w = x*m14 + y*m24 + m44`; if `|w - 1| > 2^-23` (`__real@34000000`), `out /= w` in place (`rcx` = `out`, `xmm1` = `w`). `operator/=(f)` computes one reciprocal `r = 1.0f/f` and multiplies each component by it.
