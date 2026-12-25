// docs/CHwD3DIndexBuffer.md

#include "CHwD3DIndexBuffer.h"
#include "CD3DDeviceLevel1.h"
#include "Instrumentation.h"

// 0x7FF4E103C20 CHwD3DIndexBuffer::CHwD3DIndexBuffer
// The binary is specialized for its only size (120006); the size is honored here.
CHwD3DIndexBuffer::CHwD3DIndexBuffer(UINT cbBuffer) : CHwD3DBufferSpaceLocator(cbBuffer)
{
    m_pBuffer = nullptr;
    m_fLocked = false;
    m_indices.pBuffer = nullptr;
    m_indices.offset = 0;
    m_indices.format = DXGI_FORMAT_UNKNOWN;
}

// 0x7FF4E11834C CHwD3DIndexBuffer::~CHwD3DIndexBuffer
// 0x7FF4E11830C CHwD3DIndexBuffer::`vector deleting destructor'
CHwD3DIndexBuffer::~CHwD3DIndexBuffer()
{
    if (m_pBuffer)
        m_pBuffer->Release();
}

// 0x7FF4E103E84 CHwD3DIndexBuffer::Create
HRESULT CHwD3DIndexBuffer::Create(CD3DResourceManager *pManager, CD3DDeviceLevel1 *pDevice, UINT cbBuffer,
                                  CHwD3DIndexBuffer **const ppBuffer)
{
    HRESULT hr;
    CHwD3DIndexBuffer *pBuffer = HeapNew<CHwD3DIndexBuffer>(cbBuffer);
    if (!pBuffer)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 406);
        return hr;
    }

    pBuffer->AddRef();
    hr = pBuffer->Init(pManager, pDevice);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 410);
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

// 0x7FF4E103F24 CHwD3DIndexBuffer::Init
HRESULT CHwD3DIndexBuffer::Init(CD3DResourceManager *pManager, CD3DDeviceLevel1 *pDevice)
{
    D3D10_BUFFER_DESC desc;
    desc.ByteWidth = m_cbBuffer;
    desc.Usage = D3D10_USAGE_DYNAMIC;
    desc.BindFlags = D3D10_BIND_INDEX_BUFFER;
    desc.CPUAccessFlags = D3D10_CPU_ACCESS_WRITE;
    desc.MiscFlags = 0;
    HRESULT hr = pDevice->GetD3DDeviceNoRef()->CreateBuffer(&desc, nullptr, &m_pBuffer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 485);
        return hr;
    }
    m_indices.format = DXGI_FORMAT_R16_UINT;
    m_indices.pBuffer = m_pBuffer;
    CD3DResource::Init(pManager, m_cbBuffer);
    return hr;
}

// 0x7FF4E1178D4 CHwD3DIndexBuffer::ReleaseD3DResources
void CHwD3DIndexBuffer::ReleaseD3DResources()
{
    if (m_pBuffer)
    {
        m_pBuffer->Release();
        m_pBuffer = nullptr;
    }
}

// 0x7FF4E0D3F50 CHwD3DIndexBuffer::Lock
// Maps the next chunk of cIndices indices. The draw addresses them through the index buffer's byte offset, so
// *puFirstIndex comes back 0.
HRESULT CHwD3DIndexBuffer::Lock(UINT cIndices, WORD **const ppwData, UINT *puFirstIndex)
{
    D3D10_MAP mapType;
    AdvanceToNextChunk(cIndices, sizeof(WORD), &mapType, puFirstIndex);

    HRESULT hr = m_pBuffer->Map(mapType, 0, (void **)ppwData);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 555);
        return hr;
    }
    if (!*ppwData)
    {
        m_pBuffer->Unmap();
        *ppwData = nullptr;
        hr = DXGI_ERROR_DRIVER_INTERNAL_ERROR;
        DoStackCapture(hr, 572);
        return hr;
    }
    UINT uFirst = *puFirstIndex;
    *puFirstIndex = 0;
    m_indices.offset = 2 * uFirst;
    *ppwData = (WORD *)((BYTE *)*ppwData + m_cbOffset);
    m_fLocked = true;
    return hr;
}

// 0x7FF4E0D3FE0 CHwD3DIndexBuffer::Unlock
void CHwD3DIndexBuffer::Unlock()
{
    m_pBuffer->Unmap();
    m_fLocked = false;
}

// 0x7FF4E0EA490 CHwD3DIndexBuffer::CopyFromInputBuffer
// Copies the low 16 bits of each index.
HRESULT CHwD3DIndexBuffer::CopyFromInputBuffer(const UINT *rguIndices, UINT cIndices, UINT *const puFirstIndex)
{
    WORD *pwData = nullptr;
    HRESULT hr = Lock(cIndices, &pwData, puFirstIndex);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 635);
    }
    else
    {
        for (UINT i = 0; i < cIndices; i++)
            pwData[i] = (WORD)rguIndices[i];
    }
    if (m_fLocked)
        Unlock();
    return hr;
}
