// docs/FilterEffects.md: OpenDWM's filter effects (docs/dcomp-plan.md D7d). 10240 draws its filter effects with
// Direct2D's built-in effects; these are their formulas as Microsoft documents them, one pixel shader per kind of pass
// (FilterEffectPass.h, FilterEffectShader). A pass draws a quad over part of an intermediate; each pixel is a position in
// effect space (device pixels), from which every input is sampled through its own map. Colours are premultiplied, as in
// the rest of dwmcore. Compiled by the build with the Windows SDK's fxc (src/CMakeLists.txt), for feature level 10.

struct InputDesc
{
    float4 mapU;        // the input's texel x at effect-space (x, y): dot(mapU.xyz, (x, y, 1))
    float4 mapV;        // and its texel y
    float4 valid;       // the texels that hold the input: left, top, right, bottom
    float4 texelSize;   // 1 / the texture's width and height
    uint4 flags;        // x: c_inputLinear, c_inputHard, c_inputMirror
};

cbuffer PassConstants : register(b1)
{
    float4 g_origin;            // xy: the effect-space position of the target's pixel (0, 0)
    InputDesc g_input[2];
    float4 g_params[16];        // each shader's parameters
};

cbuffer TableConstants : register(b2)
{
    float4 g_table[4096];       // the table transfer's tables, the turbulence's lattice
};

Texture2D g_input0 : register(t0);
Texture2D g_input1 : register(t1);
SamplerState g_point : register(s0);
SamplerState g_linear : register(s1);

static const uint c_inputLinear = 1;    // bilinear sampling, else nearest
static const uint c_inputHard = 2;      // the input's edge is aliased: not blended with the transparent outside
static const uint c_inputMirror = 4;    // the input mirrors at its edges (a hard-bordered blur)

float4 VSQuad(float2 position : POSITION) : SV_Position
{
    return float4(position, 0.0f, 1.0f);
}

float2 EffectPosition(float4 position)
{
    return position.xy + g_origin.xy;
}

float4 Sample(Texture2D input, InputDesc desc, float2 p)
{
    float2 t = float2(dot(desc.mapU.xyz, float3(p, 1.0f)), dot(desc.mapV.xyz, float3(p, 1.0f)));
    float2 lo = desc.valid.xy;
    float2 hi = desc.valid.zw;
    if (any(hi <= lo))
        return 0.0f;
    float coverage = 1.0f;
    if (desc.flags.x & c_inputMirror)
    {
        t = t < lo ? 2.0f * lo - t : t;
        t = t > hi ? 2.0f * hi - t : t;
    }
    else if ((desc.flags.x & c_inputLinear) && !(desc.flags.x & c_inputHard))
    {
        // Transparent outside the input: bilinear sampling blends the edge texel with it over the last half texel.
        float2 inside = saturate(t - lo + 0.5f) * saturate(hi + 0.5f - t);
        coverage = inside.x * inside.y;
    }
    else
    {
        coverage = all(t >= lo) && all(t < hi) ? 1.0f : 0.0f;
    }
    float2 uv = clamp(t, lo + 0.5f, hi - 0.5f) * desc.texelSize.xy;
    float4 color = (desc.flags.x & c_inputLinear) ? input.SampleLevel(g_linear, uv, 0.0f)
                                                  : input.SampleLevel(g_point, uv, 0.0f);
    return color * coverage;
}

float4 Unpremultiply(float4 c)
{
    return float4(c.a > 0.0f ? c.rgb / c.a : 0.0f, c.a);
}

float4 Premultiply(float4 c)
{
    return float4(c.rgb * c.a, c.a);
}

// Input 0 as it is: the composite effect's inputs, each drawn with its composite mode's blend; the affine transform's,
// through the inverse of its matrix (the input's map).
float4 PSSample(float4 position : SV_Position) : SV_Target
{
    return Sample(g_input0, g_input[0], EffectPosition(position));
}

// D2D's colour matrix: [r g b a 1] x the 5x4 matrix, rows g_params[0-4]. g_params[5].x: 1 for its premultiplied alpha
// mode (the input un-premultiplied first, the output premultiplied after), 0 for straight (the matrix on the input as
// it is); .y: 1 to clamp to [0, 1] before premultiplying. Hue rotation, saturation and linear transfer are colour
// matrices too.
float4 PSColorMatrix(float4 position : SV_Position) : SV_Target
{
    float4 c = Sample(g_input0, g_input[0], EffectPosition(position));
    bool fPremultiplied = g_params[5].x != 0.0f;
    if (fPremultiplied)
        c = Unpremultiply(c);
    float4 o = c.r * g_params[0] + c.g * g_params[1] + c.b * g_params[2] + c.a * g_params[3] + g_params[4];
    if (g_params[5].y != 0.0f)
        o = saturate(o);
    return fPremultiplied ? Premultiply(o) : o;
}

// D2D's brightness: the transfer curve its documentation gives, on each colour channel, alpha kept. g_params[0]: the
// white point's y, M, the elbow, the slope below the elbow; g_params[1].x: the scale (CFilterEffectRenderer).
static const float c_A = 42.0f;
static const float c_B = 380.0f;
static const float c_C = c_B * c_B / (4.0f * c_A);

float3 DtoLogI(float3 d)
{
    return -c_B / (2.0f * c_A) + sqrt((255.0f * d + c_C) / c_A);
}

float3 LogItoD(float3 l)
{
    return (c_A * l * l + c_B * l) / 255.0f;
}

float4 PSBrightness(float4 position : SV_Position) : SV_Target
{
    float4 c = Unpremultiply(Sample(g_input0, g_input[0], EffectPosition(position)));
    float whiteY = g_params[0].x;
    float m = g_params[0].y;
    float elbow = g_params[0].z;
    float3 x = saturate(c.rgb);
    float3 t = x >= elbow ? LogItoD(DtoLogI(x) + m) : x * g_params[0].w;
    return Premultiply(float4(saturate((t - whiteY) * g_params[1].x + whiteY), c.a));
}

// D2D's table transfer: each channel through its table, linearly between entries, on straight colour. g_params[0]: the
// entries of the red, green, blue and alpha tables (0: the channel is kept); g_params[1].x: 1 to clamp. g_table[i]: entry
// i of the four tables.
float Lookup(float c, float cEntries, uint channel)
{
    if (cEntries < 1.0f)
        return c;
    float n = cEntries - 1.0f;
    if (n < 1.0f)
        return g_table[0][channel];
    float x = saturate(c) * n;
    float k = min(floor(x), n - 1.0f);
    uint i = (uint)k;
    float v0 = g_table[i][channel];
    float v1 = g_table[i + 1][channel];
    return v0 + (x - k) * (v1 - v0);
}

float4 PSTableTransfer(float4 position : SV_Position) : SV_Target
{
    float4 c = Unpremultiply(Sample(g_input0, g_input[0], EffectPosition(position)));
    float4 o = float4(Lookup(c.r, g_params[0].x, 0), Lookup(c.g, g_params[0].y, 1), Lookup(c.b, g_params[0].z, 2),
                      Lookup(c.a, g_params[0].w, 3));
    if (g_params[1].x != 0.0f)
        o = saturate(o);
    return Premultiply(o);
}

// One direction of D2D's Gaussian blur, out to three deviations, two taps a sample (bilinear sampling between them at
// the point their weights give). g_params[0]: the step between taps in effect space, the deviation, the radius in taps.
// g_params[1].x: 1 for a shadow's second pass, whose output is g_params[2] (its colour, premultiplied) times the blurred
// alpha.
float4 PSBlur(float4 position : SV_Position) : SV_Target
{
    float2 p = EffectPosition(position);
    float2 step = g_params[0].xy;
    float k2 = -0.5f / (g_params[0].z * g_params[0].z);
    int radius = (int)g_params[0].w;
    float4 sum = Sample(g_input0, g_input[0], p);
    float weights = 1.0f;
    [loop] for (int k = 1; k <= radius; k += 2)
    {
        float w0 = exp(k * k * k2);
        float w1 = k + 1 <= radius ? exp((k + 1) * (k + 1) * k2) : 0.0f;
        float w = w0 + w1;
        float2 offset = (k + w1 / w) * step;
        sum += w * (Sample(g_input0, g_input[0], p + offset) + Sample(g_input0, g_input[0], p - offset));
        weights += 2.0f * w;
    }
    float4 color = sum / weights;
    return g_params[1].x != 0.0f ? g_params[2] * color.a : color;
}

// D2D's flood: its colour, premultiplied (g_params[0]).
float4 PSFlood(float4 position : SV_Position) : SV_Target
{
    return g_params[0];
}

// D2D's turbulence: SVG 1.1's feTurbulence (its reference implementation, in floats), at each pixel's corner. g_params[0]:
// the base frequency (adjusted for stitching), the octaves, 1 for fractal sum (else turbulence); g_params[1]: 1 to
// stitch, then the stitch's width, wrap x, height; g_params[2].x: its wrap y. g_table: the lattice for the seed, the
// gradients of channels 0 and 1 at [0, 514), of 2 and 3 at [514, 1028), the selector at [1028, 1542).
static const int c_perlinN = 4096;

int Selector(int i)
{
    return (int)g_table[1028 + i].x;
}

float2 Gradient(int channel, int i)
{
    float4 entry = g_table[(channel >> 1) * 514 + i];
    return (channel & 1) ? entry.zw : entry.xy;
}

float4 Noise2(float2 v, bool fStitch, int4 stitch)
{
    float2 f = floor(v);
    int2 b0 = (int2)f + c_perlinN;
    int2 b1 = b0 + 1;
    float2 r0 = v - f;
    float2 r1 = r0 - 1.0f;
    if (fStitch)
    {
        if (b0.x >= stitch.y)
            b0.x -= stitch.x;
        if (b1.x >= stitch.y)
            b1.x -= stitch.x;
        if (b0.y >= stitch.w)
            b0.y -= stitch.z;
        if (b1.y >= stitch.w)
            b1.y -= stitch.z;
    }
    b0 &= 255;
    b1 &= 255;
    int i = Selector(b0.x);
    int j = Selector(b1.x);
    int b00 = Selector(i + b0.y);
    int b10 = Selector(j + b0.y);
    int b01 = Selector(i + b1.y);
    int b11 = Selector(j + b1.y);
    float2 s = r0 * r0 * (3.0f - 2.0f * r0);
    float4 result;
    [unroll] for (int channel = 0; channel < 4; ++channel)
    {
        float a = lerp(dot(r0, Gradient(channel, b00)), dot(float2(r1.x, r0.y), Gradient(channel, b10)), s.x);
        float b = lerp(dot(float2(r0.x, r1.y), Gradient(channel, b01)), dot(r1, Gradient(channel, b11)), s.x);
        result[channel] = lerp(a, b, s.y);
    }
    return result;
}

float4 PSTurbulence(float4 position : SV_Position) : SV_Target
{
    float2 v = floor(EffectPosition(position)) * g_params[0].xy;
    int octaves = (int)g_params[0].z;
    bool fFractalSum = g_params[0].w != 0.0f;
    bool fStitch = g_params[1].x != 0.0f;
    int4 stitch = int4(g_params[1].yzw, g_params[2].x);
    float4 sum = 0.0f;
    float ratio = 1.0f;
    [loop] for (int octave = 0; octave < octaves; ++octave)
    {
        float4 noise = Noise2(v, fStitch, stitch);
        sum += (fFractalSum ? noise : abs(noise)) / ratio;
        v *= 2.0f;
        ratio *= 2.0f;
        stitch = int4(stitch.x * 2, 2 * stitch.y - c_perlinN, stitch.z * 2, 2 * stitch.w - c_perlinN);
    }
    float4 color = fFractalSum ? (sum + 1.0f) * 0.5f : sum;
    return Premultiply(saturate(color));
}

// D2D's arithmetic composite: C1 * A * B + C2 * A + C3 * B + C4 on premultiplied colour, A input 0, B input 1 (10240's
// bounds name input 0 for C2, CArithmeticCompositeEffect::GetBoundsFromInputs 0x18011D790). g_params[0]: C1-C4;
// g_params[1].x: 1 to clamp.
float4 PSArithmetic(float4 position : SV_Position) : SV_Target
{
    float2 p = EffectPosition(position);
    float4 a = Sample(g_input0, g_input[0], p);
    float4 b = Sample(g_input1, g_input[1], p);
    float4 k = g_params[0];
    float4 o = k.x * a * b + k.y * a + k.z * b + k.w;
    return g_params[1].x != 0.0f ? saturate(o) : o;
}

// D2D's blend: input 0 the destination B, input 1 the source F; the colour f(F, B) * FA * BA + F * FA * (1 - BA) +
// B * BA * (1 - FA), the alpha FA + BA - FA * BA, clamped (f on straight colour; its documentation's formulas, see
// docs/FilterEffects.md). g_params[0].x: the mode (D2D1_BLEND_MODE).
float Lum(float3 c)
{
    return dot(c, float3(0.30f, 0.59f, 0.11f));
}

float Sat(float3 c)
{
    return max(max(c.r, c.g), c.b) - min(min(c.r, c.g), c.b);
}

// The colour of hueColor's hue with saturation sat (its range) and luminosity lum, brought into gamut towards lum
// (D2D's HSL, whose luminosity weighs 0.30, 0.59, 0.11).
float3 SetHueSatLum(float3 hueColor, float sat, float lum)
{
    float lo = min(min(hueColor.r, hueColor.g), hueColor.b);
    float range = Sat(hueColor);
    float3 c = range > 0.0f ? (hueColor - lo) * (sat / range) : 0.0f;
    c += lum - Lum(c);
    float t = 0.0f;
    [unroll] for (int i = 0; i < 3; ++i)
    {
        if (c[i] < 0.0f)
            t = max(t, -c[i] / (lum - c[i]));
        if (c[i] > 1.0f)
            t = max(t, (1.0f - c[i]) / (lum - c[i]));
    }
    return (lum - c) * t + c;
}

float3 BlendFunction(uint mode, float3 F, float3 B)
{
    switch (mode)
    {
    case 1:     // screen
        return F + B - F * B;
    case 2:     // darken
        return min(F, B);
    case 3:     // lighten
        return max(F, B);
    case 5:     // colour burn
        return B >= 1.0f ? 1.0f : (F <= 0.0f ? 0.0f : 1.0f - min(1.0f, (1.0f - B) / F));
    case 6:     // linear burn
        return max(F + B - 1.0f, 0.0f);
    case 7:     // darker colour
        return Lum(F) < Lum(B) ? F : B;
    case 8:     // lighter colour
        return Lum(F) > Lum(B) ? F : B;
    case 9:     // colour dodge
        return F >= 1.0f ? (B > 0.0f ? 1.0f : 0.0f) : saturate(B / (1.0f - F));
    case 10:    // linear dodge
        return saturate(F + B);
    case 11:    // overlay
        return B < 0.5f ? 2.0f * F * B : 1.0f - 2.0f * (1.0f - F) * (1.0f - B);
    case 12:    // soft light
        return F < 0.5f ? B * (1.0f + (1.0f - B) * (2.0f * F - 1.0f))
                        : (B < 9.0f / 64.0f ? ((9.0f - 18.0f * F) * B + 5.76f * F - 1.88f) * B
                                            : B + (sqrt(B) - B) * (2.0f * F - 1.0f));
    case 13:    // hard light
        return F < 0.5f ? 2.0f * F * B : 1.0f - 2.0f * (1.0f - F) * (1.0f - B);
    case 14:    // vivid light
        return F <= 0.0f ? 0.0f
                         : (F < 0.5f ? saturate((2.0f * F + B - 1.0f) / (2.0f * F))
                                     : (F < 1.0f ? saturate(B / (2.0f * (1.0f - F))) : 1.0f));
    case 15:    // linear light
        return saturate(B + 2.0f * F - 1.0f);
    case 16:    // pin light
        return F > 0.5f ? max(B, 2.0f * F - 1.0f) : min(B, 2.0f * F);
    case 17:    // hard mix
        return F + B < 0.999f ? 0.0f : (F + B > 1.001f ? 1.0f : (B >= F ? 1.0f : 0.0f));
    case 18:    // difference
        return abs(F - B);
    case 19:    // exclusion
        return F + B - 2.0f * F * B;
    case 20:    // hue
        return SetHueSatLum(F, Sat(B), Lum(B));
    case 21:    // saturation
        return SetHueSatLum(B, Sat(F), Lum(B));
    case 22:    // colour
        return SetHueSatLum(F, Sat(F), Lum(B));
    case 23:    // luminosity
        return SetHueSatLum(B, Sat(B), Lum(F));
    case 24:    // subtract
        return B - F;
    case 25:    // division
        return F <= 0.0f ? (B <= 0.0f ? 0.0f : 1.0f) : B / F;
    default:    // multiply
        return F * B;
    }
}

// The dissolve's random number at a pixel (an integer hash; guess: D2D's generator is not documented).
float Random(float2 p)
{
    uint2 q = (uint2)(int2)floor(p);
    uint h = q.x * 0x8DA6B343u ^ q.y * 0xD8163841u;
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    return (h & 0xFFFFFFu) / 16777216.0f;
}

float4 PSBlend(float4 position : SV_Position) : SV_Target
{
    float2 p = EffectPosition(position);
    float4 b = Sample(g_input0, g_input[0], p);
    float4 f = Sample(g_input1, g_input[1], p);
    uint mode = (uint)g_params[0].x;
    if (mode == 4)      // dissolve: the source, opaque, where its alpha beats the pixel's random number
        return f.a > 0.0f && f.a > Random(p) ? float4(f.rgb / f.a, 1.0f) : b;
    float3 F = Unpremultiply(f).rgb;
    float3 B = Unpremultiply(b).rgb;
    float3 color = BlendFunction(mode, F, B) * f.a * b.a + f.rgb * (1.0f - b.a) + b.rgb * (1.0f - f.a);
    return saturate(float4(color, f.a + b.a - f.a * b.a));
}

// A gradient as Direct2D's brushes draw it (docs/CMilCompositionGradientDuce.md). g_params[0], [1]: the map from effect
// space to the gradient's; [2]: a linear one's start and end, a radial one's center and radius; [3]: a radial one's
// origin offset, 1 for a radial one, the extend mode (0 clamp, 1 wrap, 2 mirror); [4]: the stops, 1 for colours in linear
// light. g_table[2i], [2i + 1]: stop i's offset and straight colour, in the order of the offsets.
float ToSrgb(float c)
{
    return c <= 0.0031308f ? c * 12.92f : 1.055f * pow(abs(c), 1.0f / 2.4f) - 0.055f;
}

float4 PSGradient(float4 position : SV_Position) : SV_Target
{
    float3 e = float3(EffectPosition(position), 1.0f);
    float2 p = float2(dot(g_params[0].xyz, e), dot(g_params[1].xyz, e));
    float t;
    if (g_params[3].z != 0.0f)
    {
        float2 radius = max(abs(g_params[2].zw), 1e-6f);
        float2 o = g_params[3].xy / radius;
        float2 d = (p - g_params[2].xy) / radius - o;
        float a = 1.0f - dot(o, o);
        float b = dot(d, o);
        float root = b * b + a * dot(d, d);
        t = abs(a) > 1e-6f && root >= 0.0f ? (b + sqrt(root)) / a : 1.0f;
    }
    else
    {
        float2 axis = g_params[2].zw - g_params[2].xy;
        float length2 = dot(axis, axis);
        t = length2 > 0.0f ? dot(p - g_params[2].xy, axis) / length2 : 1.0f;
    }
    if (g_params[3].w == 1.0f)
        t = frac(t);
    else if (g_params[3].w == 2.0f)
        t = 1.0f - abs(1.0f - 2.0f * frac(t * 0.5f));

    uint cStops = (uint)g_params[4].x;
    float4 color = g_table[1];
    [loop] for (uint i = 1; i < cStops; ++i)
    {
        float from = g_table[2 * i - 2].x;
        float to = g_table[2 * i].x;
        if (t < from)
            break;
        color = to > from ? lerp(g_table[2 * i - 1], g_table[2 * i + 1], saturate((t - from) / (to - from)))
                          : g_table[2 * i + 1];
    }
    if (g_params[4].y != 0.0f)
        color.rgb = float3(ToSrgb(color.r), ToSrgb(color.g), ToSrgb(color.b));
    return Premultiply(saturate(color));
}

// ---------------------------------------------------------------------------------------------------------------------
// 19041's effect graphs (EffectGraph.cpp), after the HLSL wuceffects.dll compiles them from.

// Input 0 repeated past its valid texels: g_params[0].x and .y, along each axis: 0 clamped, 1 wrapped, 2 mirrored.
float Extend(float t, float lo, float hi, float mode)
{
    float size = hi - lo;
    t -= lo;
    if (mode == 1.0f)
        t -= size * floor(t / size);
    else if (mode == 2.0f)
    {
        t -= 2.0f * size * floor(t / (2.0f * size));
        t = size - abs(t - size);
    }
    return lo + clamp(t, 0.5f, size - 0.5f);
}

float4 PSBorder(float4 position : SV_Position) : SV_Target
{
    float3 p = float3(EffectPosition(position), 1.0f);
    InputDesc desc = g_input[0];
    if (any(desc.valid.zw <= desc.valid.xy))
        return 0.0f;
    // Bilinear by hand, so that the last texel blends with the one that follows it.
    float2 t = float2(dot(desc.mapU.xyz, p), dot(desc.mapV.xyz, p));
    float2 lo = floor(t - 0.5f) + 0.5f;
    float2 f = t - lo;
    float2 u = float2(Extend(lo.x, desc.valid.x, desc.valid.z, g_params[0].x),
                      Extend(lo.x + 1.0f, desc.valid.x, desc.valid.z, g_params[0].x)) * desc.texelSize.x;
    float2 v = float2(Extend(lo.y, desc.valid.y, desc.valid.w, g_params[0].y),
                      Extend(lo.y + 1.0f, desc.valid.y, desc.valid.w, g_params[0].y)) * desc.texelSize.y;
    return lerp(lerp(g_input0.SampleLevel(g_point, float2(u.x, v.x), 0.0f),
                     g_input0.SampleLevel(g_point, float2(u.y, v.x), 0.0f), f.x),
                lerp(g_input0.SampleLevel(g_point, float2(u.x, v.y), 0.0f),
                     g_input0.SampleLevel(g_point, float2(u.y, v.y), 0.0f), f.x), f.y);
}

// g_params[0].x: the contrast; .y: 1 to clamp the input. Two parabolas through (0, 0), (0.5, 0.5) and (1, 1).
float4 PSContrast(float4 position : SV_Position) : SV_Target
{
    float4 c = Unpremultiply(Sample(g_input0, g_input[0], EffectPosition(position)));
    if (g_params[0].y != 0.0f)
        c = saturate(c);
    float s = 1.0f - 0.75f * g_params[0].x;
    float c2 = s - 1.0f;
    float b2 = 4.0f - 3.0f * s;
    float a2 = 2.0f * c2;
    float3 low = c.rgb * (c.rgb * -a2 + s);
    float3 high = c.rgb * (c.rgb * a2 + b2) + c2;
    c.rgb = c.rgb < 0.5f ? low : high;
    return Premultiply(c);
}

// g_params[i]: channel i's amplitude, exponent and offset, 1 when it is kept as it is; [4].x: 1 to clamp the output.
float4 PSGammaTransfer(float4 position : SV_Position) : SV_Target
{
    float4 c = Unpremultiply(Sample(g_input0, g_input[0], EffectPosition(position)));
    [unroll] for (uint i = 0; i < 4; ++i)
    {
        if (g_params[i].w == 0.0f)
            c[i] = g_params[i].x * pow(abs(c[i]), g_params[i].y) + g_params[i].z;
    }
    if (g_params[4].x != 0.0f)
        c = saturate(c);
    return Premultiply(c);
}

// g_params[0]: the frequency to a pixel and the offset; [1].xy: the brush's origin.
float NoiseHash(float2 p)
{
    return frac(1e4f * sin(17.0f * p.x + p.y * 0.1f) * (0.1f + abs(sin(p.y * 13.0f + p.x))));
}

float4 PSWhiteNoise(float4 position : SV_Position) : SV_Target
{
    float2 p = (EffectPosition(position) - g_params[1].xy) * 0.81f * g_params[0].xy + g_params[0].zw;
    float2 lo = floor(p - 0.5f) + 0.5f;
    float2 f = p - lo;
    float result = lerp(lerp(NoiseHash(lo), NoiseHash(lo + float2(1.0f, 0.0f)), f.x),
                        lerp(NoiseHash(lo + float2(0.0f, 1.0f)), NoiseHash(lo + 1.0f), f.x), f.y);
    return float4(result.xxx, 1.0f);
}

// A light on the plane, whose normal is +z. g_params[0]: 0 a distant light, 1 a point, 2 a spot; 1 for specular; the
// exponent; the amount. [1].xyz: its position, or the direction to it. [2]: the spot's direction and focus. [3]: the
// cosines of the spot's inner and outer cones, the brush's units to a pixel. [4].rgb: the colour. [5].xy: the brush's origin.
float4 PSLighting(float4 position : SV_Position) : SV_Target
{
    float3 toLight = g_params[1].xyz;
    float3 color = g_params[4].rgb;
    if (g_params[0].x != 0.0f)
        toLight = normalize(toLight - float3((EffectPosition(position) - g_params[5].xy) * g_params[3].zw, 0.0f));
    if (g_params[0].x == 2.0f)
    {
        float along = saturate(dot(-toLight, g_params[2].xyz));
        color *= pow(along, g_params[2].w) * smoothstep(g_params[3].y, g_params[3].x, along);
    }
    if (g_params[0].y == 0.0f)
        return saturate(float4(max(toLight.z, 0.0f) * g_params[0].w * color, 1.0f));
    float3 lit = 0.0f;
    if (toLight.z > 0.0f)
        lit = pow(max(normalize(toLight + float3(0.0f, 0.0f, 1.0f)).z, 0.0f), g_params[0].z) * g_params[0].w * color;
    float alpha = max(lit.r, max(lit.g, lit.b));
    return saturate(float4(lit * alpha, alpha));
}

// 19041's lighting library (dwmcore.dll file offset 0x28A570: AmbientLightingLib0 to SpotLightingLib1, and the
// *SceneLightingEffectLib ones), a light to a pass (Lighting.cpp). g_params[0].x: 0 the ambient lights, 1 a distant light,
// 2 a point, 3 a spot; .y: 0 the light on input 0's colours, 1 on input 0 as a normal map, 2 on a plane; .z: 1 the
// physically based model. [1].rgb: the colour, a spot's within its inner cone; [2].rgb: at its outer one; [3]: the
// position, the inner cone's cosine; [4]: the direction, the outer one's; [5]: the attenuations and the cutoff's bias;
// [6]: the eye, a point if .w is 1; [7].x: the cutoff's scale; [8-10]: the pixel's (x, y, 1) to the light's space, times
// w; [11-13]: the plane's axes and normal there; [14]: the amounts of ambient and diffuse light, the shine and the amount
// of specular light.
float4 PSSceneLight(float4 position : SV_Position) : SV_Target
{
    bool fScene = g_params[0].y != 0.0f;
    bool fAmbient = g_params[0].x == 0.0f;
    float2 effect = EffectPosition(position);
    float4 color = g_params[0].y == 2.0f ? float4(0.5f, 0.5f, 1.0f, 1.0f) : Sample(g_input0, g_input[0], effect);
    float3 normal = g_params[13].xyz;
    float4 amounts = fScene ? g_params[14] : float4(1.0f, 0.6f, 16.0f, 0.4f);
    if (fScene)
    {
        if (!any(color))
            return float4(0.0f, 0.0f, 0.0f, fAmbient ? 1.0f : 0.0f);
        float3 map = normalize(Unpremultiply(color).rgb * 2.0f - 1.0f);
        normal = map.x * g_params[11].xyz - map.y * g_params[12].xyz + map.z * normal;
        color = float4(1.0f, 1.0f, 1.0f, fAmbient ? 1.0f : 0.0f);
    }
    if (fAmbient)
        return float4(color.rgb * g_params[1].rgb * amounts.x, color.a);

    float4 h = effect.x * g_params[8] + effect.y * g_params[9] + g_params[10];
    float3 p = h.xyz / h.w;
    float3 eye = g_params[6].w > 0.5f ? normalize(g_params[6].xyz - p) : g_params[6].xyz;
    float3 toLight = -g_params[4].xyz;
    float3 light = g_params[1].rgb;
    if (g_params[0].x != 1.0f)
    {
        float3 between = g_params[3].xyz - p;
        float distance = length(between);
        toLight = between / distance;
        if (g_params[0].x == 3.0f)
        {
            float cone = (saturate(dot(-toLight, g_params[4].xyz)) - g_params[4].w) / (g_params[3].w - g_params[4].w);
            cone = saturate(cone);
            light = lerp(g_params[2].rgb, light, cone) * (cone * cone * (3.0f - 2.0f * cone));
        }
        light *= saturate((1.0f - (distance * g_params[7].x + g_params[5].w)) /
                          (g_params[5].x + distance * (g_params[5].y + distance * g_params[5].z)));
    }
    float diffuse = dot(normal, toLight);
    float specular = 0.0f;
    if (diffuse > 0.0f)
    {
        float3 halfway = normalize(eye + toLight);
        specular = pow(max(dot(normal, halfway), 0.0f), amounts.z);
        if (g_params[0].z == 0.0f)
        {
            specular *= amounts.w;
        }
        else
        {
            float fresnel = amounts.w + (1.0f - amounts.w) * pow(saturate(1.0f - dot(toLight, halfway)), 5.0f);
            specular *= amounts.w > 0.0f ? (amounts.z + 2.0f) * 0.125f * fresnel * diffuse : 0.0f;
        }
    }
    return float4(color.rgb * light * (amounts.y * max(diffuse, 0.0f) + specular), 0.0f);
}
