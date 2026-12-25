// docs/CHwDestinationTexturePool.md

#include "CHwDestinationTexturePool.h"
#include "CHwDestinationTexture.h"
#include "Instrumentation.h"

// 0x7FF4E104F20 CHwDestinationTexturePool::CHwDestinationTexturePool
CHwDestinationTexturePool::CHwDestinationTexturePool(CD3DDeviceLevel1 *pDevice)
    : m_pDevice(pDevice), m_cUnused(0), m_cOutstanding(0)
{
    m_unused.Flink = &m_unused;
    m_unused.Blink = &m_unused;
}

// 0x7FF4E117F00 CHwDestinationTexturePool::~CHwDestinationTexturePool
// Deletes the unused textures (from the oldest).
CHwDestinationTexturePool::~CHwDestinationTexturePool()
{
    for (;;)
    {
        LIST_ENTRY *pEntry = m_unused.Blink;
        m_unused.Blink = pEntry->Blink;
        pEntry->Blink->Flink = &m_unused;
        if (pEntry == &m_unused)
            break;
        delete static_cast<CMILPoolResource *>(CONTAINING_RECORD(pEntry, CHwDestinationTexture, m_link));
        m_cUnused--;
    }
}

// 0x7FF4E104EB8 CHwDestinationTexturePool::Create
HRESULT CHwDestinationTexturePool::Create(CD3DDeviceLevel1 *pDevice, CHwDestinationTexturePool **ppPool)
{
    HRESULT hr = S_OK;
    *ppPool = HeapNew<CHwDestinationTexturePool>(pDevice);
    if (!*ppPool)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 136);
    }
    return hr;
}

// 0x7FF4E117ECC CHwDestinationTexturePool::Release
// The device's release: the pool goes when no texture is out.
void CHwDestinationTexturePool::Release()
{
    if (--m_cOutstanding == -1)
        delete this;
}

// 0x7FF4E0C8464 CHwDestinationTexturePool::AddToUnused
void CHwDestinationTexturePool::AddToUnused(CHwDestinationTexture *pTexture)
{
    pTexture->m_dwUnusedSince = GetTickCount();
    LIST_ENTRY *pFirst = m_unused.Flink;
    pTexture->m_link.Blink = &m_unused;
    pTexture->m_link.Flink = pFirst;
    pFirst->Blink = &pTexture->m_link;
    m_unused.Flink = &pTexture->m_link;
    m_cUnused++;
}

// 0x7FF4E0C8BC8 CHwDestinationTexturePool::RemoveFromUnused
// Hands out the newest unused texture (AddRef'd).
void CHwDestinationTexturePool::RemoveFromUnused(CHwDestinationTexture **ppTexture)
{
    LIST_ENTRY *pEntry = m_unused.Flink;
    CHwDestinationTexture *pTexture = CONTAINING_RECORD(pEntry, CHwDestinationTexture, m_link);
    m_unused.Flink = pEntry->Flink;
    pEntry->Flink->Blink = &m_unused;
    pTexture->AddRef();
    m_cOutstanding++;
    m_cUnused--;
    *ppTexture = pTexture;
}

// 0x7FF4E0C8430 CHwDestinationTexturePool::UnusedNotification
// A texture came back: keep it, deleting the oldest unused one beyond 4.
void CHwDestinationTexturePool::UnusedNotification(CMILPoolResource *pUnused)
{
    AddToUnused(static_cast<CHwDestinationTexture *>(pUnused));
    if (m_cUnused > 4)
        DeleteOldestUnused();
    if (--m_cOutstanding == -1)
        delete this;
}

void CHwDestinationTexturePool::DeleteOldestUnused()
{
    LIST_ENTRY *pEntry = m_unused.Blink;
    m_unused.Blink = pEntry->Blink;
    pEntry->Blink->Flink = &m_unused;
    m_cUnused--;
    delete static_cast<CMILPoolResource *>(CONTAINING_RECORD(pEntry, CHwDestinationTexture, m_link));
}

// OpenDWM: the original keeps its unused textures for good, and each stays as large as the largest layer it held.
bool CHwDestinationTexturePool::ReleaseUnused(DWORD ms)
{
    while (m_cUnused &&
           GetTickCount() - CONTAINING_RECORD(m_unused.Blink, CHwDestinationTexture, m_link)->m_dwUnusedSince >= ms)
        DeleteOldestUnused();
    return m_cUnused != 0;
}

// 0x7FF4E0C8510 CHwDestinationTexturePool::GetHwDestinationTexture
HRESULT CHwDestinationTexturePool::GetHwDestinationTexture(CHwDestinationTexture **ppTexture)
{
    HRESULT hr = S_OK;
    if (m_cUnused)
    {
        RemoveFromUnused(ppTexture);
    }
    else
    {
        hr = CHwDestinationTexture::Create(m_pDevice, this, ppTexture);
        if (FAILED(hr))
            DoStackCapture(hr, 326);
        else
            m_cOutstanding++;
    }
    return hr;
}
