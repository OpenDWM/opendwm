# D2DVector3

**Base:** none (plain value type) · **Implements:** none · **Size:** 12 bytes (`float x` @ +0x00, `float y` @ +0x04, `float z` @ +0x08)
**Source:** `../shared/dll/udwm/export/classes/D2DVector3.c` (7 functions: 1 ctor, 6 operators)

## Purpose
A 3-component float vector used by udwm's 3D path: Flip3D and top-level-window 3D transforms (`D2DMatrixLookAtRH`, `D3DXVec3TransformCoord`, `IntersectRayTriangle`), `CMesh2DVisual`/`Mesh2D` vertex positions (12-byte stride), and the `D3DXVec3*` helpers in `_global.c`. No vtable, no hidden state.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `float` | x | |
| +0x04 | `float` | y | |
| +0x08 | `float` | z | |

Sizeof 12 is the stride used by `Mesh2D` positions (`DynArrayImpl` element size 12, see `DynArrayImpl.md`) and by `D3DXVec3TransformCoordArray`.

## Vtable
None.

## Methods
Operators that return a vector follow the sret-style convention of this build: the result is written through the explicit output argument (`a2`) and the callee's return value is the `__int64` placeholder (rdx). Callers use the output pointer, not the return value (Hex-Rays shows `D2DVector3::operator*` results reused as the `this` of the next call in `CFlip3D.c:2319-2327`).

### `D2DVector3::D2DVector3(float x, float y, float z)` — 0x7FF72FAC108 (constructor)
```c
this->x = x;  this->y = y;  this->z = z;  return this;
```
Used with constant triples `(0,0,0)`, `(0,0,1)`, `(0,1,0)` (`CFlip3D.c:1284, 1878-1880`, `CTopLevelWindow3D.c:546-548`).

### `D2DVector3& D2DVector3::operator/=(float s)` — 0x7FF72FDF914
```c
float r = (float)(1.0 / s);              // pseudocode: float v3 = 1.0 / a2 (double division, rounded to float)
this->x = r * this->x;
this->y = r * this->y;
this->z = r * this->z;
return this;
```
Used by `D3DXVec3TransformCoord` (`_global.c` 0x7FF72FDF6B8) for the homogeneous divide when `|w - 1| > 1.1920929e-7`, and by `D3DXVec3TransformCoordArray` (per element).

### `D2DVector3 D2DVector3::operator+(const D2DVector3& rhs) const` — 0x7FF72FDF94C
```c
out = D2DVector3(this->x + rhs.x, this->y + rhs.y, this->z + rhs.z);
```
Pseudocode: `__int64 operator+(float *this, D2DVector3 *out, float *rhs)`. Calls the constructor.

### `D2DVector3 D2DVector3::operator-(const D2DVector3& rhs) const` — 0x7FF72FDF990
```c
out = D2DVector3(this->x - rhs.x, this->y - rhs.y, this->z - rhs.z);
```
Used in `IntersectRayTriangle` (`_global.c` 0x7FF72FD2078) for edge vectors.

### `D2DVector3 D2DVector3::operator*(float s) const` — 0x7FF72FDF9CC
```c
out = D2DVector3(s * this->x, s * this->y, s * this->z);
```

### `D2DVector3 D2DVector3::operator/(float s) const` — 0x7FF72FDF9FC
```c
float r = (float)(1.0 / s);
out = D2DVector3(r * this->x, r * this->y, r * this->z);
```
`D3DXVec3Normalize` (`_global.c` 0x7FF72FACB30) calls `operator/` with `s = sqrtf(LengthSq)` to normalise (the pseudocode drops the sqrt argument; it is `operator/(a2, out, sqrt(lenSq))`).

## Constants, strings, registry values, messages
None. Threshold constants live in the callers: `0.0000011920929` (=1.1920929e-6, float literal) in `D3DXVec3TransformCoord`/`D3DXVec3TransformCoordArray`.

## Relationships
- **Math helpers in `_global.c`** that operate on this type: `D3DXVec3Cross` (0x7FF72FABD7C), `D3DXVec3Subtract` (0x7FF72FABDFC), `D3DXVec3Dot` (0x7FF72FAC260), `D3DXVec3Normalize` (0x7FF72FACB30), `D3DXVec3LengthSq` (0x7FF72FACB90), `D3DXVec3TransformCoord` (0x7FF72FDF6B8), `D3DXVec3TransformCoordArray` (0x7FF72FDF7CC), `D3DXVec3ProjectArray` (0x7FF72FDFA38), `D3DXVec3BaryCentric` (0x7FF72FDF624), `IntersectRayTriangle` (0x7FF72FD2078), `D2DMatrixLookAtRH` (0x7FF72FAC120).
- **Users:** `CFlip3D` (heavy: 13 operator sites, `CFlip3D.c:1284-2327`), `CTopLevelWindow3D` (camera/look-at), `CMesh2DVisual` / `CTopLevelMesh2DVisual` (positions), `CDrawScene3DInstruction` (3D draw).
- **Related:** `D2DVector2` (`D2DVector2.md`), `D2DMatrix` (16 floats row-major), `D2DQuaternion` (4 floats).

## Re-implementation notes
- Plain struct `{ float x, y, z; }`, `static_assert(sizeof == 12)`. Keep the `float` precision: the original accumulates in float with explicit casts (`(float)(1.0 / s)`), which changes results if promoted to double.
- `operator/=` and `operator/` all use the same value `(float)(1.0 / s)` (the reciprocal is computed in double and rounded to float once); a single `float r` is equivalent.
- The constructor-returns-`this` form is how the original builds results; a value-returning `operator+` is equivalent.

## Open questions
None open.

Resolved:
- ~~Hidden-return convention~~ resolved (asm): MSVC x64 **member** functions that return a user-defined type always use a hidden return pointer, even for 8-byte structs. `this` is in `rcx`, the result buffer in `rdx`, operands in `r8`/`xmm2`, and `rax` = the result pointer (e.g. `D2DVector2::operator+` 0x7FF72FDF5DC, `D2DVector3::operator+` 0x7FF72FDF94C). Writing ordinary `D2DVector2 operator+(const D2DVector2&) const` in C++ reproduces this exactly. (`operator+` relies on `rdx` surviving its call to the `D2DVector3(float,float,float)` ctor, another LTCG cross-call register.)
- ~~Reciprocal in `operator/=`~~ resolved (asm 0x7FF72FDF914): a single `r = 1.0f / f` (single precision, `divss`), then `x*=r, y*=r, z*=r`.
- ~~`D3DXVec3Normalize` divisor~~ resolved (asm 0x7FF72FACB30): `l2 = LengthSq(in)`. If `|l2 - 1| <= 2^-23`, copy `in` to `out` (if they differ). Else if `l2 > FLT_MIN` (`__real@00800000`), `out = in / sqrtf(l2)` (the divisor goes in `xmm2`, the third parameter slot after `this`/sret). Else `out = (0,0,0)`. Returns `out`.
