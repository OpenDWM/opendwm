#pragma once

#include "CResource.h"

// docs/CCachedVisualImageBrushResource.md: an image brush (type 0x34) that clears itself on the channel
// (opcode 141 with an empty payload) when released.
class CCachedVisualImageBrushResource : public CResource
{
public:
    static HRESULT Create(MIL_RESOURCE_TYPE type, MIL_CHANNEL__ *const pChannel,
                          CCachedVisualImageBrushResource **ppResource);

protected:
    ~CCachedVisualImageBrushResource() override;
};
