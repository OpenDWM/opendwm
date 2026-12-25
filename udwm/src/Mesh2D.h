#pragma once

#include "DynArrayImpl.h"
#include "D2DVector3.h"

// Per-vertex texture coordinates in source texels.
struct Mesh2DTexCoord
{
    double u;
    double v;
};

// docs/Mesh2D.md: CPU-side accumulator for a 2D triangle mesh before it is sent to dwmcore.
struct Mesh2D
{
    Mesh2D() : m_z(0.0f), m_pClip(nullptr) {}

    void Reset();

    DynArray<D2DVector3> m_positions;   // +0x00 x, y, z (z = m_z)
    DynArray<Mesh2DTexCoord> m_texcoords;   // +0x20 16 bytes per vertex
    DynArray<UINT> m_indices;           // +0x40 6 per quad
    DynArray<DWORD> m_colors;           // +0x60 premultiplied ARGB per vertex
    float m_z;                          // +0x80 z of every position, 0.5 after Reset
    const RECT *m_pClip;                // +0x88 clip (visual coordinates) applied by CMeshImage::AppendMeshRect, or NULL
};
static_assert(offsetof(Mesh2D, m_colors) == 0x60, "Mesh2D layout");
static_assert(offsetof(Mesh2D, m_z) == 0x80, "Mesh2D layout");
static_assert(sizeof(Mesh2D) == 0x90, "Mesh2D layout");
