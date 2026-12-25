// docs/CD3DResource.md

#include "CD3DResource.h"
#include "CD3DResourceManager.h"
#include "CD3DUseContextGuard.h"

// 0x7FF4E0DD2A8 CD3DResource::CD3DResource
CD3DResource::CD3DResource() : CMILPoolResource(nullptr)
{
    m_cbSize = 0;
    m_uUseContext = 0;
    m_fValid = false;
    m_fRecyclable = false;
    m_cRecycledFrames = 0;
    m_fEvictable = false;
    m_slistEntry.Next = nullptr;
    m_link.Flink = nullptr;
    m_link.Blink = nullptr;
}

// 0x7FF4E0DDDFC CD3DResource::~CD3DResource
// 0x7FF4E157934 CD3DResource::`vector deleting destructor'
CD3DResource::~CD3DResource()
{
}

// 0x7FF4E0DD2E8 CD3DResource::Init
void CD3DResource::Init(IMILPoolManager *pManager, UINT cbSize)
{
    m_cbSize = cbSize;
    m_fValid = true;
    static_cast<CD3DResourceManager *>(pManager)->RegisterResource(this);
    m_pManager = pManager;
}

// 0x7FF4E0B4750 CD3DResource::Manager
CD3DResourceManager &CD3DResource::Manager() const
{
    return *static_cast<CD3DResourceManager *>(m_pManager);
}

// 0x7FF4E0B4738 CD3DResource::Device
CD3DDeviceLevel1 &CD3DResource::Device() const
{
    return *Manager().GetDevice();
}

// 0x7FF4E0BB4B0 CD3DResource::IsValid
bool CD3DResource::IsValid() const
{
    return m_fValid;
}

// 0x7FF4E0DC83C CD3DResource::SetAsEvictable
// Outside a use context, a one-call context makes the resource count as used now.
void CD3DResource::SetAsEvictable()
{
    m_fEvictable = true;
    CD3DResourceManager &manager = Manager();
    if (manager.GetUseContextDepth())
    {
        manager.Use(*this);
    }
    else
    {
        CD3DUseContextGuard guard(Device());
        manager.Use(*this);
    }
}

// 0x7FF4E116728 CD3DResource::SetAsNotEvictable
void CD3DResource::SetAsNotEvictable()
{
    Manager().SetAsNotEvictable(this);
}

// 0x7FF4E11767C CD3DResource::InvalidateAndDestroy
void CD3DResource::InvalidateAndDestroy()
{
    Manager().InvalidateAndDestroyResource(this);
}

// 0x7FF4E0F6AB0 CD3DResource::DestroyAndRelease
// Destroys the D3D objects now (through the manager's UnusableNotification), then drops the caller's reference.
void CD3DResource::DestroyAndRelease()
{
    m_fValid = false;
    m_pManager->UnusableNotification(this);
    if (InterlockedDecrement(&m_cRef) == 0)
        delete this;
}
