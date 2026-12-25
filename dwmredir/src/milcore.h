#pragma once

// The MIL protocol as this module speaks it: opcodes, resource types, command layouts, MIL_MESSAGE and the dwmcore exports
// it imports. Copied from ../dwmcore/src/milcore.h and checked against every sender in this binary (docs/DuceHelper.md).
// All of it is a contract, and nothing here is ours to change.

#include <windows.h>
#include <uxtheme.h>
#include <dwmapi.h>
#include <dxgiformat.h>
#include <stddef.h>

const UINT MIL_SDK_VERSION = 0x1042EA27;

struct MIL_CHANNEL__;
struct HMIL_CONNECTION__;
struct HMIL_CONNECTIONMANAGER__;
struct IMilRedirectedGDISurfaceManager;

typedef UINT HMIL_RESOURCE;     // per-channel handle table index; 0 is never a valid handle

struct MilPoint2D
{
    double X, Y;
};

struct MilPointAndSizeL
{
    int X, Y, Width, Height;
};

// The dwmcore class behind a handle. dwmredir creates 0x13, 0x28, 0x2E, 0x37, 0x38 and 0x39.
enum MIL_RESOURCE_TYPE
{
    TYPE_NULL                       = 0x00,
    TYPE_SCENE3D                    = 0x01, // CMilScene3DDuce
    TYPE_CAMERA                     = 0x02, // abstract: base of 0x03 (guess: name)
    TYPE_MATRIXCAMERA               = 0x03, // CMilMatrixCameraDuce
    TYPE_MODEL3D                    = 0x04, // abstract: base of 0x05, 0x07, 0x08 (guess: name)
    TYPE_MODEL3DGROUP               = 0x05, // CMilModel3DGroupDuce
    TYPE_LIGHT                      = 0x06, // abstract: base of 0x07 (guess: name)
    TYPE_AMBIENTLIGHT               = 0x07, // CMilAmbientLightDuce
    TYPE_GEOMETRYMODEL3D            = 0x08, // CMilGeometryModel3DDuce
    TYPE_GEOMETRY3D                 = 0x09, // abstract: base of 0x0A (guess: name)
    TYPE_MESHGEOMETRY3D             = 0x0A, // CMilMeshGeometry3DDuce
    TYPE_GEOMETRY2D                 = 0x0B, // abstract CMilGeometry2DDuce: base of 0x0C, 0x0D
    TYPE_MESHGEOMETRY2D             = 0x0C, // CMilMeshGeometry2DDuce
    TYPE_GEOMETRY2DGROUP            = 0x0D, // CMilGeometry2DGroupDuce
    TYPE_TRANSFORM3D                = 0x0E, // abstract: base of 0x10 (guess: name)
    TYPE_MATRIXTRANSFORM3D          = 0x10, // CMilMatrixTransform3DDuce
    TYPE_GLYPHCACHE                 = 0x11, // CMilSlaveGlyphCache
    TYPE_VISUAL                     = 0x12, // CMilVisual; CWindowNode is also a visual
    TYPE_WINDOWNODE                 = 0x13, // CWindowNode
    TYPE_GLYPHRUN                   = 0x14, // CGlyphRunResource; created by op 84, not by op 10
    TYPE_RENDERDATA                 = 0x15, // CMilSlaveRenderData
    TYPE_DRAWINGCONTEXT             = 0x16, // CDrawingContext::IsOfType; not creatable
    TYPE_RENDERTARGET               = 0x17, // abstract CRenderTarget: base of 0x18..0x1B, 0x23
    TYPE_HWNDRENDERTARGET           = 0x18, // CSlaveHWndRenderTarget
    TYPE_DESKTOPRENDERTARGET        = 0x19, // CSlaveHWndRenderTarget (the desktop target udwm creates)
    TYPE_WINDOWRENDERTARGET         = 0x1A, // CWindowRenderTarget
    TYPE_WINDOWRENDERTARGET_1B      = 0x1B, // CWindowRenderTarget as well (guess: name; no client seen creating it)
    TYPE_DOUBLERESOURCE             = 0x1C, // TMilSlaveValue<double, MILCMD_DOUBLERESOURCE, 28>
    TYPE_COLORRESOURCE              = 0x1D, // TMilSlaveValue<_D3DCOLORVALUE, MILCMD_COLORRESOURCE, 29>
    TYPE_POINTRESOURCE              = 0x1E, // TMilSlaveValue<MilPoint2D, MILCMD_POINTRESOURCE, 30>
    TYPE_RECTRESOURCE               = 0x1F, // TMilSlaveValue<MilPointAndSizeD, MILCMD_RECTRESOURCE, 31>
    TYPE_SIZERESOURCE               = 0x20, // TMilSlaveValue<MilSizeD, MILCMD_SIZERESOURCE, 32>
    TYPE_MATRIXRESOURCE             = 0x21, // TMilSlaveValue<_MilMatrix3x2D, MILCMD_MATRIXRESOURCE, 33>
    TYPE_COLORTRANSFORMRESOURCE     = 0x22, // TMilSlaveValue<MilColorTransform, MILCMD_COLORTRANSFORMRESOURCE, 34>
    TYPE_OFFSCREENRENDERTARGET      = 0x23, // CSlaveOffScreenRenderTarget
    TYPE_IMAGESOURCE                = 0x24, // abstract CMilImageSource: base of 0x25, 0x36..0x39
    TYPE_CACHEDVISUALIMAGE          = 0x25, // CMilCachedVisualImageDuce
    TYPE_TRANSFORM                  = 0x26, // abstract CMilTransformDuce: base of 0x27..0x2A
    TYPE_TRANSFORMGROUP             = 0x27, // CMilTransformGroupDuce
    TYPE_TRANSLATETRANSFORM         = 0x28, // CMilTranslateTransformDuce
    TYPE_SCALETRANSFORM             = 0x29, // CMilScaleTransformDuce
    TYPE_MATRIXTRANSFORM            = 0x2A, // CMilMatrixTransformDuce (2D, 3x2)
    TYPE_GEOMETRY                   = 0x2B, // abstract CMilGeometryDuce: base of 0x2C..0x2E
    TYPE_RECTANGLEGEOMETRY          = 0x2C, // CMilRectangleGeometryDuce
    TYPE_COMBINEDGEOMETRY           = 0x2D, // CMilCombinedGeometryDuce
    TYPE_PATHGEOMETRY               = 0x2E, // CMilPathGeometryDuce
    TYPE_BRUSH                      = 0x2F, // abstract CMilBrushDuce: base of 0x30..0x34
    TYPE_SOLIDCOLORBRUSH            = 0x30, // CMilSolidColorBrushDuce
    TYPE_GRADIENTBRUSH              = 0x31, // abstract: base of 0x32 (guess: name)
    TYPE_LINEARGRADIENTBRUSH        = 0x32, // CMilLinearGradientBrushDuce
    TYPE_TILEBRUSH                  = 0x33, // abstract CMilTileBrushDuce: base of 0x34
    TYPE_IMAGEBRUSH                 = 0x34, // CMilImageBrushDuce
    TYPE_VISUALGROUP                = 0x35, // CMilVisualGroupDuce
    TYPE_BITMAPSOURCE               = 0x36, // CMilSlaveBitmap; base of 0x37..0x39
    TYPE_FLIPCHAIN                  = 0x37, // CFlipChain
    TYPE_GDISPRITEBITMAP            = 0x38, // CMilGdiSpriteBitmap
    TYPE_DXFLIPMODELSURFACE         = 0x39, // CDxFlipModelSurface
};

// The first DWORD of every command. 0, 104..121 and 142 and above are not handled.
enum MILCMD
{
    MilCmdTransportSyncFlush                        = 1,
    MilCmdTransportDestroyResourcesOnChannel        = 2,
    MilCmdTransportRoundTripRequest                 = 3,
    MilCmdTransportAsyncFlush                       = 4,
    MilCmdPartitionRegisterForNotifications         = 5,
    MilCmdPartitionSetCurrentMmTask                 = 6,
    MilCmdPartitionSetMemoryPriority                = 7,
    MilCmdPartitionSetTuningScheme                  = 8,
    MilCmdChannelRequestTier                        = 9,
    MilCmdChannelCreateResource                     = 10,
    MilCmdChannelDeleteResource                     = 11,
    MilCmdChannelDuplicateHandle                    = 12,
    MilCmdBitmapSource                              = 13,
    MilCmdBitmapPixels                              = 14,
    MilCmdBitmapCompressedPixels                    = 15,
    MilCmdBitmapCompressedSource                    = 16,
    MilCmdBitmapSection                             = 17,
    MilCmdDoubleResource                            = 18,
    MilCmdColorResource                             = 19,
    MilCmdPointResource                             = 20,
    MilCmdRectResource                              = 21,
    MilCmdSizeResource                              = 22,
    MilCmdMatrixResource                            = 23,
    MilCmdColorTransformResource                    = 24,
    MilCmdRenderData                                = 25,
    MilCmdTileBrushSetSourceModifications           = 26,
    MilCmdTargetSetFlags                            = 27,   // name of the folded body (returns E_UNEXPECTED); visual handle
    MilCmdVisualSetOffset                           = 28,
    MilCmdVisualSetTransform                        = 29,
    MilCmdVisualSetClip                             = 30,
    MilCmdVisualSetAlpha                            = 31,
    MilCmdVisualSetRenderOptions                    = 32,
    MilCmdVisualSetContent                          = 33,
    MilCmdVisualRemoveAllChildren                   = 34,
    MilCmdVisualRemoveChild                         = 35,
    MilCmdVisualInsertChildAt                       = 36,
    MilCmdVisualSetColorTransform                   = 37,
    MilCmdVisualAddRenderParameter                  = 38,
    MilCmdVisualRemoveRenderParameter               = 39,
    MilCmdVisualSetContextualizedOpacity            = 40,
    MilCmdVisualSetColorTransformRoot               = 41,
    MilCmdVisualSetRenderForCapture                 = 42,
    MilCmdWindowNodeCreate                          = 43,
    MilCmdWindowNodeDetach                          = 44,
    MilCmdWindowNodeFlushDxUpdates                  = 45,
    MilCmdWindowNodeSetBounds                       = 46,
    MilCmdWindowNodeAddDirtyRegion                  = 47,
    MilCmdWindowNodeUpdateSpriteHandle              = 48,
    MilCmdWindowNodeNotifyDxUpdate                  = 49,
    MilCmdWindowNodeSetSpriteImage                  = 50,
    MilCmdWindowNodeSetDxImage                      = 51,
    MilCmdWindowNodeSetLogicalSurfaceImage          = 52,
    MilCmdWindowNodeSetSpriteClip                   = 53,
    MilCmdWindowNodeSetDxClip                       = 54,
    MilCmdWindowNodeSetSourceModifications          = 55,
    MilCmdWindowNodeSetAlphaMargins                 = 56,
    MilCmdWindowNodeSetComposeOnce                  = 57,
    MilCmdWindowNodeCopyCompositorOwnedResources    = 58,
    MilCmdWindowNodeSetMaximizedClipMargins         = 59,
    MilCmdWindowNodeNotifyVisRgnUpdate              = 60,
    MilCmdWindowNodeSetDxAlpha                      = 61,
    MilCmdWindowNodeSetDxFlipModelSurface           = 62,
    MilCmdWindowNodeProtectContent                  = 63,
    MilCmdWindowNodeNotifyDxImmediateUpdate         = 64,
    MilCmdVisualGroup                               = 65,
    MilCmdHwndTargetCreate                          = 66,
    MilCmdTargetUpdateWindowSettings                = 67,
    MilCmdHwndTargetRecreateDisplaySet              = 68,
    MilCmdTargetSetRoot                             = 69,
    MilCmdTargetSetClearColor                       = 70,
    MilCmdTargetInvalidate                          = 71,
    MilCmdTargetOp72                                = 72,   // (guess: name) render-target vtable +0x78, a no-op in SP1
    MilCmdTargetCaptureBits                         = 73,
    MilCmdMetaBitmapRenderTargetCaptureBits         = 74,
    MilCmdMetaBitmapRenderTargetCreate              = 75,
    MilCmdMetaBitmapRenderTargetSetTransform        = 76,
    MilCmdMetaBitmapRenderTargetSetColorTransform   = 77,
    MilCmdMetaBitmapRenderTarget                    = 78,
    MilCmdPartitionVariablePayload                  = 79,
    MilCmdMetaBitmapRenderTargetSetFilterList       = 80,
    MilCmdGlyphCacheOp81                            = 81,   // (guess: name) glyph-cache handle, folded `return S_OK`
    MilCmdGlyphCacheAddBitmaps                      = 82,
    MilCmdGlyphCacheRemoveBitmaps                   = 83,
    MilCmdGlyphRunCreate                            = 84,
    MilCmdGlyphRunAddRealization                    = 85,
    MilCmdGlyphRunRemoveRealization                 = 86,
    MilCmdGdiSpriteBitmap                           = 87,
    MilCmdGdiSpriteBitmapUpdateMargins              = 88,
    MilCmdGdiSpriteBitmapUpdateSurface              = 89,
    MilCmdGdiSpriteBitmapUnmapSection               = 90,
    MilCmdGdiSpriteBitmapNotifyDirty                = 91,
    MilCmdFlipChainCreate                           = 92,
    MilCmdFlipChainInitializeSharedDataObjects      = 93,
    MilCmdFlipChainRequestSharedHandle              = 94,
    MilCmdFlipChainUpdateMargins                    = 95,
    MilCmdFlipChainSetPresentParameters             = 96,
    MilCmdFlipChainGetCompositionTimingInfo         = 97,
    MilCmdFlipChainModifyFrameDuration              = 98,
    MilCmdFlipChainResetSourceFrameCounters         = 99,
    MilCmdDxFlipModelSurface                        = 100,
    MilCmdSpriteNotifyDirty                         = 101,
    MilCmdMeshGeometry2DSetConstantOpacity          = 102,
    MilCmdCachedVisualImageFreeze                   = 103,
    MilCmdScene3D                                   = 122,
    MilCmdMatrixCamera                              = 123,
    MilCmdModel3DGroup                              = 124,
    MilCmdAmbientLight                              = 125,
    MilCmdGeometryModel3D                           = 126,
    MilCmdMeshGeometry3D                            = 127,
    MilCmdMeshGeometry2D                            = 128,
    MilCmdGeometry2DGroup                           = 129,
    MilCmdMatrixTransform3D                         = 130,
    MilCmdCachedVisualImage                         = 131,
    MilCmdTransformGroup                            = 132,
    MilCmdTranslateTransform                        = 133,
    MilCmdScaleTransform                            = 134,
    MilCmdMatrixTransform                           = 135,
    MilCmdRectangleGeometry                         = 136,
    MilCmdCombinedGeometry                          = 137,
    MilCmdPathGeometry                              = 138,
    MilCmdSolidColorBrush                           = 139,
    MilCmdLinearGradientBrush                       = 140,
    MilCmdImageBrush                                = 141,

    // PORT10: OpenDWM's own commands that dwmredir sends (dwmcore's milcore.h has them all): a window's DirectComposition
    // hwnd targets (docs/dcomp-plan.md §5.4 item 2, D2f).
    MilCmdWindowNodeAttachDCompTarget               = 0x4F0F,
    MilCmdWindowNodeDetachDCompTarget               = 0x4F10,
    MilCmdWindowNodeSetDCompTargetClip              = 0x4F11,   // a target's clip, the client area's visible region (D2g)
    // A FlipEx swap chain's composition surface as the window's content (docs/win10-plan.md §4).
    MilCmdWindowNodeSetCompositionSurface           = 0x4F44,
    // The desktop's next frame in full, for our dwmapi's #143 DwmpEnableDDASupport (protocol 1.5).
    MilCmdPartitionForceRender                      = 0x4F50,
};

// A channel of type Remote is a cross-machine channel (DuceHelper::IsCrossMachineChannel).
namespace MilMarshalType
{
    enum Enum
    {
        SameThread  = 1,    // (guess: names) in-process, same thread
        CrossThread = 2,    // in-process, the client's thread and the partition thread (CMilCrossThreadTransport)
        Remote      = 4,    // CMilTsTransport (the WTS "dwmprox" channel); 3 is never seen
    };
}

// The MILCMD_VISUAL_SETRENDEROPTIONS field that flag 0x20 selects.
namespace MilCompositingMode
{
    enum Enum
    {
        SourceOver = 0,
        SourceCopy = 1,
        SourceAdd = 2,
        SourceAlphaMultiply = 3,
        SourceInverseAlphaMultiply = 4,
        SourceUnder = 5,
        SourceOverNonPremultiplied = 6,
        SourceInverseAlphaOverNonPremultiplied = 7,
        DestInvert = 8,
        DCompDestinationInvert = 9,     // dwmcore's own (its milcore.h): INV_DEST_COLOR, INV_SRC_ALPHA
    };
}

// The window node's caching mode, MILCMD_WINDOWNODE_CREATE +0x18: 1 uses a cached visual image.
namespace MilWindowTargetCachingMode
{
    enum Enum
    {
        None = 0,           // (guess: names)
        Cached = 1,
    };
}

// The tuning schemes (dwmcore's CTuningParameters).
enum TUNING_SCHEME
{
    TUNING_SCHEME_DEFAULT = 0,
    TUNING_SCHEME_MOVESIZE = 1,
    TUNING_SCHEME_VIDEO = 2,
};

// What a surface is shared for. dwmcore reads 8 as "on that monitor" (MILCMD_FLIPCHAIN_REQUESTSHAREDHANDLE). The bits are
// named with their users in layer 7.
namespace SharedDisplaySurface
{
    enum FlagsEnum
    {
    };
}

// A flags enum in a one-DWORD struct: passed by value in a register, like the int it wraps.
template <typename TEnum>
struct TMILFlagsEnum
{
    UINT flags;
};
typedef TMILFlagsEnum<SharedDisplaySurface::FlagsEnum> SharedDisplaySurfaceFlags;

// The path geometry wire format, the payload of MILCMD_PATHGEOMETRY (dwmcore: docs/PathGeometryData.md, PathFigureData.md).
namespace MilPathGeometryFlags
{
    enum Enum
    {
        HasCurves = 0x1,
        BoundsValid = 0x2,
        HasGaps = 0x4,
        HasHollows = 0x8,
        IsRegionData = 0x10,
    };
}

namespace MilPathFigureFlags
{
    enum Enum
    {
        HasGaps = 0x1,
        HasCurves = 0x2,
        IsClosed = 0x4,
        IsFillable = 0x8,
        IsRectangleData = 0x10,
    };
}

namespace MilSegmentType
{
    enum Enum
    {
        Line = 1,
        PolyLine = 5,       // the only two kinds dwmcore reads
    };
}

struct MilPathGeometry
{
    UINT Size;              // +0x00
    UINT Flags;             // +0x04 MilPathGeometryFlags
    double Bounds[4];       // +0x08 left, top, right, bottom (valid with BoundsValid)
    UINT FigureCount;       // +0x28
    UINT ForcePacking;      // +0x2C
    // +0x30 the figures
};
static_assert(sizeof(MilPathGeometry) == 0x30, "MilPathGeometry");

struct MilPathFigure
{
    UINT BackSize;          // +0x00 the previous figure's size
    UINT Flags;             // +0x04 MilPathFigureFlags
    UINT Count;             // +0x08 segments
    UINT Size;              // +0x0C this figure's size in bytes
    MilPoint2D StartPoint;  // +0x10
    UINT OffsetToLastSegment;   // +0x20
    UINT ForcePacking;      // +0x24
    // +0x28 the segments
};
static_assert(sizeof(MilPathFigure) == 0x28, "MilPathFigure");

struct MilSegment
{
    UINT Type;              // +0x00 MilSegmentType
    UINT Flags;             // +0x04 0x4: gap, 0x8: smooth join
    UINT BackSize;          // +0x08 the previous segment's size
    UINT Count;             // +0x0C PolyLine: the points (Line: unused)
    // +0x10 the points (MilPoint2D)
};
static_assert(sizeof(MilSegment) == 0x10, "MilSegment");

// The reply of MilChannel_SendSyncCommand and the back channel.
namespace MilMessageClass
{
    enum Enum
    {
        Invalid                 = 0,    // control: connection lost
        SyncFlushReply          = 1,    // sync/async flush complete, HRESULT at +8
        CaptureBitsReply        = 2,    // TARGET_CAPTUREBITS reply: a file mapping (or inline data over TS)
        VersionReply            = 3,    // control: count at +8, the accepted versions as data
        TierChange              = 4,
        RenderStatusChange      = 5,    // {old, new}
        PartitionIsZombie       = 6,    // batch refused / render-thread failure, HRESULT at +8
        CompositionExceeded     = 7,
        RoundTripReply          = 8,    // CCrossThreadComposition::ProcessRoundTripRequest / Reset: the round-trip id at +8
        AsyncFlushReply         = 13,   // CPresentHistory::AsyncFlushCompletion: {flush id, HRESULT}
        ConnectionLost          = 11,   // control
        MemoryUsage             = 12,   // CCrossThreadComposition::ProcessMemoryUsage (guess: name)
        RenderStatus            = 14,
        HostEvent15             = 15,   // MilConnectionManager_NotifyHostEvent stores its value at +8
        DataReply               = 16,   // size at +12, data pointer at +16
        SyncReply               = 17,   // the reply of MilChannel_SendSyncCommand
    };
}

#pragma pack(push, 4)
struct MIL_MESSAGE
{
    MilMessageClass::Enum type;     // +0x00
    UINT reserved;                  // +0x04
    union
    {
        // SyncFlushReply, PartitionIsZombie, DataReply, SyncReply.
        struct
        {
            HRESULT hr;             // +0x08
            UINT cbData;            // +0x0C
            const void *pvData;     // +0x10 DataReply / SyncReply: the data (inline at +60 inside a notification packet)
        } reply;
        // VersionReply: the count of the accepted versions that follow as data (PostVersionReplyNotification writes
        // 1 or 0 here, with MIL_SDK_VERSION as the only data).
        struct
        {
            UINT cVersions;         // +0x08
        } versionReply;
        // CaptureBitsReply: the pixels in a file mapping (same process) or inline (TS, CConnectionContext and
        // CMilTsTransport translate between the two).
        struct
        {
            HANDLE hSection;        // +0x08
            UINT cbSection;         // +0x10
            UINT uParam;            // +0x14 (copied through)
            HRESULT hr;             // +0x18
        } captureBits;
        // AsyncFlushReply.
        struct
        {
            UINT flushId;           // +0x08
            HRESULT hr;             // +0x0C
        } asyncFlushReply;
        // TierChange (CComposition::NotifyTierChange, Channel_RequestTier).
        struct
        {
            UINT fRequested;        // +0x08 the request's flag (0 from NotifyTierChange)
            ULONG tier;             // +0x0C
            DWORD caps[9];          // +0x10 MilGraphicsAccelerationCaps
            DWORD videoMemoryBandwidth;     // +0x34 WinSAT
            DWORD videoMemorySize;          // +0x38 WinSAT
        } tierChange;
        // RenderStatusChange (CComposition::ProcessRenderingStatus): the RENDERING_STATUS values.
        struct
        {
            int oldStatus;          // +0x08
            int newStatus;          // +0x0C
        } renderStatusChange;
        // RoundTripReply.
        struct
        {
            UINT requestId;         // +0x08
        } roundTripReply;
        // MemoryUsage: the DWM's share of the physical memory, in percent, and the physical memory.
        struct
        {
            UINT percent;           // +0x08
            UINT64 cbTotal;         // +0x0C
        } memoryUsage;
        // HostEvent15: the value at +0x08.
        BYTE data[52];
    };
};
#pragma pack(pop)
static_assert(sizeof(MIL_MESSAGE) == 60, "MIL_MESSAGE");
static_assert(offsetof(MIL_MESSAGE, reply.cbData) == 0x0C, "MIL_MESSAGE");
static_assert(offsetof(MIL_MESSAGE, reply.pvData) == 0x10, "MIL_MESSAGE");
static_assert(offsetof(MIL_MESSAGE, captureBits.hr) == 0x18, "MIL_MESSAGE");
static_assert(offsetof(MIL_MESSAGE, memoryUsage.cbTotal) == 0x0C, "MIL_MESSAGE");

// The commands are packed to 4, as the client's are: several have a QWORD after an odd number of DWORDs.
#pragma pack(push, 4)

struct MILCMD_TRANSPORT_ASYNCFLUSH
{
    UINT type;                  // MilCmdTransportAsyncFlush
    UINT flushId;               // +0x04 echoed in the AsyncFlushReply
    UINT tokenId;               // +0x08 the DX updates the flush waits for (guess: name)
};
static_assert(sizeof(MILCMD_TRANSPORT_ASYNCFLUSH) == 12, "MILCMD_TRANSPORT_ASYNCFLUSH");

struct MILCMD_PARTITION_REGISTERFORNOTIFICATIONS
{
    UINT type;                  // MilCmdPartitionRegisterForNotifications
    BOOL fRegister;             // +0x04
};
static_assert(sizeof(MILCMD_PARTITION_REGISTERFORNOTIFICATIONS) == 8, "MILCMD_PARTITION_REGISTERFORNOTIFICATIONS");

struct MILCMD_PARTITION_SETCURRENTMMTASK
{
    UINT type;                  // MilCmdPartitionSetCurrentMmTask
    BYTE task[144];             // +0x04 DWM_MMTASK
};
static_assert(sizeof(MILCMD_PARTITION_SETCURRENTMMTASK) == 148, "MILCMD_PARTITION_SETCURRENTMMTASK");

struct MILCMD_PARTITION_SETMEMORYPRIORITY
{
    UINT type;                  // MilCmdPartitionSetMemoryPriority
    BOOL fHigh;                 // +0x04 (guess: name)
};
static_assert(sizeof(MILCMD_PARTITION_SETMEMORYPRIORITY) == 8, "MILCMD_PARTITION_SETMEMORYPRIORITY");

struct MILCMD_PARTITION_SETTUNINGSCHEME
{
    UINT type;                  // MilCmdPartitionSetTuningScheme
    int scheme;                 // +0x04 TUNING_SCHEME; below 3 asks the scheduler to change
    UINT fEnable;               // +0x08 the scheme is wanted (nonzero) or no longer wanted
};
static_assert(sizeof(MILCMD_PARTITION_SETTUNINGSCHEME) == 12, "MILCMD_PARTITION_SETTUNINGSCHEME");

// PORT10: OpenDWM's PARTITION_FORCERENDER (dwmcore's milcore.h): the desktop's next frame in full.
struct MILCMD_PARTITION_FORCERENDER
{
    UINT type;                  // MilCmdPartitionForceRender
};
static_assert(sizeof(MILCMD_PARTITION_FORCERENDER) == 4, "MILCMD_PARTITION_FORCERENDER");

struct MILCMD_TRANSLATETRANSFORM
{
    UINT type;                  // MilCmdTranslateTransform
    HMIL_RESOURCE handle;
    double x;                   // +0x08
    double y;                   // +0x10
    HMIL_RESOURCE hXAnimations; // +0x18
    HMIL_RESOURCE hYAnimations; // +0x1C
};
static_assert(sizeof(MILCMD_TRANSLATETRANSFORM) == 32, "MILCMD_TRANSLATETRANSFORM");

struct MILCMD_PATHGEOMETRY
{
    UINT type;                  // MilCmdPathGeometry
    HMIL_RESOURCE handle;
    UINT fillRule;              // +0x08 MilFillMode
    UINT cbPathData;            // +0x0C
};
static_assert(sizeof(MILCMD_PATHGEOMETRY) == 16, "MILCMD_PATHGEOMETRY");

struct MILCMD_VISUAL_HANDLE
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT value;                 // +0x08 a handle, an index, a type or a BOOL
};
static_assert(sizeof(MILCMD_VISUAL_HANDLE) == 12, "MILCMD_VISUAL_HANDLE");

struct MILCMD_VISUAL_SETRENDEROPTIONS
{
    UINT type;                  // MilCmdVisualSetRenderOptions
    HMIL_RESOURCE handle;
    UINT flags;                 // +0x08 7 bits
    UINT interpolationMode;     // +0x0C 3 bits, MilBitmapInterpolationMode
    UINT compositingMode;       // +0x10 4 bits, MilCompositingMode, with flag 0x20
    UINT prefilterOverride;     // +0x14 2 bits
    UINT reserved18;            // +0x18 not read
};
static_assert(sizeof(MILCMD_VISUAL_SETRENDEROPTIONS) == 28, "MILCMD_VISUAL_SETRENDEROPTIONS");

// PORT10: OpenDWM's extended form (dwmcore's milcore.h), sent for a child window's node (docs/dcomp-plan.md D2h).
struct MILCMD_VISUAL_SETOFFSET
{
    UINT type;                  // MilCmdVisualSetOffset
    HMIL_RESOURCE handle;
    double offsetX;             // +0x08
    double offsetY;             // +0x10
    double offsetZ;             // +0x18 OpenDWM
};
static_assert(sizeof(MILCMD_VISUAL_SETOFFSET) == 32, "MILCMD_VISUAL_SETOFFSET");

// PORT10: a layered child window's node (docs/dpi-plan.md step 5).
struct MILCMD_VISUAL_SETALPHA
{
    UINT type;                  // MilCmdVisualSetAlpha
    HMIL_RESOURCE handle;
    double alpha;               // +0x08
};
static_assert(sizeof(MILCMD_VISUAL_SETALPHA) == 16, "MILCMD_VISUAL_SETALPHA");

struct MILCMD_MATRIXTRANSFORM
{
    UINT type;                  // MilCmdMatrixTransform
    HMIL_RESOURCE handle;
    double m11, m12, m21, m22, dx, dy;  // +0x08
    HMIL_RESOURCE hMatrixAnimations;    // +0x38
};
static_assert(sizeof(MILCMD_MATRIXTRANSFORM) == 60, "MILCMD_MATRIXTRANSFORM");

struct MILCMD_VISUAL_INSERTCHILDAT
{
    UINT type;                  // MilCmdVisualInsertChildAt
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hChild;       // +0x08
    UINT index;                 // +0x0C
};
static_assert(sizeof(MILCMD_VISUAL_INSERTCHILDAT) == 16, "MILCMD_VISUAL_INSERTCHILDAT");

struct MILCMD_HWNDTARGET_RECREATEDISPLAYSET
{
    UINT type;                  // MilCmdHwndTargetRecreateDisplaySet
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_HWNDTARGET_RECREATEDISPLAYSET) == 8, "MILCMD_HWNDTARGET_RECREATEDISPLAYSET");

struct MILCMD_TARGET_CAPTUREBITS
{
    UINT type;                  // MilCmdTargetCaptureBits
    HMIL_RESOURCE handle;
    MilPointAndSizeL rect;      // +0x08
    UINT format;                // +0x18 DXGI_FORMAT
    UINT64 hSection;            // +0x1C
};
static_assert(sizeof(MILCMD_TARGET_CAPTUREBITS) == 36, "MILCMD_TARGET_CAPTUREBITS");

struct MILCMD_WINDOWNODE_CREATE
{
    UINT type;                  // MilCmdWindowNodeCreate
    HMIL_RESOURCE handle;
    UINT64 hSprite;             // +0x08
    UINT64 hHost;               // +0x10 the window; 1 for the hosting node
    UINT flags;                 // +0x18 1: uses a cached visual image
};
static_assert(sizeof(MILCMD_WINDOWNODE_CREATE) == 28, "MILCMD_WINDOWNODE_CREATE");

struct MILCMD_WINDOWNODE_DETACH
{
    UINT type;
    HMIL_RESOURCE handle;
};

struct MILCMD_WINDOWNODE_FLUSHDXUPDATES
{
    UINT type;
    HMIL_RESOURCE handle;
};

struct MILCMD_WINDOWNODE_SETBOUNDS
{
    UINT type;
    HMIL_RESOURCE handle;
    RECT rcWindow;              // +0x08
    RECT rcClient;              // +0x18
    RECT rcContent;             // +0x28
};
static_assert(sizeof(MILCMD_WINDOWNODE_SETBOUNDS) == 56, "MILCMD_WINDOWNODE_SETBOUNDS");

struct MILCMD_WINDOWNODE_UPDATESPRITEHANDLE
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT64 hSprite;             // +0x08
};
static_assert(sizeof(MILCMD_WINDOWNODE_UPDATESPRITEHANDLE) == 16, "MILCMD_WINDOWNODE_UPDATESPRITEHANDLE");

struct MILCMD_WINDOWNODE_NOTIFYDXUPDATE
{
    UINT type;
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hFlipChain;   // +0x08
    UINT64 hSurface;            // +0x0C
    LUID luidAdapter;           // +0x14
    ULARGE_INTEGER token;       // +0x1C LowPart: the present, HighPart: the flip chain's token id
    UINT flags;                 // +0x24 SharedDisplaySurface
    RECT rcDirty;               // +0x28
    UINT bufferState;           // +0x38 (guess: name) passed to CFlipChain::UpdatePending
    UINT processToken;          // +0x3C what an async flush matches (ProcessTokenMatchPolicy)
};
static_assert(offsetof(MILCMD_WINDOWNODE_NOTIFYDXUPDATE, rcDirty) == 0x28, "MILCMD_WINDOWNODE_NOTIFYDXUPDATE");
static_assert(sizeof(MILCMD_WINDOWNODE_NOTIFYDXUPDATE) == 64, "MILCMD_WINDOWNODE_NOTIFYDXUPDATE");

struct MILCMD_WINDOWNODE_SETSPRITEIMAGE
{
    UINT type;
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hSprite;      // +0x08
};

struct MILCMD_WINDOWNODE_SETDXIMAGE
{
    UINT type;
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hFlipChain;   // +0x08
};

struct MILCMD_WINDOWNODE_SETLOGICALSURFACEIMAGE
{
    UINT type;
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hSprite;      // +0x08
};

struct MILCMD_WINDOWNODE_SETSPRITECLIP
{
    UINT type;
    HMIL_RESOURCE handle;
    BOOL fUpdateFromWindow;     // +0x08 the clip follows the window's region (NotifyDirtyClip)
    HMIL_RESOURCE hClip;        // +0x0C a path geometry
};
static_assert(sizeof(MILCMD_WINDOWNODE_SETSPRITECLIP) == 16, "MILCMD_WINDOWNODE_SETSPRITECLIP");

struct MILCMD_WINDOWNODE_SETDXCLIP
{
    UINT type;
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hClip;        // +0x08
};

struct MILCMD_WINDOWNODE_SETALPHAMARGINS
{
    UINT type;
    HMIL_RESOURCE handle;
    MARGINS margins;            // +0x08
};
static_assert(sizeof(MILCMD_WINDOWNODE_SETALPHAMARGINS) == 24, "MILCMD_WINDOWNODE_SETALPHAMARGINS");

struct MILCMD_WINDOWNODE_SETCOMPOSEONCE
{
    UINT type;
    HMIL_RESOURCE handle;
    BOOL fComposeOnce;          // +0x08
};

struct MILCMD_WINDOWNODE_COPYCOMPOSITOROWNEDRESOURCES
{
    UINT type;
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hSource;      // +0x08 a window node
};

struct MILCMD_WINDOWNODE_NOTIFYVISRGNUPDATE
{
    UINT type;
    HMIL_RESOURCE handle;
};

struct MILCMD_WINDOWNODE_SETDXALPHA
{
    UINT type;
    HMIL_RESOURCE handle;
    BOOL fAlpha;                // +0x08
};

struct MILCMD_WINDOWNODE_SETDXFLIPMODELSURFACE
{
    UINT type;
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hSurface;     // +0x08
};

struct MILCMD_WINDOWNODE_PROTECTCONTENT
{
    UINT type;
    HMIL_RESOURCE handle;
    BOOL fProtect;              // +0x08
};

struct MILCMD_WINDOWNODE_NOTIFYDXIMMEDIATEUPDATE
{
    UINT type;
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hFlipChain;   // +0x08
    UINT64 hSurface;            // +0x0C
    LUID luidAdapter;           // +0x14
    ULARGE_INTEGER token;       // +0x1C
    UINT flags;                 // +0x24 0x20: validate the content, 0x40: no accumulation context
    RECT rcDirty;               // +0x28
    UINT processToken;          // +0x38
};
static_assert(offsetof(MILCMD_WINDOWNODE_NOTIFYDXIMMEDIATEUPDATE, rcDirty) == 0x28, "NOTIFYDXIMMEDIATEUPDATE");
static_assert(sizeof(MILCMD_WINDOWNODE_NOTIFYDXIMMEDIATEUPDATE) == 60, "NOTIFYDXIMMEDIATEUPDATE");

struct MILCMD_GDISPRITEBITMAP
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT64 hSection;            // +0x08 0: the surface has no section yet
    UINT64 hSurface;            // +0x10
};
static_assert(sizeof(MILCMD_GDISPRITEBITMAP) == 24, "MILCMD_GDISPRITEBITMAP");

struct MILCMD_GDISPRITEBITMAP_UPDATEMARGINS
{
    UINT type;
    HMIL_RESOURCE handle;
    MARGINS margins;            // +0x08
};

struct MILCMD_GDISPRITEBITMAP_UPDATESURFACE
{
    UINT type;
    HMIL_RESOURCE handle;
    DXGI_FORMAT format;         // +0x08
};

struct MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT flags;                 // +0x08 1: dirty region, 2: visible region, 4: replace
    UINT64 id;                  // +0x0C
};
static_assert(sizeof(MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY) == 20, "MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY");

struct MILCMD_FLIPCHAIN_CREATE
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT width;                 // +0x08
    UINT height;                // +0x0C
    DXGI_FORMAT format;         // +0x10
};
static_assert(sizeof(MILCMD_FLIPCHAIN_CREATE) == 20, "MILCMD_FLIPCHAIN_CREATE");

struct MILCMD_FLIPCHAIN_INITIALIZESHAREDDATAOBJECTS
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT reserved08;
    UINT flags;                 // +0x0C SharedDisplaySurface
    RECT rc;                    // +0x10
    void *pReader;              // +0x20 the client's row; the flip chain takes it over
    void *pCounters;            // +0x28 FLIPCHAIN_COUNTERS, written
    void **ppSharedReader;      // +0x30 out: a reader of the flip chain's row
    HRESULT *phr;               // +0x38 out
};
static_assert(sizeof(MILCMD_FLIPCHAIN_INITIALIZESHAREDDATAOBJECTS) == 64, "MILCMD_FLIPCHAIN_INITIALIZESHAREDDATAOBJECTS");

struct MILCMD_FLIPCHAIN_REQUESTSHAREDHANDLE
{
    UINT type;
    HMIL_RESOURCE handle;
    LUID luidAdapter;           // +0x08
    HMONITOR hMonitor;          // +0x10
    UINT flags;                 // +0x18 8: on that monitor
};
static_assert(sizeof(MILCMD_FLIPCHAIN_REQUESTSHAREDHANDLE) == 28, "MILCMD_FLIPCHAIN_REQUESTSHAREDHANDLE");

struct MILCMD_FLIPCHAIN_UPDATEMARGINS
{
    UINT type;
    HMIL_RESOURCE handle;
    MARGINS margins;            // +0x08
};

struct MILCMD_FLIPCHAIN_SETPRESENTPARAMETERS
{
    UINT type;
    HMIL_RESOURCE handle;
    BYTE parameters[40];        // +0x08 DWM_PRESENT_PARAMETERS
    UINT *pcBuffers;            // +0x30 out
    HRESULT *phr;               // +0x38 out
};
static_assert(sizeof(MILCMD_FLIPCHAIN_SETPRESENTPARAMETERS) == 64, "MILCMD_FLIPCHAIN_SETPRESENTPARAMETERS");

struct MILCMD_FLIPCHAIN_GETCOMPOSITIONTIMINGINFO
{
    UINT type;
    HMIL_RESOURCE handle;
    void **ppReader;            // +0x08 out: a reader of the timing row
    HRESULT *phr;               // +0x10 out
};
static_assert(sizeof(MILCMD_FLIPCHAIN_GETCOMPOSITIONTIMINGINFO) == 24, "MILCMD_FLIPCHAIN_GETCOMPOSITIONTIMINGINFO");

struct MILCMD_FLIPCHAIN_MODIFYFRAMEDURATION
{
    UINT type;
    HMIL_RESOURCE handle;
    BOOL fRelative;             // +0x08
    int duration;               // +0x0C
};
static_assert(sizeof(MILCMD_FLIPCHAIN_MODIFYFRAMEDURATION) == 16, "MILCMD_FLIPCHAIN_MODIFYFRAMEDURATION");

struct MILCMD_FLIPCHAIN_RESETSOURCEFRAMECOUNTERS
{
    UINT type;
    HMIL_RESOURCE handle;
};

struct MILCMD_DXFLIPMODELSURFACE
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT64 hSwapChain;          // +0x08
};
static_assert(sizeof(MILCMD_DXFLIPMODELSURFACE) == 16, "MILCMD_DXFLIPMODELSURFACE");

// Sent by CMilWindowContext itself. Followed by cRects RECTs.
struct MILCMD_WINDOWNODE_ADDDIRTYREGION
{
    UINT type;                  // MilCmdWindowNodeAddDirtyRegion
    HMIL_RESOURCE handle;
    UINT cRects;                // +0x08
};
static_assert(sizeof(MILCMD_WINDOWNODE_ADDDIRTYREGION) == 12, "MILCMD_WINDOWNODE_ADDDIRTYREGION");

// Sent by CMilWindowContext itself.
struct MILCMD_WINDOWNODE_SETSOURCEMODIFICATIONS
{
    UINT type;                  // MilCmdWindowNodeSetSourceModifications
    HMIL_RESOURCE handle;
    UINT flags;                 // +0x08 MilSourceModification: 2 colour key
    UINT colorKeyMin;           // +0x0C
    UINT colorKeyMax;           // +0x10
};
static_assert(sizeof(MILCMD_WINDOWNODE_SETSOURCEMODIFICATIONS) == 20, "MILCMD_WINDOWNODE_SETSOURCEMODIFICATIONS");

typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_SETTRANSFORM;    // hTransform
typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_REMOVECHILD;     // hChild

// PORT10: OpenDWM (dwmcore's CWindowNode::ProcessAttachDCompTarget): the target's system visual goes under the node.
// dwmcore closes the handle.
struct MILCMD_WINDOWNODE_ATTACHDCOMPTARGET
{
    UINT type;                  // MilCmdWindowNodeAttachDCompTarget
    HMIL_RESOURCE handle;       // the window node
    BOOL fTopmost;              // +0x08
    UINT64 hTarget;             // +0x0C
};
static_assert(sizeof(MILCMD_WINDOWNODE_ATTACHDCOMPTARGET) == 20, "MILCMD_WINDOWNODE_ATTACHDCOMPTARGET");

struct MILCMD_WINDOWNODE_DETACHDCOMPTARGET
{
    UINT type;                  // MilCmdWindowNodeDetachDCompTarget
    HMIL_RESOURCE handle;
    BOOL fTopmost;              // +0x08
};
static_assert(sizeof(MILCMD_WINDOWNODE_DETACHDCOMPTARGET) == 12, "MILCMD_WINDOWNODE_DETACHDCOMPTARGET");

// The clip of one of the node's targets (dwmcore's milcore.h): fClip 0, none; else an RGNDATA follows, the visible region
// of the window's client area in the target's space (the client area's origin).
struct MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP
{
    UINT type;                  // MilCmdWindowNodeSetDCompTargetClip
    HMIL_RESOURCE handle;       // the window node
    BOOL fTopmost;              // +0x08 the target: topmost, or bottom
    BOOL fClip;                 // +0x0C
};
static_assert(sizeof(MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP) == 16, "MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP");

// PORT10: OpenDWM (dwmcore's CWindowNode::ProcessSetCompositionSurface; 10240's WINDOWNODE_SETCOMPOSITIONSURFACE, the same
// 16 bytes): the window shows a FlipEx swap chain's composition surface. dwmcore closes the handle; 0 unbinds.
struct MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE
{
    UINT type;                  // MilCmdWindowNodeSetCompositionSurface
    HMIL_RESOURCE handle;       // the window node
    UINT64 hSurface;            // +0x08
};
static_assert(sizeof(MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE) == 16, "MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE");

#pragma pack(pop)

// The sizes dwmcore's copy leaves to its dispatcher, which checks each one (MilCommandSizes).
static_assert(sizeof(MILCMD_WINDOWNODE_DETACH) == 8, "MILCMD_WINDOWNODE_DETACH");
static_assert(sizeof(MILCMD_WINDOWNODE_FLUSHDXUPDATES) == 8, "MILCMD_WINDOWNODE_FLUSHDXUPDATES");
static_assert(sizeof(MILCMD_WINDOWNODE_SETSPRITEIMAGE) == 12, "MILCMD_WINDOWNODE_SETSPRITEIMAGE");
static_assert(sizeof(MILCMD_WINDOWNODE_SETDXIMAGE) == 12, "MILCMD_WINDOWNODE_SETDXIMAGE");
static_assert(sizeof(MILCMD_WINDOWNODE_SETLOGICALSURFACEIMAGE) == 12, "MILCMD_WINDOWNODE_SETLOGICALSURFACEIMAGE");
static_assert(sizeof(MILCMD_WINDOWNODE_SETDXCLIP) == 12, "MILCMD_WINDOWNODE_SETDXCLIP");
static_assert(sizeof(MILCMD_WINDOWNODE_SETCOMPOSEONCE) == 12, "MILCMD_WINDOWNODE_SETCOMPOSEONCE");
static_assert(sizeof(MILCMD_WINDOWNODE_COPYCOMPOSITOROWNEDRESOURCES) == 12, "MILCMD_WINDOWNODE_COPYCOMPOSITOROWNEDRESOURCES");
static_assert(sizeof(MILCMD_WINDOWNODE_NOTIFYVISRGNUPDATE) == 8, "MILCMD_WINDOWNODE_NOTIFYVISRGNUPDATE");
static_assert(sizeof(MILCMD_WINDOWNODE_SETDXALPHA) == 12, "MILCMD_WINDOWNODE_SETDXALPHA");
static_assert(sizeof(MILCMD_WINDOWNODE_SETDXFLIPMODELSURFACE) == 12, "MILCMD_WINDOWNODE_SETDXFLIPMODELSURFACE");
static_assert(sizeof(MILCMD_WINDOWNODE_PROTECTCONTENT) == 12, "MILCMD_WINDOWNODE_PROTECTCONTENT");
static_assert(sizeof(MILCMD_GDISPRITEBITMAP_UPDATEMARGINS) == 24, "MILCMD_GDISPRITEBITMAP_UPDATEMARGINS");
static_assert(sizeof(MILCMD_GDISPRITEBITMAP_UPDATESURFACE) == 12, "MILCMD_GDISPRITEBITMAP_UPDATESURFACE");
static_assert(sizeof(MILCMD_FLIPCHAIN_UPDATEMARGINS) == 24, "MILCMD_FLIPCHAIN_UPDATEMARGINS");
static_assert(sizeof(MILCMD_FLIPCHAIN_RESETSOURCEFRAMECOUNTERS) == 8, "MILCMD_FLIPCHAIN_RESETSOURCEFRAMECOUNTERS");
static_assert(sizeof(DWM_PRESENT_PARAMETERS) == 40, "DWM_PRESENT_PARAMETERS");
static_assert(offsetof(DWM_PRESENT_PARAMETERS, cBuffer) == 0x10, "DWM_PRESENT_PARAMETERS");
static_assert(offsetof(DWM_PRESENT_PARAMETERS, fUseSourceRate) == 0x14, "DWM_PRESENT_PARAMETERS");
static_assert(offsetof(DWM_PRESENT_PARAMETERS, cRefreshesPerFrame) == 0x20, "DWM_PRESENT_PARAMETERS");

// ../dwmcore/docs/_DWM_TIMING_INFO_EX.md: the timing row a flip chain publishes (and the vertical blank scheduler, for the global form).
// For a window, CDxSharedHandleManager::GetCompositionTimingInfo overwrites the three extended fields with the ring's counters, which
// is what the names here say; dwmcore names them for the scheduler's use. Packed, like DWM_TIMING_INFO.
#pragma pack(push, 1)
struct _DWM_TIMING_INFO_EX
{
    DWM_TIMING_INFO info;       // +0x000 cbSize is not set by dwmcore
    UINT64 uUpdateCount;        // +0x124 the ring's update count (SharedBufferDataDwm::token)
    UINT64 uLastToken;          // +0x12C the client's token of the last update
    UINT64 uCompleteToken;      // +0x134 the token the flip chain last completed
};
#pragma pack(pop)
static_assert(sizeof(DWM_TIMING_INFO) == 292, "DWM_TIMING_INFO");
static_assert(offsetof(DWM_TIMING_INFO, cRefreshNextPresented) == 0xEC, "DWM_TIMING_INFO");
static_assert(offsetof(DWM_TIMING_INFO, cBuffersEmpty) == 0x11C, "DWM_TIMING_INFO");
static_assert(sizeof(_DWM_TIMING_INFO_EX) == 316, "_DWM_TIMING_INFO_EX");

// docs/dwmredir.md section 2. These three fields are the only ones ever set.
struct MIL_TRANSPORT_PARAMETERS
{
    UINT type;              // +0x00 2 when remoting
    UINT reserved04[2];     // +0x04
    UINT uTransport;        // +0x0C StartupInfo+0x14
    UINT reserved10;        // +0x10
    UINT uOne;              // +0x14 always 1
    UINT reserved18[2];     // +0x18
};
static_assert(sizeof(MIL_TRANSPORT_PARAMETERS) == 32, "MIL_TRANSPORT_PARAMETERS");

// The dwmcore exports. The original's are C++ functions, whose names dwmcore exports undecorated (src/import/dwmcore.def).
extern "C"
{
    HRESULT MilChannel_AppendCommandData(MIL_CHANNEL__ *pChannel, void *pvData, UINT cbData);
    HRESULT MilChannel_CommitChannel(MIL_CHANNEL__ *pChannel);
    HRESULT MilChannel_SetReceiveBroadcastMessages(MIL_CHANNEL__ *pChannel, bool fReceive);
    HRESULT MilChannel_BeginCommand(MIL_CHANNEL__ *pChannel, void *pvCommand, UINT cbCommand, UINT cbExtra);
    HRESULT MilChannel_EndCommand(MIL_CHANNEL__ *pChannel);
    HRESULT MilChannel_GetMarshalType(MIL_CHANNEL__ *pChannel, MilMarshalType::Enum *pType);
    HRESULT MilChannel_SendSyncCommand(const void *pvCommand, UINT cbCommand, MIL_CHANNEL__ *pChannel, MIL_MESSAGE *pReply,
                                       UINT cbReply);
    HRESULT MilComposition_SyncFlush(MIL_CHANNEL__ *pChannel);
    HRESULT MilResource_CreateOrAddRefOnChannel(MIL_CHANNEL__ *pChannel, MIL_RESOURCE_TYPE type, HMIL_RESOURCE *phResource);
    HRESULT MilResource_ReleaseOnChannel(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hResource, int *pfDeleted);
    HRESULT MilResource_SendCommand(void *pvCommand, UINT cbCommand, MIL_CHANNEL__ *pChannel);
    HRESULT MilResource_DuplicateHandle(MIL_CHANNEL__ *pSource, HMIL_RESOURCE hSource, MIL_CHANNEL__ *pTarget, HMIL_RESOURCE *phTarget);

    HRESULT MilComposition_PeekNextMessage(MIL_CHANNEL__ *pChannel, MIL_MESSAGE *pMessage, SIZE_T cbMessage, BOOL *pfMessage);
    HRESULT MilComposition_WaitForNextMessage(MIL_CHANNEL__ *pChannel, DWORD cHandles, const HANDLE *phHandles, BOOL fWaitAll,
                                              DWORD dwTimeout, DWORD *pdwIndex);

    HRESULT MilConnection_CreateChannel(HMIL_CONNECTION__ *hConnection, MIL_CHANNEL__ *pParent, MIL_CHANNEL__ **ppChannel);
    HRESULT MilConnection_DestroyChannel(MIL_CHANNEL__ *pChannel);

    void MilCoreClientIsDwm();
    HRESULT MilVersionCheck(UINT uVersion);
    HRESULT MilCompositionEngine_InitializePartitionManager(int nPriority, HANDLE hEvent, int scheduleType);
    HRESULT MilCompositionEngine_DeinitializePartitionManager();
    void MilCompositionEngine_GetComposedEventId(UINT *pId);
    HRESULT MilCompositionEngine_GetFeedbackReader(void **ppReader);

    HRESULT MilTransport_CreateSurfaceManager(IMilRedirectedGDISurfaceManager **ppManager);
    HRESULT MilTransport_InitializeConnectionManager(IMilRedirectedGDISurfaceManager *pManager, HMIL_CONNECTIONMANAGER__ **phManager);
    HRESULT MilTransport_ShutDownConnectionManager(HMIL_CONNECTIONMANAGER__ *hManager);
    HRESULT MilTransport_Create(HMIL_CONNECTIONMANAGER__ *hManager, MIL_TRANSPORT_PARAMETERS *pParameters, SIZE_T cbParameters,
                                HMIL_CONNECTION__ **phConnection);
    HRESULT MilTransport_DisconnectTransport(HMIL_CONNECTION__ *hConnection);
    ULONG MilTransport_AddRef(HMIL_CONNECTION__ *hConnection);
    ULONG MilTransport_Release(HMIL_CONNECTION__ *hConnection);
}
