// Globals.md section 7: colour conversion and the colorization registry values.

#include "Globals.h"
#include "platform/UserKeys.h"

static const WCHAR c_szDwmKey[] = L"Software\\Microsoft\\Windows\\DWM";

// 0x7FF72FE33F0 GammaLUT_sRGB_to_scRGB: 255 * sRGBToLinear(i / 255), copied bit for bit from the binary.
const float GammaLUT_sRGB_to_scRGB[256] =
{
    0x0.0p+0f, 0x1.3d07220000000p-4f, 0x1.3d07220000000p-3f, 0x1.db8ab40000000p-3f,
    0x1.3d07220000000p-2f, 0x1.8c48ea0000000p-2f, 0x1.db8ab40000000p-2f, 0x1.15663e0000000p-1f,
    0x1.3d07220000000p-1f, 0x1.64a8060000000p-1f, 0x1.8c48ea0000000p-1f, 0x1.b4ec780000000p-1f,
    0x1.e0013a0000000p-1f, 0x1.06bbc80000000p+0f, 0x1.1eac600000000p+0f, 0x1.37d6ec0000000p+0f,
    0x1.523fda0000000p+0f, 0x1.6deb820000000p+0f, 0x1.8ade2a0000000p+0f, 0x1.a91bfa0000000p+0f,
    0x1.c8a90e0000000p+0f, 0x1.e9896c0000000p+0f, 0x1.05e0840000000p+1f, 0x1.17a9e40000000p+1f,
    0x1.2a22bc0000000p+1f, 0x1.3d4cf00000000p+1f, 0x1.512a5a0000000p+1f, 0x1.65bcca0000000p+1f,
    0x1.7b06100000000p+1f, 0x1.9107ee0000000p+1f, 0x1.a7c4240000000p+1f, 0x1.bf3c6a0000000p+1f,
    0x1.d772720000000p+1f, 0x1.f067ea0000000p+1f, 0x1.050f3c0000000p+2f, 0x1.124be00000000p+2f,
    0x1.1feaac0000000p+2f, 0x1.2dec700000000p+2f, 0x1.3c51f40000000p+2f, 0x1.4b1bfe0000000p+2f,
    0x1.5a4b540000000p+2f, 0x1.69e0b80000000p+2f, 0x1.79dcea0000000p+2f, 0x1.8a40a80000000p+2f,
    0x1.9b0cb00000000p+2f, 0x1.ac41ba0000000p+2f, 0x1.bde0800000000p+2f, 0x1.cfe9b80000000p+2f,
    0x1.e25e160000000p+2f, 0x1.f53e500000000p+2f, 0x1.04458a0000000p+3f, 0x1.0e22880000000p+3f,
    0x1.18367c0000000p+3f, 0x1.2281ba0000000p+3f, 0x1.2d04960000000p+3f, 0x1.37bf680000000p+3f,
    0x1.42b2800000000p+3f, 0x1.4dde360000000p+3f, 0x1.5942d80000000p+3f, 0x1.64e0ba0000000p+3f,
    0x1.70b82c0000000p+3f, 0x1.7cc9800000000p+3f, 0x1.8915040000000p+3f, 0x1.959b080000000p+3f,
    0x1.a25bda0000000p+3f, 0x1.af57c60000000p+3f, 0x1.bc8f1e0000000p+3f, 0x1.ca022c0000000p+3f,
    0x1.d7b13c0000000p+3f, 0x1.e59c980000000p+3f, 0x1.f3c48e0000000p+3f, 0x1.0114b40000000p+4f,
    0x1.0865b80000000p+4f, 0x1.0fd5760000000p+4f, 0x1.1764140000000p+4f, 0x1.1f11b60000000p+4f,
    0x1.26de800000000p+4f, 0x1.2eca960000000p+4f, 0x1.36d61c0000000p+4f, 0x1.3f01320000000p+4f,
    0x1.474c000000000p+4f, 0x1.4fb6a40000000p+4f, 0x1.5841440000000p+4f, 0x1.60ec000000000p+4f,
    0x1.69b6fc0000000p+4f, 0x1.72a25a0000000p+4f, 0x1.7bae3a0000000p+4f, 0x1.84dabe0000000p+4f,
    0x1.8e28080000000p+4f, 0x1.97963a0000000p+4f, 0x1.a125720000000p+4f, 0x1.aad5d40000000p+4f,
    0x1.b4a77e0000000p+4f, 0x1.be9a920000000p+4f, 0x1.c8af2e0000000p+4f, 0x1.d2e5760000000p+4f,
    0x1.dd3d860000000p+4f, 0x1.e7b7800000000p+4f, 0x1.f253820000000p+4f, 0x1.fd11ac0000000p+4f,
    0x1.03f90e0000000p+5f, 0x1.097a7a0000000p+5f, 0x1.0f0d260000000p+5f, 0x1.14b1260000000p+5f,
    0x1.1a66860000000p+5f, 0x1.202d580000000p+5f, 0x1.2605a80000000p+5f, 0x1.2bef860000000p+5f,
    0x1.31eb000000000p+5f, 0x1.37f8280000000p+5f, 0x1.3e170a0000000p+5f, 0x1.4447b40000000p+5f,
    0x1.4a8a380000000p+5f, 0x1.50dea40000000p+5f, 0x1.5745020000000p+5f, 0x1.5dbd660000000p+5f,
    0x1.6447dc0000000p+5f, 0x1.6ae4720000000p+5f, 0x1.7193380000000p+5f, 0x1.7854380000000p+5f,
    0x1.7f27860000000p+5f, 0x1.860d2a0000000p+5f, 0x1.8d05380000000p+5f, 0x1.940fb80000000p+5f,
    0x1.9b2cbc0000000p+5f, 0x1.a25c520000000p+5f, 0x1.a99e840000000p+5f, 0x1.b0f3640000000p+5f,
    0x1.b85afc0000000p+5f, 0x1.bfd55c0000000p+5f, 0x1.c762920000000p+5f, 0x1.cf02a80000000p+5f,
    0x1.d6b5ae0000000p+5f, 0x1.de7bb20000000p+5f, 0x1.e654c00000000p+5f, 0x1.ee40e40000000p+5f,
    0x1.f6402e0000000p+5f, 0x1.fe52aa0000000p+5f, 0x1.033c320000000p+6f, 0x1.0758b40000000p+6f,
    0x1.0b7ee40000000p+6f, 0x1.0faec60000000p+6f, 0x1.13e8620000000p+6f, 0x1.182bbe0000000p+6f,
    0x1.1c78de0000000p+6f, 0x1.20cfcc0000000p+6f, 0x1.25308e0000000p+6f, 0x1.299b260000000p+6f,
    0x1.2e0fa00000000p+6f, 0x1.328dfe0000000p+6f, 0x1.37164a0000000p+6f, 0x1.3ba8860000000p+6f,
    0x1.4044bc0000000p+6f, 0x1.44eaf00000000p+6f, 0x1.499b280000000p+6f, 0x1.4e556a0000000p+6f,
    0x1.5319be0000000p+6f, 0x1.57e82a0000000p+6f, 0x1.5cc0b20000000p+6f, 0x1.61a35c0000000p+6f,
    0x1.6690320000000p+6f, 0x1.6b87340000000p+6f, 0x1.70886e0000000p+6f, 0x1.7593e00000000p+6f,
    0x1.7aa9960000000p+6f, 0x1.7fc9900000000p+6f, 0x1.84f3da0000000p+6f, 0x1.8a28740000000p+6f,
    0x1.8f67680000000p+6f, 0x1.94b0ba0000000p+6f, 0x1.9a04700000000p+6f, 0x1.9f62900000000p+6f,
    0x1.a4cb200000000p+6f, 0x1.aa3e260000000p+6f, 0x1.afbba80000000p+6f, 0x1.b543aa0000000p+6f,
    0x1.bad6320000000p+6f, 0x1.c073480000000p+6f, 0x1.c61af00000000p+6f, 0x1.cbcd300000000p+6f,
    0x1.d18a0c0000000p+6f, 0x1.d7518c0000000p+6f, 0x1.dd23b40000000p+6f, 0x1.e3008c0000000p+6f,
    0x1.e8e8160000000p+6f, 0x1.eeda5a0000000p+6f, 0x1.f4d75e0000000p+6f, 0x1.fadf240000000p+6f,
    0x1.0078dc0000000p+7f, 0x1.03878c0000000p+7f, 0x1.069ba60000000p+7f, 0x1.09b52e0000000p+7f,
    0x1.0cd4260000000p+7f, 0x1.0ff8920000000p+7f, 0x1.1322720000000p+7f, 0x1.1651ca0000000p+7f,
    0x1.19869c0000000p+7f, 0x1.1cc0ec0000000p+7f, 0x1.2000bc0000000p+7f, 0x1.23460e0000000p+7f,
    0x1.2690e60000000p+7f, 0x1.29e1480000000p+7f, 0x1.2d37320000000p+7f, 0x1.3092aa0000000p+7f,
    0x1.33f3b20000000p+7f, 0x1.375a4e0000000p+7f, 0x1.3ac67e0000000p+7f, 0x1.3e38440000000p+7f,
    0x1.41afa60000000p+7f, 0x1.452ca60000000p+7f, 0x1.48af440000000p+7f, 0x1.4c37860000000p+7f,
    0x1.4fc56a0000000p+7f, 0x1.5358f80000000p+7f, 0x1.56f22e0000000p+7f, 0x1.5a91100000000p+7f,
    0x1.5e35a20000000p+7f, 0x1.61dfe60000000p+7f, 0x1.658fdc0000000p+7f, 0x1.69458a0000000p+7f,
    0x1.6d00f20000000p+7f, 0x1.70c2140000000p+7f, 0x1.7488f40000000p+7f, 0x1.7855960000000p+7f,
    0x1.7c27fa0000000p+7f, 0x1.8000220000000p+7f, 0x1.83de140000000p+7f, 0x1.87c1d00000000p+7f,
    0x1.8bab5a0000000p+7f, 0x1.8f9ab20000000p+7f, 0x1.938fdc0000000p+7f, 0x1.978ada0000000p+7f,
    0x1.9b8bb00000000p+7f, 0x1.9f925e0000000p+7f, 0x1.a39ee80000000p+7f, 0x1.a7b1500000000p+7f,
    0x1.abc99a0000000p+7f, 0x1.afe7c40000000p+7f, 0x1.b40bd60000000p+7f, 0x1.b835ce0000000p+7f,
    0x1.bc65b00000000p+7f, 0x1.c09b800000000p+7f, 0x1.c4d73e0000000p+7f, 0x1.c918ee0000000p+7f,
    0x1.cd60900000000p+7f, 0x1.d1ae280000000p+7f, 0x1.d601ba0000000p+7f, 0x1.da5b460000000p+7f,
    0x1.debad00000000p+7f, 0x1.e320580000000p+7f, 0x1.e78be20000000p+7f, 0x1.ebfd700000000p+7f,
    0x1.f075040000000p+7f, 0x1.f4f2a20000000p+7f, 0x1.f9764a0000000p+7f, 0x1.fe00000000000p+7f,
};

// 0x7FF72FA3E00 Premultiply
void Premultiply(D3DCOLORVALUE *pColor)
{
    float a = pColor->a;
    pColor->r *= a;
    pColor->g *= a;
    pColor->b *= a;
}

// 0x7FF72FA3DC0 Unpremultiply
void Unpremultiply(D3DCOLORVALUE *pColor)
{
    float a = pColor->a;
    if (a > 0.0f)
    {
        pColor->r /= a;
        pColor->g /= a;
        pColor->b /= a;
    }
}

// Rounds a [0,1] channel to a byte; values above 255 are clamped, negative ones are not.
static inline BYTE PackChannel(float v)
{
    float f = floorf(v * 255.0f + 0.5f);
    if (f >= 255.0f)
        f = 255.0f;
    return (BYTE)(int)f;
}

// 0x7FF72FA3FCC PacksRGBColor
// RGBA floats to BGRA bytes (a DWORD ARGB in memory).
void PacksRGBColor(const float rgba[4], BYTE bgra[4])
{
    bgra[2] = PackChannel(rgba[0]);
    bgra[1] = PackChannel(rgba[1]);
    bgra[0] = PackChannel(rgba[2]);
    bgra[3] = PackChannel(rgba[3]);
}

// 0x7FF72FA4314 NormalizesRGBColor
// BGRA bytes to RGBA floats.
void NormalizesRGBColor(const BYTE bgra[4], float rgba[4])
{
    rgba[3] = (float)bgra[3] / 255.0f;
    rgba[0] = (float)bgra[2] / 255.0f;
    rgba[1] = (float)bgra[1] / 255.0f;
    rgba[2] = (float)bgra[0] / 255.0f;
}

// 0x7FF72FA46A0 sRGBColorToscRGBColor
// Gamma-decodes the colour channels through the table; alpha is copied.
void sRGBColorToscRGBColor(const float src[4], float dst[4])
{
    dst[3] = src[3];
    for (int i = 0; i < 3; ++i)
        dst[i] = GammaLUT_sRGB_to_scRGB[PackChannel(src[i])] / 255.0f;
}

// 0x7FF72FB8914 DwmpLoadColorizationParameter
HRESULT DwmpLoadColorizationParameter(HKEY hKey, const WCHAR *name, DWORD *pValue)
{
    static const LONG s_rgBenign[] = { HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) };

    DWORD value = 0, cb = sizeof(value);
    HRESULT hr = HRESULT_FROM_WIN32(RegQueryValueExW(hKey, name, nullptr, nullptr, (BYTE *)&value, &cb));
    if (FAILED(hr))
        MilInstrumentationCheckHR(1, s_rgBenign, 1, hr, 183);
    else
        *pValue = value;
    return hr;
}

// 0x7FF72FB8758 DwmpReadColorizationParameters
// Fills the CGlassColorizationParameters field order from HKCU\Software\Microsoft\Windows\DWM. Stops at the
// first missing value, keeping the ones read so far.
HRESULT DwmpReadColorizationParameters(DWORD params[7])
{
    static const LONG s_rgBenign[] = { HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND) };
    static const struct { const WCHAR *name; UINT index; UINT line; } s_rgValues[] =
    {
        { L"ColorizationColor", 0, 235 },
        { L"ColorizationColorBalance", 2, 236 },
        { L"ColorizationAfterglow", 1, 237 },
        { L"ColorizationAfterglowBalance", 3, 238 },
        { L"ColorizationBlurBalance", 4, 239 },
        { L"ColorizationGlassReflectionIntensity", 5, 240 },
        { L"ColorizationOpaqueBlend", 6, 241 },
    };

    if (!params)
    {
        MilInstrumentationCheckHR(1, s_rgBenign, 1, E_INVALIDARG, 216);
        return E_INVALIDARG;
    }

    HKEY hKey = nullptr;
    // PORT10: the user's key (platform/UserKeys.h).
    HRESULT hr = HRESULT_FROM_WIN32(UserKeys::Open(false, c_szDwmKey, KEY_QUERY_VALUE, &hKey));
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(1, s_rgBenign, 1, hr, 224);
    }
    else
    {
        for (UINT i = 0; i < ARRAYSIZE(s_rgValues); ++i)
        {
            DWORD value = 0;
            hr = DwmpLoadColorizationParameter(hKey, s_rgValues[i].name, &value);
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(1, s_rgBenign, 1, hr, s_rgValues[i].line);
                break;
            }
            params[s_rgValues[i].index] = value;
        }
    }

    if (hKey)
        RegCloseKey(hKey);
    return hr;
}

// 0x7FF72FE04D0 DwmpSaveColorizationParameter
HRESULT DwmpSaveColorizationParameter(HKEY hKey, const WCHAR *name, DWORD value)
{
    HRESULT hr = HRESULT_FROM_WIN32(RegSetValueExW(hKey, name, 0, REG_DWORD, (const BYTE *)&value, sizeof(value)));
    if (FAILED(hr))
        MilInstrumentationCheckHR(1, nullptr, 0, hr, 88);
    return hr;
}

// 0x7FF72FE0530 DwmpPersistColorizationParameters
// Writes the seven values in the same order as DwmpReadColorizationParameters reads them.
HRESULT DwmpPersistColorizationParameters(const DWORD params[7])
{
    static const struct { const WCHAR *name; UINT index; UINT line; } s_rgValues[] =
    {
        { L"ColorizationColor", 0, 129 },
        { L"ColorizationColorBalance", 2, 130 },
        { L"ColorizationAfterglow", 1, 131 },
        { L"ColorizationAfterglowBalance", 3, 132 },
        { L"ColorizationBlurBalance", 4, 133 },
        { L"ColorizationGlassReflectionIntensity", 5, 134 },
        { L"ColorizationOpaqueBlend", 6, 135 },
    };

    if (!params)
    {
        MilInstrumentationCheckHR(1, nullptr, 0, E_INVALIDARG, 115);
        return E_INVALIDARG;
    }

    HKEY hKey = nullptr;
    // PORT10: the user's key (platform/UserKeys.h).
    HRESULT hr = HRESULT_FROM_WIN32(UserKeys::Create(c_szDwmKey, KEY_SET_VALUE, &hKey));
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(1, nullptr, 0, hr, 127);
    }
    else
    {
        for (UINT i = 0; i < ARRAYSIZE(s_rgValues); ++i)
        {
            hr = DwmpSaveColorizationParameter(hKey, s_rgValues[i].name, params[s_rgValues[i].index]);
            if (FAILED(hr))
            {
                MilInstrumentationCheckHR(1, nullptr, 0, hr, s_rgValues[i].line);
                break;
            }
        }
    }

    if (hKey)
        RegCloseKey(hKey);
    return hr;
}

// 0x7FF72FE06F8 DwmpCalculateColorizationColor
// The ARGB colour reported to applications (WM_DWMCOLORIZATIONCOLORCHANGED): the colorization colour plus
// the afterglow weighted by the colour's Rec.709 luma, with alpha = 1 - afterglow balance - blur balance.
HRESULT DwmpCalculateColorizationColor(const DWORD params[7], DWORD *pColor)
{
    const BYTE *color = (const BYTE *)&params[0];       // BGRA
    const BYTE *afterglow = (const BYTE *)&params[1];
    float afterglowBalance = (float)params[3] / 100.0f;
    float colorBalance = (float)params[2] / 100.0f;
    float r = (float)color[2] / 255.0f;
    float g = (float)color[1] / 255.0f;
    float b = (float)color[0] / 255.0f;
    float alpha = (1.0f - afterglowBalance) - (float)params[4] / 100.0f;

    float luma = ((g * 0.71520001f + r * 0.21259999f) + b * 0.0722f) * afterglowBalance * colorBalance;
    float outR = ((float)afterglow[2] / 255.0f) * luma + r * colorBalance;
    float outG = ((float)afterglow[1] / 255.0f) * luma + g * colorBalance;
    float outB = ((float)afterglow[0] / 255.0f) * luma + b * colorBalance;
    if (alpha <= 0.0f)
        alpha = 0.0f;

    *pColor = ((DWORD)PackChannel(alpha) << 24) | ((DWORD)PackChannel(outR) << 16)
            | ((DWORD)PackChannel(outG) << 8) | PackChannel(outB);
    return S_OK;
}
