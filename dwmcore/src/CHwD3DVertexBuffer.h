#pragma once

// docs/CHwD3DVertexBuffer.md: the device's dynamic vertex buffer (640,032 bytes), written through
// CHwD3DBufferSpaceLocator chunks (CD3DDeviceLevel1::DrawPrimitiveUP, the indexed path).

#include "CD3DResource.h"
#include "CHwD3DBufferSpaceLocator.h"
#include "CHwRenderStateManager.h"

class CD3DDeviceLevel1;

class CHwD3DVertexBuffer : public CD3DResource, public CHwD3DBufferSpaceLocator
{
public:
    // Vtable 0x7FF4E175A08 (folded with CHwD3DIndexBuffer's).
    void ReleaseD3DResources() override;

    static HRESULT Create(CD3DResourceManager *pManager, CD3DDeviceLevel1 *pDevice, UINT cbBuffer,
                          CHwD3DVertexBuffer **const ppBuffer);

    HRESULT Lock(UINT cVertices, UINT cbVertex, void **const ppvData, UINT *const puFirstVertex);
    void Unlock(UINT cVertices);

    const D3D10VertexBufferState &GetStreamSourceState() const { return m_streamSource; }
    UINT GetBufferSize() const { return m_cbBuffer; }
    bool IsLocked() const { return m_fLocked; }

    explicit CHwD3DVertexBuffer(UINT cbBuffer);    // use Create
    ~CHwD3DVertexBuffer() override;

private:
    HRESULT Init(CD3DResourceManager *pManager, CD3DDeviceLevel1 *pDevice);

    ID3D10Buffer *m_pBuffer;                    // +0x60
    D3D10VertexBufferState m_streamSource;      // +0x68 the buffer (not AddRef'd), the stride of the last lock, 0
    bool m_fLocked;                             // +0x78
};
static_assert(sizeof(CHwD3DVertexBuffer) == 0x80, "CHwD3DVertexBuffer layout");
