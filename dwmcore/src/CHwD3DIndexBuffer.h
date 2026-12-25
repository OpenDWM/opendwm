#pragma once

// docs/CHwD3DIndexBuffer.md: the device's dynamic 16-bit index buffer (120,006 bytes).

#include "CD3DResource.h"
#include "CHwD3DBufferSpaceLocator.h"
#include "CHwRenderStateManager.h"

class CD3DDeviceLevel1;

class CHwD3DIndexBuffer : public CD3DResource, public CHwD3DBufferSpaceLocator
{
public:
    // Vtable 0x7FF4E175A08.
    void ReleaseD3DResources() override;

    static HRESULT Create(CD3DResourceManager *pManager, CD3DDeviceLevel1 *pDevice, UINT cbBuffer,
                          CHwD3DIndexBuffer **const ppBuffer);

    HRESULT Lock(UINT cIndices, WORD **const ppwData, UINT *puFirstIndex);
    void Unlock();
    HRESULT CopyFromInputBuffer(const UINT *rguIndices, UINT cIndices, UINT *const puFirstIndex);

    const D3D10IndexBufferState &GetIndicesState() const { return m_indices; }

    explicit CHwD3DIndexBuffer(UINT cbBuffer);     // use Create
    ~CHwD3DIndexBuffer() override;

private:
    HRESULT Init(CD3DResourceManager *pManager, CD3DDeviceLevel1 *pDevice);

    ID3D10Buffer *m_pBuffer;                    // +0x60
    D3D10IndexBufferState m_indices;            // +0x68 the buffer (not AddRef'd), R16_UINT, the byte offset of the last lock
    bool m_fLocked;                             // +0x78
};
static_assert(sizeof(CHwD3DIndexBuffer) == 0x80, "CHwD3DIndexBuffer layout");
