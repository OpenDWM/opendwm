#pragma once

// docs/TriangleWaffler.md: cuts triangles at the integer levels of a linear form ("waffling"), so that each piece lies
// within one level band; CHwTVertexBuffer::Builder chains up to four of them (BuildWafflePipeline) in front of the
// vertex buffer to cut the geometry along texture-repeat lines.

#include "dwmcore.h"

// A vertex: position and one attribute interpolated along the edges.
struct PointXYA
{
    float x;    // +0x00
    float y;    // +0x04
    float a;    // +0x08
};
static_assert(sizeof(PointXYA) == 0xC, "PointXYA layout");

// The triangle sink of the waffle pipeline (slot 0 only: no destructor in the vtable).
template <typename T>
class ITriangleSink
{
public:
    virtual HRESULT AddTriangle(const T &p0, const T &p1, const T &p2) = 0;    // +0x00
};

// Vtable 0x7FF4E1834B0 (AddTriangle). The object is 0x20 bytes; the builder fills the fields inline.
template <typename T>
class TriangleWaffler : public ITriangleSink<T>
{
public:
    TriangleWaffler() : m_rA(0), m_rB(0), m_rC(0), m_pSink(nullptr) {}

    HRESULT AddTriangle(const T &p0, const T &p1, const T &p2) override;

private:
    HRESULT SendTriangle(const T &p0, const T &p1, const T &p2);
    HRESULT SendQuad(const T &p0, const T &p1, const T &p2, const T &p3);
    HRESULT SendPent(const T &p0, const T &p1, const T &p2, const T &p3, const T &p4);

public:
    // The level function: s = m_rA * x + m_rB * y + m_rC.
    float m_rA;                 // +0x08
    float m_rB;                 // +0x0C
    float m_rC;                 // +0x10
    ITriangleSink<T> *m_pSink;  // +0x18 the next stage
};
static_assert(offsetof(TriangleWaffler<PointXYA>, m_pSink) == 0x18, "TriangleWaffler layout");
static_assert(sizeof(TriangleWaffler<PointXYA>) == 0x20, "TriangleWaffler layout");

HRESULT SortByScore(PointXYA &p0, PointXYA &p1, PointXYA &p2, float &s0, float &s1, float &s2);

extern template class TriangleWaffler<PointXYA>;
