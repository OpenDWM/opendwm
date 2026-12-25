// docs/CHwD3DVertexBuffer.md

#include "CHwD3DVertexBuffer.h"
#include "CD3DDeviceLevel1.h"
#include "Instrumentation.h"

// 0x7FF4E103E20 CHwD3DVertexBuffer::CHwD3DVertexBuffer
// The binary is specialized for its only size (0x9C420); the size is honored here.
CHwD3DVertexBuffer::CHwD3DVertexBuffer(UINT cbBuffer) : CHwD3DBufferSpaceLocator(cbBuffer)
{
    m_pBuffer = nullptr;
    m_fLocked = false;
    m_streamSource.pBuffer = nullptr;
    m_streamSource.offset = 0;
    m_streamSource.stride = 0;
}

// 0x7FF4E11834C CHwD3DIndexBuffer::~CHwD3DIndexBuffer (folded: one destructor for both buffers)
CHwD3DVertexBuffer::~CHwD3DVertexBuffer()
{
    if (m_pBuffer)
        m_pBuffer->Release();
}

// 0x7FF4E103CD0 CHwD3DVertexBuffer::Create
HRESULT CHwD3DVertexBuffer::Create(CD3DResourceManager *pManager, CD3DDeviceLevel1 *pDevice, UINT cbBuffer,
                                   CHwD3DVertexBuffer **const ppBuffer)
{
    HRESULT hr;
    *ppBuffer = nullptr;
    CHwD3DVertexBuffer *pBuffer = HeapNew<CHwD3DVertexBuffer>(cbBuffer);
    if (!pBuffer)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 182);
        return hr;
    }

    pBuffer->AddRef();
    hr = pBuffer->Init(pManager, pDevice);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 186);
    }
    else
    {
        *ppBuffer = pBuffer;
        pBuffer = nullptr;
    }
    if (pBuffer)
        pBuffer->Release();
    return hr;
}

// 0x7FF4E103D80 CHwD3DVertexBuffer::Init
HRESULT CHwD3DVertexBuffer::Init(CD3DResourceManager *pManager, CD3DDeviceLevel1 *pDevice)
{
    D3D10_BUFFER_DESC desc;
    desc.ByteWidth = m_cbBuffer;
    desc.Usage = D3D10_USAGE_DYNAMIC;
    desc.BindFlags = D3D10_BIND_VERTEX_BUFFER;
    desc.CPUAccessFlags = D3D10_CPU_ACCESS_WRITE;
    desc.MiscFlags = 0;
    HRESULT hr = pDevice->GetD3DDeviceNoRef()->CreateBuffer(&desc, nullptr, &m_pBuffer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 260);
        return hr;
    }
    m_streamSource.pBuffer = m_pBuffer;
    CD3DResource::Init(pManager, m_cbBuffer);
    return hr;
}

// 0x7FF4E1178D4 CHwD3DIndexBuffer::ReleaseD3DResources (folded: one body for both buffers)
void CHwD3DVertexBuffer::ReleaseD3DResources()
{
    if (m_pBuffer)
    {
        m_pBuffer->Release();
        m_pBuffer = nullptr;
    }
}

// 0x7FF4E0BF5F0 CHwD3DVertexBuffer::Lock
// Maps the next chunk of cVertices vertices; *ppvData points into it. A map that gives no pointer counts as a driver
// error (DXGI_ERROR_DRIVER_INTERNAL_ERROR).
HRESULT CHwD3DVertexBuffer::Lock(UINT cVertices, UINT cbVertex, void **const ppvData, UINT *const puFirstVertex)
{
    D3D10_MAP mapType;
    AdvanceToNextChunk(cVertices, cbVertex, &mapType, puFirstVertex);
    m_streamSource.offset = 0;
    m_streamSource.stride = cbVertex;

    HRESULT hr = m_pBuffer->Map(mapType, 0, ppvData);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 333);
        return hr;
    }
    if (!*ppvData)
    {
        m_pBuffer->Unmap();
        *ppvData = nullptr;
        hr = DXGI_ERROR_DRIVER_INTERNAL_ERROR;
        DoStackCapture(hr, 350);
        return hr;
    }
    *ppvData = (BYTE *)*ppvData + m_cbOffset;
    m_fLocked = true;
    return hr;
}

// 0x7FF4E0BF5AC CHwD3DVertexBuffer::Unlock
// The chunk becomes the vertices actually written.
void CHwD3DVertexBuffer::Unlock(UINT cVertices)
{
    m_pBuffer->Unmap();
    m_cbLastChunk = cVertices * m_cbElement;
    m_fLocked = false;
}
