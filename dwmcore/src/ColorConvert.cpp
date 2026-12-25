// Globals.md section 4.2: the scalar colour conversions (premultiplication and the sRGB/scRGB curves). The tables are
// defined in PixelConvert.cpp.

#include "PixelConvert.h"

// The sRGB byte of a linear value (NaN and values <= 0 give 0, values >= 1 give 255).
static BYTE LinearToSRGB(float v)
{
    if (!(v > 0.0f))
        return 0;
    if (!(1.0f > v))
        return 0xFF;
    return GammaLUT_scRGB_to_sRGB[(UINT)(__int64)floor((double)(v * 3354.0f) + 0.5)];
}

// 0x7FF4E0E7460 _GetAValue
BYTE _GetAValue(ULONG argb)
{
    return (BYTE)(argb >> 24);
}

// 0x7FF4E0E746C _GetRValue
// The COLORREF convention (red in the low byte), applied by Convert_MilColorB_* to 0xAARRGGBB: "R" is the blue byte.
BYTE _GetRValue(ULONG argb)
{
    return (BYTE)argb;
}

// 0x7FF4E0E7478 _GetGValue
BYTE _GetGValue(ULONG argb)
{
    return (BYTE)(argb >> 8);
}

// 0x7FF4E0E75B0 _GetBValue
BYTE _GetBValue(ULONG argb)
{
    return (BYTE)(argb >> 16);
}

// 0x7FF4E16B9A0 Premultiply
// Each colour byte becomes (c * a + 128 + ((c * a + 128) >> 8)) >> 8, the exact rounding of c * a / 255.
UINT Premultiply(UINT argb)
{
    UINT a = argb >> 24;
    if (a == 0xFF)
        return argb;
    if (!a)
        return 0;
    UINT g = a * ((argb >> 8) & 0xFF) + 128;
    UINT rb = a * (argb & 0xFF00FF) + 0x800080;
    return (a << 24) | ((g + ((g >> 8) & 0xFFFF)) & 0xFF00) | (((rb + ((rb >> 8) & 0xFF00FF)) >> 8) & 0xFF00FF);
}

// 0x7FF4E16B914 Unpremultiply
// Each colour byte becomes min((c * UnpremultiplyTable[a]) >> 16, 255); alpha 0 and 255 are returned unchanged.
UINT Unpremultiply(UINT argb)
{
    UINT a = argb >> 24;
    if (!a || a == 0xFF)
        return argb;
    UINT scale = UnpremultiplyTable[a];
    UINT r = (scale * ((argb >> 16) & 0xFF)) >> 16;
    UINT b = (scale * (argb & 0xFF)) >> 16;
    UINT g = (scale * ((argb >> 8) & 0xFF)) >> 16;
    if (r > 0xFF)
        r = 0xFF;
    if (g > 0xFF)
        g = 0xFF;
    if (b > 0xFF)
        b = 0xFF;
    return b | ((g | (((a << 8) | r) << 8)) << 8);
}

// 0x7FF4E0EBE9C Premultiply
void Premultiply(D3DCOLORVALUE *pColor)
{
    float a = pColor->a;
    float b = a * pColor->b;
    float r = a * pColor->r;
    float g = pColor->a * pColor->g;
    pColor->b = b;
    pColor->r = r;
    pColor->g = g;
}

// 0x7FF4E16BA0C Unpremultiply
// Only for alpha > 0 (NaN and 0 leave the colour unchanged).
void Unpremultiply(D3DCOLORVALUE *pColor)
{
    float a = pColor->a;
    if (a > 0.0f)
    {
        float g = pColor->g / a;
        pColor->r = pColor->r / a;
        float b = pColor->b;
        pColor->g = g;
        pColor->b = b / a;
    }
}

// 0x7FF4E17378C ClampAndPremultiply
// Clamps the channels to at most 1 (not below 0; NaN becomes 1), then premultiplies.
void ClampAndPremultiply(const D3DCOLORVALUE *pIn, D3DCOLORVALUE &out)
{
    out = *pIn;
    if (!(1.0f > out.a))
        out.a = 1.0f;
    if (!(1.0f > out.r))
        out.r = 1.0f;
    if (!(1.0f > out.g))
        out.g = 1.0f;
    if (!(1.0f > out.b))
        out.b = 1.0f;
    Premultiply(&out);
}

// 0x7FF4E16BBCC Convert_sRGB_UINT16_To_scRGB_float
// Linear interpolation of GammaLUT_sRGB_to_scRGB at value / 257 (16.16 fixed point), in double, divided by 255.
float Convert_sRGB_UINT16_To_scRGB_float(WORD value)
{
    UINT fixed = (0xFF01 * (UINT)value) >> 8;
    UINT index = fixed >> 16;
    UINT fraction = fixed & 0xFFFF;
    double v = GammaLUT_sRGB_to_scRGB[index];
    if (fraction)
        v = v + ((double)GammaLUT_sRGB_to_scRGB[index + 1] - v) * (double)fraction * (1.0 / 65536.0);
    return (float)(v * (1.0 / 255.0));
}

// 0x7FF4E16BC30 Convert_scRGB_float_To_sRGB_UINT16
// The inverse: finds the LUT interval of value * 255 (starting from the 8-bit LUT's guess) and interpolates inside it,
// in 1/256 steps.
WORD Convert_scRGB_float_To_sRGB_UINT16(float value)
{
    double v = (double)value * 255.0;
    if (!(v > 0.0))
        return 0;
    if (v >= 255.0)
        return 0xFFFF;

    UINT guess = LinearToSRGB(value);
    UINT i = guess < 254 ? guess : 254;
    while (i <= 254 && (double)GammaLUT_sRGB_to_scRGB[i] > v)
        --i;
    UINT j = i < 254 ? i : 254;
    while (j <= 254 && !(v < (double)GammaLUT_sRGB_to_scRGB[j + 1]))
        ++j;
    UINT k = j < 254 ? j : 254;

    float low = GammaLUT_sRGB_to_scRGB[k];
    int step = (int)(__int64)floor((v - (double)low) / (double)(GammaLUT_sRGB_to_scRGB[k + 1] - low) * 256.0 + 0.5);
    return (WORD)((0x10101 * (UINT)((k << 8) + step)) >> 16);
}

// 0x7FF4E16BA4C Convert_MilColorF_scRGB_To_MilColorB_sRGB
// Alpha floor(a * 255 + 0.5) clamped to a byte; the colour through the LUT.
UINT Convert_MilColorF_scRGB_To_MilColorB_sRGB(const D3DCOLORVALUE *pColor)
{
    D3DCOLORVALUE c = *pColor;
    int a = (int)floor((double)(c.a * 255.0f) + 0.5);
    BYTE alpha = a <= 255 ? (BYTE)(a >= 0 ? a : 0) : 0xFF;
    BYTE r = LinearToSRGB(c.r);
    BYTE g = LinearToSRGB(c.g);
    BYTE b = LinearToSRGB(c.b);
    return b | ((UINT)alpha << 24) | ((g | ((UINT)r << 8)) << 8);
}

// 0x7FF4E0B9F6C Convert_MilColorF_scRGB_To_MilColorF_sRGB
// Alpha clamped to 0..1 (NaN becomes 0); the colour through the LUT, as byte / 255.
D3DCOLORVALUE Convert_MilColorF_scRGB_To_MilColorF_sRGB(const D3DCOLORVALUE *pColor)
{
    D3DCOLORVALUE out = *pColor;
    float a = pColor->a;
    if (a > 1.0f)
        a = 1.0f;
    else if (!(a >= 0.0f))
        a = 0.0f;
    out.a = a;
    out.r = (float)LinearToSRGB(pColor->r) / 255.0f;
    out.g = (float)LinearToSRGB(pColor->g) / 255.0f;
    out.b = (float)LinearToSRGB(pColor->b) / 255.0f;
    return out;
}

// The low bits of float(x + 1.5 * 2^22 + 0.25) after the double addition: twice x rounded, in bits 1..8 (CFloatFPU-style
// rounding, Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB).
static UINT MagicRoundBits(float x)
{
    float f = (float)((double)x + 6291456.25);
    UINT bits;
    memcpy(&bits, &f, sizeof(bits));
    return bits;
}

// 0x7FF4E0D81B0 Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB
UINT Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(const D3DCOLORVALUE *pColor)
{
    D3DCOLORVALUE c = Convert_MilColorF_scRGB_To_MilColorF_sRGB(pColor);
    UINT a = MagicRoundBits(c.a * 255.0f);
    UINT r = MagicRoundBits(c.r * c.a * 255.0f);
    UINT g = MagicRoundBits(c.g * c.a * 255.0f);
    UINT b = MagicRoundBits(c.b * c.a * 255.0f);
    UINT high = (((a & ~1u) << 8) | (r & 0x1FE)) << 15;
    int low = (int)(((g & 0x1FE) << 10) | (UINT)((int)((b & 0x1FE) << 10) >> 8)) >> 3;
    return (UINT)low | high;
}

// 0x7FF4E0EC258 Convert_MilColorF_scRGB_To_Premultiplied_MilColorF_sRGB
D3DCOLORVALUE Convert_MilColorF_scRGB_To_Premultiplied_MilColorF_sRGB(const D3DCOLORVALUE *pColor)
{
    D3DCOLORVALUE out = Convert_MilColorF_scRGB_To_MilColorF_sRGB(pColor);
    float a = out.a;
    float b = a * out.b;
    float r = a * out.r;
    float g = out.a * out.g;
    out.b = b;
    out.r = r;
    out.g = g;
    return out;
}

// 0x7FF4E0E7524 Convert_MilColorB_sRGB_To_MilColorF_scRGB
// Through the _Get?Value helpers, so red comes from the low byte (see _GetRValue).
void Convert_MilColorB_sRGB_To_MilColorF_scRGB(UINT argb, D3DCOLORVALUE &color)
{
    color.a = (float)_GetAValue(argb) / 255.0f;
    color.r = GammaLUT_sRGB_to_scRGB[_GetRValue(argb)] / 255.0f;
    color.g = GammaLUT_sRGB_to_scRGB[_GetGValue(argb)] / 255.0f;
    color.b = GammaLUT_sRGB_to_scRGB[_GetBValue(argb)] / 255.0f;
}

// 0x7FF4E16BDA0 Convert_MilColorB_sRGB_To_MilColorF_sRGB
void Convert_MilColorB_sRGB_To_MilColorF_sRGB(UINT argb, D3DCOLORVALUE &color)
{
    color.a = (float)_GetAValue(argb) / 255.0f;
    color.r = (float)_GetRValue(argb) / 255.0f;
    color.g = (float)_GetGValue(argb) / 255.0f;
    color.b = (float)_GetBValue(argb) / 255.0f;
}

// OpenDWM (docs/dcomp-plan.md D2e, D7b): a D2D colour (sRGB, not premultiplied: DirectComposition's layer, heat-map and
// redraw-region colours) as dwmcore's solid colours are, scRGB: each channel through Convert_sRGB_UINT16_To_scRGB_float
// at 16 bits, clamped to 0..1 first (NaN to 0); alpha clamped to 0..1 (NaN to 0).
D3DCOLORVALUE Convert_MilColorF_sRGB_To_MilColorF_scRGB(const D3DCOLORVALUE &color)
{
    auto channel = [](float value) {
        if (!(value > 0.0f))
            return 0.0f;
        if (value >= 1.0f)
            return 1.0f;
        return Convert_sRGB_UINT16_To_scRGB_float(static_cast<WORD>(value * 65535.0f + 0.5f));
    };
    D3DCOLORVALUE out;
    out.r = channel(color.r);
    out.g = channel(color.g);
    out.b = channel(color.b);
    out.a = color.a > 0.0f ? (color.a < 1.0f ? color.a : 1.0f) : 0.0f;
    return out;
}
