#pragma once

#include "CBaseObject.h"
#include "milcore.h"

// docs/CResource.md: one dwmcore resource handle on a channel. Commands sent through it get the handle
// stamped into their second DWORD.
class CResource : public CBaseObject
{
public:
    static HRESULT Create(MIL_RESOURCE_TYPE type, MIL_CHANNEL__ *const pChannel, CResource **ppResource);
    static HRESULT WrapExistingResource(MIL_CHANNEL__ *const pChannel, HMIL_RESOURCE hResource, CResource **ppResource);

    HRESULT Send(void *pCommand, UINT cbCommand);
    HRESULT SendWithData(void *pCommand, UINT cbCommand, void *pData, UINT cbData);
    HRESULT BeginCommand(void *pCommand, UINT cbCommand, UINT cbPayload);
    HRESULT AppendCommandData(void *pData, UINT cbData);
    HRESULT EndCommand();

    MIL_CHANNEL__ *GetChannel() const { return m_pChannel; }
    HMIL_RESOURCE GetHandle() const { return m_hResource; }

protected:
    CResource();
    ~CResource() override;

    HRESULT Initialize(MIL_RESOURCE_TYPE type, MIL_CHANNEL__ *const pChannel);

public:
    MIL_CHANNEL__ *m_pChannel;  // +0x10
    HMIL_RESOURCE m_hResource;  // +0x18
};
static_assert(offsetof(CResource, m_hResource) == 0x18, "CResource layout");
static_assert(sizeof(CResource) == 0x20, "CResource layout");

// The handle of an optional resource (0 when absent), as written into command records.
inline HMIL_RESOURCE GetHandle(const CResource *pResource)
{
    return pResource ? pResource->GetHandle() : 0;
}
