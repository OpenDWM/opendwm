#pragma once

#include "CResource.h"

class CGlassColorizationParameters;

// docs/CGlassColorizationResources.md: the five dwmcore resources a glass draw reads its colorization from
// (two scRGB colours, three balances as 0..1 doubles). Update resends the values; the handles never change.
class CGlassColorizationResources : public CBaseObject
{
public:
    static HRESULT Create(MIL_CHANNEL__ *const pChannel, CGlassColorizationResources **ppResources);

    HRESULT Update(const CGlassColorizationParameters *pParams);

    CResource *m_pColor;                // +0x10 TYPE_COLORRESOURCE, ColorizationColor
    CResource *m_pAfterglow;            // +0x18 TYPE_COLORRESOURCE, ColorizationAfterglow
    CResource *m_pColorBalance;         // +0x20 TYPE_DOUBLERESOURCE
    CResource *m_pAfterglowBalance;     // +0x28 TYPE_DOUBLERESOURCE
    CResource *m_pBlurBalance;          // +0x30 TYPE_DOUBLERESOURCE

protected:
    CGlassColorizationResources(CResource *pColor, CResource *pAfterglow, CResource *pColorBalance,
                                CResource *pAfterglowBalance, CResource *pBlurBalance);
    ~CGlassColorizationResources() override;
};
static_assert(sizeof(CGlassColorizationResources) == 0x38, "CGlassColorizationResources layout");
