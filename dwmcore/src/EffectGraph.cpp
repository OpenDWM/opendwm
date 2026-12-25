// docs/EffectGraph.md (OpenDWM)

#include "EffectGraph.h"

#include <float.h>
#include <math.h>
#include <string.h>

#include "CDrawingContext.h"
#include "CMilExpressionValue.h"
#include "ContentImage.h"
#include "Instrumentation.h"
#include "WPF.h"

namespace
{
// A property of a type's structure: where its floats are.
struct Property
{
    BYTE ib;
    BYTE cFloats;       // 0: not floats (an enumeration, a flag): never animated
};

struct TypeInfo
{
    GUID id;                            // the Direct2D or Windows.UI.Composition effect
    UINT cbProperties;
    UINT cProperties;
    Property rgProperties[17];
};

// wuceffects.dll's effect types (the table at 0x180031000 and each type's getters), in CEffectGraph::Type's order.
const TypeInfo c_rgTypes[CEffectGraph::TypeCount] = {
    {{0xc80ecff0, 0x3fd5, 0x4f05, {0x83, 0x28, 0xc5, 0xd1, 0x72, 0x4b, 0x4f, 0x0a}}, 0, 0, {}},
    {{0x6aa97485, 0x6354, 0x4cfc, {0x90, 0x8c, 0xe4, 0xa7, 0x4f, 0x62, 0xc9, 0x6c}}, 36, 4,
     {{0, 0}, {4, 0}, {8, 6}, {32, 1}}},
    {{0xfc151437, 0x049a, 0x4784, {0xa2, 0x4a, 0xf1, 0xc4, 0xda, 0xf2, 0x09, 0x87}}, 20, 2, {{0, 4}, {16, 0}}},
    {{0x81c5b77b, 0x13f8, 0x4cdd, {0xad, 0x20, 0xc8, 0x90, 0x54, 0x7a, 0xc6, 0x5d}}, 4, 1, {{0, 0}}},
    {{0x2a2d49c0, 0x4acf, 0x43c7, {0x8c, 0x6a, 0x7c, 0x4a, 0x27, 0x87, 0x4d, 0x27}}, 8, 2, {{0, 0}, {4, 0}}},
    {{0x921f03d6, 0x641c, 0x47df, {0x85, 0x2d, 0xb4, 0xbb, 0x61, 0x53, 0xae, 0x11}}, 88, 3, {{0, 20}, {80, 0}, {84, 0}}},
    {{0x48fc9f51, 0xf6ac, 0x48f1, {0x8b, 0x58, 0x3b, 0x28, 0xac, 0x46, 0xf7, 0x6d}}, 4, 1, {{0, 0}}},
    {{0xb648a78a, 0x0ed5, 0x4f80, {0xa9, 0x4a, 0x8e, 0x82, 0x5a, 0xca, 0x6b, 0x77}}, 8, 2, {{0, 1}, {4, 0}}},
    {{0x12f575e8, 0x4db1, 0x485f, {0x9a, 0x84, 0x03, 0xa0, 0x7d, 0xd3, 0x82, 0x9f}}, 4, 1, {{0, 1}}},
    {{0x3e7efd62, 0xa32d, 0x46d4, {0xa8, 0x3c, 0x52, 0x78, 0x88, 0x9a, 0xc9, 0x54}}, 40, 7,
     {{0, 1}, {4, 1}, {8, 1}, {12, 1}, {16, 3}, {28, 2}, {36, 0}}},
    {{0x428c1ee5, 0x77b8, 0x4450, {0x8a, 0xb5, 0x72, 0x21, 0x9c, 0x21, 0xab, 0xda}}, 44, 8,
     {{0, 1}, {4, 1}, {8, 1}, {12, 1}, {16, 1}, {20, 3}, {32, 2}, {40, 0}}},
    {{0xb56c8cfa, 0xf634, 0x41ee, {0xbe, 0xe0, 0xff, 0xa6, 0x17, 0x10, 0x60, 0x04}}, 4, 1, {{0, 1}}},
    {{0x61c23c20, 0xae69, 0x4d8e, {0x94, 0xcf, 0x50, 0x07, 0x8d, 0xf6, 0x38, 0xf2}}, 16, 1, {{0, 4}}},
    {{0x409444c4, 0xc419, 0x41a0, {0xb0, 0xc1, 0x8c, 0xd0, 0xc0, 0xa1, 0x8e, 0x42}}, 56, 17,
     {{0, 1}, {4, 1}, {8, 1}, {48, 0}, {12, 1}, {16, 1}, {20, 1}, {49, 0}, {24, 1}, {28, 1}, {32, 1}, {50, 0}, {36, 1},
      {40, 1}, {44, 1}, {51, 0}, {52, 0}}},
    {{0x1feb6d69, 0x2fe6, 0x4ac9, {0x8c, 0x58, 0x1d, 0x7f, 0x93, 0xe7, 0xa6, 0xa5}}, 12, 3, {{0, 1}, {4, 0}, {8, 0}}},
    {{0x36dde0eb, 0x3725, 0x42e0, {0x83, 0x6d, 0x52, 0xfb, 0x20, 0xae, 0xe6, 0x44}}, 0, 0, {}},
    {{0x0f4458ec, 0x4b32, 0x491b, {0x9e, 0x85, 0xbd, 0x73, 0xf4, 0x4d, 0x3e, 0xb6}}, 4, 1, {{0, 1}}},
    {{0xe0c3784d, 0xcb39, 0x4e84, {0xb6, 0xfd, 0x6b, 0x72, 0xf0, 0x81, 0x02, 0x63}}, 0, 0, {}},
    {{0xad47c8fd, 0x63ef, 0x4acc, {0x9b, 0x51, 0x67, 0x97, 0x9c, 0x03, 0x6c, 0x06}}, 40, 13,
     {{0, 1}, {4, 1}, {32, 0}, {8, 1}, {12, 1}, {33, 0}, {16, 1}, {20, 1}, {34, 0}, {24, 1}, {28, 1}, {35, 0}, {36, 0}}},
    {{0x41251ab7, 0x0beb, 0x46f8, {0x9d, 0xa7, 0x59, 0xe9, 0x3f, 0xcc, 0xe5, 0xde}}, 0, 0, {}},
    {{0x811d79a4, 0xde28, 0x4454, {0x80, 0x94, 0xc6, 0x46, 0x85, 0xf8, 0xbd, 0x4c}}, 8, 1, {{0, 1}}},
    {{0xb9e303c3, 0xc08c, 0x4f91, {0x8b, 0x7b, 0x38, 0x65, 0x6b, 0xc4, 0x8c, 0x20}}, 44, 6,
     {{0, 3}, {12, 1}, {16, 1}, {20, 3}, {32, 2}, {40, 0}}},
    {{0x09c3ca26, 0x3ae2, 0x4f09, {0x9e, 0xbc, 0xed, 0x38, 0x65, 0xd5, 0x3f, 0x22}}, 48, 7,
     {{0, 3}, {12, 1}, {16, 1}, {20, 1}, {24, 3}, {36, 2}, {44, 0}}},
    {{0x5cb2d9cf, 0x327d, 0x459f, {0xa0, 0xce, 0x40, 0xc0, 0xb2, 0x08, 0x6b, 0xf7}}, 4, 1, {{0, 1}}},
    {{0x91bb5e52, 0x95d1, 0x4f8b, {0x9a, 0x5a, 0x64, 0x08, 0xb2, 0x4b, 0x8c, 0x6a}}, 20, 5,
     {{0, 1}, {4, 1}, {8, 1}, {12, 1}, {16, 0}}},
    {{0x3a1af410, 0x5f1d, 0x4dbe, {0x84, 0xdf, 0x91, 0x5d, 0xa7, 0x9b, 0x71, 0x53}}, 8, 2, {{0, 1}, {4, 0}}},
    {{0x818a1105, 0x7932, 0x44f4, {0xaa, 0x86, 0x08, 0xae, 0x7b, 0x2f, 0x2c, 0x93}}, 64, 9,
     {{0, 3}, {12, 3}, {24, 1}, {28, 1}, {32, 1}, {36, 1}, {40, 3}, {52, 2}, {60, 0}}},
    {{0xedae421e, 0x7654, 0x4a37, {0x9d, 0xb8, 0x71, 0xac, 0xc1, 0xbe, 0xb3, 0xc1}}, 68, 10,
     {{0, 3}, {12, 3}, {24, 1}, {28, 1}, {32, 1}, {36, 1}, {40, 1}, {44, 3}, {56, 2}, {64, 0}}},
    {{0x89176087, 0x8af9, 0x4a08, {0xae, 0xb1, 0x89, 0x5f, 0x38, 0xdb, 0x17, 0x66}}, 8, 2, {{0, 1}, {4, 1}}},
    {{0x36312b17, 0xf7dd, 0x4014, {0x91, 0x5d, 0xff, 0xca, 0x76, 0x8c, 0xf2, 0x11}}, 20, 2, {{0, 4}, {16, 0}}},
    {{0x6152dfc6, 0x9fba, 0x4810, {0x8c, 0xba, 0xb2, 0x80, 0xaa, 0x27, 0xbf, 0xf6}}, 16, 2, {{0, 2}, {8, 2}}},
};

const float c_radiansPerDegree = 0.0174532925f;
const UINT c_sourceOver = 0, c_plus = 9;        // D2D1_COMPOSITE_MODE

float Min(float a, float b)
{
    return a < b ? a : b;
}

float Max(float a, float b)
{
    return a > b ? a : b;
}

class CReader
{
public:
    CReader(const BYTE *pb, UINT cb) : m_pb(pb), m_cb(cb), m_fFailed(false) {}

    void Read(void *pv, UINT cb)
    {
        if (cb > m_cb || m_fFailed)
        {
            m_fFailed = true;
            memset(pv, 0, cb);
            return;
        }
        memcpy(pv, m_pb, cb);
        m_pb += cb;
        m_cb -= cb;
    }
    UINT ReadUInt()
    {
        UINT value;
        Read(&value, sizeof(value));
        return value;
    }
    // A count of at most cMax.
    UINT ReadCount(UINT cMax)
    {
        const UINT c = ReadUInt();
        if (c > cMax)
            m_fFailed = true;
        return m_fFailed ? 0 : c;
    }
    bool Failed() const { return m_fFailed; }

private:
    const BYTE *m_pb;
    UINT m_cb;
    bool m_fFailed;
};

// wuceffects' TempAndTintUtils: the gains of red and blue for a temperature and a tint (NormalizedTempTintToGains
// 0x1800228D8): the white points of both, on Robertson's isotemperature lines, as linear sRGB relative to green.
struct Isotherm
{
    float mired, u, v, slope;
};
const Isotherm c_rgIsotherms[31] = {
    {0.0f, 0.18006f, 0.26352f, -0.24341f},       {0.00001f, 0.18066f, 0.26589f, -0.25479f},
    {0.00002f, 0.18133f, 0.26846f, -0.26876f},   {0.00003f, 0.18208f, 0.27119f, -0.28539f},
    {0.00004f, 0.18293f, 0.27407f, -0.3047f},    {0.00005f, 0.18388f, 0.27709f, -0.32675f},
    {0.00006f, 0.18494f, 0.28021f, -0.35156f},   {0.00007f, 0.18611f, 0.28342f, -0.37915f},
    {0.00008f, 0.1874f, 0.28668f, -0.40955f},    {0.00009f, 0.1888f, 0.28997f, -0.44278f},
    {0.0001f, 0.19032f, 0.29326f, -0.47888f},    {0.000125f, 0.19462f, 0.30141f, -0.58204f},
    {0.00015f, 0.19962f, 0.30921f, -0.70471f},   {0.000175f, 0.20525f, 0.31647f, -0.84901f},
    {0.0002f, 0.21142f, 0.32312f, -1.0182f},     {0.000225f, 0.21807f, 0.32909f, -1.2168f},
    {0.00025f, 0.22511f, 0.33439f, -1.4512f},    {0.000275f, 0.23247f, 0.33904f, -1.7298f},
    {0.0003f, 0.2401f, 0.34308f, -2.0637f},      {0.000325f, 0.24792f, 0.34655f, -2.4681f},
    {0.00035f, 0.25591f, 0.34951f, -2.9641f},    {0.000375f, 0.264f, 0.352f, -3.5814f},
    {0.0004f, 0.27218f, 0.35407f, -4.3633f},     {0.000425f, 0.28039f, 0.35577f, -5.3762f},
    {0.00045f, 0.28863f, 0.35714f, -6.7262f},    {0.000475f, 0.29685f, 0.35823f, -8.5955f},
    {0.0005f, 0.30505f, 0.35907f, -11.324f},     {0.000525f, 0.3132f, 0.35968f, -15.628f},
    {0.00055f, 0.32129f, 0.36011f, -23.325f},    {0.000575f, 0.32931f, 0.36038f, -40.77f},
    {0.0006f, 0.33724f, 0.36051f, -116.45f},
};

// TempTintToYUV (0x180022C28) and Yuv1960toXYZ (0x180022E48), then linear sRGB.
void GetWhitePoint(float temperature, float tint, float (&rgb)[3])
{
    const float mired = 1.0f / Max(1666.6666f, temperature);
    tint = Min(0.1f, Max(-0.1f, tint));
    UINT i = 1;
    while (i < 30 && !(mired >= c_rgIsotherms[i - 1].mired && mired <= c_rgIsotherms[i].mired))
        ++i;
    const Isotherm &a = c_rgIsotherms[i - 1], &b = c_rgIsotherms[i];
    const float f = (mired - a.mired) / (b.mired - a.mired);
    const float ax = 1.0f / sqrtf(a.slope * a.slope + 1.0f), bx = 1.0f / sqrtf(b.slope * b.slope + 1.0f);
    const float slope = (a.slope * ax + (b.slope * bx - a.slope * ax) * f) / (ax + (bx - ax) * f);
    const float along = -tint / sqrtf(slope * slope + 1.0f);
    float u = a.u + (b.u - a.u) * f + along;
    float v = a.v + (b.v - a.v) * f + along * slope;
    // MapUV (0x18002286C) keeps the point under the line v = 0.4 - 0.1 u, moving it towards the untinted one.
    const float u0 = a.u + (b.u - a.u) * f, v0 = a.v + (b.v - a.v) * f;
    const float limit = 0.4f - u * 0.1f;
    if (v > limit)
    {
        const float t = (limit - v) / ((v0 - (u0 - u) * -0.1f) - v);
        u += (u0 - u) * t;
        v += (v0 - v) * t;
    }
    float x = 0.0f, z = 0.0f;
    if (v >= 1e-7f)
    {
        x = u * 6.0f / (v * 4.0f);
        z = ((4.0f - u) * 6.0f - v * 60.0f) / (v * 12.0f);
    }
    rgb[0] = 3.2404542f * x - 1.5371385f - 0.4985314f * z;
    rgb[1] = -0.969266f * x + 1.8760108f + 0.041556f * z;
    rgb[2] = 0.0556434f * x - 0.2040259f + 1.0572252f * z;
}

void GetTemperatureGains(float temperature, float tint, float *pRed, float *pBlue)
{
    // 0x1800228D8's constants: 1 / 6502 K, moved by the temperature; what it is compared with moves too when it is cold.
    const float t = temperature * 100.0f * 0.0125f;
    float kelvin = 6502.0781f;
    if (t > 0.0f)
        kelvin = 1.0f / (t * 0.00006842523f + 0.00015379698f);
    else if (t < 0.0f)
        kelvin = 1.0f / (0.00015379698f + t * 0.000053796315f);
    float target[3], neutral[3];
    GetWhitePoint(kelvin, 0.0032560001f + tint * 1.25f * 0.01f, target);
    GetWhitePoint(t < 0.0f ? 1.0f / (0.00015379698f - t * 0.000084298255f) : 6502.0781f, 0.0032560001f, neutral);
    *pRed = (target[0] / target[1]) / (neutral[0] / neutral[1]);
    *pBlue = (target[2] / target[1]) / (neutral[2] / neutral[1]);
}

bool Contains(const RECT &rc, const RECT &rcInner)
{
    return rcInner.left >= rc.left && rcInner.top >= rc.top && rcInner.right <= rc.right && rcInner.bottom <= rc.bottom;
}

RECT RoundOut(const CMilRectF &rc)
{
    const float limit = 1e6f;
    RECT rcOut = {static_cast<LONG>(floorf(Max(rc.left, -limit))), static_cast<LONG>(floorf(Max(rc.top, -limit))),
                  static_cast<LONG>(ceilf(Min(rc.right, limit))), static_cast<LONG>(ceilf(Min(rc.bottom, limit)))};
    return rcOut;
}

// One drawing of a graph.
class CEvaluation
{
public:
    CEvaluation(const CEffectGraph &graph, CDrawingContext *pContext, CEffectGraph::Client *pClient,
                const CEffectGraph::Space &space)
        : m_graph(graph), m_pContext(pContext), m_pClient(pClient), m_space(space)
    {
        memset(m_rgNodes, 0, sizeof(m_rgNodes));
        memset(m_rgInputs, 0, sizeof(m_rgInputs));
        memcpy(m_rgbProperties, graph.m_rgbProperties, sizeof(m_rgbProperties));
        ApplyProperties();
    }
    ~CEvaluation()
    {
        for (FilterEffectImage &image : m_rgNodes)
            ReleaseFilterEffectImage(&image);
        for (FilterEffectImage &image : m_rgInputs)
            ReleaseFilterEffectImage(&image);
    }

    // Node iNode over the pixels rc (a reference in pImage). A node named twice is drawn once.
    HRESULT DrawNode(UINT iNode, const RECT &rc, FilterEffectImage *pImage);

    // The values a premultiplied channel may have (red, green, blue, alpha).
    struct Range
    {
        float lo[4], hi[4];
    };
    // What node iNode's pixels may be, as DrawPasses' shaders and blends make them. False: not known.
    bool GetRange(UINT iNode, Range *pRange) const;

private:
    bool GetSourceRange(const CEffectGraph::Node &node, UINT i, Range *pRange) const;
    void ApplyProperties();
    HRESULT DrawSource(const CEffectGraph::Node &node, UINT i, const RECT &rc, FilterEffectImage *pImage);
    HRESULT DrawPasses(const CEffectGraph::Node &node, const RECT &rc, const FilterEffectOutput &output);
    RECT Limit(const RECT &rc) const;

    template <typename T>
    const T &Get(const CEffectGraph::Node &node, UINT ib) const
    {
        return *reinterpret_cast<const T *>(m_rgbProperties + node.ibProperties + ib);
    }

    const CEffectGraph &m_graph;
    CDrawingContext *m_pContext;
    CEffectGraph::Client *m_pClient;
    const CEffectGraph::Space &m_space;
    FilterEffectImage m_rgNodes[CEffectGraph::c_cMaxNodes];
    FilterEffectImage m_rgInputs[CEffectGraph::c_cMaxInputs];
    __declspec(align(4)) BYTE m_rgbProperties[CEffectGraph::c_cbMaxProperties];
};

// The brush's property set over the description's own values.
void CEvaluation::ApplyProperties()
{
    for (UINT i = 0; i < m_graph.m_cAnimatable; ++i)
    {
        const CEffectGraph::Animatable &animatable = m_graph.m_rgAnimatable[i];
        const CEffectGraph::Node &node = m_graph.m_rgNodes[animatable.node];
        const Property &property = c_rgTypes[node.type].rgProperties[animatable.property];
        CMilExpressionValue value;
        if (!property.cFloats || !m_pClient->GetProperty(i, &value) || !value.fValid)
            continue;
        float *prg = reinterpret_cast<float *>(m_rgbProperties + node.ibProperties + property.ib);
        const UINT c = value.GetChannelCount();
        switch (animatable.mapping)
        {
        case CEffectGraph::ComponentX:
        case CEffectGraph::ComponentY:
        case CEffectGraph::ComponentZ:
        case CEffectGraph::ComponentW:
            if (animatable.mapping - CEffectGraph::ComponentX < property.cFloats)
                prg[animatable.mapping - CEffectGraph::ComponentX] = value.rgf[0];
            break;
        case CEffectGraph::RadiansToDegrees:
            prg[0] = value.rgf[0] / c_radiansPerDegree;
            break;
        default:
            memcpy(prg, value.rgf, (c < property.cFloats ? c : property.cFloats) * sizeof(float));
            break;
        }
    }
}

// What of rc is worth drawing: an effect that moves or spreads its input asks for pixels far outside the brush.
RECT CEvaluation::Limit(const RECT &rc) const
{
    const int c_reach = 2048;
    RECT rcLimit = RoundOut(m_space.rcBrush), rcOut;
    InflateRect(&rcLimit, c_reach, c_reach);
    if (!IntersectRect(&rcOut, &rc, &rcLimit))
        SetRectEmpty(&rcOut);
    return rcOut;
}

HRESULT CEvaluation::DrawNode(UINT iNode, const RECT &rc, FilterEffectImage *pImage)
{
    HRESULT hr = S_OK;
    FilterEffectImage &cached = m_rgNodes[iNode];
    FilterEffectOutput output = {}, blended = {};
    *pImage = FilterEffectImage();
    if (IsRectEmpty(&rc))
        return S_OK;
    // wuceffects wraps a blur in composites of one source, which copy it.
    if (m_graph.m_rgNodes[iNode].type == CEffectGraph::Composite && m_graph.m_rgNodes[iNode].cSources == 1)
        return DrawSource(m_graph.m_rgNodes[iNode], 0, rc, pImage);
    if (!cached.pBitmap || !Contains(cached.rcBounds, rc))
    {
        // 19041 links the effects of a subgraph into one shader, so what one hands the next may lie outside 0..1 (acrylic's
        // saturation before its tint): such an image is of half floats, and so is one that a composite's or a mask's
        // blends build up. A subgraph's output is a texture of the target's format.
        const CEffectGraph::Node &node = m_graph.m_rgNodes[iNode];
        const bool fBlends = node.type == CEffectGraph::Composite || node.type == CEffectGraph::AlphaMask;
        bool fLinked = true;
        for (UINT i = 0; i < m_graph.m_cSubgraphs; ++i)
            fLinked = fLinked && m_graph.m_rgSubgraphOutputs[i] != iNode;
        IFC(CFilterEffectRenderer::CreateOutput(m_pContext, rc, &output,
                                                fLinked ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_UNKNOWN),
            44790);
        if (fBlends && !fLinked)
        {
            IFC(CFilterEffectRenderer::CreateOutput(m_pContext, rc, &blended, DXGI_FORMAT_R16G16B16A16_FLOAT), 45082);
            IFC(DrawPasses(node, rc, blended), 45083);
            FilterEffectPass pass = NewFilterEffectPass(FilterEffectShader::Sample, output.image);
            SetFilterEffectInput(&pass, 0, blended.image);
            IFC(DrawFilterEffectPass(output.pTarget, pass), 45084);
        }
        else
        {
            IFC(DrawPasses(node, rc, output), 44791);
        }
        ReleaseFilterEffectImage(&cached);
        cached = output.image;
        output.image.pBitmap = nullptr;
    }
    *pImage = cached;
    pImage->pBitmap->AddRef();
Cleanup:
    if (output.image.pBitmap)
        output.image.pBitmap->Release();
    if (output.pTarget)
        output.pTarget->Release();
    ReleaseFilterEffectImage(&blended.image);
    if (blended.pTarget)
        blended.pTarget->Release();
    return hr;
}

HRESULT CEvaluation::DrawSource(const CEffectGraph::Node &node, UINT i, const RECT &rcWanted, FilterEffectImage *pImage)
{
    *pImage = FilterEffectImage();
    const RECT rc = Limit(rcWanted);
    if (i >= node.cSources || IsRectEmpty(&rc))
        return S_OK;
    const CEffectGraph::Source &source = m_graph.m_rgSources[node.iFirstSource + i];
    if (source.kind == CEffectGraph::Source::FromNode)
        return DrawNode(source.index, rc, pImage);
    if (source.kind == CEffectGraph::Source::FromSubgraph)
        return DrawNode(m_graph.m_rgSubgraphOutputs[source.index], rc, pImage);

    // A named input: transparent outside the brush.
    HRESULT hr = S_OK;
    FilterEffectImage &cached = m_rgInputs[source.index];
    const RECT rcBrush = RoundOut(m_space.rcBrush);
    RECT rcInput;
    if (!IntersectRect(&rcInput, &rc, &rcBrush))
        return S_OK;
    if (!cached.pBitmap || !Contains(cached.rcBounds, rcInput))
    {
        FilterEffectImage image = {};
        IFC(m_pClient->DrawInput(source.index, rcInput, &image), 44792);
        ReleaseFilterEffectImage(&cached);
        cached = image;
    }
    *pImage = cached;
    if (pImage->pBitmap)
        pImage->pBitmap->AddRef();
Cleanup:
    return hr;
}

void SetRange(CEvaluation::Range *pRange, float lo, float hi)
{
    for (UINT i = 0; i < 4; ++i)
    {
        pRange->lo[i] = lo;
        pRange->hi[i] = hi;
    }
}

// [lo, hi] * [otherLo, otherHi].
void MultiplyRange(float *pLo, float *pHi, float otherLo, float otherHi)
{
    const float a = *pLo * otherLo, b = *pLo * otherHi, c = *pHi * otherLo, d = *pHi * otherHi;
    *pLo = Min(Min(a, b), Min(c, d));
    *pHi = Max(Max(a, b), Max(c, d));
}

void ClampRange(CEvaluation::Range *pRange)
{
    for (UINT i = 0; i < 4; ++i)
    {
        pRange->lo[i] = Max(0.0f, Min(1.0f, pRange->lo[i]));
        pRange->hi[i] = Max(0.0f, Min(1.0f, pRange->hi[i]));
    }
}

bool CEvaluation::GetSourceRange(const CEffectGraph::Node &node, UINT i, Range *pRange) const
{
    if (i >= node.cSources)
        return false;
    const CEffectGraph::Source &source = m_graph.m_rgSources[node.iFirstSource + i];
    switch (source.kind)
    {
    case CEffectGraph::Source::FromNode:
        return GetRange(source.index, pRange);
    case CEffectGraph::Source::FromSubgraph:
        if (!GetRange(m_graph.m_rgSubgraphOutputs[source.index], pRange))
            return false;
        ClampRange(pRange);
        return true;
    case CEffectGraph::Source::FromInput:
        SetRange(pRange, 0.0f, 1.0f);
        return true;
    default:
        return false;
    }
}

bool CEvaluation::GetRange(UINT iNode, Range *pRange) const
{
    const CEffectGraph::Node &node = m_graph.m_rgNodes[iNode];
    Range &out = *pRange, a, b;
    switch (node.type)
    {
    case CEffectGraph::Flood:
    {
        const float *c = &Get<float>(node, 0);
        for (UINT i = 0; i < 4; ++i)
            out.lo[i] = out.hi[i] = i < 3 ? c[i] * c[3] : c[3];
        return true;
    }
    case CEffectGraph::SceneLighting:
    {
        const Lighting::SceneAmounts amounts = {Get<float>(node, 0), Get<float>(node, 4), Get<float>(node, 8),
                                                Get<float>(node, 12), Get<UINT>(node, 16)};
        if (node.cSources || !m_pClient->GetEvenLight(amounts, &out.lo))
            return false;
        memcpy(out.hi, out.lo, sizeof(out.hi));
        return true;
    }
    case CEffectGraph::Border:
        return GetSourceRange(node, 0, pRange);
    case CEffectGraph::AlphaMask:
        if (!GetSourceRange(node, 0, pRange) || !GetSourceRange(node, 1, &b))
            return false;
        for (UINT i = 0; i < 4; ++i)
            MultiplyRange(&out.lo[i], &out.hi[i], b.lo[3], b.hi[3]);
        return true;
    case CEffectGraph::Composite:
    {
        const UINT mode = Get<UINT>(node, 0);
        if ((mode != c_sourceOver && mode != c_plus) || !GetSourceRange(node, 0, pRange))
            return false;
        for (UINT iSource = 1; iSource < node.cSources; ++iSource)
        {
            if (!GetSourceRange(node, iSource, &a))
                return false;
            for (UINT i = 0; i < 4; ++i)
            {
                if (mode == c_sourceOver)
                    MultiplyRange(&out.lo[i], &out.hi[i], 1.0f - a.hi[3], 1.0f - a.lo[3]);
                out.lo[i] += a.lo[i];
                out.hi[i] += a.hi[i];
            }
        }
        return true;
    }
    case CEffectGraph::ArithmeticComposite:
    {
        const float *k = &Get<float>(node, 0);
        if (!GetSourceRange(node, 0, &a) || !GetSourceRange(node, 1, &b))
            return false;
        for (UINT i = 0; i < 4; ++i)
        {
            // Linear in each of a and b: its extremes are at their ends.
            out.lo[i] = FLT_MAX;
            out.hi[i] = -FLT_MAX;
            for (UINT corner = 0; corner < 4; ++corner)
            {
                const float x = corner & 1 ? a.hi[i] : a.lo[i], y = corner & 2 ? b.hi[i] : b.lo[i];
                const float value = k[0] * x * y + k[1] * x + k[2] * y + k[3];
                out.lo[i] = Min(out.lo[i], value);
                out.hi[i] = Max(out.hi[i], value);
            }
        }
        if (Get<BYTE>(node, 16))
            ClampRange(pRange);
        return true;
    }
    case CEffectGraph::ColorMatrix:
    {
        const bool fPremultiplied = Get<UINT>(node, 80) == 1;
        if (!GetSourceRange(node, 0, &a))
            return false;
        if (fPremultiplied)
        {
            if (!(a.lo[3] > 0.0f))
                return false;
            for (UINT i = 0; i < 3; ++i)
                MultiplyRange(&a.lo[i], &a.hi[i], 1.0f / a.hi[3], 1.0f / a.lo[3]);
        }
        const float *m = &Get<float>(node, 0);
        for (UINT i = 0; i < 4; ++i)
        {
            out.lo[i] = out.hi[i] = m[16 + i];
            for (UINT j = 0; j < 4; ++j)
            {
                const float x = a.lo[j] * m[4 * j + i], y = a.hi[j] * m[4 * j + i];
                out.lo[i] += Min(x, y);
                out.hi[i] += Max(x, y);
            }
        }
        if (Get<BYTE>(node, 84))
            ClampRange(pRange);
        for (UINT i = 0; fPremultiplied && i < 3; ++i)
            MultiplyRange(&out.lo[i], &out.hi[i], out.lo[3], out.hi[3]);
        return true;
    }
    default:
        return false;
    }
}

// How much smaller 19041 makes a blur's input (CCustomBlur::DetermineOutputScale 0x1800401A4 and BuildEffect 0x180040220,
// k_optimizations): it then leaves out one of the small pixels at each edge and mirrors the rest, whatever the effect's
// border mode. That pixel in ours, along an axis of cx pixels.
int GetBlurInset(float cx, float deviation, UINT optimization)
{
    const float numerator = optimization < 2 ? 8.0f : 12.0f, threshold = optimization < 2 ? 1.5f : 2.0f;
    if (!(cx > 1.0f))
        return 0;
    const bool fHalved = deviation > threshold;
    const float full = Max(0.1f, Min(1.0f, numerator / (deviation + 6.0f)));
    const float scale = Max(fHalved ? 0.5f * full : full, 1.0f / cx);
    const float input = fHalved && scale <= 0.5f ? scale * 2.0f : scale;
    return input < 1.0f ? static_cast<int>(1.0f / input + 0.5f) : 0;
}

void SetParams(FilterEffectPass *pPass, UINT i, float x, float y = 0.0f, float z = 0.0f, float w = 0.0f)
{
    pPass->params[i][0] = x;
    pPass->params[i][1] = y;
    pPass->params[i][2] = z;
    pPass->params[i][3] = w;
}

// A colour matrix that keeps alpha, from its red, green and blue outputs' weights.
void SetRows(FilterEffectPass *pPass, const float (&rows)[3][3], bool fPremultiplied)
{
    for (UINT out = 0; out < 3; ++out)
    {
        for (UINT in = 0; in < 3; ++in)
            pPass->params[in][out] = rows[out][in];
    }
    pPass->params[3][3] = 1.0f;
    SetParams(pPass, 5, fPremultiplied ? 1.0f : 0.0f);
}

// 19041's shaders for the types (wuceffects.dll's GenerateCode of each, and the HLSL it includes) as passes.
HRESULT CEvaluation::DrawPasses(const CEffectGraph::Node &node, const RECT &rc, const FilterEffectOutput &output)
{
    HRESULT hr = S_OK;
    FilterEffectImage first = {}, second = {};
    FilterEffectPass pass = NewFilterEffectPass(FilterEffectShader::ColorMatrix, output.image);
    const UINT c_destinationIn = 3;

    switch (node.type)
    {
    case CEffectGraph::GaussianBlur:
    {
        const float deviationX = Max(Get<float>(node, 0) * m_space.scaleX, 0.0f);
        const float deviationY = Max(Get<float>(node, 0) * m_space.scaleY, 0.0f);
        const RECT rcBrush = RoundOut(m_space.rcBrush);
        RECT rcInput = rc;
        InflateRect(&rcInput, static_cast<int>(ceilf(3.0f * deviationX)), static_cast<int>(ceilf(3.0f * deviationY)));
        IntersectRect(&rcInput, &rcInput, &rcBrush);
        IFC(DrawSource(node, 0, rcInput, &first), 44793);
        if (first.pBitmap)
        {
            const int cx = rcBrush.right - rcBrush.left, cy = rcBrush.bottom - rcBrush.top;
            const int insetX = GetBlurInset(static_cast<float>(cx), deviationX, Get<UINT>(node, 4));
            const int insetY = GetBlurInset(static_cast<float>(cy), deviationY, Get<UINT>(node, 4));
            RECT rcValid = rcBrush;
            InflateRect(&rcValid, cx > 2 * insetX ? -insetX : 0, cy > 2 * insetY ? -insetY : 0);
            if (!IntersectRect(&first.rcBounds, &first.rcBounds, &rcValid))
                goto Cleanup;
            IFC(CFilterEffectRenderer::DrawBlur(m_pContext, deviationX, deviationY, true, nullptr, first, output), 44794);
        }
        goto Cleanup;
    }
    case CEffectGraph::AffineTransform2D:
    {
        // The matrix is in the brush's units: pixel p shows the input's pixel M^-1(p).
        const float *m = &Get<float>(node, 8);
        const float det = m[0] * m[3] - m[1] * m[2];
        if (!(fabsf(det) > 1e-12f))
            goto Cleanup;
        const float i11 = m[3] / det, i12 = -m[1] / det, i21 = -m[2] / det, i22 = m[0] / det;
        const float sx = m_space.scaleX, sy = m_space.scaleY, tx = m_space.offsetX, ty = m_space.offsetY;
        // u = ((x - tx) / sx - m31) i11 + ((y - ty) / sy - m32) i21, times sx, plus tx; v alike.
        const float a = i11, b = i21 * sx / sy, c = tx - (tx / sx + m[4]) * i11 * sx - (ty / sy + m[5]) * i21 * sx;
        const float d = i12 * sy / sx, e = i22, f = ty - (tx / sx + m[4]) * i12 * sy - (ty / sy + m[5]) * i22 * sy;
        const float x[2] = {static_cast<float>(rc.left), static_cast<float>(rc.right)};
        const float y[2] = {static_cast<float>(rc.top), static_cast<float>(rc.bottom)};
        CMilRectF rcInput(1e30f, 1e30f, -1e30f, -1e30f);
        for (UINT i = 0; i < 4; ++i)
        {
            const float u = x[i & 1] * a + y[i >> 1] * b + c, v = x[i & 1] * d + y[i >> 1] * e + f;
            rcInput = CMilRectF(Min(rcInput.left, u - 1.0f), Min(rcInput.top, v - 1.0f),
                                Max(rcInput.right, u + 1.0f), Max(rcInput.bottom, v + 1.0f));
        }
        IFC(DrawSource(node, 0, RoundOut(rcInput), &first), 44795);
        pass.shader = FilterEffectShader::Sample;
        SetFilterEffectInput(&pass, 0, first,
                             (Get<UINT>(node, 0) ? FilterEffectInputFlags::Linear : 0) |
                                 (Get<UINT>(node, 4) == 1 ? FilterEffectInputFlags::Hard : 0));
        const float rgMap[2][3] = {{a, b, c - first.ptOrigin.x}, {d, e, f - first.ptOrigin.y}};
        memcpy(pass.rgInputs[0].rgMap, rgMap, sizeof(rgMap));
        break;
    }
    case CEffectGraph::Border:
    {
        // The whole input, repeated: clamp 0, wrap 1, mirror 2 along each axis.
        const CEffectGraph::Source &source = m_graph.m_rgSources[node.iFirstSource];
        pass.shader = FilterEffectShader::Border;
        pass.cInputs = 1;
        if (source.kind == CEffectGraph::Source::FromInput &&
            m_pClient->GetInputTexture(source.index, m_space, &pass.rgInputs[0]))
        {
            first.pBitmap = pass.rgInputs[0].pBitmap;
        }
        else
        {
            IFC(DrawSource(node, 0, RoundOut(m_space.rcBrush), &first), 44796);
            SetFilterEffectInput(&pass, 0, first);
        }
        SetParams(&pass, 0, static_cast<float>(Get<UINT>(node, 0)), static_cast<float>(Get<UINT>(node, 4)));
        break;
    }
    case CEffectGraph::Composite:
    {
        // Each source over those before it.
        const UINT mode = Get<UINT>(node, 0) < c_cFilterEffectCompositeModes ? Get<UINT>(node, 0) : 0;
        pass.shader = FilterEffectShader::Sample;
        for (UINT i = 0; i < node.cSources; ++i)
        {
            ReleaseFilterEffectImage(&first);
            IFC(DrawSource(node, i, rc, &first), 44797);
            SetFilterEffectInput(&pass, 0, first);
            pass.compositeMode = i ? mode : c_filterEffectSourceCopy;
            IFC(DrawFilterEffectPass(output.pTarget, pass), 44798);
        }
        goto Cleanup;
    }
    case CEffectGraph::AlphaMask:
        pass.shader = FilterEffectShader::Sample;
        IFC(DrawSource(node, 0, rc, &first), 44799);
        SetFilterEffectInput(&pass, 0, first);
        IFC(DrawFilterEffectPass(output.pTarget, pass), 44800);
        IFC(DrawSource(node, 1, rc, &second), 44801);
        SetFilterEffectInput(&pass, 0, second);
        pass.compositeMode = c_destinationIn;
        break;
    case CEffectGraph::ArithmeticComposite:
    case CEffectGraph::CrossFade:
    case CEffectGraph::Blend:
        IFC(DrawSource(node, 0, rc, &first), 44802);
        IFC(DrawSource(node, 1, rc, &second), 44803);
        SetFilterEffectInput(&pass, 0, first);
        SetFilterEffectInput(&pass, 1, second);
        pass.shader = FilterEffectShader::Arithmetic;
        if (node.type == CEffectGraph::ArithmeticComposite)
        {
            memcpy(pass.params[0], &Get<float>(node, 0), 4 * sizeof(float));
            SetParams(&pass, 1, Get<BYTE>(node, 16) ? 1.0f : 0.0f);
        }
        else if (node.type == CEffectGraph::CrossFade)
        {
            const float weight = Get<float>(node, 0);
            SetParams(&pass, 0, 0.0f, 1.0f - weight, weight);
        }
        else
        {
            // The first source is the one blended in (wuceffects 0x180006120: D2DBlend<mode>Rgb(input 0, input 1)), as
            // in no other of Direct2D's.
            SetFilterEffectInput(&pass, 0, second);
            SetFilterEffectInput(&pass, 1, first);
            pass.shader = FilterEffectShader::Blend;
            SetParams(&pass, 0, static_cast<float>(Get<UINT>(node, 0)));
        }
        break;
    case CEffectGraph::Flood:
        pass.shader = FilterEffectShader::Flood;
    {
        const float *c = &Get<float>(node, 0);
        SetParams(&pass, 0, c[0] * c[3], c[1] * c[3], c[2] * c[3], c[3]);
        break;
    }
    case CEffectGraph::WhiteNoise:
        // In the brush's units (guess: 19041 passes the coordinates in from outside the graph).
        pass.shader = FilterEffectShader::WhiteNoise;
        SetParams(&pass, 0, Get<float>(node, 0) / m_space.scaleX, Get<float>(node, 4) / m_space.scaleY,
                  Get<float>(node, 8), Get<float>(node, 12));
        SetParams(&pass, 1, m_space.offsetX, m_space.offsetY);
        break;
    case CEffectGraph::DistantDiffuse:
    case CEffectGraph::DistantSpecular:
    case CEffectGraph::PointDiffuse:
    case CEffectGraph::PointSpecular:
    case CEffectGraph::SpotDiffuse:
    case CEffectGraph::SpotSpecular:
    {
        // 19041 lights the plane, not the input's height map (c_defaultSurfaceNormal), and so does this.
        // params[0]: 0 a distant light, 1 a point, 2 a spot; 1 for specular; the exponent; the amount. [1] the light's
        // position or direction. [2] the spot's direction, its focus. [3] the cosines of its cones, the scale. [4] the
        // colour. [5] the brush's origin.
        const bool fSpecular = node.type == CEffectGraph::DistantSpecular || node.type == CEffectGraph::PointSpecular ||
                               node.type == CEffectGraph::SpotSpecular;
        const float *p = &Get<float>(node, 0);
        float kind = 0.0f, exponent = 1.0f, amount;
        const float *pColor;
        if (node.type == CEffectGraph::DistantDiffuse || node.type == CEffectGraph::DistantSpecular)
        {
            const float azimuth = p[0] * c_radiansPerDegree, elevation = p[1] * c_radiansPerDegree;
            SetParams(&pass, 1, cosf(azimuth) * cosf(elevation), sinf(azimuth) * cosf(elevation), sinf(elevation));
            exponent = fSpecular ? p[2] : 1.0f;
            amount = fSpecular ? p[3] : p[2];
            pColor = fSpecular ? p + 5 : p + 4;
        }
        else if (node.type == CEffectGraph::PointDiffuse || node.type == CEffectGraph::PointSpecular)
        {
            kind = 1.0f;
            SetParams(&pass, 1, p[0], p[1], p[2]);
            exponent = fSpecular ? p[3] : 1.0f;
            amount = fSpecular ? p[4] : p[3];
            pColor = fSpecular ? p + 6 : p + 5;
        }
        else
        {
            kind = 2.0f;
            SetParams(&pass, 1, p[0], p[1], p[2]);
            const float x = p[3] - p[0], y = p[4] - p[1], z = p[5] - p[2], length = sqrtf(x * x + y * y + z * z);
            if (length > 0.0f)
                SetParams(&pass, 2, x / length, y / length, z / length, p[6]);
            // CalcConeAngle (0x180020294): the light fades out over a fifth more, a degree more from five degrees on.
            const float inner = fabsf(p[7]) * c_radiansPerDegree;
            const float outer = p[7] >= 5.0f ? inner + c_radiansPerDegree : inner * 1.2f;
            SetParams(&pass, 3, cosf(inner), cosf(outer));
            exponent = fSpecular ? p[8] : 1.0f;
            amount = fSpecular ? p[9] : p[8];
            pColor = fSpecular ? p + 11 : p + 10;
        }
        pass.shader = FilterEffectShader::Lighting;
        SetParams(&pass, 0, kind, fSpecular ? 1.0f : 0.0f, exponent, amount);
        pass.params[3][2] = 1.0f / m_space.scaleX;
        pass.params[3][3] = 1.0f / m_space.scaleY;
        SetParams(&pass, 4, pColor[0], pColor[1], pColor[2]);
        SetParams(&pass, 5, m_space.offsetX, m_space.offsetY);
        break;
    }
    case CEffectGraph::SceneLighting:
    {
        const Lighting::SceneAmounts amounts = {Get<float>(node, 0), Get<float>(node, 4), Get<float>(node, 8),
                                                Get<float>(node, 12), Get<UINT>(node, 16)};
        if (node.cSources)
            IFC(DrawSource(node, 0, rc, &first), 44858);
        IFC(m_pClient->DrawLight(m_space, amounts, node.cSources ? &first : nullptr, output), 44859);
        goto Cleanup;
    }

    default:
    {
        // One input, each of its pixels on its own.
        IFC(DrawSource(node, 0, rc, &first), 44804);
        SetFilterEffectInput(&pass, 0, first);
        const float gray[3] = {0.2126f, 0.7152f, 0.0722f};
        float rows[3][3] = {{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}};
        switch (node.type)
        {
        case CEffectGraph::ColorMatrix:
            memcpy(pass.params, &Get<float>(node, 0), 20 * sizeof(float));
            SetParams(&pass, 5, Get<UINT>(node, 80) == 1 ? 1.0f : 0.0f, Get<BYTE>(node, 84) ? 1.0f : 0.0f);
            break;
        case CEffectGraph::Contrast:
            pass.shader = FilterEffectShader::Contrast;
            SetParams(&pass, 0, Get<float>(node, 0), Get<BYTE>(node, 4) ? 1.0f : 0.0f);
            break;
        case CEffectGraph::GammaTransfer:
            pass.shader = FilterEffectShader::GammaTransfer;
            for (UINT i = 0; i < 4; ++i)
            {
                const float *p = &Get<float>(node, 12 * i);
                SetParams(&pass, i, p[0], p[1], p[2], Get<BYTE>(node, 48 + i) ? 1.0f : 0.0f);
            }
            SetParams(&pass, 4, Get<BYTE>(node, 52) ? 1.0f : 0.0f);
            break;
        case CEffectGraph::LinearTransfer:
            for (UINT i = 0; i < 4; ++i)
            {
                const float *p = &Get<float>(node, 8 * i);
                const bool fDisabled = Get<BYTE>(node, 32 + i) != 0;
                pass.params[4][i] = fDisabled ? 0.0f : p[0];
                pass.params[i][i] = fDisabled ? 1.0f : p[1];
            }
            SetParams(&pass, 5, 1.0f, Get<BYTE>(node, 36) ? 1.0f : 0.0f);
            break;
        case CEffectGraph::Exposure:
            rows[0][0] = rows[1][1] = rows[2][2] = powf(2.0f, Get<float>(node, 0));
            SetRows(&pass, rows, false);
            break;
        case CEffectGraph::Grayscale:
        case CEffectGraph::Saturation:
        {
            const float amount = node.type == CEffectGraph::Saturation ? Get<float>(node, 0) : 0.0f;
            for (UINT out = 0; out < 3; ++out)
            {
                for (UINT in = 0; in < 3; ++in)
                    rows[out][in] = gray[in] * (1.0f - amount) + (in == out ? amount : 0.0f);
            }
            SetRows(&pass, rows, false);
            break;
        }
        case CEffectGraph::HueRotation:
        {
            // UpdateMatrix (0x18001FF10).
            const float angle = Get<float>(node, 0) * c_radiansPerDegree, c = cosf(angle), s = sinf(angle);
            const float hue[3][3] = {
                {0.213f + 0.787f * c - 0.213f * s, 0.715f - 0.715f * c - 0.715f * s, 0.072f - 0.072f * c + 0.928f * s},
                {0.213f - 0.213f * c + 0.143f * s, 0.715f + 0.285f * c + 0.140f * s, 0.072f - 0.072f * c - 0.283f * s},
                {0.213f - 0.213f * c - 0.787f * s, 0.715f - 0.715f * c + 0.715f * s, 0.072f + 0.928f * c + 0.072f * s}};
            SetRows(&pass, hue, true);
            break;
        }
        case CEffectGraph::Invert:
            rows[0][0] = rows[1][1] = rows[2][2] = -1.0f;
            SetRows(&pass, rows, true);
            SetParams(&pass, 4, 1.0f, 1.0f, 1.0f);
            break;
        case CEffectGraph::LuminanceToAlpha:
            pass.params[0][3] = 0.2125f;
            pass.params[1][3] = 0.7154f;
            pass.params[2][3] = 0.0721f;
            SetParams(&pass, 5, 1.0f);
            break;
        case CEffectGraph::Opacity:
            for (UINT i = 0; i < 4; ++i)
                pass.params[i][i] = Get<float>(node, 0);
            break;
        case CEffectGraph::Sepia:
        {
            const float t = Get<float>(node, 0);
            const float sepia[3][3] = {{1.0f - 0.607f * t, 0.769f * t, 0.189f * t},
                                       {0.349f * t, 1.0f - 0.314f * t, 0.168f * t},
                                       {0.272f * t, 0.534f * t, 1.0f - 0.869f * t}};
            SetRows(&pass, sepia, Get<UINT>(node, 4) == 1);
            break;
        }
        case CEffectGraph::TemperatureAndTint:
            GetTemperatureGains(Get<float>(node, 0), Get<float>(node, 4), &rows[0][0], &rows[2][2]);
            SetRows(&pass, rows, false);
            break;
        case CEffectGraph::Tint:
            for (UINT i = 0; i < 4; ++i)
                pass.params[i][i] = Get<float>(node, 4 * i);
            SetParams(&pass, 5, 0.0f, Get<BYTE>(node, 16) ? 1.0f : 0.0f);
            break;
        default:
            IFC(E_INVALIDARG, 44805);
        }
        break;
    }
    }
    IFC(DrawFilterEffectPass(output.pTarget, pass), 44806);
Cleanup:
    ReleaseFilterEffectImage(&first);
    ReleaseFilterEffectImage(&second);
    return hr;
}
}

// FlattenedEffectGraph::FlattenedEffectGraph(void const *, uint) (wuceffects.dll 0x180002D3C) reads the same.
HRESULT CEffectGraph::Create(const BYTE *pb, UINT cb, CEffectGraph **ppGraph)
{
    *ppGraph = nullptr;
    CEffectGraph *pGraph = static_cast<CEffectGraph *>(WPF::g_pProcessHeap->Alloc(sizeof(CEffectGraph)));
    if (!pGraph)
        return TraceHR(E_OUTOFMEMORY, 44787);
    memset(pGraph, 0, sizeof(*pGraph));

    CReader reader(pb, cb);
    bool fValid = true;
    pGraph->m_cInputs = reader.ReadCount(c_cMaxInputs);
    for (UINT i = 0; i < pGraph->m_cInputs; ++i)
    {
        // Which transform node samples the input and whether it has a border: the nodes say so themselves.
        BYTE rgbInput[5];
        reader.Read(rgbInput, sizeof(rgbInput));
    }
    pGraph->m_cSubgraphs = reader.ReadCount(c_cMaxSubgraphs);
    for (UINT i = 0; i < pGraph->m_cSubgraphs; ++i)
    {
        const UINT cNodes = reader.ReadCount(c_cMaxNodes);
        for (UINT j = 0; j < cNodes; ++j)
            pGraph->m_rgSubgraphOutputs[i] = reader.ReadUInt();
        const UINT cInputs = reader.ReadCount(c_cMaxSources);
        for (UINT j = 0; j < cInputs * 2; ++j)
            reader.ReadUInt();
        BYTE flag;
        reader.Read(&flag, sizeof(flag));
        fValid = fValid && cNodes;
    }

    pGraph->m_cNodes = reader.ReadCount(c_cMaxNodes);
    UINT cSources = 0, ibProperties = 0;
    for (UINT i = 0; i < pGraph->m_cNodes && fValid && !reader.Failed(); ++i)
    {
        Node &node = pGraph->m_rgNodes[i];
        GUID id;
        reader.Read(&id, sizeof(id));
        reader.ReadUInt();
        UINT type = 0;
        while (type < TypeCount && !IsEqualGUID(id, c_rgTypes[type].id))
            ++type;
        node.cSources = reader.ReadCount(c_cMaxSources - cSources);
        if (type == TypeCount || reader.Failed())
        {
            fValid = false;
            break;
        }
        node.type = static_cast<Type>(type);
        node.iFirstSource = cSources;
        for (UINT j = 0; j < node.cSources; ++j)
        {
            Source &source = pGraph->m_rgSources[cSources++];
            source.kind = reader.ReadUInt();
            source.index = reader.ReadUInt();
            // A node names only nodes before it: the graph has no cycles.
            fValid = fValid && ((source.kind == Source::FromNode && source.index < i) ||
                                (source.kind == Source::FromInput && source.index < pGraph->m_cInputs) ||
                                (source.kind == Source::FromSubgraph && source.index < pGraph->m_cSubgraphs &&
                                 pGraph->m_rgSubgraphOutputs[source.index] < i) ||
                                (source.kind == Source::None && type == SceneLighting));
        }
        if (node.cSources && pGraph->m_rgSources[node.iFirstSource].kind == Source::None)
            node.cSources = 0;      // a scene-lighting effect without a normal map
        const TypeInfo &info = c_rgTypes[type];
        WORD rgFlags[ARRAYSIZE(info.rgProperties)];
        reader.Read(rgFlags, info.cProperties * sizeof(rgFlags[0]));
        node.ibProperties = ibProperties;
        reader.Read(pGraph->m_rgbProperties + ibProperties, info.cbProperties);
        ibProperties += info.cbProperties;
        fValid = fValid && (node.cSources || type == Flood || type == WhiteNoise || type == SceneLighting);
    }

    pGraph->m_cAnimatable = fValid ? reader.ReadCount(c_cMaxAnimatable) : 0;
    for (UINT i = 0; i < pGraph->m_cAnimatable && !reader.Failed(); ++i)
    {
        Animatable &animatable = pGraph->m_rgAnimatable[i];
        animatable.node = reader.ReadUInt();
        animatable.property = reader.ReadUInt();
        reader.ReadUInt();      // the expression type: the property set's value says it itself
        animatable.mapping = reader.ReadUInt();
        fValid = fValid && animatable.node < pGraph->m_cNodes &&
                 animatable.property < c_rgTypes[pGraph->m_rgNodes[animatable.node].type].cProperties;
    }
    if (!fValid || reader.Failed() || !pGraph->m_cNodes || !pGraph->m_cSubgraphs ||
        pGraph->m_rgSubgraphOutputs[pGraph->m_cSubgraphs - 1] >= pGraph->m_cNodes)
    {
        WPF::g_pProcessHeap->Free(pGraph);
        return TraceHR(E_INVALIDARG, 44788);
    }
    *ppGraph = pGraph;
    return S_OK;
}

bool CEffectGraph::SpreadsPixels() const
{
    return HasType(GaussianBlur) || HasType(Border) || HasType(AffineTransform2D);
}

bool CEffectGraph::HasType(Type type) const
{
    for (UINT i = 0; i < m_cNodes; ++i)
    {
        if (m_rgNodes[i].type == type)
            return true;
    }
    return false;
}

HRESULT CEffectGraph::Draw(CDrawingContext *pContext, Client *pClient, const Space &space, const RECT &rc,
                           FilterEffectImage *pOutput) const
{
    CEvaluation evaluation(*this, pContext, pClient, space);
    return TraceHR(evaluation.DrawNode(m_rgSubgraphOutputs[m_cSubgraphs - 1], rc, pOutput), 44789);
}

bool CEffectGraph::IsTransparent(CDrawingContext *pContext, Client *pClient, const Space &space) const
{
    const CEvaluation evaluation(*this, pContext, pClient, space);
    CEvaluation::Range range;
    if (!evaluation.GetRange(m_rgSubgraphOutputs[m_cSubgraphs - 1], &range))
        return false;
    bool fTransparent = true;
    for (float hi : range.hi)
        fTransparent = fTransparent && hi < 0.5f / 255.0f;
    return fTransparent;
}
