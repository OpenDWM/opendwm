#include "CGlassColorizationResources.h"
#include "CGlassColorizationParameters.h"
#include "Globals.h"

// 0x7FF72FB0FF4 CGlassColorizationResources::CGlassColorizationResources
CGlassColorizationResources::CGlassColorizationResources(CResource *pColor, CResource *pAfterglow,
                                                         CResource *pColorBalance, CResource *pAfterglowBalance,
                                                         CResource *pBlurBalance)
{
    ReplaceInterface(m_pColor, pColor);
    ReplaceInterface(m_pAfterglow, pAfterglow);
    ReplaceInterface(m_pColorBalance, pColorBalance);
    ReplaceInterface(m_pAfterglowBalance, pAfterglowBalance);
    ReplaceInterface(m_pBlurBalance, pBlurBalance);
}

// 0x7FF72FBB158 CGlassColorizationResources::~CGlassColorizationResources
CGlassColorizationResources::~CGlassColorizationResources()
{
    ReleaseInterface(m_pColor);
    ReleaseInterface(m_pAfterglow);
    ReleaseInterface(m_pColorBalance);
    ReleaseInterface(m_pAfterglowBalance);
    ReleaseInterface(m_pBlurBalance);
}

// 0x7FF72FB0E60 CGlassColorizationResources::Create
HRESULT CGlassColorizationResources::Create(MIL_CHANNEL__ *const pChannel, CGlassColorizationResources **ppResources)
{
    CResource *rgpResources[5] = {};
    static const MIL_RESOURCE_TYPE s_rgTypes[5] =
    {
        TYPE_COLORRESOURCE, TYPE_COLORRESOURCE, TYPE_DOUBLERESOURCE, TYPE_DOUBLERESOURCE, TYPE_DOUBLERESOURCE,
    };
    static const UINT s_rgLines[5] = { 100, 102, 104, 106, 108 };

    HRESULT hr = S_OK;
    for (UINT i = 0; i < 5; ++i)
    {
        hr = CResource::Create(s_rgTypes[i], pChannel, &rgpResources[i]);
        if (FAILED(hr))
        {
            MilTrace(hr, s_rgLines[i]);
            break;
        }
    }

    if (SUCCEEDED(hr))
    {
        void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(CGlassColorizationResources));
        CGlassColorizationResources *pResources = pv
            ? new (pv) CGlassColorizationResources(rgpResources[0], rgpResources[1], rgpResources[2],
                                                   rgpResources[3], rgpResources[4])
            : nullptr;
        if (pResources)
        {
            *ppResources = pResources;
        }
        else
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0x77);
        }
    }

    for (UINT i = 0; i < 5; ++i)
        ReleaseInterface(rgpResources[i]);
    return hr;
}

// 0x7FF72FA4494 CGlassColorizationResources::Update
// Sends the two colours (opcode 19) and the three balances / 100 (opcode 18); stops at the first failure.
HRESULT CGlassColorizationResources::Update(const CGlassColorizationParameters *pParams)
{
    MILCMD_COLORRESOURCE color = {};
    color.Type = MilCmdColorResource;
    pParams->GetColor_scRGB((D3DCOLORVALUE *)&color.Value);
    HRESULT hr = m_pColor->Send(&color, sizeof(color));
    if (FAILED(hr))
    {
        MilTrace(hr, 0xA0);
        return hr;
    }

    color = {};
    color.Type = MilCmdColorResource;
    pParams->GetAfterglow_scRGB((D3DCOLORVALUE *)&color.Value);
    hr = m_pAfterglow->Send(&color, sizeof(color));
    if (FAILED(hr))
    {
        MilTrace(hr, 0xA8);
        return hr;
    }

    const struct { CResource *pResource; UINT value; UINT line; } rgBalances[3] =
    {
        { m_pColorBalance, pParams->m_colorBalance, 0xB0 },
        { m_pAfterglowBalance, pParams->m_afterglowBalance, 0xB8 },
        { m_pBlurBalance, pParams->m_blurBalance, 0xC0 },
    };
    for (UINT i = 0; i < 3; ++i)
    {
        // The percentage is divided in single precision, then widened.
        MILCMD_DOUBLERESOURCE value = { MilCmdDoubleResource, 0, (double)((float)rgBalances[i].value / 100.0f) };
        hr = rgBalances[i].pResource->Send(&value, sizeof(value));
        if (FAILED(hr))
        {
            MilTrace(hr, rgBalances[i].line);
            return hr;
        }
    }
    return hr;
}
