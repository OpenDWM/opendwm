#pragma once

// The scenes of the layer 9 comparison: resources and render data, made through a sink. tests/RenderPassTests.cpp plays them into a
// composition on the host; tools/vmprobe/scenebench.cpp plays them through the DLL's exports on the Windows 7 VM, into the
// original and into ours, and compares the pixels.

#include "milcore.h"
#include <d3d9types.h>
#include <string.h>

namespace Scene
{
const int c_width = 320;
const int c_height = 240;

struct ISink
{
    virtual HMIL_RESOURCE Create(MIL_RESOURCE_TYPE type) = 0;
    virtual void Send(const void *pvCommand, UINT cbCommand, const void *pvData = nullptr, UINT cbData = 0) = 0;
};

inline D3DCOLORVALUE Color(float r, float g, float b, float a = 1.0f)
{
    D3DCOLORVALUE color = {r, g, b, a};
    return color;
}

inline MilPointAndSizeD Rect(double x, double y, double w, double h)
{
    MilPointAndSizeD rc = {x, y, w, h};
    return rc;
}

// A stream of render instructions: {DWORD size; DWORD op; fields}.
class RenderData
{
public:
    RenderData() : m_cb(0) {}

    const BYTE *Data() const { return m_rgb; }
    UINT Size() const { return m_cb; }

    void DrawRectangle(MilPointAndSizeD rc, HMIL_RESOURCE hBrush)
    {
        UINT rg[12] = {};
        memcpy(rg, &rc, sizeof(rc));
        rg[8] = hBrush;
        Add(MilRenderDataOp_DrawRectangle, rg, 40);
    }
    void DrawGeometry(HMIL_RESOURCE hBrush, HMIL_RESOURCE hGeometry)
    {
        UINT rg[2] = {hBrush, hGeometry};
        Add(MilRenderDataOp_DrawGeometry, rg, 8);
    }
    void DrawImage(MilPointAndSizeD rc, HMIL_RESOURCE hImage)
    {
        UINT rg[12] = {};
        memcpy(rg, &rc, sizeof(rc));
        rg[8] = hImage;
        Add(MilRenderDataOp_DrawImage, rg, 40);
    }
    void DrawBitmap(HMIL_RESOURCE hBitmap)
    {
        UINT rg[2] = {hBitmap, 0};
        Add(MilRenderDataOp_DrawBitmap, rg, 8);
    }
    void DrawGlyphRun(HMIL_RESOURCE hBrush, HMIL_RESOURCE hRun)
    {
        UINT rg[2] = {hBrush, hRun};
        Add(MilRenderDataOp_DrawGlyphRun, rg, 8);
    }
    void DrawVisual(HMIL_RESOURCE hVisual)
    {
        Add(MilRenderDataOp_DrawVisual, &hVisual, 4);
    }
    void DrawMesh2D(HMIL_RESOURCE hMesh, HMIL_RESOURCE hImage)
    {
        UINT rg[2] = {hMesh, hImage};
        Add(MilRenderDataOp_DrawMesh2D, rg, 8);
    }
    void DrawScene3D(HMIL_RESOURCE hScene)
    {
        UINT rg[2] = {hScene, 0};
        Add(MilRenderDataOp_DrawScene3D, rg, 8);
    }
    void DrawGlass(const HMIL_RESOURCE *rghGeometry, HMIL_RESOURCE hColor, HMIL_RESOURCE hAfterglow, HMIL_RESOURCE hColorWeight,
                   HMIL_RESOURCE hAfterglowWeight, HMIL_RESOURCE hOpacity)
    {
        UINT rg[9] = {rghGeometry[0], rghGeometry[1], rghGeometry[2], rghGeometry[3], hColor, hAfterglow, hColorWeight, hAfterglowWeight, hOpacity};
        Add(MilRenderDataOp_DrawGlass, rg, sizeof(rg));
    }
    void PushOpacity(double rOpacity)
    {
        UINT rg[3] = {};
        memcpy(rg, &rOpacity, sizeof(rOpacity));
        Add(MilRenderDataOp_PushOpacity, rg, 12);
    }
    void PushClip(HMIL_RESOURCE hGeometry)
    {
        UINT rg[2] = {hGeometry, 0};
        Add(MilRenderDataOp_PushClip, rg, 8);
    }
    void PushTransform(HMIL_RESOURCE hTransform)
    {
        UINT rg[2] = {hTransform, 0};
        Add(MilRenderDataOp_PushTransform, rg, 8);
    }
    void Pop() { Add(MilRenderDataOp_Pop, nullptr, 0); }

private:
    enum
    {
        MilRenderDataOp_DrawBitmap = 104,
        MilRenderDataOp_DrawGlass = 105,
        MilRenderDataOp_DrawMesh2D = 106,
        MilRenderDataOp_DrawVisual = 108,
        MilRenderDataOp_DrawRectangle = 109,
        MilRenderDataOp_DrawGeometry = 111,
        MilRenderDataOp_DrawImage = 112,
        MilRenderDataOp_DrawGlyphRun = 114,
        MilRenderDataOp_DrawScene3D = 115,
        MilRenderDataOp_PushClip = 116,
        MilRenderDataOp_PushOpacity = 117,
        MilRenderDataOp_PushTransform = 119,
        MilRenderDataOp_Pop = 120,
    };

    void Add(UINT op, const void *pv, UINT cb)
    {
        UINT cbItem = 8 + cb;
        memcpy(m_rgb + m_cb, &cbItem, 4);
        memcpy(m_rgb + m_cb + 4, &op, 4);
        if (cb)
            memcpy(m_rgb + m_cb + 8, pv, cb);
        m_cb += cbItem;
    }

    BYTE m_rgb[4096];
    UINT m_cb;
};

// Commands.
class Builder
{
public:
    explicit Builder(ISink *pSink) : m_pSink(pSink) {}

    ISink *Sink() { return m_pSink; }

    HMIL_RESOURCE Solid(D3DCOLORVALUE color, double rOpacity = 1.0)
    {
        MILCMD_SOLIDCOLORBRUSH cmd = {};
        cmd.type = MilCmdSolidColorBrush;
        cmd.handle = m_pSink->Create(TYPE_SOLIDCOLORBRUSH);
        cmd.opacity = rOpacity;
        cmd.color = color;
        m_pSink->Send(&cmd, sizeof(cmd));
        return cmd.handle;
    }
    void UpdateSolid(HMIL_RESOURCE hBrush, D3DCOLORVALUE color)
    {
        MILCMD_SOLIDCOLORBRUSH cmd = {};
        cmd.type = MilCmdSolidColorBrush;
        cmd.handle = hBrush;
        cmd.opacity = 1.0;
        cmd.color = color;
        m_pSink->Send(&cmd, sizeof(cmd));
    }
    HMIL_RESOURCE Gradient(double x0, double y0, double x1, double y1, D3DCOLORVALUE color0, D3DCOLORVALUE color1, UINT mappingMode = 0)
    {
        MILCMD_LINEARGRADIENTBRUSH cmd = {};
        cmd.type = MilCmdLinearGradientBrush;
        cmd.handle = m_pSink->Create(TYPE_LINEARGRADIENTBRUSH);
        cmd.opacity = 1.0;
        cmd.startPoint.X = x0;
        cmd.startPoint.Y = y0;
        cmd.endPoint.X = x1;
        cmd.endPoint.Y = y1;
        cmd.mappingMode = mappingMode;
        MilGradientStop rgStops[2] = {};
        rgStops[0].position = 0.0;
        rgStops[0].color = color0;
        rgStops[1].position = 1.0;
        rgStops[1].color = color1;
        cmd.cbGradientStops = sizeof(rgStops);
        m_pSink->Send(&cmd, sizeof(cmd), rgStops, sizeof(rgStops));
        return cmd.handle;
    }
    HMIL_RESOURCE RectGeometry(MilPointAndSizeD rc)
    {
        MILCMD_RECTANGLEGEOMETRY cmd = {};
        cmd.type = MilCmdRectangleGeometry;
        cmd.handle = m_pSink->Create(TYPE_RECTANGLEGEOMETRY);
        cmd.rect = rc;
        m_pSink->Send(&cmd, sizeof(cmd));
        return cmd.handle;
    }
    HMIL_RESOURCE Double(double value)
    {
        MILCMD_DOUBLERESOURCE cmd = {};
        cmd.type = MilCmdDoubleResource;
        cmd.handle = m_pSink->Create(TYPE_DOUBLERESOURCE);
        cmd.value = value;
        m_pSink->Send(&cmd, sizeof(cmd));
        return cmd.handle;
    }
    HMIL_RESOURCE ColorValue(D3DCOLORVALUE color)
    {
        MILCMD_COLORRESOURCE cmd = {};
        cmd.type = MilCmdColorResource;
        cmd.handle = m_pSink->Create(TYPE_COLORRESOURCE);
        cmd.value = color;
        m_pSink->Send(&cmd, sizeof(cmd));
        return cmd.handle;
    }
    HMIL_RESOURCE Visual(HMIL_RESOURCE hParent, double x = 0.0, double y = 0.0, UINT index = 0xFFFFFFFF)
    {
        HMIL_RESOURCE h = m_pSink->Create(TYPE_VISUAL);
        if (x != 0.0 || y != 0.0)
            Offset(h, x, y);
        if (hParent)
            Insert(hParent, h, index);
        return h;
    }
    void Insert(HMIL_RESOURCE hParent, HMIL_RESOURCE hChild, UINT index = 0xFFFFFFFF)
    {
        UINT &cChildren = m_rgcChildren[hParent & 0xFF];
        MILCMD_VISUAL_INSERTCHILDAT cmd = {};
        cmd.type = MilCmdVisualInsertChildAt;
        cmd.handle = hParent;
        cmd.hChild = hChild;
        cmd.index = index == 0xFFFFFFFF ? cChildren : index;
        m_pSink->Send(&cmd, sizeof(cmd));
        cChildren++;
    }
    void Offset(HMIL_RESOURCE hVisual, double x, double y)
    {
        MILCMD_VISUAL_SETOFFSET cmd = {};
        cmd.type = MilCmdVisualSetOffset;
        cmd.handle = hVisual;
        cmd.offsetX = x;
        cmd.offsetY = y;
        m_pSink->Send(&cmd, sizeof(cmd));
    }
    void Alpha(HMIL_RESOURCE hVisual, double alpha)
    {
        MILCMD_VISUAL_SETALPHA cmd = {};
        cmd.type = MilCmdVisualSetAlpha;
        cmd.handle = hVisual;
        cmd.alpha = alpha;
        m_pSink->Send(&cmd, sizeof(cmd));
    }
    void Clip(HMIL_RESOURCE hVisual, HMIL_RESOURCE hGeometry)
    {
        MILCMD_VISUAL_SETCLIP cmd = {};
        cmd.type = MilCmdVisualSetClip;
        cmd.handle = hVisual;
        cmd.value = hGeometry;
        m_pSink->Send(&cmd, sizeof(cmd));
    }
    void Transform(HMIL_RESOURCE hVisual, HMIL_RESOURCE hTransform)
    {
        MILCMD_VISUAL_SETTRANSFORM cmd = {};
        cmd.type = MilCmdVisualSetTransform;
        cmd.handle = hVisual;
        cmd.value = hTransform;
        m_pSink->Send(&cmd, sizeof(cmd));
    }
    HMIL_RESOURCE Matrix(double m11, double m12, double m21, double m22, double dx, double dy)
    {
        MILCMD_MATRIXTRANSFORM cmd = {};
        cmd.type = MilCmdMatrixTransform;
        cmd.handle = m_pSink->Create(TYPE_MATRIXTRANSFORM);
        cmd.matrix.S_11 = m11;
        cmd.matrix.S_12 = m12;
        cmd.matrix.S_21 = m21;
        cmd.matrix.S_22 = m22;
        cmd.matrix.DX = dx;
        cmd.matrix.DY = dy;
        m_pSink->Send(&cmd, sizeof(cmd));
        return cmd.handle;
    }
    HMIL_RESOURCE Content(HMIL_RESOURCE hVisual, const RenderData &data)
    {
        HMIL_RESOURCE h = m_pSink->Create(TYPE_RENDERDATA);
        UpdateContent(hVisual, h, data);
        return h;
    }
    void UpdateContent(HMIL_RESOURCE hVisual, HMIL_RESOURCE hContent, const RenderData &data)
    {
        MILCMD_RENDERDATA cmd = {};
        cmd.type = MilCmdRenderData;
        cmd.handle = hContent;
        cmd.cbData = data.Size();
        m_pSink->Send(&cmd, sizeof(cmd), data.Data(), data.Size());

        MILCMD_VISUAL_SETCONTENT set = {};
        set.type = MilCmdVisualSetContent;
        set.handle = hVisual;
        set.value = hContent;
        m_pSink->Send(&set, sizeof(set));
    }
    // A cSize x cSize checkerboard of premultiplied colours.
    HMIL_RESOURCE Bitmap(UINT cSize, DWORD dwColor0, DWORD dwColor1, UINT pixelFormat = 16)
    {
        static DWORD s_rgPixels[64 * 64];
        for (UINT y = 0; y < cSize; y++)
        {
            for (UINT x = 0; x < cSize; x++)
                s_rgPixels[y * cSize + x] = (((x * 4 / cSize) ^ (y * 4 / cSize)) & 1) ? dwColor0 : dwColor1;
        }
        MILCMD_BITMAP_PIXELS cmd = {};
        cmd.type = MilCmdBitmapPixels;
        cmd.handle = m_pSink->Create(TYPE_BITMAPSOURCE);
        cmd.width = cSize;
        cmd.height = cSize;
        cmd.pixelFormat = pixelFormat;
        cmd.stride = cSize * 4;
        cmd.cbPixels = cSize * cSize * 4;
        cmd.dpiX = 96.0;
        cmd.dpiY = 96.0;
        m_pSink->Send(&cmd, sizeof(cmd), s_rgPixels, cmd.cbPixels);
        return cmd.handle;
    }
    HMIL_RESOURCE ImageBrush(HMIL_RESOURCE hImage, MilPointAndSizeD viewport, MilPointAndSizeD viewbox, UINT stretch, UINT tileMode, double rOpacity = 1.0)
    {
        MILCMD_IMAGEBRUSH cmd = {};
        cmd.type = MilCmdImageBrush;
        cmd.handle = m_pSink->Create(TYPE_IMAGEBRUSH);
        cmd.opacity = rOpacity;
        cmd.viewport = viewport;
        cmd.viewbox = viewbox;
        cmd.cacheInvalidationThresholdMinimum = 0.707;
        cmd.cacheInvalidationThresholdMaximum = 1.414;
        cmd.stretch = stretch;
        cmd.tileMode = tileMode;
        cmd.hImageSource = hImage;
        m_pSink->Send(&cmd, sizeof(cmd));
        return cmd.handle;
    }
    void RenderOptions(HMIL_RESOURCE hVisual, UINT flags, UINT interpolationMode)
    {
        MILCMD_VISUAL_SETRENDEROPTIONS cmd = {};
        cmd.type = MilCmdVisualSetRenderOptions;
        cmd.handle = hVisual;
        cmd.flags = flags;
        cmd.interpolationMode = interpolationMode;
        m_pSink->Send(&cmd, sizeof(cmd));
    }
    void ColorTransform(HMIL_RESOURCE hVisual, const float rgMatrix[5][5])
    {
        MILCMD_COLORTRANSFORMRESOURCE value = {};
        value.type = MilCmdColorTransformResource;
        value.handle = m_pSink->Create(TYPE_COLORTRANSFORMRESOURCE);
        memcpy(&value.value, rgMatrix, sizeof(value.value));
        m_pSink->Send(&value, sizeof(value));

        MILCMD_VISUAL_SETCOLORTRANSFORM cmd = {};
        cmd.type = MilCmdVisualSetColorTransform;
        cmd.handle = hVisual;
        cmd.value = value.handle;
        m_pSink->Send(&cmd, sizeof(cmd));
    }
    void OpacityParameter(HMIL_RESOURCE hVisual, double rOpacity)
    {
        MILCMD_VISUAL_ADDRENDERPARAMETER cmd = {};
        cmd.type = MilCmdVisualAddRenderParameter;
        cmd.handle = hVisual;
        cmd.parameter.type = 0;
        cmd.parameter.value08 = rOpacity;
        m_pSink->Send(&cmd, sizeof(cmd));
    }
    // A glyph of width x height pixels, solid, and a run of it.
    HMIL_RESOURCE SolidGlyphRun(UINT widthPixels, UINT height)
    {
        HMIL_RESOURCE hCache = m_pSink->Create(TYPE_GLYPHCACHE);
        MILCMD_GLYPHCACHE_BITMAPS add = {MilCmdGlyphCacheAddBitmaps, hCache, 0, 1};
        UINT width = 6 * widthPixels;
        UINT stride = ((width + 31) / 32) * 4;
        static BYTE s_rgRecord[0x28 + 64 * 64 + 4];
        memset(s_rgRecord, 0, sizeof(s_rgRecord));
        memcpy(s_rgRecord + 0x0C, &height, 4);
        memcpy(s_rgRecord + 0x1C, &width, 4);
        memcpy(s_rgRecord + 0x20, &height, 4);
        memcpy(s_rgRecord + 0x24, &stride, 4);
        for (UINT y = 0; y < height; y++)
        {
            for (UINT x = 0; x < width; x++)
                s_rgRecord[0x28 + y * stride + x / 8] |= (BYTE)(1 << (x % 8));
        }
        UINT cbRecord = 0x28 + stride * height;
        WORD rgIndex[2] = {7, 0};
        memcpy(s_rgRecord + cbRecord, rgIndex, sizeof(rgIndex));
        m_pSink->Send(&add, sizeof(add), s_rgRecord, cbRecord + sizeof(rgIndex));

        HMIL_RESOURCE hRun = m_pSink->Create(TYPE_GLYPHRUN);
        MILCMD_GLYPHRUN_CREATE create = {MilCmdGlyphRunCreate, hRun, hCache, 1, 0};
        WORD rgGlyph[2] = {7, 0};
        m_pSink->Send(&create, sizeof(create), rgGlyph, sizeof(rgGlyph));
        MILCMD_GLYPHRUN_ADDREALIZATION realization = {MilCmdGlyphRunAddRealization, hRun, 0, 0};
        m_pSink->Send(&realization, sizeof(realization));
        return hRun;
    }
    HMIL_RESOURCE CachedVisualImage(HMIL_RESOURCE hVisual, MilPointAndSizeD viewBox, double width, double height)
    {
        MILCMD_CACHEDVISUALIMAGE cmd = {};
        cmd.type = MilCmdCachedVisualImage;
        cmd.handle = m_pSink->Create(TYPE_CACHEDVISUALIMAGE);
        cmd.viewBox = viewBox;
        cmd.renderSize.Width = width;
        cmd.renderSize.Height = height;
        cmd.hVisual = hVisual;
        m_pSink->Send(&cmd, sizeof(cmd));
        return cmd.handle;
    }

private:
    ISink *m_pSink;
    UINT m_rgcChildren[256] = {};
};

struct Script
{
    const char *pszName;
    D3DCOLORVALUE clearColor;
    void (*pfnBuild)(Builder &b, HMIL_RESOURCE hRoot);
    // A second frame: what changes after the first capture. Null: one frame.
    void (*pfnUpdate)(Builder &b);
};

// Handles the second frames need.
static HMIL_RESOURCE s_hBrush, s_hVisual, s_hContent, s_hClip;

inline void BuildRectangles(Builder &b, HMIL_RESOURCE hRoot)
{
    RenderData data;
    data.DrawRectangle(Rect(10, 10, 120, 80), b.Solid(Color(1, 0, 0)));
    data.DrawRectangle(Rect(70, 50, 120, 80), b.Solid(Color(0, 1, 0, 0.5f)));
    b.Content(hRoot, data);

    HMIL_RESOURCE hChild = b.Visual(hRoot, 150.5, 100.25);
    RenderData child;
    child.DrawRectangle(Rect(0, 0, 100, 100), b.Solid(Color(0, 0, 1)));
    b.Content(hChild, child);

    HMIL_RESOURCE hRotated = b.Visual(hChild, 30, 30);
    b.Transform(hRotated, b.Matrix(0.866, 0.5, -0.5, 0.866, 10, 0));
    RenderData rotated;
    rotated.DrawRectangle(Rect(0, 0, 50, 30), b.Solid(Color(1, 1, 0)));
    b.Content(hRotated, rotated);
}

inline void BuildEffects(Builder &b, HMIL_RESOURCE hRoot)
{
    RenderData data;
    data.DrawRectangle(Rect(0, 0, 320, 120), b.Solid(Color(0.2f, 0.6f, 0.9f)));
    b.Content(hRoot, data);

    HMIL_RESOURCE hAlpha = b.Visual(hRoot, 20, 20);
    b.Alpha(hAlpha, 0.5);
    RenderData alpha;
    alpha.DrawRectangle(Rect(0, 0, 100, 150), b.Solid(Color(1, 0, 0)));
    alpha.DrawRectangle(Rect(50, 50, 100, 100), b.Solid(Color(0, 1, 0)));
    b.Content(hAlpha, alpha);

    HMIL_RESOURCE hClipped = b.Visual(hRoot, 170, 30);
    b.Clip(hClipped, b.RectGeometry(Rect(10.5, 10.5, 80, 60)));
    RenderData clipped;
    clipped.DrawRectangle(Rect(0, 0, 200, 200), b.Solid(Color(1, 0.5f, 0)));
    b.Content(hClipped, clipped);

    HMIL_RESOURCE hPush = b.Visual(hRoot, 170, 120);
    RenderData push;
    push.PushOpacity(0.25);
    push.DrawRectangle(Rect(0, 0, 120, 100), b.Solid(Color(1, 1, 1)));
    push.PushClip(b.RectGeometry(Rect(20, 20, 40, 40)));
    push.DrawRectangle(Rect(0, 0, 120, 100), b.Solid(Color(0, 0, 0)));
    push.Pop();
    push.Pop();
    b.Content(hPush, push);
}

inline void BuildGradients(Builder &b, HMIL_RESOURCE hRoot)
{
    RenderData data;
    data.DrawRectangle(Rect(10, 10, 300, 60), b.Gradient(10, 0, 310, 0, Color(1, 0, 0), Color(0, 0, 1)));
    data.DrawRectangle(Rect(10, 80, 140, 150), b.Gradient(0, 0, 1, 1, Color(0, 1, 0), Color(1, 1, 1, 0.25f), 1));
    data.DrawGeometry(b.Gradient(160, 0, 160, 240, Color(0, 0, 0), Color(1, 1, 0)), b.RectGeometry(Rect(170, 90, 130, 130)));
    b.Content(hRoot, data);
}

inline void BuildImages(Builder &b, HMIL_RESOURCE hRoot)
{
    HMIL_RESOURCE hBitmap = b.Bitmap(32, 0xFFFF0000, 0xFF00FF00);
    RenderData data;
    data.DrawBitmap(hBitmap);
    data.DrawImage(Rect(50, 10, 96.5, 64.5), hBitmap);
    data.DrawRectangle(Rect(160, 10, 150, 100), b.ImageBrush(hBitmap, Rect(160, 10, 32, 32), Rect(0, 0, 32, 32), 1, 4));
    data.DrawRectangle(Rect(10, 120, 140, 100), b.ImageBrush(hBitmap, Rect(0, 0, 1, 1), Rect(0, 0, 32, 32), 1, 0, 0.5));
    b.Content(hRoot, data);

    HMIL_RESOURCE hAlpha = b.Bitmap(16, 0x80800000, 0x00000000);
    HMIL_RESOURCE hChild = b.Visual(hRoot, 170, 130);
    b.Transform(hChild, b.Matrix(3, 0, 0, 3, 0, 0));
    RenderData child;
    child.DrawImage(Rect(0, 0, 16, 16), hAlpha);
    b.Content(hChild, child);
}

inline void BuildGlass(Builder &b, HMIL_RESOURCE hRoot)
{
    RenderData data;
    for (int i = 0; i < 16; i++)
        data.DrawRectangle(Rect(i * 20.0, 0, 20, 240), b.Solid((i & 1) ? Color(1, 1, 1) : Color(0.1f, 0.2f, 0.8f)));
    b.Content(hRoot, data);

    HMIL_RESOURCE hGlass = b.Visual(hRoot, 40, 30);
    HMIL_RESOURCE rgh[4] = {b.RectGeometry(Rect(0, 0, 240, 30)), b.RectGeometry(Rect(0, 30, 20, 120)),
                            b.RectGeometry(Rect(220, 30, 20, 120)), b.RectGeometry(Rect(0, 150, 240, 30))};
    RenderData glass;
    glass.DrawGlass(rgh, b.ColorValue(Color(0.4f, 0.6f, 0.9f)), b.ColorValue(Color(0.9f, 0.9f, 0.9f)), b.Double(0.3), b.Double(0.2), b.Double(0.5));
    glass.DrawRectangle(Rect(20, 30, 200, 120), b.Solid(Color(1, 1, 1)));
    b.Content(hGlass, glass);

    // Opaque glass: a colour, no blur.
    HMIL_RESOURCE hOpaque = b.Visual(hRoot, 100, 190);
    HMIL_RESOURCE rghOpaque[4] = {b.RectGeometry(Rect(0, 0, 120, 40)), 0, 0, 0};
    RenderData opaque;
    opaque.DrawGlass(rghOpaque, b.ColorValue(Color(0.8f, 0.2f, 0.2f)), b.ColorValue(Color(0, 0, 0)), b.Double(1.0), b.Double(0.0), b.Double(0.0));
    b.Content(hOpaque, opaque);
}

inline void BuildCached(Builder &b, HMIL_RESOURCE hRoot)
{
    HMIL_RESOURCE hSource = b.Visual(0);
    RenderData source;
    s_hBrush = b.Solid(Color(0.9f, 0.9f, 0.1f));
    source.DrawRectangle(Rect(0, 0, 100, 100), s_hBrush);
    source.DrawRectangle(Rect(20, 20, 40, 40), b.Solid(Color(0.1f, 0.1f, 0.9f)));
    b.Content(hSource, source);

    HMIL_RESOURCE hImage = b.CachedVisualImage(hSource, Rect(0, 0, 100, 100), 100, 100);
    RenderData data;
    data.DrawImage(Rect(10, 10, 100, 100), hImage);
    data.DrawImage(Rect(130, 10, 50, 50), hImage);
    data.DrawRectangle(Rect(190, 10, 120, 100), b.ImageBrush(hImage, Rect(190, 10, 120, 100), Rect(0, 0, 100, 100), 1, 0));
    data.DrawVisual(hSource);
    b.Content(hRoot, data);
}

inline void BuildMesh(Builder &b, HMIL_RESOURCE hRoot)
{
    float rgPositions[4 * 3] = {20, 20, 0, 300, 40, 0, 280, 220, 0, 40, 200, 0};
    double rgTexture[4 * 2] = {0, 0, 32, 0, 32, 32, 0, 32};
    DWORD rgColors[4] = {0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF};
    UINT rgIndices[6] = {0, 1, 2, 0, 2, 3};
    BYTE rgData[sizeof(rgPositions) + sizeof(rgTexture) + sizeof(rgColors) + sizeof(rgIndices)];
    memcpy(rgData, rgPositions, sizeof(rgPositions));
    memcpy(rgData + sizeof(rgPositions), rgTexture, sizeof(rgTexture));
    memcpy(rgData + sizeof(rgPositions) + sizeof(rgTexture), rgColors, sizeof(rgColors));
    memcpy(rgData + sizeof(rgPositions) + sizeof(rgTexture) + sizeof(rgColors), rgIndices, sizeof(rgIndices));

    MILCMD_MESHGEOMETRY2D cmd = {};
    cmd.type = MilCmdMeshGeometry2D;
    cmd.handle = b.Sink()->Create(TYPE_MESHGEOMETRY2D);
    cmd.cbPositions = sizeof(rgPositions);
    cmd.cbTextureCoordinates = sizeof(rgTexture);
    cmd.cbColors = sizeof(rgColors);
    cmd.cbIndices = sizeof(rgIndices);
    b.Sink()->Send(&cmd, sizeof(cmd), rgData, sizeof(rgData));

    RenderData data;
    data.DrawMesh2D(cmd.handle, b.Bitmap(32, 0xFF2040C0, 0xFFE0E0E0));
    b.Content(hRoot, data);
}

inline void Build3D(Builder &b, HMIL_RESOURCE hRoot)
{
    float rgPositions[4 * 3] = {-1, -1, 0, 1, -1, 0, 1, 1, 0, -1, 1, 0};
    double rgTexture[4 * 2] = {0, 1, 1, 1, 1, 0, 0, 0};
    UINT rgIndices[6] = {0, 1, 2, 0, 2, 3};
    BYTE rgData[sizeof(rgPositions) + sizeof(rgTexture) + sizeof(rgIndices)];
    memcpy(rgData, rgPositions, sizeof(rgPositions));
    memcpy(rgData + sizeof(rgPositions), rgTexture, sizeof(rgTexture));
    memcpy(rgData + sizeof(rgPositions) + sizeof(rgTexture), rgIndices, sizeof(rgIndices));

    ISink *pSink = b.Sink();
    MILCMD_MESHGEOMETRY3D mesh = {};
    mesh.type = MilCmdMeshGeometry3D;
    mesh.handle = pSink->Create(TYPE_MESHGEOMETRY3D);
    mesh.cbPositions = sizeof(rgPositions);
    mesh.cbTextureCoordinates = sizeof(rgTexture);
    mesh.cbIndices = sizeof(rgIndices);
    pSink->Send(&mesh, sizeof(mesh), rgData, sizeof(rgData));

    HMIL_RESOURCE hBitmap = b.Bitmap(32, 0xFFFF8000, 0xFF0080FF);
    HMIL_RESOURCE hBrush = b.ImageBrush(hBitmap, Rect(0, 0, 1, 1), Rect(0, 0, 32, 32), 1, 0);

    MILCMD_MATRIXTRANSFORM3D transform = {};
    transform.type = MilCmdMatrixTransform3D;
    transform.handle = pSink->Create(TYPE_MATRIXTRANSFORM3D);
    // A rotation about Y by 30 degrees.
    transform.matrix.m[0][0] = 0.866f;
    transform.matrix.m[0][2] = -0.5f;
    transform.matrix.m[1][1] = 1.0f;
    transform.matrix.m[2][0] = 0.5f;
    transform.matrix.m[2][2] = 0.866f;
    transform.matrix.m[3][3] = 1.0f;
    pSink->Send(&transform, sizeof(transform));

    MILCMD_GEOMETRYMODEL3D model = {};
    model.type = MilCmdGeometryModel3D;
    model.handle = pSink->Create(TYPE_GEOMETRYMODEL3D);
    model.hTransform = transform.handle;
    model.hGeometry = mesh.handle;
    model.hMaterial = hBrush;
    pSink->Send(&model, sizeof(model));

    MILCMD_AMBIENTLIGHT light = {};
    light.type = MilCmdAmbientLight;
    light.handle = pSink->Create(TYPE_AMBIENTLIGHT);
    light.color = Color(1, 1, 1);
    pSink->Send(&light, sizeof(light));

    HMIL_RESOURCE rgChildren[2] = {light.handle, model.handle};
    MILCMD_MODEL3DGROUP group = {};
    group.type = MilCmdModel3DGroup;
    group.handle = pSink->Create(TYPE_MODEL3DGROUP);
    group.cbChildren = sizeof(rgChildren);
    pSink->Send(&group, sizeof(group), rgChildren, sizeof(rgChildren));

    // A camera 4 units back, with a perspective projection.
    MILCMD_MATRIXCAMERA camera = {};
    camera.type = MilCmdMatrixCamera;
    camera.handle = pSink->Create(TYPE_MATRIXCAMERA);
    camera.viewMatrix.m[0][0] = 1.0f;
    camera.viewMatrix.m[1][1] = 1.0f;
    camera.viewMatrix.m[2][2] = 1.0f;
    camera.viewMatrix.m[3][3] = 1.0f;
    camera.viewMatrix.m[3][2] = -4.0f;
    camera.projectionMatrix.m[0][0] = 2.0f;
    camera.projectionMatrix.m[1][1] = 2.0f * 320.0f / 240.0f;
    camera.projectionMatrix.m[2][2] = -1.002f;
    camera.projectionMatrix.m[2][3] = -1.0f;
    camera.projectionMatrix.m[3][2] = -0.2002f;
    pSink->Send(&camera, sizeof(camera));

    MILCMD_SCENE3D scene = {};
    scene.type = MilCmdScene3D;
    scene.handle = pSink->Create(TYPE_SCENE3D);
    scene.viewport = Rect(0, 0, 320, 240);
    scene.hModels = group.handle;
    scene.hCamera = camera.handle;
    pSink->Send(&scene, sizeof(scene));

    RenderData data;
    data.DrawRectangle(Rect(0, 0, 320, 240), b.Solid(Color(0.3f, 0.3f, 0.3f)));
    data.DrawScene3D(scene.handle);
    b.Content(hRoot, data);
}

inline void UpdateCached(Builder &b)
{
    b.UpdateSolid(s_hBrush, Color(0.2f, 0.8f, 0.3f));
}

// Two frames: a small change after the first capture, which only redraws its dirty rectangle.
inline void BuildDirty(Builder &b, HMIL_RESOURCE hRoot)
{
    RenderData data;
    data.DrawRectangle(Rect(0, 0, 320, 240), b.Solid(Color(0.5f, 0.5f, 0.5f)));
    b.Content(hRoot, data);

    s_hVisual = b.Visual(hRoot, 40, 40);
    s_hBrush = b.Solid(Color(1, 0, 0));
    RenderData child;
    child.DrawRectangle(Rect(0, 0, 60, 60), s_hBrush);
    s_hContent = b.Content(s_hVisual, child);

    HMIL_RESOURCE hOther = b.Visual(hRoot, 200, 120);
    RenderData other;
    other.DrawRectangle(Rect(0, 0, 80, 80), b.Solid(Color(0, 0, 1)));
    b.Content(hOther, other);
}

inline void UpdateDirty(Builder &b)
{
    b.UpdateSolid(s_hBrush, Color(0, 1, 0));
    b.Offset(s_hVisual, 120, 60);
}

// Occluders: most of the scene is covered; what shows must not change with occlusion on.
inline void BuildOccluded(Builder &b, HMIL_RESOURCE hRoot)
{
    RenderData back;
    back.DrawRectangle(Rect(0, 0, 320, 240), b.Solid(Color(1, 0, 0)));
    b.Content(hRoot, back);

    HMIL_RESOURCE hUnder = b.Visual(hRoot, 20, 20);
    RenderData under;
    under.DrawRectangle(Rect(0, 0, 200, 200), b.Solid(Color(0, 1, 0)));
    b.Content(hUnder, under);

    HMIL_RESOURCE hGlassOver = b.Visual(hRoot, 10, 10);
    HMIL_RESOURCE rgh[4] = {b.RectGeometry(Rect(0, 0, 100, 40)), 0, 0, 0};
    RenderData glass;
    glass.DrawGlass(rgh, b.ColorValue(Color(0.2f, 0.4f, 0.9f)), b.ColorValue(Color(1, 1, 1)), b.Double(0.3), b.Double(0.1), b.Double(0.4));
    b.Content(hGlassOver, glass);

    HMIL_RESOURCE hOver = b.Visual(hRoot, 40, 60);
    RenderData over;
    over.DrawRectangle(Rect(0, 0, 240, 160), b.Solid(Color(0, 0, 1)));
    b.Content(hOver, over);
}

inline void BuildGlassDirty(Builder &b, HMIL_RESOURCE hRoot)
{
    RenderData data;
    for (int i = 0; i < 16; i++)
        data.DrawRectangle(Rect(0, i * 15.0, 320, 15), b.Solid((i & 1) ? Color(1, 0.9f, 0.2f) : Color(0.1f, 0.5f, 0.3f)));
    b.Content(hRoot, data);

    s_hVisual = b.Visual(hRoot, 10, 10);
    s_hBrush = b.Solid(Color(1, 0, 0));
    RenderData moving;
    moving.DrawRectangle(Rect(0, 0, 50, 50), s_hBrush);
    b.Content(s_hVisual, moving);

    HMIL_RESOURCE hGlass = b.Visual(hRoot, 60, 40);
    HMIL_RESOURCE rgh[4] = {b.RectGeometry(Rect(0, 0, 200, 25)), b.RectGeometry(Rect(0, 25, 12, 100)),
                            b.RectGeometry(Rect(188, 25, 12, 100)), b.RectGeometry(Rect(0, 125, 200, 25))};
    RenderData glass;
    glass.DrawGlass(rgh, b.ColorValue(Color(0.3f, 0.5f, 0.8f)), b.ColorValue(Color(1, 1, 1)), b.Double(0.25), b.Double(0.15), b.Double(0.45));
    b.Content(hGlass, glass);
}

inline void UpdateGlassDirty(Builder &b)
{
    b.Offset(s_hVisual, 90, 70);
    b.UpdateSolid(s_hBrush, Color(0, 0, 1));
}

inline void BuildColorTransform(Builder &b, HMIL_RESOURCE hRoot)
{
    RenderData data;
    data.DrawRectangle(Rect(0, 0, 320, 240), b.Solid(Color(0.4f, 0.4f, 0.4f)));
    b.Content(hRoot, data);

    static const float s_rgSwap[5][5] = {{0, 0, 1, 0, 0}, {0, 1, 0, 0, 0}, {1, 0, 0, 0, 0}, {0, 0, 0, 1, 0}, {0, 0, 0, 0, 1}};
    HMIL_RESOURCE hVisual = b.Visual(hRoot, 30, 30);
    b.ColorTransform(hVisual, s_rgSwap);
    RenderData content;
    content.DrawRectangle(Rect(0, 0, 100, 100), b.Solid(Color(1, 0, 0)));
    content.DrawRectangle(Rect(50, 50, 100, 100), b.Solid(Color(0, 0.8f, 0.2f, 0.5f)));
    b.Content(hVisual, content);

    HMIL_RESOURCE hAlpha = b.Visual(hRoot, 180, 40);
    b.ColorTransform(hAlpha, s_rgSwap);
    b.Alpha(hAlpha, 0.5);
    RenderData alpha;
    alpha.DrawRectangle(Rect(0, 0, 120, 120), b.Solid(Color(1, 0.5f, 0)));
    b.Content(hAlpha, alpha);
}

inline void BuildRotatedClip(Builder &b, HMIL_RESOURCE hRoot)
{
    RenderData data;
    data.DrawRectangle(Rect(0, 0, 320, 240), b.Gradient(0, 0, 320, 240, Color(0, 0.2f, 0.5f), Color(1, 0.8f, 0.4f)));
    b.Content(hRoot, data);

    HMIL_RESOURCE hRotated = b.Visual(hRoot, 160, 20);
    b.Transform(hRotated, b.Matrix(0.707, 0.707, -0.707, 0.707, 0, 0));
    b.Clip(hRotated, b.RectGeometry(Rect(10, 10, 100, 100)));
    b.Alpha(hRotated, 0.75);
    RenderData rotated;
    rotated.DrawRectangle(Rect(0, 0, 200, 60), b.Solid(Color(1, 1, 1)));
    rotated.DrawImage(Rect(20, 40, 60, 60), b.Bitmap(32, 0xFF800080, 0xFFFFFF00));
    b.Content(hRotated, rotated);

    HMIL_RESOURCE hScaled = b.Visual(hRoot, 10, 130);
    b.Transform(hScaled, b.Matrix(2.5, 0, 0, 1.5, 0, 0));
    RenderData scaled;
    scaled.DrawGeometry(b.Solid(Color(0, 1, 1, 0.75f)), b.RectGeometry(Rect(0.25, 0.5, 40.5, 30.75)));
    b.Content(hScaled, scaled);
}

inline void BuildRenderOptions(Builder &b, HMIL_RESOURCE hRoot)
{
    HMIL_RESOURCE hBitmap = b.Bitmap(32, 0xFF0000FF, 0xFFFFFFFF);
    HMIL_RESOURCE hLinear = b.Visual(hRoot, 10, 10);
    RenderData linear;
    linear.DrawImage(Rect(0, 0, 140, 140), hBitmap);
    b.Content(hLinear, linear);

    HMIL_RESOURCE hNearest = b.Visual(hRoot, 170, 10);
    b.RenderOptions(hNearest, 0x10, 0);
    RenderData nearest;
    nearest.DrawImage(Rect(0, 0, 140, 140), hBitmap);
    b.Content(hNearest, nearest);

    HMIL_RESOURCE hParameter = b.Visual(hRoot, 10, 160);
    b.OpacityParameter(hParameter, 0.5);
    RenderData parameter;
    parameter.DrawRectangle(Rect(0, 0, 300, 30), b.Solid(Color(1, 0, 0)));
    b.Content(hParameter, parameter);
    HMIL_RESOURCE hChild = b.Visual(hParameter, 20, 10);
    RenderData child;
    child.DrawRectangle(Rect(0, 0, 100, 50), b.Solid(Color(0, 0.6f, 0)));
    b.Content(hChild, child);
}

// Opaque bitmaps under occlusion: what is hidden is cut away, with glass above them.
inline void BuildOpaqueImages(Builder &b, HMIL_RESOURCE hRoot)
{
    HMIL_RESOURCE hOpaque = b.Bitmap(32, 0xFFFF00FF, 0xFF00FFFF, 14);
    RenderData back;
    back.DrawImage(Rect(0, 0, 320, 240), hOpaque);
    b.Content(hRoot, back);

    HMIL_RESOURCE hMiddle = b.Visual(hRoot, 60, 40);
    RenderData middle;
    middle.DrawImage(Rect(0, 0, 200, 160), b.Bitmap(32, 0xFF204020, 0xFFC0F0C0, 14));
    b.Content(hMiddle, middle);

    HMIL_RESOURCE hGlass = b.Visual(hRoot, 30, 20);
    HMIL_RESOURCE rgh[4] = {b.RectGeometry(Rect(0, 0, 150, 40)), 0, 0, 0};
    RenderData glass;
    glass.DrawGlass(rgh, b.ColorValue(Color(0.2f, 0.4f, 0.9f)), b.ColorValue(Color(1, 1, 1)), b.Double(0.3), b.Double(0.1), b.Double(0.4));
    b.Content(hGlass, glass);

    HMIL_RESOURCE hTop = b.Visual(hRoot, 120, 100);
    RenderData top;
    top.DrawImage(Rect(0, 0, 100, 80), b.Bitmap(16, 0xFF000000, 0xFFFFFFFF, 14));
    b.Content(hTop, top);
}

inline void BuildGlyphs(Builder &b, HMIL_RESOURCE hRoot)
{
    RenderData data;
    data.DrawRectangle(Rect(0, 0, 160, 240), b.Solid(Color(0.1f, 0.1f, 0.3f)));
    b.Content(hRoot, data);

    HMIL_RESOURCE hRun = b.SolidGlyphRun(10, 12);
    HMIL_RESOURCE hWhite = b.Solid(Color(1, 1, 1));
    HMIL_RESOURCE hBlack = b.Solid(Color(0, 0, 0));
    for (int i = 0; i < 6; i++)
    {
        HMIL_RESOURCE hText = b.Visual(hRoot, 20.0 + i * 50, 30.0 + i * 30);
        RenderData text;
        text.DrawGlyphRun(i < 3 ? hWhite : hBlack, hRun);
        b.Content(hText, text);
    }
}

static const Script c_rgScripts[] = {
    {"rectangles", {1, 1, 1, 1}, BuildRectangles, nullptr},
    {"effects", {0.8f, 0.8f, 0.8f, 1}, BuildEffects, nullptr},
    {"gradients", {1, 1, 1, 1}, BuildGradients, nullptr},
    {"images", {0.9f, 0.9f, 1, 1}, BuildImages, nullptr},
    {"glass", {1, 1, 1, 1}, BuildGlass, nullptr},
    {"cached", {0.9f, 0.9f, 0.9f, 1}, BuildCached, UpdateCached},
    {"mesh2d", {1, 1, 1, 1}, BuildMesh, nullptr},
    {"scene3d", {0, 0, 0, 1}, Build3D, nullptr},
    {"dirty", {0, 0, 0, 1}, BuildDirty, UpdateDirty},
    {"occluded", {0, 0, 0, 1}, BuildOccluded, nullptr},
    {"glassdirty", {0, 0, 0, 1}, BuildGlassDirty, UpdateGlassDirty},
    {"colortransform", {0, 0, 0, 1}, BuildColorTransform, nullptr},
    {"rotatedclip", {0, 0, 0, 1}, BuildRotatedClip, nullptr},
    {"renderoptions", {1, 1, 1, 1}, BuildRenderOptions, nullptr},
    {"opaqueimages", {0, 0, 0, 1}, BuildOpaqueImages, nullptr},
    {"glyphs", {1, 1, 1, 1}, BuildGlyphs, nullptr},
};

// What a target needs: the window and clear colour, then the root.
inline HMIL_RESOURCE MakeTarget(ISink *pSink, HWND hwnd, D3DCOLORVALUE clearColor, UINT flags, HMIL_RESOURCE hRoot)
{
    MILCMD_HWNDTARGET_CREATE create = {};
    create.type = MilCmdHwndTargetCreate;
    create.handle = pSink->Create(TYPE_DESKTOPRENDERTARGET);
    create.hwnd = reinterpret_cast<UINT64>(hwnd);
    create.clearColor = clearColor;
    create.flags = flags;
    pSink->Send(&create, sizeof(create));

    MILCMD_TARGET_SETROOT root = {};
    root.type = MilCmdTargetSetRoot;
    root.handle = create.handle;
    root.hRoot = hRoot;
    pSink->Send(&root, sizeof(root));

    RECT rc;
    GetWindowRect(hwnd, &rc);
    MILCMD_TARGET_UPDATEWINDOWSETTINGS settings = {};
    settings.type = MilCmdTargetUpdateWindowSettings;
    settings.handle = create.handle;
    settings.windowRect = rc;
    settings.renderingEnabled = TRUE;
    settings.constantAlpha = 1.0f;
    pSink->Send(&settings, sizeof(settings));
    return create.handle;
}
}
