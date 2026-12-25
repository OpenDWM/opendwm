// docs/CD3DVertexBuffer.md

#include "CD3DVertexBuffer.h"
#include "Instrumentation.h"

// 0x7FF4E10499C CD3DVertexBuffer::CD3DVertexBuffer
CD3DVertexBuffer::CD3DVertexBuffer(UINT cbVertex)
    : m_pVertices(nullptr), m_cVertices(0), m_cbVertex(cbVertex), m_cCapacity(0)
{
}

// 0x7FF4E11822C CD3DVertexBuffer::~CD3DVertexBuffer
// 0x7FF4E1578F4 CD3DVertexBufferDUV6::`scalar deleting destructor'
CD3DVertexBuffer::~CD3DVertexBuffer()
{
    WPF::g_pProcessHeap->Free(m_pVertices);
}

// 0x7FF4E0D5470 CD3DVertexBuffer::GetMultipleVertices
// Appends cVertices vertices. The binary is specialized for 4 (its only caller, the glyph painter); it grows the
// array unless more than cVertices are free.
HRESULT CD3DVertexBuffer::GetMultipleVertices(void **ppVertices, UINT cVertices)
{
    HRESULT hr = S_OK;
    if (m_cCapacity - m_cVertices <= cVertices)
    {
        hr = GrowVertexBufferSize(cVertices);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 81);
            return hr;
        }
    }
    *ppVertices = m_pVertices + m_cVertices * m_cbVertex;
    m_cVertices += cVertices;
    return hr;
}

// 0x7FF4E0FA950 CD3DVertexBuffer::GrowVertexBufferSize
// Doubles the capacity (from 4) until it exceeds capacity + cMin; at most 0xFFFE vertices. The new vertices are
// zeroed.
HRESULT CD3DVertexBuffer::GrowVertexBufferSize(UINT cMin)
{
    HRESULT hr;
    UINT cNew = m_cCapacity;
    UINT cTarget = m_cCapacity + cMin;
    do
    {
        UINT cOld = cNew;
        cNew *= 2;
        if (!cOld)
            cNew = 4;
    } while (cTarget >= cNew);

    if (cNew >= 0xFFFF)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 123);
        return hr;
    }

    void *pv = m_pVertices;
    hr = WPF::g_pProcessHeap->Realloc(&pv, cNew * m_cbVertex);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 129);
        return hr;
    }
    m_pVertices = (BYTE *)pv;
    memset(m_pVertices + m_cCapacity * m_cbVertex, 0, m_cbVertex * (cNew - m_cCapacity));
    m_cCapacity = cNew;
    return hr;
}
