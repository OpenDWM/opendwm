#pragma once

// dwmcore (MIL composition engine) interface as used by udwm. dwmcore ships no headers, so the types, opcodes,
// resource types and command layouts are recovered from udwm's call sites and dwmcore's dispatcher
// (docs/udwm.md, sections 5 and 15). Layouts that match WPF's milcore are named after it.

#include "udwm.h"

struct IMILBitmapSource;

typedef UINT HMIL_RESOURCE;

// MIL_RESOURCE_TYPE: the dwmcore class created for a resource handle (udwm.md section 5).
enum MIL_RESOURCE_TYPE : UINT
{
    TYPE_NULL                   = 0x00, // CreateOrAddRef with an existing handle only adds a reference
    TYPE_SCENE3D                = 0x01,
    TYPE_MATRIXCAMERA           = 0x03,
    TYPE_MODEL3DGROUP           = 0x05,
    TYPE_AMBIENTLIGHT           = 0x07,
    TYPE_GEOMETRYMODEL3D        = 0x08,
    TYPE_MESHGEOMETRY3D         = 0x0A,
    TYPE_MESHGEOMETRY2D         = 0x0C,
    TYPE_GEOMETRY2DGROUP        = 0x0D,
    TYPE_MATRIXTRANSFORM3D      = 0x10,
    TYPE_GLYPHCACHE             = 0x11,
    TYPE_VISUAL                 = 0x12,
    TYPE_WINDOWNODE             = 0x13,
    TYPE_GLYPHRUN               = 0x14,
    TYPE_RENDERDATA             = 0x15,
    TYPE_RENDERTARGET           = 0x17,
    TYPE_HWNDRENDERTARGET       = 0x18,
    TYPE_DESKTOPRENDERTARGET    = 0x19,
    TYPE_WINDOWRENDERTARGET     = 0x1A,
    TYPE_DOUBLERESOURCE         = 0x1C,
    TYPE_COLORRESOURCE          = 0x1D,
    TYPE_POINTRESOURCE          = 0x1E,
    TYPE_RECTRESOURCE           = 0x1F,
    TYPE_SIZERESOURCE           = 0x20,
    TYPE_MATRIXRESOURCE         = 0x21,
    TYPE_COLORTRANSFORMRESOURCE = 0x22,
    TYPE_OFFSCREENRENDERTARGET  = 0x23,
    TYPE_IMAGESOURCE            = 0x24,
    TYPE_CACHEDVISUALIMAGE      = 0x25,
    TYPE_TRANSFORMGROUP         = 0x27,
    TYPE_TRANSLATETRANSFORM     = 0x28,
    TYPE_SCALETRANSFORM         = 0x29,
    TYPE_MATRIXTRANSFORM        = 0x2A,
    TYPE_RECTANGLEGEOMETRY      = 0x2C,
    TYPE_COMBINEDGEOMETRY       = 0x2D,
    TYPE_PATHGEOMETRY           = 0x2E,
    TYPE_SOLIDCOLORBRUSH        = 0x30,
    TYPE_LINEARGRADIENTBRUSH    = 0x32,
    TYPE_TILEBRUSH              = 0x33,
    TYPE_IMAGEBRUSH             = 0x34,
    TYPE_VISUALGROUP            = 0x35,
    TYPE_BITMAPSOURCE           = 0x36,
};

// Command opcodes (MILCMD), first DWORD of every command. Only the ones udwm sends are listed.
enum MILCMD : UINT
{
    MilCmdTransportRoundTripRequest   = 3,
    MilCmdPartitionSetTuningScheme    = 8,
    MilCmdBitmapSource                = 14,
    MilCmdBitmapCompressedPixels      = 15,
    MilCmdBitmapCompressedSource      = 16,
    MilCmdDoubleResource              = 18,
    MilCmdColorResource               = 19,
    MilCmdRectResource                = 21,
    MilCmdSizeResource                = 22,
    MilCmdColorTransformUpdate        = 24,   // colour transform resource: 5x5 floats
    MilCmdRenderData                  = 25,
    MilCmdVisualGroup                 = 65,   // magnifier filter list
    MilCmdTargetSetRoot               = 69,
    MilCmdTargetSetClearColor         = 70,
    MilCmdMetaBitmapTargetCaptureBits = 74,   // sync; reply MilMessageCaptureBitsReply
    MilCmdMetaBitmapTargetCreate      = 75,
    MilCmdOffscreenTargetSetTransform = 76,
    MilCmdOffscreenTargetSetColorTransform = 77,
    MilCmdOffscreenTargetUpdate       = 78,
    MilCmdOffscreenTargetSetFilterList = 80,
    MilCmdGlyphCacheAddBitmaps        = 82,
    MilCmdGlyphCacheRemoveBitmaps     = 83,
    MilCmdScene3D                     = 122,
    MilCmdMatrixCamera                = 123,
    MilCmdModel3DGroup                = 124,
    MilCmdGeometryModel3D             = 126,
    MilCmdMeshGeometry3D              = 127,
    MilCmdMatrixTransform3D           = 130,
    MilCmdCachedVisualImageFreeze     = 103,
    MilCmdCachedVisualImage           = 131,
    MilCmdMatrixTransformUpdate2D     = 135,  // 2x3 matrix transform resource
    MilCmdRectangleGeometry           = 136,
    MilCmdCombinedGeometry            = 137,
    MilCmdPathGeometry                = 138,
    MilCmdSolidColorBrush             = 139,
    MilCmdLinearGradientBrush         = 140,
    MilCmdImageBrush                  = 141,
    // PORT10: OpenDWM's own (dwmcore milcore.h): a visual in an application's DirectComposition tree (docs/dcomp-plan.md
    // D5a). On a build without DirectComposition dwmcore leaves the visual where it is.
    MilCmdVisualAttachToSharedVisual  = 0x4F26,
    MilCmdVisualDetachFromSharedVisual = 0x4F27,
    // PORT10: OpenDWM's own (dwmcore milcore.h): a magnifier target's slicer (docs/magnifier-plan.md §8; 10240's
    // METABITMAPRENDERTARGET_SETSLICER, 111). Only 10240's kernel asks for one.
    MilCmdMetaBitmapTargetSetSlicer   = 0x4F43,
    // PORT10: OpenDWM's own (dwmcore milcore.h, MILCMD_CACHEDVISUALIMAGE_SNAPSHOT {Type, Handle}): a cached image
    // rendered at once and kept (10240's CACHEDVISUALIMAGE_SNAPSHOT, 0x9A): a transition's snapshot (docs/
    // CTransitionScheduler.md). On Windows 7 the scheduler takes no snapshots, so none is sent.
    MilCmdCachedVisualImageSnapshot   = 0x4F4F,
    // PORT10: OpenDWM's own (dwmcore milcore.h, MILCMD_COMPOSITION_SETBACKDROPGLASS below): the glass DirectComposition's
    // backdrops draw (docs/accent-plan.md section 9). Sent off Windows 7 only.
    MilCmdCompositionSetBackdropGlass = 0x4F79,
};

// Record types inside a render-data stream (opcode 25). Each record is [DWORD size][DWORD type][payload].
enum MILRENDERDATA : UINT
{
    MilDrawGlass              = 105,
    MilDrawMesh2D             = 106,
    MilDrawOcclusionRectangle = 107,
    MilDrawVisualTree         = 108,
    MilDrawRectangle          = 109,
    MilDrawGeometry           = 111,
    MilDrawImage              = 112,
    MilDrawGlyphRun           = 114,
    MilDrawScene3D            = 115,
    MilPushTransform          = 119,
    MilPop                    = 120,
};

namespace MilMarshalType
{
    // WPF's names (guess). udwm only tests for CrossThread (2): dwmcore runs in the same process, so
    // pointers (e.g. an IWICStream) can be passed in commands.
    enum Enum : UINT { Invalid = 0, SameThread = 1, CrossThread = 2 };
}

namespace MilCombineMode
{
    enum Enum : UINT { Union = 0, Intersect = 1, Xor = 2, Exclude = 3 };   // WPF GeometryCombineMode order (guess)
}

namespace MilStretch
{
    enum Enum : UINT { None = 0, Fill = 1, Uniform = 2, UniformToFill = 3 };
}

struct MilPointAndSizeD { double X, Y, Width, Height; };
struct MilPointAndSizeL { int X, Y, Width, Height; };
struct MilPointAndSizeF { float X, Y, Width, Height; };
struct MilSizeD { double Width, Height; };
struct MilPoint3F { float X, Y, Z; };
struct MilColorF { float r, g, b, a; };
struct MilPoint2D { double X, Y; };

// Command structs are 4-byte packed (MILCMD_RECTANGLEGEOMETRY is 0x2C bytes).
#pragma pack(push, 4)

// {14, h, ...}: a 1x1 placeholder bitmap, sent with 4 bytes of pixel data (CBitmapSource::Update(NULL)).
struct MILCMD_BITMAP_SOURCE_PLACEHOLDER
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT Width;         // 1
    UINT Height;        // 1
    UINT Field10;       // 16 (guess: pixel format)
    UINT Stride;        // 4
    UINT Field18;       // 0
    UINT BufferSize;    // 4
    BYTE Reserved[0x14];
};
static_assert(sizeof(MILCMD_BITMAP_SOURCE_PLACEHOLDER) == 0x34, "MILCMD_BITMAP_SOURCE_PLACEHOLDER");

// {15, h, dpiX, dpiY} followed by the compressed image bytes.
struct MILCMD_BITMAP_COMPRESSEDPIXELS
{
    UINT Type;
    HMIL_RESOURCE Handle;
    double DpiX;
    double DpiY;
};
static_assert(sizeof(MILCMD_BITMAP_COMPRESSEDPIXELS) == 0x18, "MILCMD_BITMAP_COMPRESSEDPIXELS");

// {16, h, stream, buffer, size, dpiX, dpiY}: same-process variant that hands dwmcore an IWICStream.
struct MILCMD_BITMAP_COMPRESSEDSOURCE
{
    UINT Type;
    HMIL_RESOURCE Handle;
    IUnknown *pStream;
    void *pBuffer;
    UINT cbBuffer;
    UINT Reserved;
    double DpiX;
    double DpiY;
};
static_assert(sizeof(MILCMD_BITMAP_COMPRESSEDSOURCE) == 0x30, "MILCMD_BITMAP_COMPRESSEDSOURCE");

struct MILCMD_DOUBLERESOURCE
{
    UINT Type;
    HMIL_RESOURCE Handle;
    double Value;
};
static_assert(sizeof(MILCMD_DOUBLERESOURCE) == 0x10, "MILCMD_DOUBLERESOURCE");

struct MILCMD_COLORRESOURCE
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MilColorF Value;
};
static_assert(sizeof(MILCMD_COLORRESOURCE) == 0x18, "MILCMD_COLORRESOURCE");

struct MILCMD_RECTRESOURCE
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MilPointAndSizeD Value;
};
static_assert(sizeof(MILCMD_RECTRESOURCE) == 0x28, "MILCMD_RECTRESOURCE");

// Opcode 131: a cached image of a visual. Field names are guesses (dwmcore CMilCachedVisualImageDuce).
struct MILCMD_CACHEDVISUALIMAGE
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MilPointAndSizeD ViewBox;           // +0x08 the part of the visual; (0, 0, 1, 1) relative without a rect resource
    MilSizeD RenderSize;                // +0x28 0: taken from hRenderSizeAnimations
    HMIL_RESOURCE hViewBoxAnimations;   // +0x38 rect resource
    HMIL_RESOURCE hRenderSizeAnimations;    // +0x3C size resource
    HMIL_RESOURCE hVisual;              // +0x40
    UINT ViewBoxUnits;                  // +0x44 1 = relative to the visual's bounds
    UINT Reserved[3];                   // +0x48
};
static_assert(sizeof(MILCMD_CACHEDVISUALIMAGE) == 0x54, "MILCMD_CACHEDVISUALIMAGE");

struct MILCMD_SIZERESOURCE
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MilSizeD Value;
};
static_assert(sizeof(MILCMD_SIZERESOURCE) == 0x18, "MILCMD_SIZERESOURCE");

// {82/83, glyphCache, face, 1}, followed by the glyph data (see CGlyphCache).
struct MILCMD_GLYPHCACHE_BITMAPS
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT FaceHandle;
    UINT GlyphCount;
};
static_assert(sizeof(MILCMD_GLYPHCACHE_BITMAPS) == 0x10, "MILCMD_GLYPHCACHE_BITMAPS");

struct MILCMD_RECTANGLEGEOMETRY
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MilPointAndSizeD Rect;
    UINT Reserved;
};
static_assert(sizeof(MILCMD_RECTANGLEGEOMETRY) == 0x2C, "MILCMD_RECTANGLEGEOMETRY");

struct MILCMD_COMBINEDGEOMETRY
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT CombineMode;
    HMIL_RESOURCE hGeometry1;
    HMIL_RESOURCE hGeometry2;
};
static_assert(sizeof(MILCMD_COMBINEDGEOMETRY) == 0x14, "MILCMD_COMBINEDGEOMETRY");

// Opcode 138 header; the payload is a WPF MilPathGeometry serialization (see UpdateGeometryFromRegionData).
struct MILCMD_PATHGEOMETRY
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT Reserved;
    UINT cbFiguresData;
};
static_assert(sizeof(MILCMD_PATHGEOMETRY) == 0x10, "MILCMD_PATHGEOMETRY");

struct MILCMD_SOLIDCOLORBRUSH
{
    UINT Type;
    HMIL_RESOURCE Handle;
    double Opacity;
    MilColorF Color;
    HMIL_RESOURCE hOpacityAnimations;
    HMIL_RESOURCE hTransform;
    HMIL_RESOURCE hRelativeTransform;
    HMIL_RESOURCE hColorAnimations;
};
static_assert(sizeof(MILCMD_SOLIDCOLORBRUSH) == 0x30, "MILCMD_SOLIDCOLORBRUSH");

// Layout confirmed against dwmcore CMilLinearGradientBrushDuce::ProcessUpdate (udwm.md section 5).
struct MILCMD_LINEARGRADIENTBRUSH
{
    UINT Type;
    HMIL_RESOURCE Handle;
    double Opacity;
    MilPoint2D StartPoint;
    MilPoint2D EndPoint;
    HMIL_RESOURCE hOpacityAnimations;
    HMIL_RESOURCE hTransform;
    HMIL_RESOURCE hRelativeTransform;
    UINT ColorInterpolationMode;
    UINT MappingMode;
    UINT SpreadMethod;
    UINT GradientStopsSize;
    HMIL_RESOURCE hStartPointAnimations;
    HMIL_RESOURCE hEndPointAnimations;
};
static_assert(sizeof(MILCMD_LINEARGRADIENTBRUSH) == 0x54, "MILCMD_LINEARGRADIENTBRUSH");

struct MilGradientStop
{
    double Position;
    MilColorF Color;
};
static_assert(sizeof(MilGradientStop) == 0x18, "MilGradientStop");

// Field names follow WPF's MILCMD_IMAGEBRUSH; the offsets match every udwm writer (CBitmapSource,
// CDrawNineGridInstruction, CCachedVisualImageBrushResource).
struct MILCMD_IMAGEBRUSH
{
    UINT Type;
    HMIL_RESOURCE Handle;
    double Opacity;                             // +0x08
    MilPointAndSizeD Viewport;                  // +0x10
    MilPointAndSizeD Viewbox;                   // +0x30
    double CacheInvalidationThresholdMinimum;   // +0x50
    double CacheInvalidationThresholdMaximum;   // +0x58
    HMIL_RESOURCE hOpacityAnimations;           // +0x60
    HMIL_RESOURCE hTransform;                   // +0x64
    HMIL_RESOURCE hRelativeTransform;           // +0x68
    UINT ViewportUnits;                         // +0x6C 0 absolute, 1 relative to the bounding box
    UINT ViewboxUnits;                          // +0x70
    HMIL_RESOURCE hViewportAnimations;          // +0x74
    HMIL_RESOURCE hViewboxAnimations;           // +0x78
    UINT Stretch;                               // +0x7C MilStretch
    UINT TileMode;                              // +0x80
    UINT AlignmentX;                            // +0x84 1 = center
    UINT AlignmentY;                            // +0x88 1 = center
    UINT CachingHint;                           // +0x8C
    HMIL_RESOURCE hImageSource;                 // +0x90
};
static_assert(offsetof(MILCMD_IMAGEBRUSH, hOpacityAnimations) == 0x60, "MILCMD_IMAGEBRUSH");
static_assert(offsetof(MILCMD_IMAGEBRUSH, hImageSource) == 0x90, "MILCMD_IMAGEBRUSH");
static_assert(sizeof(MILCMD_IMAGEBRUSH) == 0x94, "MILCMD_IMAGEBRUSH");

// PORT10: OpenDWM (dwmcore milcore.h, docs/dcomp-plan.md D5a): the visual goes under the shared visual hShared names (a
// handle of this process, which dwmcore closes), above its children, once dwmcore has it; DETACH takes it out again.
struct MILCMD_VISUAL_ATTACHTOSHAREDVISUAL
{
    UINT Type;                                  // MilCmdVisualAttachToSharedVisual
    HMIL_RESOURCE Handle;                       // the visual
    UINT64 hShared;                             // +0x08
};
static_assert(sizeof(MILCMD_VISUAL_ATTACHTOSHAREDVISUAL) == 16, "MILCMD_VISUAL_ATTACHTOSHAREDVISUAL");

struct MILCMD_VISUAL_DETACHFROMSHAREDVISUAL
{
    UINT Type;                                  // MilCmdVisualDetachFromSharedVisual
    HMIL_RESOURCE Handle;                       // the visual
};
static_assert(sizeof(MILCMD_VISUAL_DETACHFROMSHAREDVISUAL) == 8, "MILCMD_VISUAL_DETACHFROMSHAREDVISUAL");

// PORT10: OpenDWM (dwmcore milcore.h, docs/accent-plan.md section 9): the glass DirectComposition's acrylic and backdrop
// brushes draw, as an accent's state 3 without its environment map (CDesktopManager::UpdateBackdropGlass). A composition
// command: no resource.
struct MILCMD_COMPOSITION_SETBACKDROPGLASS
{
    UINT Type;                                  // MilCmdCompositionSetBackdropGlass
    MilColorF glassColor;                       // +0x04 scRGB, as CGlassColorizationResources sends it
    MilColorF afterglowColor;                   // +0x14 scRGB
    float colorBalance;                         // +0x24 each the percentage / 100, as CGlassColorizationResources
    float afterglowBalance;                     // +0x28
    float blurBalance;                          // +0x2C
    UINT fOpaqueBlend;                          // +0x30
};
static_assert(sizeof(MILCMD_COMPOSITION_SETBACKDROPGLASS) == 0x34, "MILCMD_COMPOSITION_SETBACKDROPGLASS");

#pragma pack(pop)

enum : UINT
{
    BrushMappingModeAbsolute              = 0,
    BrushMappingModeRelativeToBoundingBox = 1,
};

// IMILBitmapSource: implemented by WIC bitmaps (QueryInterface with IID_IMILBitmap). Only GetSize is used.
struct __declspec(novtable) IMILBitmapSource : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetSize(UINT *puiWidth, UINT *puiHeight) = 0;
};

extern "C" const IID IID_IMILBitmap;

// dwmcore exports (src/import/dwmcore.def). dwmcore exports them undecorated.
extern "C" {
HRESULT MilChannel_BeginCommand(MIL_CHANNEL__ *pChannel, void *pvCommand, UINT cbCommand, UINT cbExtra);
HRESULT MilChannel_AppendCommandData(MIL_CHANNEL__ *pChannel, void *pvData, UINT cbSize);
HRESULT MilChannel_EndCommand(MIL_CHANNEL__ *pChannel);
HRESULT MilChannel_CommitChannel(MIL_CHANNEL__ *pChannel);
HRESULT MilChannel_GetMarshalType(MIL_CHANNEL__ *pChannel, MilMarshalType::Enum *pType);
HRESULT MilChannel_SendSyncCommand(const void *pvCommand, UINT cbCommand, MIL_CHANNEL__ *pChannel,
                                   MIL_MESSAGE *pReply, UINT dwTimeout);
HRESULT MilChannel_FreeSyncCommandReplay(MIL_CHANNEL__ *pChannel, MIL_MESSAGE *pReply, UINT cbReply);
HRESULT MilConnection_CreateChannel(HMIL_CONNECTION__ *hConnection, MIL_CHANNEL__ *pParent, MIL_CHANNEL__ **ppChannel);
HRESULT MilConnection_DestroyChannel(MIL_CHANNEL__ *pChannel);
HRESULT MilResource_CreateOrAddRefOnChannel(MIL_CHANNEL__ *pChannel, MIL_RESOURCE_TYPE type, HMIL_RESOURCE *phResource);
HRESULT MilResource_ReleaseOnChannel(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hResource, int *pfDeleted);
HRESULT MilResource_SendCommand(void *pvCommand, UINT cbCommand, MIL_CHANNEL__ *pChannel);
HRESULT MilResource_SendCommandBitmapSource(HMIL_RESOURCE hResource, IMILBitmapSource *pBitmapSource,
                                            BOOL fShareBitmap, BOOL fSystemMemory, MIL_CHANNEL__ *pChannel);
// PORT10: OpenDWM's own (dwmcore's src/platform/MitInput.h): the Master Input Thread, which calls the frames' hit test
// (platform/MitHitTest.h).
typedef BOOL(WINAPI *PFN_MilInputHitTest)(const void *pRequest, void *pResult);
typedef bool(WINAPI *PFN_MilInputShownAt)(HWND hwndTop, POINT pt);
typedef HWND(WINAPI *PFN_MilInputTopWindow)(POINT pt, PFN_MilInputShownAt pfnShownAt);
typedef void(WINAPI *PFN_MilInputActive)(void);
BOOL MilInput_Start(PFN_MilInputHitTest pfnHitTest, PFN_MilInputTopWindow pfnTopWindow, PFN_MilInputActive pfnActive);
void MilInput_Stop(void);
void MilInput_RequestCursorUpdate(void);
// Where DirectComposition content's input goes, for win32k's hit-test result.
struct MilInputTarget
{
    HWND hwnd;              // the top-level window the content is in: win32k activates it for the sink's window
    HANDLE hSink;           // a duplicate of the content's input sink, for the result (win32k closes it)
    float rgTransform[16];  // the space of the visual with the sink to the screen, for the pointer's position there
    UINT id;                // MilInput_HitTestInteraction: the interaction's name
};

// The mouse at pt over hwndTop (the front-most top-level window there): TRUE on DirectComposition content of that window
// that takes it, a button going down or anything else (platform/MitHitTest.cpp).
BOOL MilInput_HitTestMouse(HWND hwndTop, POINT pt, BOOL fButtonDown, MilInputTarget *pTarget);
// The wheel, touch or pen at pt: TRUE on a DirectComposition interaction that takes it, with its name too when it
// moves an interaction tracker (else 0: its sink's window alone hears it).
BOOL MilInput_HitTestInteraction(HWND hwndTop, POINT pt, DWORD pointerType, DWORD attributes, MilInputTarget *pTarget);
}
