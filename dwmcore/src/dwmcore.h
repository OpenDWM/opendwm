#pragma once

// Common includes and basic types of the re-implementation. Every source file includes this first (directly or through
// its class header).

#include <windows.h>
#include <unknwn.h>
#include <stddef.h>
#include <string.h>
#include <math.h>
#include <float.h>

// C4324 (structure padded due to an alignment specifier): the 16-byte aligned SLIST entries of the D3D resources pad
// their classes on purpose.
#pragma warning(disable : 4324)

// Placement new without <new> (no C++ standard library in this build). Same guard as vcruntime_new.h.
#ifndef __PLACEMENT_NEW_INLINE
#define __PLACEMENT_NEW_INLINE
inline void *__cdecl operator new(size_t, void *pv) noexcept { return pv; }
inline void __cdecl operator delete(void *, void *) noexcept {}
#endif

// ---------------------------------------------------------------------------------------------------------------------
// Basic MIL value types (the PDB's names; layouts from their uses).

struct MilPoint2F
{
    float X, Y;
};

struct MilPoint2D
{
    double X, Y;
};

struct MilRectF
{
    float left, top, right, bottom;
};

struct MilRectU
{
    UINT left, top, right, bottom;
};

struct MilPointAndSizeF
{
    float X, Y, Width, Height;
};

struct MilPointAndSizeL
{
    int X, Y, Width, Height;
};

struct MilSizeD
{
    double Width, Height;
};

#ifndef D3DCOLORVALUE_DEFINED
typedef struct _D3DCOLORVALUE
{
    float r, g, b, a;
} D3DCOLORVALUE;
#define D3DCOLORVALUE_DEFINED
#endif

static_assert(sizeof(MilPoint2F) == 8, "MilPoint2F");
static_assert(sizeof(MilRectF) == 16, "MilRectF");
static_assert(sizeof(MilPointAndSizeL) == 16, "MilPointAndSizeL");
