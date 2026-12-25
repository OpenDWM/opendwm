#pragma once

// docs/CD3DVertexBuffer.md: a growable system-memory vertex array (the device's two scratch buffers at +0x12B8 and
// +0x1308, strides 0x20 and 0x40). Not a D3D resource.

#include "WPF.h"

class CD3DVertexBuffer
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    explicit CD3DVertexBuffer(UINT cbVertex);
    // Vtable 0x7FF4E17F990 (CD3DVertexBufferDUV6: the destructor only).
    virtual ~CD3DVertexBuffer();

    void Clear() { m_cVertices = 0; }
    BYTE *GetVertices() const { return m_pVertices; }
    UINT GetCount() const { return m_cVertices; }
    UINT GetStride() const { return m_cbVertex; }
    HRESULT GetMultipleVertices(void **ppVertices, UINT cVertices);

protected:
    HRESULT GrowVertexBufferSize(UINT cMin);

    BYTE *m_pVertices;          // +0x08
    UINT m_cVertices;           // +0x10
    UINT m_cbVertex;            // +0x14
    UINT m_cCapacity;           // +0x18
};
static_assert(sizeof(CD3DVertexBuffer) == 0x20, "CD3DVertexBuffer layout");
