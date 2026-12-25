#include "CCachedVisualImageBrushResource.h"
#include "Globals.h"

// 0x7FF72FADBCC CCachedVisualImageBrushResource::Create
// The binary ignores the type and always creates an image brush (its callers pass TYPE_IMAGEBRUSH).
HRESULT CCachedVisualImageBrushResource::Create(MIL_RESOURCE_TYPE type, MIL_CHANNEL__ *const pChannel,
                                                CCachedVisualImageBrushResource **ppResource)
{
    if (!ppResource)
    {
        MilTrace(E_INVALIDARG, 0x36);
        return E_INVALIDARG;
    }

    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CCachedVisualImageBrushResource));
    CCachedVisualImageBrushResource *pResource = pv ? new (pv) CCachedVisualImageBrushResource() : nullptr;
    if (!pResource)
    {
        MilTrace(E_OUTOFMEMORY, 0x39);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pResource->Initialize(type, pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x3B);
        pResource->Release();
        return hr;
    }

    *ppResource = pResource;
    return hr;
}

// 0x7FF72FACBFC CCachedVisualImageBrushResource::~CCachedVisualImageBrushResource
CCachedVisualImageBrushResource::~CCachedVisualImageBrushResource()
{
    MILCMD_IMAGEBRUSH cmd = {};
    cmd.Type = MilCmdImageBrush;
    Send(&cmd, sizeof(cmd));
}
