#pragma once

// The receiver of a fill tessellator's output (docs/CFillTessellator.md): CHwTVertexBuffer<...>::Builder implements it
// (layer 7). Slot order from the builder's vtable (0x7FF4E17A9C0); the first two are the mesh path's.

#include "dwmcore.h"

class MILMatrix3x2;

struct IGeometrySink
{
    virtual HRESULT AddIndexedVertices(UINT cVertices, const void *pVertexBuffer, UINT cbVertexStride,
                                       DWORD vertexFormat, UINT cIndices, const UINT *puIndexBuffer) = 0;   // +0x00
    virtual void SetTransformMapping(const MILMatrix3x2 &mat2DTransform) = 0;                               // +0x08
    virtual HRESULT AddTriangle(MilPoint2F *pPoints) = 0;                       // +0x10 three points
    virtual HRESULT AddParallelogram(const MilPoint2F *pPoints) = 0;            // +0x18 four points
};
