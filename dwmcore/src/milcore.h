#pragma once

// The MIL protocol shared by dwmcore and its clients (uDWM.dll, dwmredir.dll, dwm.exe): opcodes and command sizes,
// resource types, transport packets, MIL_MESSAGE, and the exported API (docs/dwmcore.md sections 4 and 5, Globals.md
// section 2). It started as Windows 7's, read from dwmcore's code (CComposition::ProcessCommandBatch, the IsOfType
// methods, CTransportCmdPacker, the export signatures in the PDB), and is OpenDWM's now: a contract between our modules
// only, with extended forms and OpenDWM's own commands (docs/dcomp-plan.md §5.4 item 5), marked where they differ.
// Names follow the PDB (MILCMD_* struct names, MIL_RESOURCE_TYPE, MIL_MESSAGE) and ../udwm/src/milcore.h where they
// agree; names not found in either are marked (guess).
//
// The command structs (MILCMD_*) are declared with their handlers (layer 5), when their layouts are read.

#include <windows.h>
#include <uxtheme.h>
#include <dxgiformat.h>
#include "dwmcore.h"

// ---------------------------------------------------------------------------------------------------------------------
// Version

// MilVersionCheck, MILCreateFactory, the transport version handshake (VersionAnnouncement, CheckVersionReply).
const UINT MIL_SDK_VERSION = 0x1042EA27;

// ---------------------------------------------------------------------------------------------------------------------
// Opaque handles of the exported API (the PDB's types; each is a dwmcore object, Globals.md section 2.0).

struct MIL_CHANNEL__;               // CMilChannel
struct HMIL_CONNECTION__;           // CMilConnection
struct HMIL_CONNECTIONMANAGER__;    // CMilConnectionManager
struct HMIL_COMMANDTRANSPORT__;     // an IMilCommandTransport (packet transport)
struct HMIL_PLAYER__;               // never created (MilPlayer_Create always fails)

struct IMILBitmapSource;
struct IMilRedirectedGDISurfaceManager;
struct IMilNotificationTransport;
class CMILFactory;
class CMilConnectionManager;

typedef UINT HMIL_RESOURCE;         // per-channel handle table index; 0 is never a valid handle

// ---------------------------------------------------------------------------------------------------------------------
// Resource types (CResourceFactory::Create creates the concrete ones; CMilSlaveHandleTable::GetResource checks a
// handle with resource->IsOfType(type), and the IsOfType methods give the abstract base types).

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
    TYPE_GEOMETRY                   = 0x2B, // abstract CMilGeometryDuce: base of 0x2C..0x2E and OpenDWM's 0x4F13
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

    // OpenDWM's own resource types (0x4F00-0x4FFF, the same on every build; docs/dcomp-plan.md §5.3): what Windows 7
    // has no type for. The DirectComposition decoder creates them for build 10240's.
    TYPE_TRANSLATETRANSFORM3D       = 0x4F00, // CMilTranslateTransform3DDuce: a 3D transform (0x0E); 10240's 25
    TYPE_ROTATETRANSFORM3D          = 0x4F01, // CMilRotateTransform3DDuce: a 3D transform (0x0E); 10240's 27
    TYPE_TRANSFORM3DGROUP           = 0x4F02, // CMilTransform3DGroupDuce: a 3D transform (0x0E); 10240's 30
    TYPE_EFFECTGROUP                = 0x4F03, // CMilEffectGroupDuce; 10240's 8
    TYPE_SHAREDSECTION              = 0x4F04, // CMilSharedSectionDuce; 10240's 82
    TYPE_PRIMITIVEGROUP             = 0x4F05, // CMilPrimitiveGroupDuce: a visual's content (D2D's primitives); 10240's 84
    TYPE_COMPOSITIONSURFACEBITMAP   = 0x4F06, // CMilCompositionSurfaceBitmapDuce: a composition surface; 10240's 79
    TYPE_DCOMPCONTENT               = 0x4F07, // abstract: a visual's content besides render data (a primitive group, a
                                              // composition-surface bitmap, a primitive, an hwnd bitmap); 10240's 73
                                              // (CContent). Not creatable
    TYPE_ANIMATION                  = 0x4F08, // CMilAnimationDuce: a value over time, bound to resources' properties;
                                              // 10240's 75 (CAnimation)
    TYPE_MANIPULATIONTRANSFORM      = 0x4F09, // CMilManipulationTransformDuce: a 2D transform (0x26) DirectManipulation
                                              // moves; 10240's 60 (CManipulationTransform)
    TYPE_FILTEREFFECT               = 0x4F0A, // abstract: a filter effect (CMilFilterEffectDuce); 10240's 9 (CFilterEffect).
                                              // Not creatable
    TYPE_GAUSSIANBLUREFFECT         = 0x4F0B, // CMilFilterEffectDuce; 10240's 10 (CGaussianBlurEffect)
    TYPE_COLORMATRIXEFFECT          = 0x4F0C, // CMilFilterEffectDuce; 10240's 12 (CColorMatrixEffect)
    TYPE_HUEROTATIONEFFECT          = 0x4F0D, // CMilFilterEffectDuce; 10240's 13 (CHueRotationEffect)
    TYPE_SATURATIONEFFECT           = 0x4F0E, // CMilFilterEffectDuce; 10240's 15 (CSaturationEffect)
    TYPE_SCALETRANSFORM3D           = 0x4F0F, // CMilScaleTransform3DDuce: a 3D transform (0x0E); 10240's 26
    TYPE_ROTATETRANSFORM            = 0x4F10, // CMilRotateTransformDuce: a 2D transform (0x26); 10240's 57
    TYPE_SKEWTRANSFORM              = 0x4F11, // CMilSkewTransformDuce: a 2D transform (0x26); 10240's 58
    TYPE_COMPONENTTRANSFORM3D       = 0x4F12, // CMilComponentTransform3DDuce: a 3D transform (0x0E); 10240's 29
    TYPE_GEOMETRYGROUP              = 0x4F13, // CMilGeometryGroupDuce: a clip, a geometry (0x2B); 10240's 62
    TYPE_PRIMITIVECOLOR             = 0x4F14, // CMilPrimitiveColorDuce: a primitive group's colour resource; 10240's 85
    TYPE_PRIMITIVE                  = 0x4F15, // CMilPrimitiveDuce: a visual's content (0x4F07) as Windows.UI.Composition
                                              // draws a visual's colour or image; 10240's 100
    TYPE_BRIGHTNESSEFFECT           = 0x4F16, // CMilFilterEffectDuce; 10240's 11 (CBrightnessEffect)
    TYPE_SHADOWEFFECT               = 0x4F17, // CMilFilterEffectDuce; 10240's 14 (CShadowEffect)
    TYPE_TURBULENCEEFFECT           = 0x4F18, // CMilFilterEffectDuce; 10240's 16 (CTurbulenceEffect)
    TYPE_FLOODEFFECT                = 0x4F19, // CMilFilterEffectDuce; 10240's 17 (CFloodEffect)
    TYPE_ARITHMETICCOMPOSITEEFFECT  = 0x4F1A, // CMilFilterEffectDuce; 10240's 18 (CArithmeticCompositeEffect)
    TYPE_LINEARTRANSFEREFFECT       = 0x4F1B, // CMilFilterEffectDuce; 10240's 19 (CLinearTransferEffect)
    TYPE_TABLETRANSFEREFFECT        = 0x4F1C, // CMilFilterEffectDuce; 10240's 20 (CTableTransferEffect)
    TYPE_COMPOSITEEFFECT            = 0x4F1D, // CMilFilterEffectDuce; 10240's 21 (CCompositeEffect)
    TYPE_BLENDEFFECT                = 0x4F1E, // CMilFilterEffectDuce; 10240's 22 (CBlendEffect)
    TYPE_AFFINETRANSFORM2DEFFECT    = 0x4F1F, // CMilFilterEffectDuce; 10240's 23 (CAffineTransform2DEffect)
    TYPE_HWNDBITMAP                 = 0x4F20, // CMilHwndBitmapDuce: a window as a visual's content (0x4F07); 10240's 81
    TYPE_BASEANIMATION              = 0x4F21, // abstract: a value bound to resources' properties (CMilBaseAnimationDuce:
                                              // an animation, a scalar); 10240's 74 (CBaseAnimation). Not creatable
    TYPE_SCALAR                     = 0x4F22, // CMilScalarDuce: a float set into its bindings (0x4F21); 10240's 76
    TYPE_ANIMATIONTRIGGER           = 0x4F23, // CMilAnimationTriggerDuce: starts its animations; 10240's 83
    TYPE_PROPERTYBAG                = 0x4F24, // CMilPropertyBagDuce: typed values by id; 10240's 95 (and its base, 94)
    TYPE_NOTIFICATIONRESOURCE       = 0x4F25, // abstract: tells its application of changes (base expressions, visuals);
                                              // 10240's 92 (CNotificationResource). Not creatable
    TYPE_BASEEXPRESSION             = 0x4F26, // abstract: a value computed each frame into a resource's property
                                              // (CMilBaseExpressionDuce: an expression, a keyframe animation); 10240's 89.
                                              // Not creatable
    TYPE_EXPRESSION                 = 0x4F27, // CMilExpressionDuce: a program of nodes (0x4F26); 10240's 90
    TYPE_KEYFRAMEANIMATION          = 0x4F28, // CMilKeyframeAnimationDuce: keyframes over time (0x4F26); 10240's 91
    // 19041 Visual Layer & clips (docs/win10-19041-plan.md §3 P4).
    TYPE_VISUALREFERENCECONTROLLER  = 0x4F29, // CMilVisualReferenceControllerDuce; 19041's 199
    TYPE_COMPONENTTRANSFORM2D       = 0x4F2A, // CMilComponentTransform2DDuce: a 2D transform (0x26); 19041's 27
    TYPE_COMPOSITIONBRUSH           = 0x4F2B, // abstract: a SpriteVisual's brush (0x4F07); 19041's 14. Not creatable
    TYPE_COLORBRUSH                 = 0x4F2C, // CMilColorBrushDuce (0x4F2B); 19041's 20
    TYPE_SURFACEBRUSH               = 0x4F2D, // CMilSurfaceBrushDuce (0x4F2B); 19041's 180
    TYPE_NINEGRIDBRUSH              = 0x4F2E, // CMilNineGridBrushDuce (0x4F2B); 19041's 111
    TYPE_MASKBRUSH                  = 0x4F2F, // CMilMaskBrushDuce (0x4F2B); 19041's 105
    TYPE_BACKDROPBRUSH              = 0x4F30, // CMilBackdropBrushDuce (0x4F2B); 19041's 8 (Win7 blur)
    TYPE_EFFECTBRUSH                = 0x4F31, // CMilEffectBrushDuce (0x4F2B); 19041's 55
    TYPE_REGIONGEOMETRY             = 0x4F32, // CMilRegionGeometryDuce: a clip, a geometry (0x2B); 19041's 142
    TYPE_WINDOWBACKDROPBRUSH        = 0x4F33, // CMilWindowBackdropBrushDuce: the host backdrop (0x4F30); 19041's 202
    TYPE_INTERACTION                = 0x4F34, // CMilInteractionDuce: where a visual's mouse input goes; 19041's 87
    TYPE_PROXYGEOMETRY              = 0x4F35, // CMilProxyGeometryDuce: a clip group (0x4F13) of one clip; 19041's 135
    // 19041's gradients, shapes, shadows and lights (docs/CMilNode.md, docs/dcomp-plan.md §11).
    TYPE_GRADIENTSTOP               = 0x4F36, // CMilNodeDuce: an offset and a colour; 19041's 21
    TYPE_COMPOSITIONGRADIENT        = 0x4F37, // abstract: a gradient brush (0x4F2B); 19041's 69. Not creatable
    TYPE_COMPOSITIONLINEARGRADIENT  = 0x4F38, // CMilCompositionGradientDuce (0x4F37); 19041's 97
    TYPE_COMPOSITIONRADIALGRADIENT  = 0x4F39, // CMilCompositionGradientDuce (0x4F37); 19041's 136
    TYPE_ELLIPSEGEOMETRY            = 0x4F3A, // CMilNodeGeometryDuce: a geometry (0x2B); 19041's 57
    TYPE_LINEGEOMETRY               = 0x4F3B, // CMilNodeGeometryDuce: a geometry (0x2B); 19041's 100
    TYPE_COMPOSITIONPATHGEOMETRY    = 0x4F3C, // CMilNodeGeometryDuce: a geometry (0x2B); 19041's 124
    TYPE_VECTORSHAPE                = 0x4F3D, // abstract: a shape visual's shape (CMilNodeDuce); 19041's 192. Not creatable
    TYPE_SPRITESHAPE                = 0x4F3E, // CMilNodeDuce: a geometry filled and stroked (0x4F3D); 19041's 177
    TYPE_CONTAINERSHAPE             = 0x4F3F, // CMilNodeDuce: shapes under a transform (0x4F3D); 19041's 44
    TYPE_VIEWBOX                    = 0x4F40, // CMilNodeDuce: the part of a shape visual's space it shows; 19041's 193
    TYPE_VISUALSURFACE              = 0x4F41, // CMilNodeDuce: a visual's drawing as a surface brush's surface; 19041's 200
    TYPE_DROPSHADOW                 = 0x4F42, // CMilNodeDuce: a visual's shadow; 19041's 53
    TYPE_COMPOSITIONLIGHT           = 0x4F43, // abstract: a light (CMilNodeDuce); 19041's 34. Not creatable
    TYPE_COMPOSITIONAMBIENTLIGHT    = 0x4F44, // CMilNodeDuce (0x4F43); 19041's 30
    TYPE_COMPOSITIONDISTANTLIGHT    = 0x4F45, // CMilNodeDuce (0x4F43); 19041's 32
    TYPE_COMPOSITIONPOINTLIGHT      = 0x4F46, // CMilNodeDuce (0x4F43); 19041's 36
    TYPE_COMPOSITIONSPOTLIGHT       = 0x4F47, // CMilNodeDuce (0x4F43); 19041's 39
    TYPE_EFFECTTEMPLATE             = 0x4F48, // CMilEffectTemplateDuce: an effect brush's graph; 19041's 26
    TYPE_NATURALANIMATION           = 0x4F49, // CMilNaturalAnimationDuce: a spring or a bounce (0x4F26); 19041's 110
    TYPE_SHADOWCASTER               = 0x4F4A, // CMilNodeDuce: a visual that throws shadows; 19041's 130
    TYPE_SHADOWRECEIVER             = 0x4F4B, // CMilNodeDuce: a visual they fall on; 19041's 131
    TYPE_SHADOWSCENE                = 0x4F4C, // CMilProjectedShadowSceneDuce: the light and both; 19041's 132
    TYPE_CONDITIONALEXPRESSION      = 0x4F4D, // CMilConditionalExpressionDuce: values by conditions (0x4F26); 19041's 43
    TYPE_INTERACTIONTRACKER         = 0x4F4E, // CMilInteractionTrackerDuce: a position and a scale with inertia; 19041's 88
    TYPE_INTERACTIONSOURCE          = 0x4F4F, // CMilInteractionSourceDuce: a user's manipulation of a visual; 19041's 103
    TYPE_HOVERPOINTERSOURCE         = 0x4F50, // CMilHoverPointerSourceDuce: where the pointer hovers over one; 19041's 79
};

// ---------------------------------------------------------------------------------------------------------------------
// Command opcodes: the first DWORD of every command in a batch. Names from the PDB's MILCMD_* struct names of the
// handlers (CComposition::ProcessCommandBatch, 0x7FF4E0DAA88). 0, 104..121 and 142..0x4EFF are not handled; 0x4F00 on
// are OpenDWM's own.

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

    // OpenDWM's own commands (0x4F00-0x4FFF, the same on every build; docs/dcomp-plan.md §5.3, §5.4 item 5): what
    // Windows 7 has no command for. The DirectComposition decoder emits them for build 10240's.
    MilCmdVisualSetSize                             = 0x4F00,   // 10240's VISUAL_SETSIZE (0x29)
    MilCmdVisualSetRelativeOffset                   = 0x4F01,   // 10240's VISUAL_SETRELATIVEOFFSET (0x28)
    MilCmdVisualSetRelativeSize                     = 0x4F02,   // 10240's VISUAL_SETRELATIVESIZE (0x2A)
    MilCmdTranslateTransform3D                      = 0x4F03,   // 10240's TRANSLATETRANSFORM3D (0xE7)
    MilCmdRotateTransform3D                         = 0x4F04,   // 10240's ROTATETRANSFORM3D (0xE9)
    MilCmdTransform3DGroup                          = 0x4F05,   // 10240's TRANSFORM3DGROUP (0xEC)
    MilCmdEffectGroup                               = 0x4F06,   // 10240's EFFECTGROUP (0x97)
    MilCmdVisualSetEffect                           = 0x4F07,   // 10240's VISUAL_SETEFFECT (0x2D)
    MilCmdSharedSection                             = 0x4F08,   // 10240's SHAREDSECTION (0xFB)
    MilCmdPrimitiveGroupAddPrimitives               = 0x4F09,   // 10240's PRIMITIVEGROUP_ADDPRIMITIVES (0x9B)
    MilCmdPrimitiveGroupSetDirtyRect                = 0x4F0A,   // 10240's PRIMITIVEGROUP_SETDIRTYRECT (0xA0)
    MilCmdPrimitiveGroupSetBoundsRect               = 0x4F0B,   // 10240's PRIMITIVEGROUP_SETBOUNDSRECT (0xA1)
    MilCmdCompositionSurfaceBitmap                  = 0x4F0C,   // 10240's COMPOSITIONSURFACEBITMAP (0x90)
    MilCmdPrimitiveGroupAddSurfaceResources         = 0x4F0D,   // 10240's PRIMITIVEGROUP_ADDSURFACERESOURCES (0x9C)
    MilCmdPrimitiveGroupClearSurfaceResources       = 0x4F0E,   // 10240's PRIMITIVEGROUP_CLEARSURFACERESOURCES (0x9D)
    MilCmdWindowNodeAttachDCompTarget               = 0x4F0F,   // dwmredir: a DirectComposition hwnd target (D2f)
    MilCmdWindowNodeDetachDCompTarget               = 0x4F10,
    MilCmdWindowNodeSetDCompTargetClip              = 0x4F11,   // dwmredir: the targets' clip, the window's region (D2g)
    MilCmdAnimationAddBinding                       = 0x4F12,   // 10240's BASEANIMATION_ADDBINDING (0x76)
    MilCmdAnimationRemoveBinding                    = 0x4F13,   // 10240's BASEANIMATION_REMOVEBINDING (0x77)
    MilCmdAnimationSetBeginTime                     = 0x4F14,   // 10240's ANIMATION_BEGINTIME (0x78)
    MilCmdAnimationSetPrimitives                    = 0x4F15,   // 10240's ANIMATION_SETPRIMITIVES (0x7A)
    MilCmdAnimationSetHandoff                       = 0x4F16,   // 10240's ANIMATION_SETHANDOFF (0x7D)
    MilCmdAnimationSetPaused                        = 0x4F17,   // 10240's ANIMATION_SETPAUSED (0x7E)
    MilCmdAnimationSetSeek                          = 0x4F18,   // 10240's ANIMATION_SETSEEK (0x7F)
    MilCmdAnimationSetInstance                      = 0x4F19,   // 10240's ANIMATION_SETINSTANCE (0x80)
    MilCmdManipulationTransformSetComponents        = 0x4F1A,   // 10240's MANIPULATIONTRANSFORM_SETCOMPONENTS (0xB0)
    MilCmdAnimationSetCallbackId                    = 0x4F1B,   // 10240's ANIMATION_SETCALLBACKID (0x83)
    MilCmdAnimationAddTimeEvents                    = 0x4F1C,   // 10240's ANIMATION_ADDTIMEEVENTS (0x82)
    MilCmdAnimationClearTimeEvents                  = 0x4F1D,   // 10240's 0x81
    MilCmdVisualSetModes                            = 0x4F1E,   // 10240's VISUAL_SETRENDEROPTIONS (0x2F)
    MilCmdVisualSetModesToDefault                   = 0x4F1F,   // 10240's VISUAL_SETMODESTODEFAULT (0x3C)
    MilCmdRectangleGeometrySetRadii                 = 0x4F20,   // 10240's RECTANGLEGEOMETRY_SETRECTANGLE (0x5C), +0x18
    MilCmdFilterEffectSetInputs                     = 0x4F21,   // 10240's FILTEREFFECT_UPDATEINPUTS (0xB4)
    MilCmdGaussianBlurEffect                        = 0x4F22,   // 10240's GAUSSIANBLUREFFECT (0xD9)
    MilCmdColorMatrixEffect                         = 0x4F23,   // 10240's COLORMATRIXEFFECT (0xDB)
    MilCmdHueRotationEffect                         = 0x4F24,   // 10240's HUEROTATIONEFFECT (0xDC)
    MilCmdSaturationEffect                          = 0x4F25,   // 10240's SATURATIONEFFECT (0xDE)
    MilCmdVisualAttachToSharedVisual                = 0x4F26,   // udwm: a thumbnail in an application's tree (D5a)
    MilCmdVisualDetachFromSharedVisual              = 0x4F27,
    MilCmdVisualSetTransformParent                  = 0x4F28,   // 10240's VISUAL_SETTRANSFORMPARENT (0x2C)
    MilCmdScaleTransform3D                          = 0x4F29,   // 10240's SCALETRANSFORM3D (0xE8)
    MilCmdRotateTransform                           = 0x4F2A,   // 10240's ROTATETRANSFORM (0xF1)
    MilCmdSkewTransform                             = 0x4F2B,   // 10240's SKEWTRANSFORM (0xF2)
    MilCmdComponentTransform3D                      = 0x4F2C,   // 10240's COMPONENTTRANSFORM3D (0xEB)
    MilCmdGeometrySetTransform                      = 0x4F2D,   // 10240's GEOMETRY_SETTRANSFORM (0x5B)
    MilCmdGeometryGroup                             = 0x4F2E,   // 10240's GEOMETRYGROUP (0xF5)
    MilCmdVisualSetOpacity                          = 0x4F2F,   // 10240's VISUAL_SETOPACITY (0x41)
    MilCmdVisualSetOptions                          = 0x4F30,   // 10240's VISUAL_SETOPTIONS (0x30)
    MilCmdVisualSetHeatMapMode                      = 0x4F31,   // 10240's VISUAL_SETHEATMAPMODE (0x3D)
    MilCmdVisualSetRedrawRegionMode                 = 0x4F32,   // 10240's VISUAL_SETREDRAWREGIONMODE (0x3E)
    MilCmdPrimitiveColorSetValue                    = 0x4F33,   // 10240's PRIMITIVECOLOR_SETVALUE (0x85)
    MilCmdPrimitiveGroupAddColorResources           = 0x4F34,   // 10240's PRIMITIVEGROUP_ADDCOLORRESOURCES (0x9E)
    MilCmdPrimitiveGroupClearColorResources         = 0x4F35,   // 10240's PRIMITIVEGROUP_CLEARCOLORRESOURCES (0x9F)
    MilCmdPrimitiveColorStateUpdate                 = 0x4F36,   // 10240's PRIMITIVE_COLORSTATEUPDATE (0xC5)
    MilCmdPrimitiveSurfaceStateUpdate               = 0x4F37,   // 10240's PRIMITIVE_SURFACESTATEUPDATE (0xC7)
    MilCmdBrightnessEffect                          = 0x4F38,   // 10240's BRIGHTNESSEFFECT (0xDA)
    MilCmdShadowEffect                              = 0x4F39,   // 10240's SHADOWEFFECT (0xDD)
    MilCmdTurbulenceEffect                          = 0x4F3A,   // 10240's TURBULENCEEFFECT (0xDF)
    MilCmdFloodEffect                               = 0x4F3B,   // 10240's FLOODEFFECT (0xE0)
    MilCmdArithmeticCompositeEffect                 = 0x4F3C,   // 10240's ARITHMETICCOMPOSITEEFFECT (0xE1)
    MilCmdLinearTransferEffect                      = 0x4F3D,   // 10240's LINEARTRANSFEREFFECT (0xE2)
    MilCmdTableTransferEffect                       = 0x4F3E,   // 10240's TABLETRANSFEREFFECT (0xE3)
    MilCmdTableTransferEffectUpdateTable            = 0x4F3F,   // 10240's TABLETRANSFEREFFECT_UPDATETABLE (0xB8)
    MilCmdCompositeEffect                           = 0x4F40,   // 10240's COMPOSITEEFFECT (0xE4)
    MilCmdBlendEffect                               = 0x4F41,   // 10240's BLENDEFFECT (0xE5)
    MilCmdAffineTransform2DEffect                   = 0x4F42,   // 10240's AFFINETRANSFORM2DEFFECT (0xE6)
    MilCmdMetaBitmapRenderTargetSetSlicer           = 0x4F43,   // udwm: 10240's METABITMAPRENDERTARGET_SETSLICER (0x6F),
                                                                // the magnifier's slicer (docs/magnifier-plan.md §8)
    MilCmdWindowNodeSetCompositionSurface           = 0x4F44,   // dwmredir: 10240's WINDOWNODE_SETCOMPOSITIONSURFACE (85),
                                                                // a FlipEx swap chain (docs/win10-plan.md §4)
    MilCmdHwndBitmap                                = 0x4F45,   // 10240's HWNDBITMAP (0x91)
    MilCmdScalarSetValue                            = 0x4F46,   // 10240's SCALAR_SETVALUE (0x84)
    MilCmdAnimationSetTrigger                       = 0x4F47,   // 10240's ANIMATION_SETTRIGGER (0x7C)
    MilCmdAnimationTriggerTrigger                   = 0x4F48,   // 10240's ANIMATIONTRIGGER_TRIGGER (0xA2)
    MilCmdPropertyBagSetScalarProperty              = 0x4F49,   // 10240's PROPERTYBAGBASE_SETSCALARPROPERTY (0xBE)
    MilCmdPropertyBagSetVector2Property             = 0x4F4A,   // 10240's PROPERTYBAGBASE_SETVECTOR2PROPERTY (0xBF)
    MilCmdPropertyBagSetVector3Property             = 0x4F4B,   // 10240's PROPERTYBAGBASE_SETVECTOR3PROPERTY (0xC0)
    MilCmdPropertyBagSetVector4Property             = 0x4F4C,   // 10240's PROPERTYBAGBASE_SETVECTOR4PROPERTY (0xC1)
    MilCmdPropertyBagSetMatrix3x2Property           = 0x4F4D,   // 10240's PROPERTYBAGBASE_SETMATRIX3X2PROPERTY (0xC2)
    MilCmdPropertyBagSetMatrix4x4Property           = 0x4F4E,   // 10240's PROPERTYBAGBASE_SETMATRIX4X4PROPERTY (0xC3)
    MilCmdCachedVisualImageSnapshot                 = 0x4F4F,   // udwm: 10240's CACHEDVISUALIMAGE_SNAPSHOT (0x9A), the
                                                                // image of a transition's snapshot
    MilCmdPartitionForceRender                      = 0x4F50,   // dwmredir: 10240's PARTITION_FORCERENDER, the next
                                                                // frame in full (dwmapi #143, protocol 1.5)
    MilCmdBaseExpressionSetTarget                   = 0x4F51,   // 10240's BASEEXPRESSION_SETTARGET (0xA9)
    MilCmdBaseExpressionSetBindingBroken            = 0x4F52,   // 10240's BASEEXPRESSION_SETBINDINGBROKEN (0xAA)
    MilCmdExpressionSetNodesInfo                    = 0x4F53,   // 10240's EXPRESSION_SETNODESINFO (0xAC)
    MilCmdKeyframeAnimationSetKeyframeData          = 0x4F54,   // 10240's KEYFRAMEANIMATION_SETKEYFRAMEDATA (0xAD)
    MilCmdKeyframeAnimationAddExpressionResources   = 0x4F55,   // 10240's KEYFRAMEANIMATION_ADDEXPRESSIONRESOURCES (0xAE)
    MilCmdKeyframeAnimationUpdatePlaybackState      = 0x4F56,   // 10240's KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE (0xAF)
    MilCmdNotificationResourceSetCallbackId         = 0x4F57,   // 10240's NOTIFICATIONRESOURCE_SETCALLBACKID (0xB2)
    MilCmdVisualSetPropertyChangeMask               = 0x4F58,   // 10240's 0xB3 (a property-change resource's mask)
    MilCmdResourceSetScalarProperty                 = 0x4F59,   // 19041's per-property float setters (MilProperties::Set)
    MilCmdResourceSetValueProperty                  = 0x4F5A,   // 19041's per-property typed setters (MilProperties::Set)
    MilCmdGeometrySetTransformResource              = 0x4F5B,   // 19041's GEOMETRY_SETTRANSFORM (0xA2, transform handle)
    MilCmdEffectGroupSetTransform3D                 = 0x4F5C,   // 19041's EFFECTGROUP_SETTRANSFORM3D (0x20B)
    MilCmdEffectGroupSetFlags                       = 0x4F5D,   // 19041's EFFECTGROUP_SETFLAGS (0x20A)
    MilCmdTransformGroupAppend                      = 0x4F5E,   // 19041's TRANSFORMGROUP_APPENDCHILDREN (0x29D)
    MilCmdTransform3DGroupAppend                    = 0x4F5F,   // 19041's TRANSFORM3DGROUP_APPENDCHILDREN (0x29B)
    MilCmdVisualSetVisible                          = 0x4F60,   // 19041's VISUAL_SETVISIBLE (0x1B2)
    MilCmdRectangleGeometrySetMode                  = 0x4F61,   // 19041's RECTANGLEGEOMETRY_SETRECTANGLE inset/radius flags
    MilCmdVisualReferenceController                 = 0x4F62,   // 19041's VISUALREFERENCECONTROLLER (0x200)
    MilCmdSpriteVisualSetBrush                      = 0x4F63,   // 19041's SPRITEVISUAL_SETBRUSH (0x17D)
    MilCmdColorBrushSetColor                        = 0x4F64,   // 19041's COLORBRUSH_SETCOLOR (0x36)
    MilCmdSurfaceBrushSetSurface                    = 0x4F65,   // 19041's SURFACEBRUSH_SETSURFACE (0x183)
    MilCmdSurfaceBrushSetStretch                    = 0x4F66,   // 19041's SURFACEBRUSH_SETSTRETCH (0x182)
    MilCmdSurfaceBrushSetAlignment                  = 0x4F67,   // 19041's SURFACEBRUSH_SET{HORIZONTAL,VERTICAL}ALIGNMENT
    MilCmdSurfaceBrushSetTransform                  = 0x4F68,   // 19041's SURFACEBRUSH_SETTRANSFORM (0x184)
    MilCmdSurfaceBrushSetInterpolation              = 0x4F69,   // 19041's SURFACEBRUSH_SETINTERPOLATIONMODE (0x180)
    MilCmdNineGridBrushSetSource                    = 0x4F6A,   // 19041's NINEGRIDBRUSH_SETSOURCE (0x114)
    MilCmdNineGridBrushSetInset                     = 0x4F6B,   // 19041's NINEGRIDBRUSH_SETINSETPROPERTY (0x112)
    MilCmdNineGridBrushSetHollow                    = 0x4F6C,   // 19041's NINEGRIDBRUSH_SETISCENTERHOLLOW (0x113)
    MilCmdMaskBrushSetSource                        = 0x4F6D,   // 19041's MASKBRUSH_SETSOURCE (0x109)
    MilCmdMaskBrushSetMask                          = 0x4F6E,   // 19041's MASKBRUSH_SETMASK (0x108)
    MilCmdEffectBrushSetInput                       = 0x4F6F,   // 19041's EFFECTBRUSH_SETINPUT (0x8F)
    MilCmdEffectBrushSetPropertySet                 = 0x4F70,   // 19041's EFFECTBRUSH_SETPROPERTYSET (0x90)
    MilCmdRegionGeometrySetRects                    = 0x4F71,   // 19041's REGIONGEOMETRY (0x1EE, 0x249, 0x24A)
    MilCmdBaseExpressionSetTarget19041              = 0x4F72,   // 19041's BASEEXPRESSION_SETTARGET (0x1A)
    MilCmdExpressionSetReferenceInfo                = 0x4F73,   // 19041's EXPRESSION_SETREFERENCEINFO (0x95)
    MilCmdExpressionSetSources                      = 0x4F74,   // 19041's EXPRESSION_SETSOURCES (0x96)
    MilCmdExpressionSetNodesInfo19041               = 0x4F75,   // 19041's EXPRESSION_SETNODESINFO (0x94)
    MilCmdKeyframeAnimationSetKeyframeData19041     = 0x4F76,   // 19041's KEYFRAMEANIMATION_SETKEYFRAMEDATA (0xE6)
    MilCmdKeyframeAnimationSetPlaybackRate          = 0x4F77,   // 19041's KEYFRAMEANIMATION_SETPLAYBACKRATE (0xE8)
    MilCmdKeyframeAnimationSetProgress              = 0x4F78,   // 19041's KEYFRAMEANIMATION_SETPROGRESS (0xE9)
    MilCmdCompositionSetBackdropGlass               = 0x4F79,   // udwm: the glass DirectComposition's backdrops draw
                                                                // (docs/accent-plan.md section 9)
    MilCmdInteractionSetInputSink                   = 0x4F7A,   // 19041's INTERACTION_SETINPUTSINK (0xC9)
    MilCmdInteractionSetMouseConfiguration          = 0x4F7B,   // 19041's INTERACTION_UPDATECONFIGURATION (0xCC), mouse
    MilCmdVisualSetInteraction                      = 0x4F7C,   // 19041's VISUAL_SETINTERACTION (0x1A3)
    MilCmdVisualSetWindowBackgroundTreatment        = 0x4F7D,   // 19041's VISUAL_SETWINDOWBACKGROUNDTREATMENT (0x1B3)
    // A slot of a resource's node (docs/CMilNode.md): the settings, references and lists of 19041's newer classes.
    MilCmdResourceSetUInt                           = 0x4F7E,
    MilCmdResourceSetReference                      = 0x4F7F,
    MilCmdResourceSetArray                          = 0x4F80,
    MilCmdSurfaceBrushSetSnapToPixels               = 0x4F81,   // 19041's SURFACEBRUSH_SETSNAPTOPIXELS (0x181)
    MilCmdEffectTemplate                            = 0x4F82,   // 19041's COMPILEDEFFECTTEMPLATE (0x3B)
    MilCmdEffectBrushSetTemplate                    = 0x4F83,   // 19041's EFFECTBRUSH_SETTEMPLATE (0x91)
    MilCmdKeyframeAnimationSetPathData              = 0x4F84,   // 19041's KEYFRAMEANIMATION_SETPATHDATA (0xE7)
    MilCmdKeyframeAnimationSetProgressBehavior      = 0x4F85,   // 19041's KEYFRAMEANIMATION_SETPROGRESSBEHAVIOR (0xEA)
    MilCmdKeyframeAnimationSetSeekState             = 0x4F86,   // 19041's KEYFRAMEANIMATION_SETSEEKSTATE (0xEB)
    MilCmdNaturalAnimationSetBounceParameters       = 0x4F87,   // 19041's NATURALANIMATION_SETBOUNCEPARAMETERS (0x10C)
    MilCmdNaturalAnimationSetCommonParameters       = 0x4F88,   // 19041's NATURALANIMATION_SETCOMMONPARAMETERS (0x10D)
    MilCmdNaturalAnimationSetSpringParameters       = 0x4F89,   // 19041's NATURALANIMATION_SETSPRINGPARAMETERS (0x111)
    MilCmdBaseExpressionAddInitialValueExpressions  = 0x4F8A,   // 19041's BASEEXPRESSION_ADDINITIALVALUEEXPRESSIONS (0x17)
    MilCmdBaseExpressionSetInitialValueExpression   = 0x4F8B,   // 19041's 0x19 (it is another one's initial value)
    MilCmdInteractionTrackerSetRequestedPosition    = 0x4F8C,   // 19041's INTERACTIONTRACKER_SETREQUESTEDPOSITION (0xE0)
    MilCmdInteractionTrackerSetRequestedDeltaPosition = 0x4F8D,   // 19041's INTERACTIONTRACKER_SETREQUESTEDDELTAPOSITION (0xDF)
    MilCmdInteractionTrackerSetRequestedScale       = 0x4F8E,   // 19041's INTERACTIONTRACKER_SETREQUESTEDSCALE (0xE2)
    MilCmdInteractionTrackerSetPositionAnimation    = 0x4F8F,   // 19041's INTERACTIONTRACKER_SETREQUESTEDPOSITIONANIMATION (0xE1)
    MilCmdInteractionTrackerSetScaleAnimation       = 0x4F90,   // 19041's INTERACTIONTRACKER_SETREQUESTEDSCALEANIMATION (0xE3)
    MilCmdInteractionTrackerApplyPositionImpulse    = 0x4F91,   // 19041's INTERACTIONTRACKER_APPLYPOSITIONIMPULSE (0xCF)
    MilCmdInteractionTrackerApplyScaleImpulse       = 0x4F92,   // 19041's INTERACTIONTRACKER_APPLYSCALEIMPULSE (0xD1)
    MilCmdInteractionTrackerApplyPositionShift      = 0x4F93,   // 19041's INTERACTIONTRACKER_APPLYPOSITIONSHIFT (0xD0)
    MilCmdInteractionTrackerSetCallbackMask         = 0x4F94,   // 19041's INTERACTIONTRACKER_SETCALLBACKPROPERTYIDSET (0xD4)
    MilCmdInteractionTrackerSetDecayRates           = 0x4F95,   // 19041's INTERACTIONTRACKER_SETINERTIADECAYRATES (0xD7)
    MilCmdInteractionTrackerSetInertiaModifiers     = 0x4F96,   // 19041's INTERACTIONTRACKER_SETINERTIAMODIFIERANIMATIONS (0xD8)
    MilCmdInteractionTrackerSetCenterPointX         = 0x4F97,   // 19041's INTERACTIONTRACKER_SETINERTIACENTERPOINTX (0xD5)
    MilCmdInteractionTrackerSetCenterPointY         = 0x4F98,   // 19041's INTERACTIONTRACKER_SETINERTIACENTERPOINTY (0xD6)
    MilCmdInteractionTrackerDwmStarted              = 0x4F99,   // 19041's INTERACTIONTRACKER_DWMSTARTED (0xD3)
    MilCmdInteractionTrackerDwmRestartCompleted     = 0x4F9A,   // 19041's INTERACTIONTRACKER_DWMRESTARTCOMPLETED (0xD2)
    MilCmdConditionalExpressionAddConditions        = 0x4F9B,   // 19041's CONDITIONALEXPRESSION, conditions (0x77)
    MilCmdConditionalExpressionSetDefault           = 0x4F9C,   // 19041's CONDITIONALEXPRESSION, the default (0x78)
    MilCmdConditionalExpressionSetSelection         = 0x4F9D,   // 19041's CONDITIONALEXPRESSION, the selection (0x79)
    MilCmdInteractionTrackerSetBinding              = 0x4F9E,   // 19041's INTERACTIONTRACKERBINDINGMANAGER_SETTRACKERBINDINGMODE (0xE4)
    MilCmdInteractionSetProcess                     = 0x4F9F,   // 19041's INTERACTION_CREATIONCOMMAND (0xCB)
    MilCmdInteractionSetPointerConfiguration        = 0x4FA0,   // 19041's INTERACTION_UPDATECONFIGURATION (0xCC), not mouse
    MilCmdInteractionSetRails                       = 0x4FA1,   // 19041's INTERACTION_UPDATERAILS (0xCE)
    MilCmdInteractionCapture                        = 0x4FA2,   // 19041's INTERACTION_CAPTUREMANIPULATIONINCOMPOSITOR (0xC5)
    MilCmdInteractionSourceSetModifiers             = 0x4FA3,   // 19041's MANIPULATION_SETSOURCEMODIFIERS (0x103)
    MilCmdInteractionSourceSetSettings              = 0x4FA4,   // 19041's MANIPULATION_UPDATESETTINGS (0x105)
    MilCmdInteractionTrackerSetSources              = 0x4FA5,   // 19041's INTERACTIONTRACKER_SETMANIPULATIONS (0xDA)
    MilCmdInteractionSetHoverSource                 = 0x4FA6,   // 19041's INTERACTION_SETHOVERSOURCE (0xC8)
};

// Command sizes the dispatcher checks (opcode and handle included, the item size DWORD excluded). A fixed command must
// be exactly cbCommand bytes; a variable one at least cbCommand, followed by a blob the handler gets as (ptr, size).
// handleType is the type of the command's handle at +4 (TYPE_NULL: no handle check by the dispatcher).
struct MilCommandInfo
{
    MILCMD opcode;
    UINT cbCommand;
    bool fVariable;
    MIL_RESOURCE_TYPE handleType;
};

// One row per handled opcode, in opcode order (docs/dwmcore.md section 5).
const MilCommandInfo g_rgMilCommandInfo[] =
{
    { MilCmdTransportSyncFlush,                       4, false, TYPE_NULL },
    { MilCmdTransportDestroyResourcesOnChannel,       8, false, TYPE_NULL },
    { MilCmdTransportRoundTripRequest,                8, false, TYPE_NULL },
    { MilCmdTransportAsyncFlush,                     12, false, TYPE_NULL },
    { MilCmdPartitionRegisterForNotifications,        8, false, TYPE_NULL },
    { MilCmdPartitionSetCurrentMmTask,              148, false, TYPE_NULL },
    { MilCmdPartitionSetMemoryPriority,               8, false, TYPE_NULL },
    { MilCmdPartitionSetTuningScheme,                12, false, TYPE_NULL },
    { MilCmdChannelRequestTier,                       8, false, TYPE_NULL },
    { MilCmdChannelCreateResource,                   12, false, TYPE_NULL },
    { MilCmdChannelDeleteResource,                   12, false, TYPE_NULL },
    { MilCmdChannelDuplicateHandle,                  16, false, TYPE_NULL },
    { MilCmdBitmapSource,                            36, false, TYPE_BITMAPSOURCE },
    { MilCmdBitmapPixels,                            52, true,  TYPE_BITMAPSOURCE },
    { MilCmdBitmapCompressedPixels,                  24, true,  TYPE_BITMAPSOURCE },
    { MilCmdBitmapCompressedSource,                  48, false, TYPE_BITMAPSOURCE },
    { MilCmdBitmapSection,                           56, false, TYPE_BITMAPSOURCE },
    { MilCmdDoubleResource,                          16, false, TYPE_DOUBLERESOURCE },
    { MilCmdColorResource,                           24, false, TYPE_COLORRESOURCE },
    { MilCmdPointResource,                           24, false, TYPE_POINTRESOURCE },
    { MilCmdRectResource,                            40, false, TYPE_RECTRESOURCE },
    { MilCmdSizeResource,                            24, false, TYPE_SIZERESOURCE },
    { MilCmdMatrixResource,                          56, false, TYPE_MATRIXRESOURCE },
    { MilCmdColorTransformResource,                 108, false, TYPE_COLORTRANSFORMRESOURCE },
    { MilCmdRenderData,                              12, true,  TYPE_RENDERDATA },
    { MilCmdTileBrushSetSourceModifications,         20, false, TYPE_TILEBRUSH },
    { MilCmdTargetSetFlags,                           8, false, TYPE_VISUAL },
    { MilCmdVisualSetOffset,                         32, false, TYPE_VISUAL },     // OpenDWM: with z (Windows 7: 24)
    { MilCmdVisualSetTransform,                      12, false, TYPE_VISUAL },
    { MilCmdVisualSetClip,                           12, false, TYPE_VISUAL },
    { MilCmdVisualSetAlpha,                          16, false, TYPE_VISUAL },
    { MilCmdVisualSetRenderOptions,                  28, false, TYPE_VISUAL },
    { MilCmdVisualSetContent,                        12, false, TYPE_VISUAL },
    { MilCmdVisualRemoveAllChildren,                  8, false, TYPE_VISUAL },
    { MilCmdVisualRemoveChild,                       12, false, TYPE_VISUAL },
    { MilCmdVisualInsertChildAt,                     16, false, TYPE_VISUAL },
    { MilCmdVisualSetColorTransform,                 12, false, TYPE_VISUAL },
    { MilCmdVisualAddRenderParameter,                48, false, TYPE_VISUAL },
    { MilCmdVisualRemoveRenderParameter,             12, false, TYPE_VISUAL },
    { MilCmdVisualSetContextualizedOpacity,          12, false, TYPE_VISUAL },
    { MilCmdVisualSetColorTransformRoot,             12, false, TYPE_VISUAL },
    { MilCmdVisualSetRenderForCapture,               12, false, TYPE_VISUAL },
    { MilCmdWindowNodeCreate,                        28, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeDetach,                         8, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeFlushDxUpdates,                 8, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetBounds,                     56, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeAddDirtyRegion,                12, true,  TYPE_WINDOWNODE },
    { MilCmdWindowNodeUpdateSpriteHandle,            16, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeNotifyDxUpdate,                64, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetSpriteImage,                12, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetDxImage,                    12, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetLogicalSurfaceImage,        12, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetSpriteClip,                 16, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetDxClip,                     12, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetSourceModifications,        20, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetAlphaMargins,               24, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetComposeOnce,                12, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeCopyCompositorOwnedResources,  12, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetMaximizedClipMargins,       24, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeNotifyVisRgnUpdate,             8, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetDxAlpha,                    12, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetDxFlipModelSurface,         12, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeProtectContent,                12, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeNotifyDxImmediateUpdate,       60, false, TYPE_WINDOWNODE },
    { MilCmdVisualGroup,                             16, true,  TYPE_VISUALGROUP },
    { MilCmdHwndTargetCreate,                        48, false, TYPE_NULL },
    { MilCmdTargetUpdateWindowSettings,              68, false, TYPE_RENDERTARGET },
    { MilCmdHwndTargetRecreateDisplaySet,             8, false, TYPE_HWNDRENDERTARGET },
    { MilCmdTargetSetRoot,                           12, false, TYPE_RENDERTARGET },
    { MilCmdTargetSetClearColor,                     24, false, TYPE_RENDERTARGET },
    { MilCmdTargetInvalidate,                        24, true,  TYPE_RENDERTARGET },
    { MilCmdTargetOp72,                              12, false, TYPE_RENDERTARGET },
    { MilCmdTargetCaptureBits,                       36, false, TYPE_NULL },
    { MilCmdMetaBitmapRenderTargetCaptureBits,       72, false, TYPE_NULL },
    { MilCmdMetaBitmapRenderTargetCreate,           224, false, TYPE_NULL },
    { MilCmdMetaBitmapRenderTargetSetTransform,      12, false, TYPE_OFFSCREENRENDERTARGET },
    { MilCmdMetaBitmapRenderTargetSetColorTransform, 12, false, TYPE_OFFSCREENRENDERTARGET },
    { MilCmdMetaBitmapRenderTarget,                 216, false, TYPE_OFFSCREENRENDERTARGET },
    { MilCmdPartitionVariablePayload,                 4, false, TYPE_NULL },
    { MilCmdMetaBitmapRenderTargetSetFilterList,     12, false, TYPE_OFFSCREENRENDERTARGET },
    { MilCmdGlyphCacheOp81,                           8, false, TYPE_GLYPHCACHE },
    { MilCmdGlyphCacheAddBitmaps,                    16, true,  TYPE_GLYPHCACHE },
    { MilCmdGlyphCacheRemoveBitmaps,                 16, true,  TYPE_GLYPHCACHE },
    { MilCmdGlyphRunCreate,                          20, true,  TYPE_NULL },          // creates TYPE_GLYPHRUN
    { MilCmdGlyphRunAddRealization,                  16, false, TYPE_GLYPHRUN },
    { MilCmdGlyphRunRemoveRealization,               12, false, TYPE_GLYPHRUN },
    { MilCmdGdiSpriteBitmap,                         24, false, TYPE_GDISPRITEBITMAP },
    { MilCmdGdiSpriteBitmapUpdateMargins,            24, false, TYPE_GDISPRITEBITMAP },
    { MilCmdGdiSpriteBitmapUpdateSurface,            12, false, TYPE_GDISPRITEBITMAP },
    { MilCmdGdiSpriteBitmapUnmapSection,              8, false, TYPE_GDISPRITEBITMAP },
    { MilCmdGdiSpriteBitmapNotifyDirty,              20, false, TYPE_GDISPRITEBITMAP },
    { MilCmdFlipChainCreate,                         20, false, TYPE_FLIPCHAIN },
    { MilCmdFlipChainInitializeSharedDataObjects,    64, false, TYPE_FLIPCHAIN },
    { MilCmdFlipChainRequestSharedHandle,            28, false, TYPE_FLIPCHAIN },
    { MilCmdFlipChainUpdateMargins,                  24, false, TYPE_FLIPCHAIN },
    { MilCmdFlipChainSetPresentParameters,           64, false, TYPE_FLIPCHAIN },
    { MilCmdFlipChainGetCompositionTimingInfo,       24, false, TYPE_FLIPCHAIN },
    { MilCmdFlipChainModifyFrameDuration,            16, false, TYPE_FLIPCHAIN },
    { MilCmdFlipChainResetSourceFrameCounters,        8, false, TYPE_FLIPCHAIN },
    { MilCmdDxFlipModelSurface,                      16, false, TYPE_DXFLIPMODELSURFACE },
    { MilCmdSpriteNotifyDirty,                       20, false, TYPE_NULL },
    { MilCmdMeshGeometry2DSetConstantOpacity,        12, false, TYPE_MESHGEOMETRY2D },
    { MilCmdCachedVisualImageFreeze,                  8, false, TYPE_CACHEDVISUALIMAGE },
    { MilCmdScene3D,                                 52, false, TYPE_SCENE3D },
    { MilCmdMatrixCamera,                           140, false, TYPE_MATRIXCAMERA },
    { MilCmdModel3DGroup,                            16, true,  TYPE_MODEL3DGROUP },
    { MilCmdAmbientLight,                            32, false, TYPE_AMBIENTLIGHT },
    { MilCmdGeometryModel3D,                         20, false, TYPE_GEOMETRYMODEL3D },
    { MilCmdMeshGeometry3D,                          24, true,  TYPE_MESHGEOMETRY3D },
    { MilCmdMeshGeometry2D,                          24, true,  TYPE_MESHGEOMETRY2D },
    { MilCmdGeometry2DGroup,                         12, true,  TYPE_GEOMETRY2DGROUP },
    { MilCmdMatrixTransform3D,                       72, false, TYPE_MATRIXTRANSFORM3D },
    { MilCmdCachedVisualImage,                       84, false, TYPE_CACHEDVISUALIMAGE },
    { MilCmdTransformGroup,                          12, true,  TYPE_TRANSFORMGROUP },
    { MilCmdTranslateTransform,                      32, false, TYPE_TRANSLATETRANSFORM },
    { MilCmdScaleTransform,                          56, false, TYPE_SCALETRANSFORM },
    { MilCmdMatrixTransform,                         60, false, TYPE_MATRIXTRANSFORM },
    { MilCmdRectangleGeometry,                       44, false, TYPE_RECTANGLEGEOMETRY },
    { MilCmdCombinedGeometry,                        20, false, TYPE_COMBINEDGEOMETRY },
    { MilCmdPathGeometry,                            16, true,  TYPE_PATHGEOMETRY },
    { MilCmdSolidColorBrush,                         48, false, TYPE_SOLIDCOLORBRUSH },
    { MilCmdLinearGradientBrush,                     84, true,  TYPE_LINEARGRADIENTBRUSH },
    { MilCmdImageBrush,                             148, false, TYPE_IMAGEBRUSH },
    { MilCmdVisualSetSize,                           24, false, TYPE_VISUAL },
    { MilCmdVisualSetRelativeOffset,                 24, false, TYPE_VISUAL },
    { MilCmdVisualSetRelativeSize,                   24, false, TYPE_VISUAL },
    { MilCmdTranslateTransform3D,                    32, false, TYPE_TRANSLATETRANSFORM3D },
    { MilCmdRotateTransform3D,                       64, false, TYPE_ROTATETRANSFORM3D },
    { MilCmdTransform3DGroup,                        12, true,  TYPE_TRANSFORM3DGROUP },
    { MilCmdEffectGroup,                             24, false, TYPE_EFFECTGROUP },
    { MilCmdVisualSetEffect,                         12, false, TYPE_VISUAL },
    { MilCmdSharedSection,                           20, false, TYPE_SHAREDSECTION },
    { MilCmdPrimitiveGroupAddPrimitives,             20, false, TYPE_PRIMITIVEGROUP },
    { MilCmdPrimitiveGroupSetDirtyRect,              12, true,  TYPE_PRIMITIVEGROUP },
    { MilCmdPrimitiveGroupSetBoundsRect,             24, false, TYPE_PRIMITIVEGROUP },
    { MilCmdCompositionSurfaceBitmap,                20, false, TYPE_COMPOSITIONSURFACEBITMAP },
    { MilCmdPrimitiveGroupAddSurfaceResources,       12, true,  TYPE_PRIMITIVEGROUP },
    { MilCmdPrimitiveGroupClearSurfaceResources,      8, false, TYPE_PRIMITIVEGROUP },
    { MilCmdWindowNodeAttachDCompTarget,             20, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeDetachDCompTarget,             12, false, TYPE_WINDOWNODE },
    { MilCmdWindowNodeSetDCompTargetClip,            16, true,  TYPE_WINDOWNODE },
    { MilCmdAnimationAddBinding,                     16, false, TYPE_BASEANIMATION },
    { MilCmdAnimationRemoveBinding,                  16, false, TYPE_BASEANIMATION },
    { MilCmdAnimationSetBeginTime,                   16, false, TYPE_ANIMATION },
    { MilCmdAnimationSetPrimitives,                  20, false, TYPE_ANIMATION },
    { MilCmdAnimationSetHandoff,                     48, false, TYPE_ANIMATION },
    { MilCmdAnimationSetPaused,                      12, false, TYPE_ANIMATION },
    { MilCmdAnimationSetSeek,                        24, false, TYPE_ANIMATION },
    { MilCmdAnimationSetInstance,                     8, false, TYPE_ANIMATION },
    { MilCmdManipulationTransformSetComponents,      56, false, TYPE_MANIPULATIONTRANSFORM },
    { MilCmdAnimationSetCallbackId,                  12, false, TYPE_ANIMATION },
    { MilCmdAnimationAddTimeEvents,                   8, true,  TYPE_ANIMATION },
    { MilCmdAnimationClearTimeEvents,                 8, false, TYPE_ANIMATION },
    { MilCmdVisualSetModes,                          36, false, TYPE_VISUAL },
    { MilCmdVisualSetModesToDefault,                  8, false, TYPE_VISUAL },
    { MilCmdRectangleGeometrySetRadii,               40, false, TYPE_RECTANGLEGEOMETRY },
    { MilCmdFilterEffectSetInputs,                   16, true,  TYPE_FILTEREFFECT },
    { MilCmdGaussianBlurEffect,                      20, false, TYPE_GAUSSIANBLUREFFECT },
    { MilCmdColorMatrixEffect,                       96, false, TYPE_COLORMATRIXEFFECT },
    { MilCmdHueRotationEffect,                       12, false, TYPE_HUEROTATIONEFFECT },
    { MilCmdSaturationEffect,                        12, false, TYPE_SATURATIONEFFECT },
    { MilCmdVisualAttachToSharedVisual,              16, false, TYPE_VISUAL },
    { MilCmdVisualDetachFromSharedVisual,             8, false, TYPE_VISUAL },
    { MilCmdVisualSetTransformParent,                16, false, TYPE_VISUAL },
    { MilCmdScaleTransform3D,                        56, false, TYPE_SCALETRANSFORM3D },
    { MilCmdRotateTransform,                         32, false, TYPE_ROTATETRANSFORM },
    { MilCmdSkewTransform,                           40, false, TYPE_SKEWTRANSFORM },
    { MilCmdComponentTransform3D,                   184, false, TYPE_COMPONENTTRANSFORM3D },
    { MilCmdGeometrySetTransform,                    56, false, TYPE_GEOMETRY },
    { MilCmdGeometryGroup,                           16, true,  TYPE_GEOMETRYGROUP },
    { MilCmdVisualSetOpacity,                        12, false, TYPE_VISUAL },
    { MilCmdVisualSetOptions,                        16, false, TYPE_VISUAL },
    { MilCmdVisualSetHeatMapMode,                    28, false, TYPE_VISUAL },
    { MilCmdVisualSetRedrawRegionMode,               12, false, TYPE_VISUAL },
    { MilCmdPrimitiveColorSetValue,                  24, false, TYPE_PRIMITIVECOLOR },
    { MilCmdPrimitiveGroupAddColorResources,         12, true,  TYPE_PRIMITIVEGROUP },
    { MilCmdPrimitiveGroupClearColorResources,        8, false, TYPE_PRIMITIVEGROUP },
    { MilCmdPrimitiveColorStateUpdate,               24, false, TYPE_PRIMITIVE },
    { MilCmdPrimitiveSurfaceStateUpdate,            104, false, TYPE_PRIMITIVE },
    { MilCmdBrightnessEffect,                        24, false, TYPE_BRIGHTNESSEFFECT },
    { MilCmdShadowEffect,                            32, false, TYPE_SHADOWEFFECT },
    { MilCmdTurbulenceEffect,                        48, false, TYPE_TURBULENCEEFFECT },
    { MilCmdFloodEffect,                             24, false, TYPE_FLOODEFFECT },
    { MilCmdArithmeticCompositeEffect,               28, false, TYPE_ARITHMETICCOMPOSITEEFFECT },
    { MilCmdLinearTransferEffect,                    60, false, TYPE_LINEARTRANSFEREFFECT },
    { MilCmdTableTransferEffect,                     28, false, TYPE_TABLETRANSFEREFFECT },
    { MilCmdTableTransferEffectUpdateTable,          16, true,  TYPE_TABLETRANSFEREFFECT },
    { MilCmdCompositeEffect,                         12, false, TYPE_COMPOSITEEFFECT },
    { MilCmdBlendEffect,                             12, false, TYPE_BLENDEFFECT },
    { MilCmdAffineTransform2DEffect,                 44, false, TYPE_AFFINETRANSFORM2DEFFECT },
    { MilCmdMetaBitmapRenderTargetSetSlicer,         32, false, TYPE_OFFSCREENRENDERTARGET },
    { MilCmdWindowNodeSetCompositionSurface,         16, false, TYPE_WINDOWNODE },
    { MilCmdHwndBitmap,                              16, false, TYPE_HWNDBITMAP },
    { MilCmdScalarSetValue,                          12, false, TYPE_SCALAR },
    { MilCmdAnimationSetTrigger,                     12, false, TYPE_ANIMATION },
    { MilCmdAnimationTriggerTrigger,                 16, false, TYPE_ANIMATIONTRIGGER },
    { MilCmdPropertyBagSetScalarProperty,            20, false, TYPE_PROPERTYBAG },
    { MilCmdPropertyBagSetVector2Property,           24, false, TYPE_PROPERTYBAG },
    { MilCmdPropertyBagSetVector3Property,           28, false, TYPE_PROPERTYBAG },
    { MilCmdPropertyBagSetVector4Property,           32, false, TYPE_PROPERTYBAG },
    { MilCmdPropertyBagSetMatrix3x2Property,         40, false, TYPE_PROPERTYBAG },
    { MilCmdPropertyBagSetMatrix4x4Property,         80, false, TYPE_PROPERTYBAG },
    { MilCmdCachedVisualImageSnapshot,                8, false, TYPE_CACHEDVISUALIMAGE },
    { MilCmdPartitionForceRender,                     4, false, TYPE_NULL },
    { MilCmdBaseExpressionSetTarget,                 32, false, TYPE_BASEEXPRESSION },
    { MilCmdBaseExpressionSetBindingBroken,          12, false, TYPE_BASEEXPRESSION },
    { MilCmdExpressionSetNodesInfo,                  52, false, TYPE_EXPRESSION },
    { MilCmdKeyframeAnimationSetKeyframeData,        40, false, TYPE_KEYFRAMEANIMATION },
    { MilCmdKeyframeAnimationAddExpressionResources, 12, true,  TYPE_KEYFRAMEANIMATION },
    { MilCmdKeyframeAnimationUpdatePlaybackState,    24, false, TYPE_KEYFRAMEANIMATION },
    { MilCmdNotificationResourceSetCallbackId,       12, false, TYPE_NOTIFICATIONRESOURCE },
    { MilCmdVisualSetPropertyChangeMask,             12, false, TYPE_VISUAL },
    { MilCmdResourceSetScalarProperty,               16, false, TYPE_NULL },
    { MilCmdResourceSetValueProperty,                80, false, TYPE_NULL },
    { MilCmdGeometrySetTransformResource,            12, false, TYPE_GEOMETRY },
    { MilCmdEffectGroupSetTransform3D,               12, false, TYPE_EFFECTGROUP },
    { MilCmdEffectGroupSetFlags,                     12, false, TYPE_EFFECTGROUP },
    { MilCmdTransformGroupAppend,                    12, true,  TYPE_TRANSFORMGROUP },
    { MilCmdTransform3DGroupAppend,                  12, true,  TYPE_TRANSFORM3DGROUP },
    { MilCmdVisualSetVisible,                        12, false, TYPE_VISUAL },
    { MilCmdRectangleGeometrySetMode,                16, false, TYPE_RECTANGLEGEOMETRY },
    { MilCmdVisualReferenceController,               12, false, TYPE_VISUALREFERENCECONTROLLER },
    { MilCmdSpriteVisualSetBrush,                    12, false, TYPE_VISUAL },
    { MilCmdColorBrushSetColor,                      24, false, TYPE_COLORBRUSH },
    { MilCmdSurfaceBrushSetSurface,                  28, false, TYPE_SURFACEBRUSH },
    { MilCmdSurfaceBrushSetStretch,                  12, false, TYPE_SURFACEBRUSH },
    { MilCmdSurfaceBrushSetAlignment,                16, false, TYPE_SURFACEBRUSH },
    { MilCmdSurfaceBrushSetTransform,                12, false, TYPE_SURFACEBRUSH },
    { MilCmdSurfaceBrushSetInterpolation,            12, false, TYPE_SURFACEBRUSH },
    { MilCmdNineGridBrushSetSource,                  12, false, TYPE_NINEGRIDBRUSH },
    { MilCmdNineGridBrushSetInset,                   16, false, TYPE_NINEGRIDBRUSH },
    { MilCmdNineGridBrushSetHollow,                  12, false, TYPE_NINEGRIDBRUSH },
    { MilCmdMaskBrushSetSource,                      12, false, TYPE_MASKBRUSH },
    { MilCmdMaskBrushSetMask,                        12, false, TYPE_MASKBRUSH },
    { MilCmdEffectBrushSetInput,                     16, false, TYPE_EFFECTBRUSH },
    { MilCmdEffectBrushSetPropertySet,               12, false, TYPE_EFFECTBRUSH },
    { MilCmdRegionGeometrySetRects,                  12, true,  TYPE_REGIONGEOMETRY },
    { MilCmdBaseExpressionSetTarget19041,            40, false, TYPE_BASEEXPRESSION },
    { MilCmdExpressionSetReferenceInfo,              16, true,  TYPE_EXPRESSION },
    { MilCmdExpressionSetSources,                    16, true,  TYPE_EXPRESSION },
    { MilCmdExpressionSetNodesInfo19041,             44, false, TYPE_EXPRESSION },
    { MilCmdKeyframeAnimationSetKeyframeData19041,   52, false, TYPE_KEYFRAMEANIMATION },
    { MilCmdKeyframeAnimationSetPlaybackRate,        12, false, TYPE_KEYFRAMEANIMATION },
    { MilCmdKeyframeAnimationSetProgress,            12, false, TYPE_KEYFRAMEANIMATION },
    { MilCmdCompositionSetBackdropGlass,             52, false, TYPE_NULL },
    { MilCmdInteractionSetInputSink,                 32, false, TYPE_INTERACTION },
    { MilCmdInteractionSetMouseConfiguration,        12, false, TYPE_INTERACTION },
    { MilCmdVisualSetInteraction,                    12, false, TYPE_VISUAL },
    { MilCmdVisualSetWindowBackgroundTreatment,      12, false, TYPE_VISUAL },
    { MilCmdResourceSetUInt,                         16, false, TYPE_NULL },
    { MilCmdResourceSetReference,                    16, false, TYPE_NULL },
    { MilCmdResourceSetArray,                        20, true,  TYPE_NULL },
    { MilCmdSurfaceBrushSetSnapToPixels,             12, false, TYPE_SURFACEBRUSH },
    { MilCmdEffectTemplate,                          20, false, TYPE_EFFECTTEMPLATE },
    { MilCmdEffectBrushSetTemplate,                  12, false, TYPE_EFFECTBRUSH },
    { MilCmdKeyframeAnimationSetPathData,            16, true,  TYPE_KEYFRAMEANIMATION },
    { MilCmdKeyframeAnimationSetProgressBehavior,    12, false, TYPE_KEYFRAMEANIMATION },
    { MilCmdKeyframeAnimationSetSeekState,           28, false, TYPE_KEYFRAMEANIMATION },
    { MilCmdNaturalAnimationSetBounceParameters,     16, false, TYPE_NATURALANIMATION },
    { MilCmdNaturalAnimationSetCommonParameters,     32, false, TYPE_NATURALANIMATION },
    { MilCmdNaturalAnimationSetSpringParameters,     16, false, TYPE_NATURALANIMATION },
    { MilCmdBaseExpressionAddInitialValueExpressions, 12, true, TYPE_BASEEXPRESSION },
    { MilCmdBaseExpressionSetInitialValueExpression,  8, false, TYPE_BASEEXPRESSION },
    { MilCmdInteractionTrackerSetRequestedPosition, 28, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerSetRequestedDeltaPosition, 28, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerSetRequestedScale,    24, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerSetPositionAnimation, 32, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerSetScaleAnimation,    32, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerApplyPositionImpulse, 20, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerApplyScaleImpulse,    24, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerApplyPositionShift,   12, true,  TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerSetCallbackMask,      12, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerSetDecayRates,        20, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerSetInertiaModifiers,  20, true,  TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerSetCenterPointX,      12, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerSetCenterPointY,      12, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerDwmStarted,           24, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionTrackerDwmRestartCompleted,   8, false, TYPE_INTERACTIONTRACKER },
    { MilCmdConditionalExpressionAddConditions,     12, true,  TYPE_CONDITIONALEXPRESSION },
    { MilCmdConditionalExpressionSetDefault,        12, false, TYPE_CONDITIONALEXPRESSION },
    { MilCmdConditionalExpressionSetSelection,      12, false, TYPE_CONDITIONALEXPRESSION },
    { MilCmdInteractionTrackerSetBinding,           16, false, TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionSetProcess,                  12, false, TYPE_INTERACTION },
    { MilCmdInteractionSetPointerConfiguration,     20, false, TYPE_INTERACTION },
    { MilCmdInteractionSetRails,                    16, false, TYPE_INTERACTION },
    { MilCmdInteractionCapture,                     24, false, TYPE_INTERACTION },
    { MilCmdInteractionSourceSetModifiers,          28, false, TYPE_INTERACTIONSOURCE },
    { MilCmdInteractionSourceSetSettings,           32, false, TYPE_INTERACTIONSOURCE },
    { MilCmdInteractionTrackerSetSources,           12, true,  TYPE_INTERACTIONTRACKER },
    { MilCmdInteractionSetHoverSource,              12, false, TYPE_INTERACTION },
};

// ---------------------------------------------------------------------------------------------------------------------
// Command structs. The channel commands are sent by dwmcore's own client side (CMilMasterHandleTable,
// CConnectionContext); the others come with their handlers (layer 5).

struct MILCMD_TRANSPORT_SYNCFLUSH
{
    UINT type;                  // MilCmdTransportSyncFlush
};
static_assert(sizeof(MILCMD_TRANSPORT_SYNCFLUSH) == 4, "MILCMD_TRANSPORT_SYNCFLUSH");

struct MILCMD_TRANSPORT_DESTROYRESOURCESONCHANNEL
{
    UINT type;                  // MilCmdTransportDestroyResourcesOnChannel
    UINT channelId;             // the channel whose resources go (CConnectionContext::CloseChannelForced)
};
static_assert(sizeof(MILCMD_TRANSPORT_DESTROYRESOURCESONCHANNEL) == 8, "MILCMD_TRANSPORT_DESTROYRESOURCESONCHANNEL");

struct MILCMD_CHANNEL_CREATERESOURCE
{
    UINT type;                  // MilCmdChannelCreateResource
    HMIL_RESOURCE handle;
    MIL_RESOURCE_TYPE resType;
};
static_assert(sizeof(MILCMD_CHANNEL_CREATERESOURCE) == 12, "MILCMD_CHANNEL_CREATERESOURCE");

struct MILCMD_CHANNEL_DELETERESOURCE
{
    UINT type;                  // MilCmdChannelDeleteResource
    HMIL_RESOURCE handle;
    MIL_RESOURCE_TYPE resType;
};
static_assert(sizeof(MILCMD_CHANNEL_DELETERESOURCE) == 12, "MILCMD_CHANNEL_DELETERESOURCE");

struct MILCMD_CHANNEL_DUPLICATEHANDLE
{
    UINT type;                  // MilCmdChannelDuplicateHandle
    HMIL_RESOURCE original;
    UINT targetChannel;         // the channel id the duplicate lives in
    HMIL_RESOURCE duplicate;
};
static_assert(sizeof(MILCMD_CHANNEL_DUPLICATEHANDLE) == 16, "MILCMD_CHANNEL_DUPLICATEHANDLE");

// ---------------------------------------------------------------------------------------------------------------------
// Marshal types (MilChannel_GetMarshalType; CComposition +0x198 gates commands on it, docs/dwmcore.md section 5).

namespace MilMarshalType
{
    enum Enum
    {
        SameThread  = 1,    // (guess: names) in-process, same thread
        CrossThread = 2,    // in-process, the client's thread and the partition thread (CMilCrossThreadTransport)
        Remote      = 4,    // Windows 7's CMilTsTransport, gone (../../docs/rdp-plan.md D8): never seen; nor is 3
    };
}

// The scheduler CPartitionManager runs (names are guesses): dwmredir starts with 1, dwm.exe switches to 3.
namespace MilScheduleType
{
    enum Enum
    {
        Thread = 1,             // CPartitionThread: renders when there is work
        Timer = 2,              // CPartitionScheduler: also wakes on a 1 ms waitable timer
        VerticalBlank = 3,      // CPartitionVerticalBlankScheduler: the vblank-paced frame loop
    };
}
// The tile brush parameters (MILCMD_IMAGEBRUSH; CTileBrushUtils uses them in layer 9). Names and values from WPF.
namespace MilStretch { enum Enum { None = 0, Fill = 1, Uniform = 2, UniformToFill = 3 }; }
namespace MilHorizontalAlignment { enum Enum { Left = 0, Center = 1, Right = 2 }; }
namespace MilVerticalAlignment { enum Enum { Top = 0, Center = 1, Bottom = 2 }; }
namespace MilTileMode { enum Enum { None = 0, FlipX = 1, FlipY = 2, FlipXY = 3, Tile = 4 }; }
namespace MilCachingHint { enum Enum { Unspecified = 0, Cache = 1 }; }

// The brushes' viewport and gradient point units: RelativeToBoundingBox (1) is read by the brushes' NeedsBounds and
// HasRealizationContextChanged.
namespace MilBrushMappingMode
{
    enum Enum
    {
        Absolute = 0,
        RelativeToBoundingBox = 1,
    };
}

// Geometry (layer 2). CScanner::SetFillMode / CChain::Initialize test for Winding == 1.
namespace MilFillMode
{
    enum Enum
    {
        Alternate = 0,
        Winding = 1,
    };
}

// The path geometry wire format (MILCMD_PATHGEOMETRY's payload, docs/PathGeometryData.md and PathFigureData.md). Names
// and flags from WPF's MilPathGeometry / MilPathFigure / MilSegment*, checked against PathGeometryData's and
// PathFigureData's reads.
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

// CShapeBase::Combine. The values are confirmed by CBoolean::CBooleanClassifier (docs/CBoolean.md).
namespace MilCombineMode
{
    enum Enum
    {
        Union = 0,
        Intersect = 1,
        Xor = 2,
        Exclude = 3,
    };
}

// The gradient brushes (CMILBrushGradient, CGradientTextureGenerator). Names from WPF.
namespace MilGradientWrapMode
{
    enum Enum
    {
        Extend = 0,     // pad: the end colours continue past the ends
        Flip = 1,       // reflect
        Tile = 2,       // repeat
    };
}

namespace MilColorInterpolationMode
{
    enum Enum
    {
        ScRgbLinearInterpolation = 0,   // interpolate linear colours, encode each texel to sRGB
        SRgbLinearInterpolation = 1,    // convert the stops to sRGB first, interpolate those
    };
}

// CMILBrushBitmap::SetWrapMode accepts Extend (0) only. Names from WPF.
namespace MilBitmapWrapMode
{
    enum Enum
    {
        Extend = 0,
        FlipX = 1,
        FlipY = 2,
        FlipXY = 3,
        Tile = 4,
        Border = 5,
        // OpenDWM (docs/dcomp-plan.md D7c): D2D's extend modes, one per axis, that Windows 7's modes lack: clamped
        // (extended) along one axis, wrapped (tiled) or mirrored (flipped) along the other; x's first.
        ExtendXTileY = 0x10,
        ExtendXFlipY = 0x11,
        TileXExtendY = 0x12,
        FlipXExtendY = 0x13,
    };
}

// CMILBrushBitmap::SetSourceModifications (bit 2 is cleared when the colour key is empty). Names (guess).
namespace MilSourceModification
{
    enum FlagsEnum
    {
        None = 0,
        RemoveAlpha = 1,        // (guess: name) the source is drawn opaque (CHwShaderPipelineBuilder::Set_Texture: MakeOpaque)
        ColorKey = 2,
    };
}

// ---------------------------------------------------------------------------------------------------------------------
// Transport packets (CTransportCmdPacker). Every packet starts with {type, size}; size counts the whole packet. The
// client's requests are 16 bytes ({type, size, two DWORDs}); notifications are 76 bytes plus data: a MIL_MESSAGE at
// +16 and the data at +76.

struct UCE_RDP_HEADER
{
    UINT cmdType;   // UCE_PACKET_TYPE
    UINT cbSize;
};

// The 32-byte transport description (CConnectionHelpers::CreateTransportParameters; dwmredir builds its own and passes
// sizeof = 32 to MilTransport_Create). Names (guess).
struct MIL_TRANSPORT_PARAMETERS
{
    UINT type;              // +0x00 1 cross-thread (CMilCrossThreadTransport); 0 = default (1). Windows 7's 2, TS, is gone (D8)
    BOOL fGroup;            // +0x04 wrap the transport in a CMILTransportGroup
    UINT marshalType;       // +0x08 MilMarshalType for type 1; 0 = default (CrossThread)
    DWORD generation;       // +0x0C DwmGetTransportAttributes' generation: the hello packet's generation
    BOOL fConnected;        // +0x10 DwmGetTransportAttributes' fIsConnected (1 when the query is unsupported)
    BOOL fIsDwm;            // +0x14 hello flag 1 (dwmredir sets it)
    BOOL fIsHost;           // +0x18 hello flag 2
    UINT reserved;          // +0x1C
};
static_assert(sizeof(MIL_TRANSPORT_PARAMETERS) == 32, "MIL_TRANSPORT_PARAMETERS");

// The packet types (the PDB's MilRdpControl::Enum, the first argument of CTransportCmdPacker::AllocateNotification).
// Names (guess) except where the packer's method names give them.
namespace MilRdpControl
{
    enum Enum
    {
        VersionRequest          = 1,    // {1, 16, 0, 0}
        VersionAnnouncement     = 2,    // {2, 16, MIL_SDK_VERSION, 0}
        Hello                   = 3,    // {3, 16, generation, flags}; flag 1 = the DWM's connection, 2 = host connection
        ShutdownChannels        = 4,    // shut down all channels
        ChannelCreate           = 5,    // {5, 16, channelId, parentChannelId}
        ChannelDestroy          = 6,    // {6, 16, channelId, 0}
        Batch                   = 7,    // {7, 16 + cb, channelId, 0, items...}
        BatchPointer            = 8,    // {8, 24, channelId, 0, CMilCommandBatch *}: marshal types <= 2 (same process)
        ControlNotification     = 9,    // {9, 76 + cb, 0, 0, MIL_MESSAGE, data}
        ChannelNotification     = 10,   // {10, 76 + cb, channelId, 0, MIL_MESSAGE, data}
        BroadcastNotification   = 11,   // as 10, to every channel with the receive-broadcast flag
        SfmEvent                = 12,   // {12, 16, channelId, fSet}
    };
}

// Message classes (MIL_MESSAGE.type) seen in dwmcore. (guess: names)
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
        // OpenDWM's (0x4F00-0x4FFF): an animation's notifications to its application (CMilAnimationDuce;
        // docs/dcomp-plan.md D3). The decoder's channels send them on (platform/AppMessages.h).
        AnimationTimeEvent      = 0x4F00,   // its time passed a time event: {callback id, the event's two values}
        AnimationHandoffValue   = 0x4F01,   // its handoff resolved: {callback id, the value}
        // OpenDWM's (D7e4): an expression's or a keyframe animation's state (CMilBaseExpressionDuce), and a visual's
        // property that changed (CMilVisual). The decoder's channels send them on too.
        ExpressionStateChange   = 0x4F02,   // {callback id, MilExpressionEvent, value type, the value's floats}
        PropertyChange          = 0x4F03,   // {callback id, property, value type, its floats}
        // OpenDWM's: an interaction tracker's states and values (CMilInteractionTrackerDuce), sent on likewise.
        InteractionTrackerChange = 0x4F04,  // {callback id, MilInteractionTrackerCallback, request id, the values}
    };
}

// OpenDWM: the state an expression or a keyframe animation tells its application of (10240's AnimationEventType).
namespace MilExpressionEvent
{
    enum Enum : UINT
    {
        Completed = 1,          // the keyframe animation reached its end
        Stopped = 2,            // the keyframe animation that ran was stopped
        Started = 4,            // the keyframe animation runs (a state, not sent)
        BindingBroken = 8,      // the target let go of
        NoTarget = 16,          // SETTARGET without a target, when there was none
    };
}

// OpenDWM: what an interaction tracker tells its application (19041's CInteractionTracker, CoreUICallSend's message 8).
namespace MilInteractionTrackerCallback
{
    enum Enum : UINT
    {
        ValuesChanged = 0,      // the kinds
        Inertia = 1,
        RequestIgnored = 2,
        Idle = 3,
        Interacting = 4,
        CustomAnimation = 5,
        MaskStates = 1 << 0,    // MILCMD_INTERACTIONTRACKER_SETCALLBACKMASK's
        MaskValuesChanged = 1 << 1,
        MaskRequestIgnored = 1 << 12,
    };
}

// ... each {x, y, z, scale}. ValuesChanged: the position and the scale in the first. Inertia: the velocity, where it
// comes to rest by itself, and where it does.
struct MilInteractionTrackerValues
{
    float rgrgf[3][4];
    bool fPositionRests;        // the last one's position is known, and its scale
    bool fScaleRests;
    bool fImpulse;              // it is not a user's
};

// 60 bytes: the copy size of CMilChannel::PeekNextMessage and the notification header (76 = 16 + 60). Packed to 4: the
// data pointer of a reply sits at +16 and the message is 60 bytes, not 64. The union after the type is laid out per
// class.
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
        // CaptureBitsReply to a magnifier target's capture (CSlaveOffScreenRenderTarget): reply's fields, then
        // PORT10: OpenDWM's slices a slicer took (docs/magnifier-plan.md §8; 10240 sends them at +0x0C).
        struct
        {
            HRESULT hr;             // +0x08
            UINT cbData;            // +0x0C
            const void *pvData;     // +0x10
            UINT cSlices;           // +0x18
        } magnifierReply;
        // CaptureBitsReply: the pixels in a file mapping (Windows 7's TS transport, gone with ../../docs/rdp-plan.md
        // D8, carried them inline; CConnectionContext still translates).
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
        // AnimationTimeEvent (OpenDWM).
        struct
        {
            UINT callbackId;        // +0x08 MILCMD_ANIMATION_SETCALLBACKID's
            UINT rgValue[2];        // +0x0C the event's (MilAnimationTimeEvent)
        } animationTimeEvent;
        // AnimationHandoffValue (OpenDWM).
        struct
        {
            UINT callbackId;        // +0x08
            float value;            // +0x0C
        } animationHandoffValue;
        // ExpressionStateChange (OpenDWM). The value can be a 4x4 matrix, larger than the message: pValue points at the
        // sender's floats, which last as long as the call. Only the decoder's channels send it on; a client channel
        // drops it (CMilServerChannel::PostMessageToChannel).
        struct
        {
            UINT callbackId;        // +0x08 MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID's
            UINT event;             // +0x0C MilExpressionEvent
            UINT valueType;         // +0x10 MilExpressionType
            UINT reserved;
            const float *pValue;    // +0x18 GetExpressionTypeChannelCount(valueType) floats
        } expressionStateChange;
        // PropertyChange (OpenDWM): a visual's offset (a vector3) or size (a vector2).
        struct
        {
            UINT callbackId;        // +0x08
            UINT property;          // +0x0C MilAnimatedProperty
            UINT valueType;         // +0x10 MilExpressionType
            float rgf[3];           // +0x14
        } propertyChange;
        // InteractionTrackerChange (OpenDWM). The values last as long as the call, as an expression's.
        struct
        {
            UINT callbackId;        // +0x08
            UINT callback;          // +0x0C MilInteractionTrackerCallback
            INT requestId;          // +0x10
            UINT fFromBinding;      // +0x14 a state's: the tracker follows one it is bound to
            const MilInteractionTrackerValues *pValues;     // +0x18 ValuesChanged, Inertia
        } interactionTrackerChange;
        // HostEvent15: the value at +0x08.
        BYTE data[52];
    };
};
#pragma pack(pop)
static_assert(sizeof(MIL_MESSAGE) == 60, "MIL_MESSAGE");
static_assert(offsetof(MIL_MESSAGE, reply.cbData) == 0x0C, "MIL_MESSAGE");
static_assert(offsetof(MIL_MESSAGE, reply.pvData) == 0x10, "MIL_MESSAGE");
static_assert(offsetof(MIL_MESSAGE, captureBits.hr) == 0x18, "MIL_MESSAGE");
static_assert(offsetof(MIL_MESSAGE, magnifierReply.cSlices) == 0x18, "MIL_MESSAGE");
static_assert(offsetof(MIL_MESSAGE, memoryUsage.cbTotal) == 0x0C, "MIL_MESSAGE");

const UINT c_cbNotificationHeader = 16 + sizeof(MIL_MESSAGE);
static_assert(c_cbNotificationHeader == 76, "notification header");

// ---------------------------------------------------------------------------------------------------------------------
// Types of the remaining export signatures (the PDB's decorated names, src/dwmcore.def).

struct MilPointAndSizeD { double X, Y, Width, Height; };
static_assert(sizeof(MilPointAndSizeD) == 32, "MilPointAndSizeD");

#ifndef D3DMATRIX_DEFINED
typedef struct _D3DMATRIX
{
    float m[4][4];
} D3DMATRIX;
#define D3DMATRIX_DEFINED
#endif

namespace CoordinateSpace
{
    struct Local3D;
    struct PageInPixels;
    struct BaseSampling;
    struct RealizationSampling;
    struct IdealSampling;
    struct LocalRenderingHPC;
    struct DeviceHPC;
}
template <typename InSpace, typename OutSpace> class CMatrix;
template <typename Space> class CRectF;
class CMilPointAndSize3F;

// ---------------------------------------------------------------------------------------------------------------------
// Exports. C++ functions in the original (the PDB keeps their decorated names), exported undecorated; dwmcore.def maps
// each name to the decorated symbol, so a declaration that does not match the original's signature fails to link.
// MILCreateFactory is extern "C". The three folded exports (Globals.md section 2.9) have no PDB symbol in dwmcore;
// the signatures of MilTransport_AddRef and MilCoreClientIsDwm come from dwmredir's PDB, which imports them.

HRESULT MilChannel_AppendCommandData(MIL_CHANNEL__ *pChannel, void *pvData, UINT cbData);
HRESULT MilChannel_BeginCommand(MIL_CHANNEL__ *pChannel, void *pvCommand, UINT cbCommand, UINT cbExtra);
HRESULT MilChannel_CommitChannel(MIL_CHANNEL__ *pChannel);
HRESULT MilChannel_EndCommand(MIL_CHANNEL__ *pChannel);
HRESULT MilChannel_FreeSyncCommandReplay(MIL_CHANNEL__ *pChannel, MIL_MESSAGE *pReply, UINT cbReply);
HRESULT MilChannel_GetMarshalType(MIL_CHANNEL__ *pChannel, MilMarshalType::Enum *pType);
HRESULT MilChannel_SendSyncCommand(const void *pvCommand, UINT cbCommand, MIL_CHANNEL__ *pChannel, MIL_MESSAGE *pReply,
                                   UINT cbReply);
HRESULT MilChannel_SetNotificationWindow(MIL_CHANNEL__ *pChannel, HWND hwnd, UINT message);
HRESULT MilChannel_SetReceiveBroadcastMessages(MIL_CHANNEL__ *pChannel, bool fReceive);
ULONG MilCommandTransport_AddRef(HMIL_COMMANDTRANSPORT__ *pTransport);
ULONG MilCommandTransport_Release(HMIL_COMMANDTRANSPORT__ *pTransport);
HRESULT MilCompositionEngine_DeinitializePartitionManager();
HRESULT MilCompositionEngine_GetComposedEventId(UINT *pId);
HRESULT MilCompositionEngine_GetFeedbackReader(void **ppReader);
HRESULT MilCompositionEngine_InitializePartitionManager(int priority, void *pv, MilScheduleType::Enum scheduleType);
HRESULT MilCompositionEngine_UpdateSchedulerSettings(int priority, MilScheduleType::Enum scheduleType);
HRESULT MilComposition_PeekNextMessage(MIL_CHANNEL__ *pChannel, MIL_MESSAGE *pMessage, unsigned __int64 cbMessage,
                                       int *pfMessageRetrieved);
HRESULT MilComposition_SyncFlush(MIL_CHANNEL__ *pChannel);
HRESULT MilComposition_WaitForNextMessage(MIL_CHANNEL__ *pChannel, DWORD nCount, void *const *pHandles, int bWaitAll,
                                          DWORD dwTimeout, DWORD *pdwResult);
HRESULT MilConnectionManager_NotifyHostEvent(HMIL_CONNECTIONMANAGER__ *pManager, MilMessageClass::Enum messageClass,
                                             long value);
HRESULT MilConnection_ClearSfmEventOnPartition(HMIL_CONNECTION__ *pConnection, MIL_CHANNEL__ *pChannel);
HRESULT MilConnection_CreateChannel(HMIL_CONNECTION__ *pConnection, MIL_CHANNEL__ *pParent, MIL_CHANNEL__ **ppChannel);
HRESULT MilConnection_DestroyChannel(MIL_CHANNEL__ *pChannel);
HRESULT MilConnection_HandleSfmEventOnPartition(HMIL_CONNECTION__ *pConnection, MIL_CHANNEL__ *pChannel);
HRESULT MilCrossThreadPacketTransport_Create(HMIL_CONNECTIONMANAGER__ *pManager, MilMarshalType::Enum marshalType,
                                             HMIL_COMMANDTRANSPORT__ **ppTransport);
HRESULT MilPlayer_Create(HMIL_PLAYER__ **ppPlayer);
HRESULT MilPlayer_Process(HMIL_PLAYER__ *pPlayer, const BYTE *pb1, const BYTE *pb2, const BYTE *pb3, UINT cb);
HRESULT MilResource_CreateOrAddRefOnChannel(MIL_CHANNEL__ *pChannel, MIL_RESOURCE_TYPE type, HMIL_RESOURCE *phResource);
HRESULT MilResource_DuplicateHandle(MIL_CHANNEL__ *pSourceChannel, HMIL_RESOURCE hOriginal, MIL_CHANNEL__ *pTargetChannel,
                                    HMIL_RESOURCE *phDuplicate);
HRESULT MilResource_ReleaseOnChannel(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hResource, int *pfDeleted);
HRESULT MilResource_SendCommand(void *pvCommand, UINT cbCommand, MIL_CHANNEL__ *pChannel);
HRESULT MilResource_SendCommandBitmapSource(HMIL_RESOURCE hResource, IMILBitmapSource *pBitmapSource, int fFlagA,
                                            int fFlagB, MIL_CHANNEL__ *pChannel);
HRESULT MilTransport_Close(HMIL_COMMANDTRANSPORT__ *pTransport);
HRESULT MilTransport_Create(HMIL_CONNECTIONMANAGER__ *pManager, MIL_TRANSPORT_PARAMETERS *pParameters,
                            unsigned __int64 cbParameters, HMIL_CONNECTION__ **ppConnection);
HRESULT MilTransport_CreateFromPacketTransport(HMIL_CONNECTIONMANAGER__ *pManager, HMIL_COMMANDTRANSPORT__ *pTransport,
                                               HMIL_CONNECTION__ **ppConnection);
HRESULT MilTransport_CreateSurfaceManager(IMilRedirectedGDISurfaceManager **ppSurfaceManager);
HRESULT MilTransport_CreateTransportParameters(bool fFlag, int *p2, UINT *p3, MIL_TRANSPORT_PARAMETERS **ppParameters,
                                               unsigned __int64 *pFlags);
HRESULT MilTransport_DisconnectTransport(HMIL_CONNECTION__ *pConnection);
HRESULT MilTransport_InitializeConnectionManager(IMilRedirectedGDISurfaceManager *pSurfaceManager,
                                                 HMIL_CONNECTIONMANAGER__ **ppManager);
HRESULT MilTransport_Open(HMIL_COMMANDTRANSPORT__ *pTransport, IMilNotificationTransport *pNotify);
HRESULT MilTransport_PostPacket(HMIL_COMMANDTRANSPORT__ *pTransport, UCE_RDP_HEADER *pPacket);
ULONG MilTransport_AddRef(HMIL_CONNECTION__ *pConnection);
ULONG MilTransport_Release(HMIL_CONNECTION__ *pConnection);
HRESULT MilTransport_ShutDownConnectionManager(HMIL_CONNECTIONMANAGER__ *pManager);
void MilUtility_GetTileBrushMapping(const D3DMATRIX *pTransform, const D3DMATRIX *pRelativeTransform,
                                    MilStretch::Enum stretch, MilHorizontalAlignment::Enum alignX,
                                    MilVerticalAlignment::Enum alignY, MilBrushMappingMode::Enum viewportUnits,
                                    MilBrushMappingMode::Enum viewboxUnits, const MilPointAndSizeD *pShapeBounds,
                                    const MilPointAndSizeD *pContentBounds, MilPointAndSizeD *pViewport,
                                    MilPointAndSizeD *pViewbox, D3DMATRIX *pContentToViewport, int *pfBrushIsEmpty);
HRESULT MilVersionCheck(UINT uiVersion);
HRESULT MilVisualTarget_AttachToHwnd(HWND hwnd);
HRESULT MilVisualTarget_DetachFromHwnd(HWND hwnd);
void SetMilPerfInstrumentationFlags(UINT flags);
void MilCoreClientIsDwm();
HRESULT MIL3DCalcBrushToIdealSampleSpace(const CMatrix<CoordinateSpace::Local3D, CoordinateSpace::PageInPixels> *pWorldTransform,
                                         const CMilPointAndSize3F *pBounds,
                                         const CRectF<CoordinateSpace::BaseSampling> *pSampleBounds,
                                         CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::IdealSampling> *pOut);
HRESULT MIL3DCalcProjected2DBounds(const CMatrix<CoordinateSpace::Local3D, CoordinateSpace::PageInPixels> *pWorldTransform,
                                   const CMilPointAndSize3F *pBounds, CRectF<CoordinateSpace::PageInPixels> *pOut);

extern "C" {
HRESULT MILCreateFactory(CMILFactory **ppFactory, int version);
// No client imports it and no PDB names it; the body is `return S_OK` (Globals.md 2.9).
HRESULT MilConnection_RecordUCE();
}

// ---------------------------------------------------------------------------------------------------------------------
// Resource commands (layer 5). Each starts with {type, handle}; the handle is the resource the dispatcher looked up
// (g_rgMilCommandInfo's handleType). Handles of other resources inside a command are resolved by its handler.

// A 3x2 matrix of doubles: {m11, m12, m21, m22, dx, dy}.
struct _MilMatrix3x2D
{
    double S_11, S_12, S_21, S_22, DX, DY;
};
static_assert(sizeof(_MilMatrix3x2D) == 48, "_MilMatrix3x2D");

// A 5x5 colour matrix (row vectors: [r g b a 1] * M; row 4 is the offset row).
struct MilColorTransform
{
    float m[5][5];
};
static_assert(sizeof(MilColorTransform) == 100, "MilColorTransform");

struct MILCMD_DOUBLERESOURCE
{
    UINT type;                  // MilCmdDoubleResource
    HMIL_RESOURCE handle;
    double value;               // +0x08
};
static_assert(sizeof(MILCMD_DOUBLERESOURCE) == 16, "MILCMD_DOUBLERESOURCE");

struct MILCMD_COLORRESOURCE
{
    UINT type;                  // MilCmdColorResource
    HMIL_RESOURCE handle;
    D3DCOLORVALUE value;        // +0x08
};
static_assert(sizeof(MILCMD_COLORRESOURCE) == 24, "MILCMD_COLORRESOURCE");

struct MILCMD_POINTRESOURCE
{
    UINT type;                  // MilCmdPointResource
    HMIL_RESOURCE handle;
    MilPoint2D value;           // +0x08
};
static_assert(sizeof(MILCMD_POINTRESOURCE) == 24, "MILCMD_POINTRESOURCE");

struct MILCMD_RECTRESOURCE
{
    UINT type;                  // MilCmdRectResource
    HMIL_RESOURCE handle;
    MilPointAndSizeD value;     // +0x08
};
static_assert(sizeof(MILCMD_RECTRESOURCE) == 40, "MILCMD_RECTRESOURCE");

struct MILCMD_SIZERESOURCE
{
    UINT type;                  // MilCmdSizeResource
    HMIL_RESOURCE handle;
    MilSizeD value;             // +0x08
};
static_assert(sizeof(MILCMD_SIZERESOURCE) == 24, "MILCMD_SIZERESOURCE");

struct MILCMD_MATRIXRESOURCE
{
    UINT type;                  // MilCmdMatrixResource
    HMIL_RESOURCE handle;
    _MilMatrix3x2D value;       // +0x08
};
static_assert(sizeof(MILCMD_MATRIXRESOURCE) == 56, "MILCMD_MATRIXRESOURCE");

struct MILCMD_COLORTRANSFORMRESOURCE
{
    UINT type;                  // MilCmdColorTransformResource
    HMIL_RESOURCE handle;
    MilColorTransform value;    // +0x08
};
static_assert(sizeof(MILCMD_COLORTRANSFORMRESOURCE) == 108, "MILCMD_COLORTRANSFORMRESOURCE");

// The commands below are packed to 4 like the client's (several have a double after an odd number of DWORDs, or end
// on a DWORD after doubles).
#pragma pack(push, 4)

// Transforms. The animation handles are double (matrix: 3x2 matrix) value resources, or 0.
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

struct MILCMD_SCALETRANSFORM
{
    UINT type;                  // MilCmdScaleTransform
    HMIL_RESOURCE handle;
    double scaleX;              // +0x08
    double scaleY;              // +0x10
    double centerX;             // +0x18
    double centerY;             // +0x20
    HMIL_RESOURCE hScaleXAnimations;    // +0x28
    HMIL_RESOURCE hScaleYAnimations;    // +0x2C
    HMIL_RESOURCE hCenterXAnimations;   // +0x30
    HMIL_RESOURCE hCenterYAnimations;   // +0x34
};
static_assert(sizeof(MILCMD_SCALETRANSFORM) == 56, "MILCMD_SCALETRANSFORM");

struct MILCMD_MATRIXTRANSFORM
{
    UINT type;                  // MilCmdMatrixTransform
    HMIL_RESOURCE handle;
    _MilMatrix3x2D matrix;      // +0x08
    HMIL_RESOURCE hMatrixAnimations;    // +0x38
};
static_assert(sizeof(MILCMD_MATRIXTRANSFORM) == 60, "MILCMD_MATRIXTRANSFORM");

// Followed by cbChildren bytes of transform handles.
struct MILCMD_TRANSFORMGROUP
{
    UINT type;                  // MilCmdTransformGroup
    HMIL_RESOURCE handle;
    UINT cbChildren;            // +0x08 the size of the handle array, in bytes
};
static_assert(sizeof(MILCMD_TRANSFORMGROUP) == 12, "MILCMD_TRANSFORMGROUP");

// OpenDWM's 3D transforms and effect group (docs/dcomp-plan.md D2c): 10240's commands, the same layouts.
struct MILCMD_TRANSLATETRANSFORM3D
{
    UINT type;                  // MilCmdTranslateTransform3D
    HMIL_RESOURCE handle;
    double x;                   // +0x08
    double y;                   // +0x10
    double z;                   // +0x18
};
static_assert(sizeof(MILCMD_TRANSLATETRANSFORM3D) == 32, "MILCMD_TRANSLATETRANSFORM3D");

struct MILCMD_ROTATETRANSFORM3D
{
    UINT type;                  // MilCmdRotateTransform3D
    HMIL_RESOURCE handle;
    double angle;               // +0x08 degrees
    double axisX;               // +0x10
    double axisY;               // +0x18
    double axisZ;               // +0x20
    double centerX;             // +0x28
    double centerY;             // +0x30
    double centerZ;             // +0x38
};
static_assert(sizeof(MILCMD_ROTATETRANSFORM3D) == 64, "MILCMD_ROTATETRANSFORM3D");

struct MILCMD_SCALETRANSFORM3D
{
    UINT type;                  // MilCmdScaleTransform3D
    HMIL_RESOURCE handle;
    double scaleX;              // +0x08
    double scaleY;              // +0x10
    double scaleZ;              // +0x18
    double centerX;             // +0x20
    double centerY;             // +0x28
    double centerZ;             // +0x30
};
static_assert(sizeof(MILCMD_SCALETRANSFORM3D) == 56, "MILCMD_SCALETRANSFORM3D");

// OpenDWM's 2D rotation and skew (docs/dcomp-plan.md D7a): 10240's commands, the same layouts.
struct MILCMD_ROTATETRANSFORM
{
    UINT type;                  // MilCmdRotateTransform
    HMIL_RESOURCE handle;
    double angle;               // +0x08 degrees
    double centerX;             // +0x10
    double centerY;             // +0x18
};
static_assert(sizeof(MILCMD_ROTATETRANSFORM) == 32, "MILCMD_ROTATETRANSFORM");

struct MILCMD_SKEWTRANSFORM
{
    UINT type;                  // MilCmdSkewTransform
    HMIL_RESOURCE handle;
    double angleX;              // +0x08 degrees
    double angleY;              // +0x10 degrees
    double centerX;             // +0x18
    double centerY;             // +0x20
};
static_assert(sizeof(MILCMD_SKEWTRANSFORM) == 40, "MILCMD_SKEWTRANSFORM");

// OpenDWM's 3D transform of components (docs/dcomp-plan.md D7a): 10240's command, the same layout.
struct MILCMD_COMPONENTTRANSFORM3D
{
    UINT type;                  // MilCmdComponentTransform3D
    HMIL_RESOURCE handle;
    double rgCenter[3];         // +0x08
    double rgOrientation[4];    // +0x20 a quaternion {x, y, z, w}
    double rgAxis[3];           // +0x40
    double angle;               // +0x58 degrees
    double rgScale[3];          // +0x60
    float rgMatrix[16];         // +0x78 applied first
};
static_assert(sizeof(MILCMD_COMPONENTTRANSFORM3D) == 184, "MILCMD_COMPONENTTRANSFORM3D");

// OpenDWM's clip transform and clip group (docs/dcomp-plan.md D7a): 10240's commands, the same layouts. A clip
// (OpenDWM's: a rectangle geometry or a geometry group) takes a 3x2 matrix, applied to its shape.
struct MILCMD_GEOMETRY_SETTRANSFORM
{
    UINT type;                  // MilCmdGeometrySetTransform
    HMIL_RESOURCE handle;       // a rectangle geometry or a geometry group
    double m11, m12;            // +0x08
    double m21, m22;            // +0x18
    double dx, dy;              // +0x28
};
static_assert(sizeof(MILCMD_GEOMETRY_SETTRANSFORM) == 56, "MILCMD_GEOMETRY_SETTRANSFORM");

// Followed by cbChildren bytes of geometry handles: the group's clips, which replace its own (fAppend 0) or follow them.
struct MILCMD_GEOMETRYGROUP
{
    UINT type;                  // MilCmdGeometryGroup
    HMIL_RESOURCE handle;
    UINT cbChildren;            // +0x08
    UINT fAppend;               // +0x0C
};
static_assert(sizeof(MILCMD_GEOMETRYGROUP) == 16, "MILCMD_GEOMETRYGROUP");

// OpenDWM's visual opacity (docs/dcomp-plan.md D7b): 10240's command, the same layout; the opacity the visual's
// animated opacity property sets (CVisual::SetOpacity 0x180105068).
struct MILCMD_VISUAL_SETOPACITY
{
    UINT type;                  // MilCmdVisualSetOpacity
    HMIL_RESOURCE handle;       // the visual
    float opacity;              // +0x08
};
static_assert(sizeof(MILCMD_VISUAL_SETOPACITY) == 12, "MILCMD_VISUAL_SETOPACITY");

// OpenDWM's visual options (docs/dcomp-plan.md D7b): 10240's command, the same layout (CVisual::ProcessSetOptions
// 0x18002C188).
struct MILCMD_VISUAL_SETOPTIONS
{
    UINT type;                  // MilCmdVisualSetOptions
    HMIL_RESOURCE handle;       // the visual
    BOOL fTransparentForInput;  // +0x08 the compositor's hit test passes over it (D6-input)
    BOOL fPixelSnapping;        // +0x0C its local transform's translation is rounded to whole units
};
static_assert(sizeof(MILCMD_VISUAL_SETOPTIONS) == 16, "MILCMD_VISUAL_SETOPTIONS");

// OpenDWM's visual diagnostics (docs/dcomp-plan.md D7b; dcomp's IDCompositionVisualDebug): 10240's commands, the same
// layouts.
struct MILCMD_VISUAL_SETHEATMAPMODE
{
    UINT type;                  // MilCmdVisualSetHeatMapMode
    HMIL_RESOURCE handle;       // the visual
    D3DCOLORVALUE color;        // +0x08 a D2D colour: sRGB, not premultiplied
    BOOL fEnable;               // +0x18
};
static_assert(sizeof(MILCMD_VISUAL_SETHEATMAPMODE) == 28, "MILCMD_VISUAL_SETHEATMAPMODE");

struct MILCMD_VISUAL_SETREDRAWREGIONMODE
{
    UINT type;                  // MilCmdVisualSetRedrawRegionMode
    HMIL_RESOURCE handle;       // the visual
    BOOL fEnable;               // +0x08
};
static_assert(sizeof(MILCMD_VISUAL_SETREDRAWREGIONMODE) == 12, "MILCMD_VISUAL_SETREDRAWREGIONMODE");

// Followed by cbChildren bytes of 3D transform handles.
struct MILCMD_TRANSFORM3DGROUP
{
    UINT type;                  // MilCmdTransform3DGroup
    HMIL_RESOURCE handle;
    UINT cbChildren;            // +0x08
};
static_assert(sizeof(MILCMD_TRANSFORM3DGROUP) == 12, "MILCMD_TRANSFORM3DGROUP");

struct MILCMD_EFFECTGROUP
{
    UINT type;                  // MilCmdEffectGroup
    HMIL_RESOURCE handle;
    double opacity;             // +0x08
    UINT flags;                 // +0x10 (guess: name) 0 in every D0 tape; kept, not used
    HMIL_RESOURCE hTransform3D; // +0x14 a 3D transform, or 0
};
static_assert(sizeof(MILCMD_EFFECTGROUP) == 24, "MILCMD_EFFECTGROUP");

// OpenDWM's shared section and primitive group (docs/dcomp-plan.md D2d): 10240's commands, the same layouts.
// The section handle is the sender's: dwmcore maps a view of it while it processes the command and never closes it.
struct MILCMD_SHAREDSECTION
{
    UINT type;                  // MilCmdSharedSection
    HMIL_RESOURCE handle;
    UINT64 hSection;            // +0x08 a section handle of this process, or 0 (no view)
    UINT cbSection;             // +0x10 the view's size
};
static_assert(sizeof(MILCMD_SHAREDSECTION) == 20, "MILCMD_SHAREDSECTION");

// The group's content: cbAllocation bytes at ibAllocation in the shared section (CMilPrimitiveGroupDuce.md).
struct MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES
{
    UINT type;                  // MilCmdPrimitiveGroupAddPrimitives
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hSection;     // +0x08 a shared section
    UINT cbAllocation;          // +0x0C at least 60 (the buffer's header)
    UINT ibAllocation;          // +0x10
};
static_assert(sizeof(MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES) == 20, "MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES");

// Followed by cRects MilRectF (left, top, right, bottom floats): where the content changed.
struct MILCMD_PRIMITIVEGROUP_SETDIRTYRECT
{
    UINT type;                  // MilCmdPrimitiveGroupSetDirtyRect
    HMIL_RESOURCE handle;
    UINT cRects;                // +0x08
};
static_assert(sizeof(MILCMD_PRIMITIVEGROUP_SETDIRTYRECT) == 12, "MILCMD_PRIMITIVEGROUP_SETDIRTYRECT");

struct MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT
{
    UINT type;                  // MilCmdPrimitiveGroupSetBoundsRect
    HMIL_RESOURCE handle;
    float left, top, right, bottom;     // +0x08 the content's bounds
};
static_assert(sizeof(MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT) == 24, "MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT");

// OpenDWM's composition-surface bitmap (docs/dcomp-plan.md D2e): 10240's command, the same layout. The surface handle is
// the sender's: dwmcore keeps a copy of its own when it is a surface it did not know.
struct MILCMD_COMPOSITIONSURFACEBITMAP
{
    UINT type;                  // MilCmdCompositionSurfaceBitmap
    HMIL_RESOURCE handle;
    UINT64 hSurface;            // +0x08 a composition surface handle of this process, or 0 (no surface)
    UINT flags;                 // +0x10 != 0: ignore the buffer's alpha (dcomp: a surface of DXGI_ALPHA_MODE_IGNORE)
};
static_assert(sizeof(MILCMD_COMPOSITIONSURFACEBITMAP) == 20, "MILCMD_COMPOSITIONSURFACEBITMAP");

// OpenDWM's hwnd bitmap (CMilHwndBitmapDuce): 10240's HWNDBITMAP (CHwndBitmap::ProcessUpdate 0x18010B550), the same
// layout.
struct MILCMD_HWNDBITMAP
{
    UINT type;                  // MilCmdHwndBitmap
    HMIL_RESOURCE handle;
    UINT64 hwnd;                // +0x08 the window
};
static_assert(sizeof(MILCMD_HWNDBITMAP) == 16, "MILCMD_HWNDBITMAP");

// Followed by cSurfaces composition-surface bitmap handles, appended to the group's surfaces.
struct MILCMD_PRIMITIVEGROUP_ADDSURFACERESOURCES
{
    UINT type;                  // MilCmdPrimitiveGroupAddSurfaceResources
    HMIL_RESOURCE handle;
    UINT cSurfaces;             // +0x08
};
static_assert(sizeof(MILCMD_PRIMITIVEGROUP_ADDSURFACERESOURCES) == 12, "MILCMD_PRIMITIVEGROUP_ADDSURFACERESOURCES");

struct MILCMD_PRIMITIVEGROUP_CLEARSURFACERESOURCES
{
    UINT type;                  // MilCmdPrimitiveGroupClearSurfaceResources
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_PRIMITIVEGROUP_CLEARSURFACERESOURCES) == 8, "MILCMD_PRIMITIVEGROUP_CLEARSURFACERESOURCES");

// OpenDWM's colour resources of primitive groups (docs/dcomp-plan.md D7c): 10240's commands, the same layouts.
// ADDCOLORRESOURCES' data is cColors primitive-colour handles, appended to the group's.
struct MILCMD_PRIMITIVEGROUP_ADDCOLORRESOURCES
{
    UINT type;                  // MilCmdPrimitiveGroupAddColorResources
    HMIL_RESOURCE handle;
    UINT cColors;               // +0x08
};
static_assert(sizeof(MILCMD_PRIMITIVEGROUP_ADDCOLORRESOURCES) == 12, "MILCMD_PRIMITIVEGROUP_ADDCOLORRESOURCES");

struct MILCMD_PRIMITIVEGROUP_CLEARCOLORRESOURCES
{
    UINT type;                  // MilCmdPrimitiveGroupClearColorResources
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_PRIMITIVEGROUP_CLEARCOLORRESOURCES) == 8, "MILCMD_PRIMITIVEGROUP_CLEARCOLORRESOURCES");

struct MILCMD_PRIMITIVECOLOR_SETVALUE
{
    UINT type;                  // MilCmdPrimitiveColorSetValue
    HMIL_RESOURCE handle;
    D3DCOLORVALUE color;        // +0x08 a D2D colour: sRGB, not premultiplied
};
static_assert(sizeof(MILCMD_PRIMITIVECOLOR_SETVALUE) == 24, "MILCMD_PRIMITIVECOLOR_SETVALUE");

// OpenDWM's primitive (docs/dcomp-plan.md D7c; CMilPrimitiveDuce.md), Windows.UI.Composition's colour and image content:
// 10240's commands, the same layouts.
struct MILCMD_PRIMITIVE_COLORSTATEUPDATE
{
    UINT type;                  // MilCmdPrimitiveColorStateUpdate
    HMIL_RESOURCE handle;
    D3DCOLORVALUE color;        // +0x08 a D2D colour: sRGB, not premultiplied
};
static_assert(sizeof(MILCMD_PRIMITIVE_COLORSTATEUPDATE) == 24, "MILCMD_PRIMITIVE_COLORSTATEUPDATE");

#pragma pack(push, 4)
struct MILCMD_PRIMITIVE_SURFACESTATEUPDATE
{
    UINT type;                  // MilCmdPrimitiveSurfaceStateUpdate
    HMIL_RESOURCE handle;
    float horizontalRatio;      // +0x08 CompositionImage's horizontal alignment ratio, 0..1
    UINT stretch;               // +0x0C CompositionStretch: 0 none, 1 fill, 2 uniform, 3 uniform to fill
    HMIL_RESOURCE hSurface;     // +0x10 a composition-surface bitmap, or 0
    float rcSource[4];          // +0x14 the part of the surface shown: left, top, right, bottom
    float reserved24[4];        // +0x24 written by the kernel (its marshaler's +64), not read by 10240's dwmcore
    double matrix[6];           // +0x34 from the source rectangle's space to the surface's 0..1 (3x2, row vectors)
    float verticalRatio;        // +0x64 the vertical alignment ratio, 0..1
};
#pragma pack(pop)
static_assert(sizeof(MILCMD_PRIMITIVE_SURFACESTATEUPDATE) == 104, "MILCMD_PRIMITIVE_SURFACESTATEUPDATE");

// OpenDWM's DirectComposition hwnd targets (docs/dcomp-plan.md §5.4 item 2, D2f), from dwmredir: the system visual a
// target handle names (win32k's, opened in this process) goes under the window node, below its children or (topmost)
// above them. dwmcore closes the handle once it has read it.
struct MILCMD_WINDOWNODE_ATTACHDCOMPTARGET
{
    UINT type;                  // MilCmdWindowNodeAttachDCompTarget
    HMIL_RESOURCE handle;       // the window node
    BOOL fTopmost;              // +0x08
    UINT64 hTarget;             // +0x0C the target's handle, or 0
};
static_assert(sizeof(MILCMD_WINDOWNODE_ATTACHDCOMPTARGET) == 20, "MILCMD_WINDOWNODE_ATTACHDCOMPTARGET");

struct MILCMD_WINDOWNODE_DETACHDCOMPTARGET
{
    UINT type;                  // MilCmdWindowNodeDetachDCompTarget
    HMIL_RESOURCE handle;       // the window node
    BOOL fTopmost;              // +0x08
};
static_assert(sizeof(MILCMD_WINDOWNODE_DETACHDCOMPTARGET) == 12, "MILCMD_WINDOWNODE_DETACHDCOMPTARGET");

// The clip of one of the node's targets (docs/dcomp-plan.md D2g), as 10240's dwmredir makes it for each target
// (CreateHwndTargetClip 0x180009DB0): the visible region of the window's client area, without its children for the bottom
// target of a WS_CLIPCHILDREN window, in the target's space (the client area's origin). fClip 0: none; else an RGNDATA
// follows (no rectangles: an empty region, nothing shows).
struct MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP
{
    UINT type;                  // MilCmdWindowNodeSetDCompTargetClip
    HMIL_RESOURCE handle;       // the window node
    BOOL fTopmost;              // +0x08 the target: topmost, or bottom
    BOOL fClip;                 // +0x0C
};
static_assert(sizeof(MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP) == 16, "MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP");

// OpenDWM's animations (docs/dcomp-plan.md D3; docs/CMilAnimationDuce.md): 10240's commands, the same layouts but for
// SETBEGINTIME, whose second QWORD (always 0) is gone. Times are QPC values (a begin or reference time) or QPC ticks (an
// offset, a duration).

// Binds the animation or scalar to a property of a resource, or unbinds it: every frame the animation runs, it sets the
// property to its value. The property ids are 10240's, per type (MilAnimatedProperty).
struct MILCMD_ANIMATION_ADDBINDING
{
    UINT type;                  // MilCmdAnimationAddBinding or MilCmdAnimationRemoveBinding
    HMIL_RESOURCE handle;       // the animation or scalar (TYPE_BASEANIMATION)
    HMIL_RESOURCE hTarget;      // +0x08 a resource of any type
    UINT property;              // +0x0C
};
static_assert(sizeof(MILCMD_ANIMATION_ADDBINDING) == 16, "MILCMD_ANIMATION_ADDBINDING");
typedef MILCMD_ANIMATION_ADDBINDING MILCMD_ANIMATION_REMOVEBINDING;

struct MILCMD_ANIMATION_SETBEGINTIME
{
    UINT type;                  // MilCmdAnimationSetBeginTime
    HMIL_RESOURCE handle;
    UINT64 qpcBegin;            // +0x08 the animation's time 0; nothing is set before it
};
static_assert(sizeof(MILCMD_ANIMATION_SETBEGINTIME) == 16, "MILCMD_ANIMATION_SETBEGINTIME");

// The animation's primitives: cbPrimitives bytes (32 per MilAnimationPrimitive) at ibPrimitives of a shared section, read
// from its view every frame.
struct MILCMD_ANIMATION_SETPRIMITIVES
{
    UINT type;                  // MilCmdAnimationSetPrimitives
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hSection;     // +0x08 a shared section, or 0
    UINT cbPrimitives;          // +0x0C
    UINT ibPrimitives;          // +0x10
};
static_assert(sizeof(MILCMD_ANIMATION_SETPRIMITIVES) == 20, "MILCMD_ANIMATION_SETPRIMITIVES");

// A handoff from the value a property had (MilAnimationHandoff). With hSource, `value` becomes the source animation's
// value at this animation's begin time, the source's time then being sourceOffset + (begin - qpcSourceReference) (or
// sourceOffset when it was paused).
struct MILCMD_ANIMATION_SETHANDOFF
{
    UINT type;                  // MilCmdAnimationSetHandoff
    HMIL_RESOURCE handle;
    UINT handoffType;           // +0x08 MilAnimationHandoff
    UINT64 duration;            // +0x0C QPC ticks
    HMIL_RESOURCE hSource;      // +0x14 an animation, or 0
    float value;                // +0x18
    BOOL fSourcePaused;         // +0x1C
    INT64 sourceOffset;         // +0x20
    UINT64 qpcSourceReference;  // +0x28
};
static_assert(sizeof(MILCMD_ANIMATION_SETHANDOFF) == 48, "MILCMD_ANIMATION_SETHANDOFF");

struct MILCMD_ANIMATION_SETPAUSED
{
    UINT type;                  // MilCmdAnimationSetPaused
    HMIL_RESOURCE handle;
    BOOL fPaused;               // +0x08
};
static_assert(sizeof(MILCMD_ANIMATION_SETPAUSED) == 12, "MILCMD_ANIMATION_SETPAUSED");

// The animation's time is `offset` at qpcReference (0: the frame's time, once the animation has begun).
struct MILCMD_ANIMATION_SETSEEK
{
    UINT type;                  // MilCmdAnimationSetSeek
    HMIL_RESOURCE handle;
    INT64 offset;               // +0x08 QPC ticks
    UINT64 qpcReference;        // +0x10
};
static_assert(sizeof(MILCMD_ANIMATION_SETSEEK) == 24, "MILCMD_ANIMATION_SETSEEK");

// The animation keeps running at its end, with its bindings (an instance of a shared animation, guess: name).
struct MILCMD_ANIMATION_SETINSTANCE
{
    UINT type;                  // MilCmdAnimationSetInstance
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_ANIMATION_SETINSTANCE) == 8, "MILCMD_ANIMATION_SETINSTANCE");

// The animation's notifications to its application (docs/CMilAnimationDuce.md): they go to its callback id, through the
// channel the command came on (MilMessageClass::AnimationTimeEvent, AnimationHandoffValue).
struct MILCMD_ANIMATION_SETCALLBACKID
{
    UINT type;                  // MilCmdAnimationSetCallbackId
    HMIL_RESOURCE handle;
    UINT callbackId;            // +0x08 0: none
};
static_assert(sizeof(MILCMD_ANIMATION_SETCALLBACKID) == 12, "MILCMD_ANIMATION_SETCALLBACKID");

// A time event: when the animation's time reaches `time`, its application is told, once, with the two values.
struct MilAnimationTimeEvent
{
    INT64 time;                 // QPC ticks of the animation's time
    UINT rgValue[2];            // the application's
};
static_assert(sizeof(MilAnimationTimeEvent) == 16, "MilAnimationTimeEvent");

// Time events appended: the MilAnimationTimeEvents follow (a size that is not a multiple of 16 leaves the rest out).
struct MILCMD_ANIMATION_ADDTIMEEVENTS
{
    UINT type;                  // MilCmdAnimationAddTimeEvents
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_ANIMATION_ADDTIMEEVENTS) == 8, "MILCMD_ANIMATION_ADDTIMEEVENTS");

// Every time event gone.
struct MILCMD_ANIMATION_CLEARTIMEEVENTS
{
    UINT type;                  // MilCmdAnimationClearTimeEvents
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_ANIMATION_CLEARTIMEEVENTS) == 8, "MILCMD_ANIMATION_CLEARTIMEEVENTS");

// The animation waits for a trigger (docs/CMilAnimationTriggerDuce.md): it begins when the trigger fires, or at the time
// the trigger fired.
struct MILCMD_ANIMATION_SETTRIGGER
{
    UINT type;                  // MilCmdAnimationSetTrigger
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hTrigger;     // +0x08 an animation trigger
};
static_assert(sizeof(MILCMD_ANIMATION_SETTRIGGER) == 12, "MILCMD_ANIMATION_SETTRIGGER");

// The trigger fires: its animations begin at qpcTime (0: the frame's time).
struct MILCMD_ANIMATIONTRIGGER_TRIGGER
{
    UINT type;                  // MilCmdAnimationTriggerTrigger
    HMIL_RESOURCE handle;
    UINT64 qpcTime;             // +0x08
};
static_assert(sizeof(MILCMD_ANIMATIONTRIGGER_TRIGGER) == 16, "MILCMD_ANIMATIONTRIGGER_TRIGGER");

// OpenDWM's scalar (docs/CMilScalarDuce.md): its value, set into its bindings at the next frame.
struct MILCMD_SCALAR_SETVALUE
{
    UINT type;                  // MilCmdScalarSetValue
    HMIL_RESOURCE handle;
    float value;                // +0x08
};
static_assert(sizeof(MILCMD_SCALAR_SETVALUE) == 12, "MILCMD_SCALAR_SETVALUE");

// OpenDWM's property bag (docs/CMilPropertyBagDuce.md): 10240's commands, the same layouts. A value of the command's
// type (MilExpressionType) for the property id: added (a property the bag does not have), or changed (one of that type).
namespace MilPropertyBagUpdate
{
    enum Enum : UINT
    {
        Add = 0,
        Change = 1,
        Quaternion = 0x100,     // a flag: the vector4 is 19041's quaternion
    };
}

// The six commands share this header; the value's floats follow at +0x10: 1 (the scalar's, 20 bytes), 2, 3 or 4 (the
// vectors', 24, 28, 32 bytes), 6 (a 3x2 matrix, 40 bytes) or 16 (a 4x4 matrix, row by row, 80 bytes).
struct MILCMD_PROPERTYBAG_SETPROPERTY
{
    UINT type;                  // MilCmdPropertyBagSet*Property
    HMIL_RESOURCE handle;
    UINT property;              // +0x08 the application's id
    UINT update;                // +0x0C MilPropertyBagUpdate
};
static_assert(sizeof(MILCMD_PROPERTYBAG_SETPROPERTY) == 16, "MILCMD_PROPERTYBAG_SETPROPERTY");

// OpenDWM's manipulation transform (docs/CMilManipulationTransformDuce.md): 10240's command, the same layout. Four
// vector3s: the matrix is translate(-center) * scale * translate(center) * translate(translation).
struct MILCMD_MANIPULATIONTRANSFORM_SETCOMPONENTS
{
    UINT type;                  // MilCmdManipulationTransformSetComponents
    HMIL_RESOURCE handle;
    float rgTranslation[3];     // +0x08
    float rgComponent1[3];      // +0x14 (guess: a rotation) not part of the matrix
    float rgScale[3];           // +0x20
    float rgCenter[3];          // +0x2C
};
static_assert(sizeof(MILCMD_MANIPULATIONTRANSFORM_SETCOMPONENTS) == 56, "MILCMD_MANIPULATIONTRANSFORM_SETCOMPONENTS");

// One segment of an animation (10240's DwmAnimationPrimitive), from its time on. Times are QPC ticks of the animation's
// time; t below is the time since the segment's own, in seconds.
namespace MilAnimationPrimitiveType
{
    enum Enum : UINT
    {
        Cubic = 1,          // c3 t^3 + c2 t^2 + c1 t + c0: {c3, c2, c1, c0} floats at +0x10
        Sinusoidal = 2,     // sin(frequency t + phase) * amplitude + bias: {bias, amplitude, frequency, phase}
        Repeat = 3,         // from here, the `duration` (UINT64 at +0x10) before this segment repeats
        End = 4,            // the value (float at +0x10) from here on; the animation ends
        Reverse = 5,        // from here, time runs back towards the first segment's
        Hold = 6,           // the value the segment before reaches at this time; when last, the animation ends
    };
}

struct MilAnimationPrimitive
{
    UINT type;                  // MilAnimationPrimitiveType
    UINT reserved;
    INT64 time;                 // +0x08
    union
    {
        float rgf[4];           // +0x10
        UINT64 duration;
    };
};
static_assert(sizeof(MilAnimationPrimitive) == 32, "MilAnimationPrimitive");

#pragma pack(pop)

namespace MilAnimationHandoff
{
    enum Enum : UINT
    {
        None = 0,
        Blend = 1,          // over the handoff's duration, the curve's start moves to the handoff value, its end stays
        Offset = 2,         // the whole curve moves by the handoff value's distance from its start
    };
}

// A typed value's type (docs/CMilExpressionValue.md): 10240's DCOMPOSITION_EXPRESSION_TYPE, its float count in the high
// bits (GetExpressionTypeChannelCount 0x180101554).
namespace MilExpressionType
{
    enum Enum : UINT
    {
        None = 0,
        Scalar = 0x11,
        Vector2 = 0x22,
        Vector3 = 0x33,
        Vector4 = 0x44,
        Matrix3x2 = 0x65,   // {m11, m12, m21, m22, dx, dy}
        Matrix4x4 = 0x106,  // row by row
    };
}

// The properties an animation can drive, by resource type: 10240's ids (each class's SetProperty), which are OpenDWM's.
// The value is a float (10240's DCOMPOSITION_EXPRESSION_TYPE 17, MilExpressionType::Scalar) unless noted; expressions
// read some of them too (docs/MilProperties.md).
namespace MilAnimatedProperty
{
    enum Enum : UINT
    {
        // TYPE_VISUAL (10240's CVisual::SetProperty 0x1801050B0); the offset a vector3, the size a vector2
        VisualOffsetX = 0, VisualOffsetY = 1, VisualOffsetZ = 2,
        VisualWidth = 20, VisualHeight = 21, VisualOpacity = 22,
        VisualOffset = 24, VisualSize = 25,
        VisualRelativeOffsetX = 26, VisualRelativeOffsetY = 27, VisualRelativeWidth = 28, VisualRelativeHeight = 29,
        VisualRelativeOffset = 30, VisualRelativeSize = 31, VisualVisible = 38,
        // TYPE_EFFECTGROUP (CEffectGroup::SetProperty 0x180023EF0)
        EffectGroupOpacity = 0,
        // TYPE_TRANSLATETRANSFORM (CTranslateTransform::SetProperty 0x18007FB20)
        TranslateX = 0, TranslateY = 1,
        // TYPE_MATRIXTRANSFORM (CMatrixTransform::SetProperty 0x18011FC10): the six elements, in _MilMatrix3x2D's order
        MatrixM11 = 0, MatrixDY = 5,
        // TYPE_SCALETRANSFORM (CScaleTransform::SetProperty 0x18007F500)
        ScaleX = 0, ScaleY = 1, ScaleCenterX = 2, ScaleCenterY = 3,
        // TYPE_TRANSLATETRANSFORM3D (CTranslateTransform3D::SetProperty 0x180006C70)
        Translate3DX = 0, Translate3DY = 1, Translate3DZ = 2,
        // TYPE_ROTATETRANSFORM3D (CRotateTransform3D::SetProperty 0x180119080)
        Rotate3DAngle = 0, Rotate3DCenterX = 1, Rotate3DCenterY = 2, Rotate3DCenterZ = 3,
        Rotate3DAxisX = 4, Rotate3DAxisY = 5, Rotate3DAxisZ = 6,
        // TYPE_ROTATETRANSFORM (CRotateTransform::SetProperty 0x180080280)
        RotateAngle = 0, RotateCenterX = 1, RotateCenterY = 2,
        // TYPE_SKEWTRANSFORM (CSkewTransform::SetProperty 0x180119210)
        SkewAngleX = 0, SkewAngleY = 1, SkewCenterX = 2, SkewCenterY = 3,
        // TYPE_COMPONENTTRANSFORM3D (CComponentTransform3D::SetProperty 0x18011F780): the angle a float, the matrix a
        // 4x4 matrix, the orientation a vector4 (a quaternion), the others vector3s (19041 adds offset and anchor point)
        ComponentRotationAngle = 10, ComponentMatrix = 14, ComponentCenter = 15, ComponentOrientation = 16,
        ComponentRotationAxis = 17, ComponentScale = 18, ComponentOffset = 19, ComponentAnchorPoint = 20,
        ComponentRotationAngleInRadians = 21,
        // TYPE_MANIPULATIONTRANSFORM (CManipulationTransform::SetProperty 0x18007F070): vector3s; the matrix, a 4x4
        // matrix, is read only (GetSourcePropertyValue 0x180111960)
        ManipulationTranslation = 0, ManipulationComponent1 = 1, ManipulationScale = 2, ManipulationCenter = 3,
        ManipulationMatrix = 4,
        // TYPE_MATRIXTRANSFORM3D (CMatrixTransform3D::SetProperty 0x18011C480): element (id / 4, id % 4)
        Matrix3DM11 = 0, Matrix3DM44 = 15,
        // TYPE_SCALETRANSFORM3D (CScaleTransform3D::SetProperty 0x180119150)
        Scale3DX = 0, Scale3DY = 1, Scale3DZ = 2, Scale3DCenterX = 3, Scale3DCenterY = 4, Scale3DCenterZ = 5,
        // TYPE_RECTANGLEGEOMETRY (CRectangleGeometry::SetProperty 0x180107D70); 4..11 are its corner radii
        RectangleLeft = 0, RectangleTop = 1, RectangleRight = 2, RectangleBottom = 3,
        RectangleRadiusFirst = 4, RectangleRadiusLast = 11,
        // ... 19041's vector2s (CRectangleGeometry::k_rgAnimDef 0x18027A5C0): the position and the size
        RectangleOffset = 17, RectangleSize = 18, RectangleCornerRadius = 19,
        RectangleTrimStart = 20, RectangleTrimEnd = 21, RectangleTrimOffset = 22,
        // TYPE_PRIMITIVECOLOR (CPrimitiveColor::SetProperty 0x1801084E0)
        PrimitiveColorR = 1, PrimitiveColorG = 2, PrimitiveColorB = 3, PrimitiveColorA = 4,
        // TYPE_COMPONENTTRANSFORM2D (19041 CComponentTransform2D::SetProperty 0x1800BDA40)
        Component2DAnchorPoint = 0, Component2DCenterPoint = 1, Component2DOffset = 2,
        Component2DRotationAngle = 3, Component2DRotationAngleInDegrees = 4, Component2DScale = 5,
        Component2DTransformMatrix = 6,
        // TYPE_COLORBRUSH (19041 CColorBrush::SetColorProperty)
        ColorBrushColor = 0,
        // TYPE_SURFACEBRUSH (19041 CSurfaceBrush::k_rgAnimDef 0x180285300)
        SurfaceBrushHorizontalRatio = 2, SurfaceBrushVerticalRatio = 3, SurfaceBrushSnapToPixels = 7,
        // TYPE_KEYFRAMEANIMATION (19041 CKeyframeAnimation::SetProperty 0x1800C3AB0): its driver's progress; the
        // controller's rate and progress
        KeyframeProgress = 24, KeyframePlaybackRate = 31, KeyframeSeekProgress = 33,
        // TYPE_NATURALANIMATION (19041 CNaturalAnimation::SetProperty 0x1801D8B30)
        NaturalFinalValue = 38, NaturalInitialValue = 42, NaturalInitialVelocity = 46, NaturalDampingRatio = 47,
        NaturalPeriod = 48, NaturalAcceleration = 49, NaturalRestitution = 50,
        // TYPE_INTERACTIONTRACKER (19041 CInteractionTracker::GetProperty 0x1801C9620): the positions, and their
        // velocity and decay, vector3s
        TrackerPosition = 1, TrackerScale = 2, TrackerMinPosition = 23, TrackerMaxPosition = 26, TrackerMinScale = 29,
        TrackerMaxScale = 30, TrackerPositionX = 52, TrackerPositionY = 53, TrackerScaleOnly = 54,
        TrackerNaturalRestingPosition = 56, TrackerNaturalRestingScale = 57, TrackerPositionVelocity = 58,
        TrackerScaleVelocity = 59, TrackerRoundingSuggested = 60, TrackerPositionDecay = 61, TrackerScaleDecay = 64,
        TrackerInertiaFromImpulse = 69,
        // TYPE_INTERACTIONSOURCE (19041 CManipulation::GetProperty 0x1801D3D60): the user's movement, vector3s and scales,
        // the deltas of the frame, the velocities a millisecond
        SourcePosition = 0, SourceDeltaPosition = 1, SourceScale = 2, SourceDeltaScale = 3, SourcePositionVelocity = 6,
        SourceScaleVelocity = 7,
        // TYPE_HOVERPOINTERSOURCE (19041 CHoverPointerSource::GetProperty 0x1800D3180): a vector2
        HoverPoint = 0,
    };
}

#pragma pack(push, 4)

// Geometries.
struct MILCMD_RECTANGLEGEOMETRY
{
    UINT type;                  // MilCmdRectangleGeometry
    HMIL_RESOURCE handle;
    MilPointAndSizeD rect;      // +0x08
    HMIL_RESOURCE hRectAnimations;      // +0x28 a rect value resource, or 0
};
static_assert(sizeof(MILCMD_RECTANGLEGEOMETRY) == 44, "MILCMD_RECTANGLEGEOMETRY");

// OpenDWM: a rectangle geometry's corner radii, in 10240's order (its RECTANGLEGEOMETRY_SETRECTANGLE +0x18; dcomp's
// IDCompositionRectangleClip, properties 4-11): {x, y} of the top left, top right, bottom left and bottom right
// corners. A corner with a radius of 0 or less is square; Windows 7's rectangles have none (docs/dcomp-plan.md D4).
struct MILCMD_RECTANGLEGEOMETRY_SETRADII
{
    UINT type;                  // MilCmdRectangleGeometrySetRadii
    HMIL_RESOURCE handle;
    float radii[8];             // +0x08
};
static_assert(sizeof(MILCMD_RECTANGLEGEOMETRY_SETRADII) == 40, "MILCMD_RECTANGLEGEOMETRY_SETRADII");

struct MILCMD_COMBINEDGEOMETRY
{
    UINT type;                  // MilCmdCombinedGeometry
    HMIL_RESOURCE handle;
    UINT geometryCombineMode;   // +0x08 MilCombineMode (not checked)
    HMIL_RESOURCE hGeometry1;   // +0x0C geometries, or 0
    HMIL_RESOURCE hGeometry2;   // +0x10
};
static_assert(sizeof(MILCMD_COMBINEDGEOMETRY) == 20, "MILCMD_COMBINEDGEOMETRY");

// Followed by cbPathData bytes: a MilPathGeometry with its figures.
struct MILCMD_PATHGEOMETRY
{
    UINT type;                  // MilCmdPathGeometry
    HMIL_RESOURCE handle;
    UINT fillRule;              // +0x08 MilFillMode
    UINT cbPathData;            // +0x0C
};
static_assert(sizeof(MILCMD_PATHGEOMETRY) == 16, "MILCMD_PATHGEOMETRY");

#pragma pack(pop)

#pragma pack(push, 4)

// Brushes. The animation handles are value resources (double, colour, point, rect) of their field's type, the
// transforms transform resources, or 0.
struct MILCMD_SOLIDCOLORBRUSH
{
    UINT type;                  // MilCmdSolidColorBrush
    HMIL_RESOURCE handle;
    double opacity;             // +0x08
    D3DCOLORVALUE color;        // +0x10
    HMIL_RESOURCE hOpacityAnimations;   // +0x20
    HMIL_RESOURCE hTransform;           // +0x24
    HMIL_RESOURCE hRelativeTransform;   // +0x28
    HMIL_RESOURCE hColorAnimations;     // +0x2C
};
static_assert(sizeof(MILCMD_SOLIDCOLORBRUSH) == 48, "MILCMD_SOLIDCOLORBRUSH");

// A gradient stop of MILCMD_LINEARGRADIENTBRUSH's payload.
struct MilGradientStop
{
    double position;            // +0x00
    D3DCOLORVALUE color;        // +0x08
};
static_assert(sizeof(MilGradientStop) == 24, "MilGradientStop");

// Followed by cbGradientStops bytes of MilGradientStop.
struct MILCMD_LINEARGRADIENTBRUSH
{
    UINT type;                  // MilCmdLinearGradientBrush
    HMIL_RESOURCE handle;
    double opacity;             // +0x08
    MilPoint2D startPoint;      // +0x10
    MilPoint2D endPoint;        // +0x20
    HMIL_RESOURCE hOpacityAnimations;   // +0x30
    HMIL_RESOURCE hTransform;           // +0x34
    HMIL_RESOURCE hRelativeTransform;   // +0x38
    UINT colorInterpolationMode;        // +0x3C MilColorInterpolationMode
    UINT mappingMode;                   // +0x40 MilBrushMappingMode
    UINT spreadMethod;                  // +0x44 MilGradientWrapMode
    UINT cbGradientStops;               // +0x48 a multiple of 24
    HMIL_RESOURCE hStartPointAnimations;    // +0x4C
    HMIL_RESOURCE hEndPointAnimations;      // +0x50
};
static_assert(sizeof(MILCMD_LINEARGRADIENTBRUSH) == 84, "MILCMD_LINEARGRADIENTBRUSH");

struct MILCMD_IMAGEBRUSH
{
    UINT type;                  // MilCmdImageBrush
    HMIL_RESOURCE handle;
    double opacity;             // +0x08
    MilPointAndSizeD viewport;  // +0x10
    MilPointAndSizeD viewbox;   // +0x30
    double cacheInvalidationThresholdMinimum;   // +0x50
    double cacheInvalidationThresholdMaximum;   // +0x58
    HMIL_RESOURCE hOpacityAnimations;   // +0x60
    HMIL_RESOURCE hTransform;           // +0x64
    HMIL_RESOURCE hRelativeTransform;   // +0x68
    UINT viewportUnits;                 // +0x6C MilBrushMappingMode
    UINT viewboxUnits;                  // +0x70 MilBrushMappingMode
    HMIL_RESOURCE hViewportAnimations;  // +0x74
    HMIL_RESOURCE hViewboxAnimations;   // +0x78
    UINT stretch;                       // +0x7C MilStretch
    UINT tileMode;                      // +0x80 MilTileMode
    UINT alignmentX;                    // +0x84 MilHorizontalAlignment
    UINT alignmentY;                    // +0x88 MilVerticalAlignment
    UINT cachingHint;                   // +0x8C MilCachingHint
    HMIL_RESOURCE hImageSource;         // +0x90 an image source (type 0x24), or 0
};
static_assert(sizeof(MILCMD_IMAGEBRUSH) == 148, "MILCMD_IMAGEBRUSH");

struct MILCMD_TILEBRUSH_SETSOURCEMODIFICATIONS
{
    UINT type;                  // MilCmdTileBrushSetSourceModifications
    HMIL_RESOURCE handle;
    UINT sourceModifications;   // +0x08 MilSourceModification flags
    UINT colorKeyMin;           // +0x0C sRGB ARGB
    UINT colorKeyMax;           // +0x10 sRGB ARGB
};
static_assert(sizeof(MILCMD_TILEBRUSH_SETSOURCEMODIFICATIONS) == 20, "MILCMD_TILEBRUSH_SETSOURCEMODIFICATIONS");

#pragma pack(pop)

// The bitmap sampling of a visual subtree (CMilVisual::CollectAdditionalDirtyRegion, the render pass). Names and values
// from WPF (guess).
namespace MilBitmapInterpolationMode
{
    enum Enum
    {
        NearestNeighbor = 0,
        Linear = 1,
        Cubic = 2,
        Fant = 3,
        TriLinear = 4,
        Anisotropic = 5,
    };
}

// How a primitive combines with the target (the HW pipeline's blend; CHwPipeline::SetupCompositionMode maps each to a
// BlendModeType). Names and values from WPF.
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
        // OpenDWM: DirectComposition's DESTINATION_INVERT and MIN_BLEND (CMilVisual::ProcessSetModes; 10240's blends).
        DCompDestinationInvert = 9,
        DCompMinBlend = 10,
        // OpenDWM: SourceOverNonPremultiplied with the destination's alpha kept (CHwSurfaceRenderTarget::EndLayerInternal).
        SourceOverNonPremultipliedColor = 11,
    };
}

// A render parameter of a visual (MILCMD_VISUAL_ADDRENDERPARAMETER; CMilVisualGroupDuce adds and removes them).
// Type 2 is the contextualized opacity (udwm's CVisual::ApplyContextualizedOpacityParameter).
struct MilVisualRenderParameter
{
    UINT type;                  // +0x00 MilVisualRenderParameterType
    BYTE reserved04[4];
    double value08;             // +0x08 type 0: multiplies the opacity of the subtree
    UINT uValue10;              // +0x10 1 in the capture parameter (type 1)
    BYTE reserved14[4];
    double value;               // +0x18
    UINT uValue20;              // +0x20 type 3
    BYTE reserved24[4];
};
static_assert(sizeof(MilVisualRenderParameter) == 40, "MilVisualRenderParameter");

namespace MilVisualRenderParameterType
{
    enum Enum
    {
        ContextualizedOpacity = 2,
    };
}

#pragma pack(push, 4)

// Visuals.
// OpenDWM's extended form (docs/dcomp-plan.md §4): 10240's offset has a z, so ours does, and the extended form is the
// only one. Windows 7's ends at +0x18; its senders send z = 0. z has no effect on screen until D4 (perspective).
struct MILCMD_VISUAL_SETOFFSET
{
    UINT type;                  // MilCmdVisualSetOffset
    HMIL_RESOURCE handle;
    double offsetX;             // +0x08
    double offsetY;             // +0x10
    double offsetZ;             // +0x18 OpenDWM
};
static_assert(sizeof(MILCMD_VISUAL_SETOFFSET) == 32, "MILCMD_VISUAL_SETOFFSET");

// OpenDWM's VISUAL_SETSIZE, VISUAL_SETRELATIVEOFFSET and VISUAL_SETRELATIVESIZE (10240's 0x29, 0x28 and 0x2A, the same
// layout): a visual's size, and its offset and size as fractions of its parent's layout size (CMilVisual::UpdateLayout).
struct MILCMD_VISUAL_SETVECTOR
{
    UINT type;
    HMIL_RESOURCE handle;
    double x;                   // +0x08 the width for the sizes
    double y;                   // +0x10 the height
};
static_assert(sizeof(MILCMD_VISUAL_SETVECTOR) == 24, "MILCMD_VISUAL_SETVECTOR");
typedef MILCMD_VISUAL_SETVECTOR MILCMD_VISUAL_SETSIZE;
typedef MILCMD_VISUAL_SETVECTOR MILCMD_VISUAL_SETRELATIVEOFFSET;
typedef MILCMD_VISUAL_SETVECTOR MILCMD_VISUAL_SETRELATIVESIZE;

// The commands that carry one handle (a resource, or 0 to clear) or one DWORD.
struct MILCMD_VISUAL_HANDLE
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT value;                 // +0x08 a handle, an index, a type or a BOOL
};
static_assert(sizeof(MILCMD_VISUAL_HANDLE) == 12, "MILCMD_VISUAL_HANDLE");
typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_SETTRANSFORM;                // hTransform
typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_SETCLIP;                     // hClip
typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_SETCONTENT;                  // hContent: render data, or OpenDWM's
                                                                        // primitive group or composition-surface
                                                                        // bitmap (10240's 0x31)
typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_REMOVECHILD;                 // hChild
typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_SETCOLORTRANSFORM;           // hColorTransform
typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_REMOVERENDERPARAMETER;       // MilVisualRenderParameterType
typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_SETCONTEXTUALIZEDOPACITY;    // BOOL
typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_SETCOLORTRANSFORMROOT;       // BOOL
typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_SETRENDERFORCAPTURE;         // BOOL
typedef MILCMD_VISUAL_HANDLE MILCMD_VISUAL_SETEFFECT;                   // OpenDWM: hEffect, an effect group or a 3D
                                                                        // transform (10240's 0x2D, the same layout)

struct MILCMD_VISUAL_SETALPHA
{
    UINT type;                  // MilCmdVisualSetAlpha
    HMIL_RESOURCE handle;
    double alpha;               // +0x08
};
static_assert(sizeof(MILCMD_VISUAL_SETALPHA) == 16, "MILCMD_VISUAL_SETALPHA");

// OpenDWM's visual modes (docs/dcomp-plan.md D4; docs/CMilVisual.md), a DirectComposition visual's, with 10240's flags and
// values (its VISUAL_SETRENDEROPTIONS, which dcomp's IDCompositionVisual setters fill). A mode whose flag is clear is the
// parent's. 10240's flags 0x1000 and the ones without a value are not taken.
namespace MilVisualModeFlags
{
    enum Enum
    {
        Interpolation = 0x10,       // MilBitmapInterpolationMode: NearestNeighbor or Linear
        Border = 0x40,              // MilVisualBorderMode (D7c-edges), 0xFFFFFFFF for the parent's
        Composite = 0x80,           // MilVisualCompositeMode
        Opacity = 0x200,            // MilVisualOpacityMode
        Backface = 0x400,           // MilVisualBackfaceVisibility
        TransformMode = 0x800,      // MilVisualTransformMode
    };
}

namespace MilVisualCompositeMode
{
    enum Enum
    {
        SourceOver = 0,
        DestinationInvert = 2,
        MinBlend = 4,
        Inherit = 5,                // the parent's (win32kbase CVisualMarshaler::SetIntegerProperty 0x1C0022770)
    };
}

// LAYER: the visual's subtree is drawn, then made transparent as a whole; MULTIPLY: each of its contents is drawn with the
// visual's opacity.
namespace MilVisualOpacityMode
{
    enum Enum
    {
        Layer = 0,
        Multiply = 1,
    };
}

// SOFT: the primitives below draw their edges as their edge flags say; HARD: aliased, whatever the flags (10240's
// D2D1_ANTIALIAS_MODE for CDrawListPrimitiveBuilder::AppendRect 0x180016A30; D7c-edges). Above the root, hard (10240's
// CDrawingContext::BeginFrame 0x18003ED40 starts every frame with it).
namespace MilVisualBorderMode
{
    enum Enum
    {
        Soft = 0,
        Hard = 1,
    };
}

namespace MilVisualBackfaceVisibility
{
    enum Enum
    {
        Visible = 0,
        Hidden = 1,
    };
}

// Whether the effect's 3D transform keeps its depth for the visual's transform and the parent's (10240's
// CVisual::CalcEffectiveTransform 0x18002B870): FlattenEffect drops it, as 10240 does by default (CPreComputeContext's
// first transform mode); any other value keeps it.
namespace MilVisualTransformMode
{
    enum Enum
    {
        FlattenEffect = 0,
        Preserve3D = 1,
    };
}

struct MILCMD_VISUAL_SETMODES
{
    UINT type;                  // MilCmdVisualSetModes
    HMIL_RESOURCE handle;
    UINT flags;                 // +0x08 MilVisualModeFlags: the modes the visual sets
    UINT interpolationMode;     // +0x0C
    UINT compositeMode;         // +0x10
    UINT opacityMode;           // +0x14
    UINT backfaceVisibility;    // +0x18
    UINT transformMode;         // +0x1C
    UINT borderMode;            // +0x20 (D7c-edges)
};
static_assert(sizeof(MILCMD_VISUAL_SETMODES) == 36, "MILCMD_VISUAL_SETMODES");

// Linear interpolation, source over, layer opacity, hard borders; a backface visibility the visual set is visible again;
// the transform mode stays (10240's CVisual::ProcessSetModesToDefault 0x180003FDC).
struct MILCMD_VISUAL_SETMODESTODEFAULT
{
    UINT type;                  // MilCmdVisualSetModesToDefault
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_VISUAL_SETMODESTODEFAULT) == 8, "MILCMD_VISUAL_SETMODESTODEFAULT");

// OpenDWM's filter effects (CMilFilterEffectDuce; docs/dcomp-plan.md D4): 10240's commands, the same layouts.
// FILTEREFFECT_UPDATEINPUTS (CFilterEffect::ProcessUpdateInputs 0x180112120): followed by cInputs records.
struct MILCMD_FILTEREFFECT_SETINPUTS
{
    UINT type;                  // MilCmdFilterEffectSetInputs
    HMIL_RESOURCE handle;
    UINT reserved;              // +0x08 not read by 10240
    UINT cInputs;               // +0x0C
};
static_assert(sizeof(MILCMD_FILTEREFFECT_SETINPUTS) == 16, "MILCMD_FILTEREFFECT_SETINPUTS");

struct MilFilterEffectInput
{
    UINT index;                 // the effect's input it sets
    HMIL_RESOURCE input;        // a filter effect or a composition-surface bitmap; 0: the drawing of the visual whose
                                // effect it is
    RECT rcSource;              // +0x08 a surface input's part of its buffer (CFilterEffect::
                                // GetInputEffectForAtlasedSurface 0x180111DF0: cropped, then moved to the origin)
    UINT flags;                 // +0x18 2: the input at the index goes
};
static_assert(sizeof(MilFilterEffectInput) == 28, "MilFilterEffectInput");

// GAUSSIANBLUREFFECT (CGaussianBlurEffect::ProcessUpdate 0x1800114F0).
struct MILCMD_GAUSSIANBLUREFFECT
{
    UINT type;                  // MilCmdGaussianBlurEffect
    HMIL_RESOURCE handle;
    float standardDeviation;    // +0x08 (DIPs)
    UINT optimization;          // +0x0C D2D1_GAUSSIANBLUR_OPTIMIZATION
    UINT borderMode;            // +0x10 D2D1_BORDER_MODE
};
static_assert(sizeof(MILCMD_GAUSSIANBLUREFFECT) == 20, "MILCMD_GAUSSIANBLUREFFECT");

// COLORMATRIXEFFECT (CColorMatrixEffect::ProcessUpdate 0x180117FD0).
struct MILCMD_COLORMATRIXEFFECT
{
    UINT type;                  // MilCmdColorMatrixEffect
    HMIL_RESOURCE handle;
    float matrix[5][4];         // +0x08 D2D1_MATRIX_5X4_F: [r g b a 1] x matrix
    UINT alphaMode;             // +0x58 D2D1_COLORMATRIX_ALPHA_MODE
    UINT clampOutput;           // +0x5C
};
static_assert(sizeof(MILCMD_COLORMATRIXEFFECT) == 96, "MILCMD_COLORMATRIXEFFECT");

// HUEROTATIONEFFECT (handled by CSaturationEffect::ProcessUpdate's body, 0x180118C90).
struct MILCMD_HUEROTATIONEFFECT
{
    UINT type;                  // MilCmdHueRotationEffect
    HMIL_RESOURCE handle;
    float angle;                // +0x08 degrees
};
static_assert(sizeof(MILCMD_HUEROTATIONEFFECT) == 12, "MILCMD_HUEROTATIONEFFECT");

// SATURATIONEFFECT (CSaturationEffect::ProcessUpdate 0x180118C90).
struct MILCMD_SATURATIONEFFECT
{
    UINT type;                  // MilCmdSaturationEffect
    HMIL_RESOURCE handle;
    float saturation;           // +0x08
};
static_assert(sizeof(MILCMD_SATURATIONEFFECT) == 12, "MILCMD_SATURATIONEFFECT");

// The rest of 10240's filter effects (D7d; docs/FilterEffects.md), the same layouts: each ProcessUpdate copies its
// fields in order into its effect, which hands them to D2D (SetD2DEffectProperties, the D2D property in brackets).
// BRIGHTNESSEFFECT (CBrightnessEffect::ProcessUpdate 0x180117F5C).
struct MILCMD_BRIGHTNESSEFFECT
{
    UINT type;                  // MilCmdBrightnessEffect
    HMIL_RESOURCE handle;
    float whitePoint[2];        // +0x08 x, y [D2D1_BRIGHTNESS_PROP_WHITE_POINT]
    float blackPoint[2];        // +0x10 x, y [BLACK_POINT]
};
static_assert(sizeof(MILCMD_BRIGHTNESSEFFECT) == 24, "MILCMD_BRIGHTNESSEFFECT");

// SHADOWEFFECT (CShadowEffect::ProcessUpdate 0x180118D54).
struct MILCMD_SHADOWEFFECT
{
    UINT type;                  // MilCmdShadowEffect
    HMIL_RESOURCE handle;
    float color[4];             // +0x08 r, g, b, a, not premultiplied [D2D1_SHADOW_PROP_COLOR]
    float standardDeviation;    // +0x18 [BLUR_STANDARD_DEVIATION]
    UINT optimization;          // +0x1C D2D1_SHADOW_OPTIMIZATION [OPTIMIZATION]
};
static_assert(sizeof(MILCMD_SHADOWEFFECT) == 32, "MILCMD_SHADOWEFFECT");

// TURBULENCEEFFECT (CTurbulenceEffect::ProcessUpdate 0x180118E84).
struct MILCMD_TURBULENCEEFFECT
{
    UINT type;                  // MilCmdTurbulenceEffect
    HMIL_RESOURCE handle;
    float offset[2];            // +0x08 [D2D1_TURBULENCE_PROP_OFFSET]
    float baseFrequency[2];     // +0x10 [BASE_FREQUENCY]
    float size[2];              // +0x18 [SIZE]
    UINT octaves;               // +0x20 [NUM_OCTAVES]
    INT seed;                   // +0x24 [SEED]
    UINT noise;                 // +0x28 D2D1_TURBULENCE_NOISE [NOISE]
    BOOL stitchable;            // +0x2C [STITCHABLE]
};
static_assert(sizeof(MILCMD_TURBULENCEEFFECT) == 48, "MILCMD_TURBULENCEEFFECT");

// FLOODEFFECT (CFloodEffect::ProcessUpdate 0x180118378).
struct MILCMD_FLOODEFFECT
{
    UINT type;                  // MilCmdFloodEffect
    HMIL_RESOURCE handle;
    float color[4];             // +0x08 r, g, b, a, not premultiplied [D2D1_FLOOD_PROP_COLOR]
};
static_assert(sizeof(MILCMD_FLOODEFFECT) == 24, "MILCMD_FLOODEFFECT");

// ARITHMETICCOMPOSITEEFFECT (CArithmeticCompositeEffect::ProcessUpdate 0x180117EE4).
struct MILCMD_ARITHMETICCOMPOSITEEFFECT
{
    UINT type;                  // MilCmdArithmeticCompositeEffect
    HMIL_RESOURCE handle;
    float coefficients[4];      // +0x08 C1-C4 [D2D1_ARITHMETICCOMPOSITE_PROP_COEFFICIENTS]
    BOOL clampOutput;           // +0x18 [CLAMP_OUTPUT]
};
static_assert(sizeof(MILCMD_ARITHMETICCOMPOSITEEFFECT) == 28, "MILCMD_ARITHMETICCOMPOSITEEFFECT");

// LINEARTRANSFEREFFECT (CLinearTransferEffect::ProcessUpdate 0x180118838): per channel, red, green, blue, alpha.
struct MilLinearTransfer
{
    float intercept;            // [D2D1_LINEARTRANSFER_PROP_<channel>_Y_INTERCEPT]
    float slope;                // [<channel>_SLOPE]
    BOOL disable;               // [<channel>_DISABLE]
};

struct MILCMD_LINEARTRANSFEREFFECT
{
    UINT type;                  // MilCmdLinearTransferEffect
    HMIL_RESOURCE handle;
    MilLinearTransfer channels[4];  // +0x08
    BOOL clampOutput;           // +0x38 [CLAMP_OUTPUT]
};
static_assert(sizeof(MILCMD_LINEARTRANSFEREFFECT) == 60, "MILCMD_LINEARTRANSFEREFFECT");

// TABLETRANSFEREFFECT (CTableTransferEffect::ProcessUpdate 0x180118DE0); the tables come in UPDATETABLE.
struct MILCMD_TABLETRANSFEREFFECT
{
    UINT type;                  // MilCmdTableTransferEffect
    HMIL_RESOURCE handle;
    BOOL disable[4];            // +0x08 red, green, blue, alpha [D2D1_TABLETRANSFER_PROP_<channel>_DISABLE]
    BOOL clampOutput;           // +0x18 [CLAMP_OUTPUT]
};
static_assert(sizeof(MILCMD_TABLETRANSFEREFFECT) == 28, "MILCMD_TABLETRANSFEREFFECT");

// TABLETRANSFEREFFECT_UPDATETABLE (CTableTransferEffect::ProcessUpdateTable 0x180114030): followed by floats appended
// to a channel's table [<channel>_TABLE], which they replace first unless fAppend.
struct MILCMD_TABLETRANSFEREFFECT_UPDATETABLE
{
    UINT type;                  // MilCmdTableTransferEffectUpdateTable
    HMIL_RESOURCE handle;
    BOOL fAppend;               // +0x08
    UINT channel;               // +0x0C 0 red, 1 green, 2 blue, 3 alpha
};
static_assert(sizeof(MILCMD_TABLETRANSFEREFFECT_UPDATETABLE) == 16, "MILCMD_TABLETRANSFEREFFECT_UPDATETABLE");

// COMPOSITEEFFECT and BLENDEFFECT (CBlendEffect::ProcessUpdate 0x180118320, which both use).
struct MILCMD_COMPOSITEEFFECT
{
    UINT type;                  // MilCmdCompositeEffect
    HMIL_RESOURCE handle;
    UINT mode;                  // +0x08 D2D1_COMPOSITE_MODE [D2D1_COMPOSITE_PROP_MODE]
};
static_assert(sizeof(MILCMD_COMPOSITEEFFECT) == 12, "MILCMD_COMPOSITEEFFECT");

struct MILCMD_BLENDEFFECT
{
    UINT type;                  // MilCmdBlendEffect
    HMIL_RESOURCE handle;
    UINT mode;                  // +0x08 D2D1_BLEND_MODE [D2D1_BLEND_PROP_MODE]
};
static_assert(sizeof(MILCMD_BLENDEFFECT) == 12, "MILCMD_BLENDEFFECT");

// AFFINETRANSFORM2DEFFECT (CAffineTransform2DEffect::ProcessUpdate 0x180117E34).
struct MILCMD_AFFINETRANSFORM2DEFFECT
{
    UINT type;                  // MilCmdAffineTransform2DEffect
    HMIL_RESOURCE handle;
    float matrix[6];            // +0x08 m11, m12, m21, m22, dx, dy [D2D1_2DAFFINETRANSFORM_PROP_TRANSFORM_MATRIX]
    UINT interpolationMode;     // +0x20 D2D1_2DAFFINETRANSFORM_INTERPOLATION_MODE [INTERPOLATION_MODE]
    UINT borderMode;            // +0x24 D2D1_BORDER_MODE [BORDER_MODE]
    float sharpness;            // +0x28 [SHARPNESS]
};
static_assert(sizeof(MILCMD_AFFINETRANSFORM2DEFFECT) == 44, "MILCMD_AFFINETRANSFORM2DEFFECT");

// OpenDWM's DWM content in applications' trees (docs/dcomp-plan.md D5a; SharedVisuals.h), from udwm: the visual goes under
// the shared visual hShared names (a handle win32k opened in this process for a DirectComposition visual the application
// shares with the DWM, 10240's RegisterSharedThumbnailVisual), above its children, once the decoder has made it; dwmcore
// closes the handle once it has read it. DETACH takes it out again. The visual stays the sender's resource.
struct MILCMD_VISUAL_ATTACHTOSHAREDVISUAL
{
    UINT type;                  // MilCmdVisualAttachToSharedVisual
    HMIL_RESOURCE handle;       // the visual
    UINT64 hShared;             // +0x08 the shared visual's handle, or 0
};
static_assert(sizeof(MILCMD_VISUAL_ATTACHTOSHAREDVISUAL) == 16, "MILCMD_VISUAL_ATTACHTOSHAREDVISUAL");

struct MILCMD_VISUAL_DETACHFROMSHAREDVISUAL
{
    UINT type;                  // MilCmdVisualDetachFromSharedVisual
    HMIL_RESOURCE handle;       // the visual
};
static_assert(sizeof(MILCMD_VISUAL_DETACHFROMSHAREDVISUAL) == 8, "MILCMD_VISUAL_DETACHFROMSHAREDVISUAL");

// PORT10: 10240's VISUAL_SETTRANSFORMPARENT (0x2C, CVisual::ProcessSetTransformParent 0x18002BF4C) and 19041's (0x1B1,
// 0x1800D5650): places the visual in its transform parent's space (0: none). When fAllowNonAncestor is 0 (10240, or
// 19041 byte +12 == 0) the parent must be an ancestor in the walked tree; when non-zero (19041 byte +12 != 0) any
// visual in the same tree (e.g. a sibling subtree for XAML popups) may be used.
struct MILCMD_VISUAL_SETTRANSFORMPARENT
{
    UINT type;                  // MilCmdVisualSetTransformParent
    HMIL_RESOURCE handle;       // the visual
    HMIL_RESOURCE hParent;      // +0x08 the transform parent (visual or visual reference controller), or 0
    UINT fAllowNonAncestor;     // +0x0C 0: ancestor only; non-zero: any visual in the same tree
};
static_assert(sizeof(MILCMD_VISUAL_SETTRANSFORMPARENT) == 16, "MILCMD_VISUAL_SETTRANSFORMPARENT");

// udwm's VisualRenderOptions block.
struct MILCMD_VISUAL_SETRENDEROPTIONS
{
    UINT type;                  // MilCmdVisualSetRenderOptions
    HMIL_RESOURCE handle;
    UINT flags;                 // +0x08 7 bits
    UINT interpolationMode;     // +0x0C 3 bits, MilBitmapInterpolationMode
    UINT option10;              // +0x10 4 bits (udwm never sets it)
    UINT prefilterOverride;     // +0x14 2 bits
    UINT reserved18;            // +0x18 not read
};
static_assert(sizeof(MILCMD_VISUAL_SETRENDEROPTIONS) == 28, "MILCMD_VISUAL_SETRENDEROPTIONS");

struct MILCMD_VISUAL_REMOVEALLCHILDREN
{
    UINT type;                  // MilCmdVisualRemoveAllChildren
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_VISUAL_REMOVEALLCHILDREN) == 8, "MILCMD_VISUAL_REMOVEALLCHILDREN");

struct MILCMD_VISUAL_INSERTCHILDAT
{
    UINT type;                  // MilCmdVisualInsertChildAt
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hChild;       // +0x08
    UINT index;                 // +0x0C
};
static_assert(sizeof(MILCMD_VISUAL_INSERTCHILDAT) == 16, "MILCMD_VISUAL_INSERTCHILDAT");

struct MILCMD_VISUAL_ADDRENDERPARAMETER
{
    UINT type;                  // MilCmdVisualAddRenderParameter
    HMIL_RESOURCE handle;
    MilVisualRenderParameter parameter;     // +0x08
};
static_assert(sizeof(MILCMD_VISUAL_ADDRENDERPARAMETER) == 48, "MILCMD_VISUAL_ADDRENDERPARAMETER");

// Followed by cbIncluded bytes of visual handles, then cbExcluded bytes.
struct MILCMD_VISUALGROUP
{
    UINT type;                  // MilCmdVisualGroup
    HMIL_RESOURCE handle;
    UINT cbIncluded;            // +0x08
    UINT cbExcluded;            // +0x0C
};
static_assert(sizeof(MILCMD_VISUALGROUP) == 16, "MILCMD_VISUALGROUP");

// Followed by cbData bytes of render instructions (CMilSlaveRenderData).
struct MILCMD_RENDERDATA
{
    UINT type;                  // MilCmdRenderData
    HMIL_RESOURCE handle;
    UINT cbData;                // +0x08
};
static_assert(sizeof(MILCMD_RENDERDATA) == 12, "MILCMD_RENDERDATA");

#pragma pack(pop)

#pragma pack(push, 4)

// Bitmaps (CMilSlaveBitmap; built by MilResource_SendCommandBitmapSource).
struct IMILBitmap;
struct IWICStream;

// The client's CBitmap by reference (same process).
struct MILCMD_BITMAP_SOURCE
{
    UINT type;                  // MilCmdBitmapSource
    HMIL_RESOURCE handle;
    UINT width;                 // +0x08
    UINT height;                // +0x0C
    UINT pixelFormat;           // +0x10 MilPixelFormat
    UINT stride;                // +0x14
    UINT offset;                // +0x18
    IMILBitmap *pBitmap;        // +0x1C a reference the bitmap resource takes
};
static_assert(sizeof(MILCMD_BITMAP_SOURCE) == 36, "MILCMD_BITMAP_SOURCE");

// Followed by cbPixels bytes of rows and cPaletteColors ARGB colours, padded to 4 bytes.
struct MILCMD_BITMAP_PIXELS
{
    UINT type;                  // MilCmdBitmapPixels
    HMIL_RESOURCE handle;
    UINT width;                 // +0x08
    UINT height;                // +0x0C
    UINT pixelFormat;           // +0x10 MilPixelFormat
    UINT stride;                // +0x14
    UINT offset;                // +0x18
    UINT cbPixels;              // +0x1C (not read)
    UINT cPaletteColors;        // +0x20
    double dpiX;                // +0x24
    double dpiY;                // +0x2C
};
static_assert(sizeof(MILCMD_BITMAP_PIXELS) == 52, "MILCMD_BITMAP_PIXELS");

// Followed by the encoded image.
struct MILCMD_BITMAP_COMPRESSEDPIXELS
{
    UINT type;                  // MilCmdBitmapCompressedPixels
    HMIL_RESOURCE handle;
    double dpiX;                // +0x08
    double dpiY;                // +0x10
};
static_assert(sizeof(MILCMD_BITMAP_COMPRESSEDPIXELS) == 24, "MILCMD_BITMAP_COMPRESSEDPIXELS");

// The encoded image as a stream (same process).
struct MILCMD_BITMAP_COMPRESSEDSOURCE
{
    UINT type;                  // MilCmdBitmapCompressedSource
    HMIL_RESOURCE handle;
    IWICStream *pStream;        // +0x08
    void *pBuffer;              // +0x10
    UINT cbBuffer;              // +0x18
    UINT reserved;              // +0x1C
    double dpiX;                // +0x20
    double dpiY;                // +0x28
};
static_assert(sizeof(MILCMD_BITMAP_COMPRESSEDSOURCE) == 48, "MILCMD_BITMAP_COMPRESSEDSOURCE");

// The pixels in a section the server maps (same process; the section handle is the server's duplicate).
struct MILCMD_BITMAP_SECTION
{
    UINT type;                  // MilCmdBitmapSection
    HMIL_RESOURCE handle;
    UINT width;                 // +0x08
    UINT height;                // +0x0C
    UINT pixelFormat;           // +0x10 MilPixelFormat
    UINT stride;                // +0x14
    UINT offset;                // +0x18 of the pixels in the view
    UINT cbPixels;              // +0x1C (not read)
    UINT64 hSection;            // +0x20
    double dpiX;                // +0x28
    double dpiY;                // +0x30
};
static_assert(sizeof(MILCMD_BITMAP_SECTION) == 56, "MILCMD_BITMAP_SECTION");

#pragma pack(pop)

#pragma pack(push, 4)

// Glyph caches and runs. ADDBITMAPS is followed by cGlyphs MILGLYPHBITMAP records (40 bytes and height * stride bytes
// each) and then their cGlyphs WORD glyph indices; REMOVEBITMAPS by the indices only.
struct MILCMD_GLYPHCACHE_BITMAPS
{
    UINT type;                  // MilCmdGlyphCacheAddBitmaps / MilCmdGlyphCacheRemoveBitmaps
    HMIL_RESOURCE handle;
    UINT faceIndex;             // +0x08
    UINT cGlyphs;               // +0x0C
};
static_assert(sizeof(MILCMD_GLYPHCACHE_BITMAPS) == 16, "MILCMD_GLYPHCACHE_BITMAPS");
typedef MILCMD_GLYPHCACHE_BITMAPS MILCMD_GLYPHCACHE_ADDBITMAPS;
typedef MILCMD_GLYPHCACHE_BITMAPS MILCMD_GLYPHCACHE_REMOVEBITMAPS;

#pragma pack(pop)

#pragma pack(push, 4)

// Followed by cGlyphs - 1 float x positions and cGlyphs WORD glyph indices (CGlyphRunStorage::InitStorage).
struct MILCMD_GLYPHRUN_CREATE
{
    UINT type;                  // MilCmdGlyphRunCreate
    HMIL_RESOURCE handle;       // the glyph run (created when the handle is new)
    HMIL_RESOURCE hGlyphCache;  // +0x08
    UINT cGlyphs;               // +0x0C
    int boldStrength;           // +0x10
};
static_assert(sizeof(MILCMD_GLYPHRUN_CREATE) == 20, "MILCMD_GLYPHRUN_CREATE");

struct MILCMD_GLYPHRUN_ADDREALIZATION
{
    UINT type;                  // MilCmdGlyphRunAddRealization
    HMIL_RESOURCE handle;
    UINT realizationIndex;      // +0x08 below 1000
    UINT faceIndex;             // +0x0C in the run's glyph cache
};
static_assert(sizeof(MILCMD_GLYPHRUN_ADDREALIZATION) == 16, "MILCMD_GLYPHRUN_ADDREALIZATION");

struct MILCMD_GLYPHRUN_REMOVEREALIZATION
{
    UINT type;                  // MilCmdGlyphRunRemoveRealization
    HMIL_RESOURCE handle;
    UINT realizationIndex;      // +0x08
};
static_assert(sizeof(MILCMD_GLYPHRUN_REMOVEREALIZATION) == 12, "MILCMD_GLYPHRUN_REMOVEREALIZATION");

#pragma pack(pop)

#pragma pack(push, 4)

// Followed by cbPositions bytes of float {x, y, z}, cbTextureCoordinates of MilPoint2D, cbColors of ARGB DWORDs and
// cbIndices of UINT indices.
struct MILCMD_MESHGEOMETRY2D
{
    UINT type;                  // MilCmdMeshGeometry2D
    HMIL_RESOURCE handle;
    UINT cbPositions;           // +0x08 a multiple of 12
    UINT cbTextureCoordinates;  // +0x0C a multiple of 16
    UINT cbColors;              // +0x10 a multiple of 4
    UINT cbIndices;             // +0x14 a multiple of 4
};
static_assert(sizeof(MILCMD_MESHGEOMETRY2D) == 24, "MILCMD_MESHGEOMETRY2D");

struct MILCMD_MESHGEOMETRY2D_SETCONSTANTOPACITY
{
    UINT type;                  // MilCmdMeshGeometry2DSetConstantOpacity
    HMIL_RESOURCE handle;
    UINT color;                 // +0x08 given to every vertex
};
static_assert(sizeof(MILCMD_MESHGEOMETRY2D_SETCONSTANTOPACITY) == 12, "MILCMD_MESHGEOMETRY2D_SETCONSTANTOPACITY");

// Followed by cbChildren bytes of Geometry2D handles (0 allowed).
struct MILCMD_GEOMETRY2DGROUP
{
    UINT type;                  // MilCmdGeometry2DGroup
    HMIL_RESOURCE handle;
    UINT cbChildren;            // +0x08
};
static_assert(sizeof(MILCMD_GEOMETRY2DGROUP) == 12, "MILCMD_GEOMETRY2DGROUP");

#pragma pack(pop)

// A vertex of a 2D mesh as the drawing code takes it (CMilGeometry2DDuce::GetMeshData).
struct MilVertexXYZDUV2
{
    float x, y, z;              // +0x00
    DWORD diffuse;              // +0x0C ARGB
    float u, v;                 // +0x10
    float u2, v2;               // +0x18 (0)
};
static_assert(sizeof(MilVertexXYZDUV2) == 32, "MilVertexXYZDUV2");

#pragma pack(push, 4)

// A cached image of a visual subtree (CMilCachedVisualImageDuce).
struct MILCMD_CACHEDVISUALIMAGE
{
    UINT type;                  // MilCmdCachedVisualImage
    HMIL_RESOURCE handle;
    MilPointAndSizeD viewBox;   // +0x08
    MilSizeD renderSize;        // +0x28
    HMIL_RESOURCE hViewBoxAnimations;       // +0x38 a rect value resource, or 0
    HMIL_RESOURCE hRenderSizeAnimations;    // +0x3C a size value resource, or 0
    HMIL_RESOURCE hVisual;      // +0x40
    UINT viewBoxUnits;          // +0x44 MilBrushMappingMode
    UINT format;                // +0x48 DXGI_FORMAT of the image
    BOOL fPremultiplied;        // +0x4C
    UINT colorSpace;            // +0x50 ColorSpace
};
static_assert(sizeof(MILCMD_CACHEDVISUALIMAGE) == 84, "MILCMD_CACHEDVISUALIMAGE");

struct MILCMD_CACHEDVISUALIMAGE_FREEZE
{
    UINT type;                  // MilCmdCachedVisualImageFreeze
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_CACHEDVISUALIMAGE_FREEZE) == 8, "MILCMD_CACHEDVISUALIMAGE_FREEZE");

// PORT10: OpenDWM's (10240's CACHEDVISUALIMAGE_SNAPSHOT, 0x9A, 24 bytes, whose rectangle only chooses the display whose
// device renders the image: there is one device here). The image is rendered at once and kept
// (CMilCachedVisualImageDuce::ProcessSnapshot).
struct MILCMD_CACHEDVISUALIMAGE_SNAPSHOT
{
    UINT type;                  // MilCmdCachedVisualImageSnapshot
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_CACHEDVISUALIMAGE_SNAPSHOT) == 8, "MILCMD_CACHEDVISUALIMAGE_SNAPSHOT");

// PORT10: OpenDWM's PARTITION_FORCERENDER (0x4F50), from dwmredir for our dwmapi's #143 DwmpEnableDDASupport (10240
// dwmredir CWindowManager::RenderDesktopForDDA 0x1800190F0 sends its Composition_ForceRender): the desktop target's next
// frame is rendered in full, as the DirectComposition decoder's PARTITION_FORCERENDER does (CComposition::
// Partition_ForceRender).
struct MILCMD_PARTITION_FORCERENDER
{
    UINT type;                  // MilCmdPartitionForceRender
};
static_assert(sizeof(MILCMD_PARTITION_FORCERENDER) == 4, "MILCMD_PARTITION_FORCERENDER");

// PORT10: OpenDWM's (0x4F79, docs/accent-plan.md section 9), from udwm (CDesktopManager::UpdateBackdropGlass) after each
// change of theme or colorization, off Windows 7: the glass DirectComposition's acrylic and backdrop brushes draw
// (CDrawingContext::DrawBackdropBlur), as an accent's state 3 draws it, without its environment map. The colours and
// balances are an active window's glass in the user's colorization, as a DrawGlass record's resources carry them. The
// composition keeps the last one (CComposition::Composition_SetBackdropGlass).
struct MILCMD_COMPOSITION_SETBACKDROPGLASS
{
    UINT type;                          // MilCmdCompositionSetBackdropGlass
    D3DCOLORVALUE glassColor;           // +0x04 scRGB
    D3DCOLORVALUE afterglowColor;       // +0x14 scRGB
    float colorBalance;                 // +0x24 each as a DrawGlass balance: the percentage / 100
    float afterglowBalance;             // +0x28
    float blurBalance;                  // +0x2C
    UINT fOpaqueBlend;                  // +0x30 transparency off: a brush's tint is opaque
};
static_assert(sizeof(MILCMD_COMPOSITION_SETBACKDROPGLASS) == 52, "MILCMD_COMPOSITION_SETBACKDROPGLASS");

// OpenDWM's expressions and keyframe animations (docs/CMilBaseExpressionDuce.md, docs/dcomp-plan.md D7e2-D7e4): 10240's
// commands, the same layouts.

// Which floats of a value go where: count of them, each an index into the other value, the first in the highest bits:
// kind 1 two bits each in a byte (vectors), kind 2 four bits each in 64 (matrices). A target's mask
// (BASEEXPRESSION_SETTARGET) and a swizzle node's (MilExpressionNode).
namespace MilExpressionMaskKind
{
    enum Enum : UINT
    {
        Vector = 1,
        Matrix = 2,
    };
}

// The expression's value goes into the target's property (0 handle: none): the whole value, or with a mask some of the
// target's floats.
struct MILCMD_BASEEXPRESSION_SETTARGET
{
    UINT type;                  // MilCmdBaseExpressionSetTarget
    HMIL_RESOURCE handle;
    UINT fHasTarget;            // +0x08
    HMIL_RESOURCE hTarget;      // +0x0C
    UINT property;              // +0x10 the target's (MilAnimatedProperty, a property bag's id)
    UINT64 maskData;            // +0x14 the indices of the target's floats
    USHORT cMask;               // +0x1C 0: no mask
    USHORT maskKind;            // +0x1E MilExpressionMaskKind
};
static_assert(sizeof(MILCMD_BASEEXPRESSION_SETTARGET) == 32, "MILCMD_BASEEXPRESSION_SETTARGET");

// The target let go of: no more values, and its application is told.
struct MILCMD_BASEEXPRESSION_SETBINDINGBROKEN
{
    UINT type;                  // MilCmdBaseExpressionSetBindingBroken
    HMIL_RESOURCE handle;
    UINT fStop;                 // +0x08 a playing keyframe animation gives its target the stop behavior's value first
};
static_assert(sizeof(MILCMD_BASEEXPRESSION_SETBINDINGBROKEN) == 12, "MILCMD_BASEEXPRESSION_SETBINDINGBROKEN");

// The expression's program (MilExpressionNode records) in a shared section, and its cache of the values it read: cache
// entries of 8 to 72 bytes in a second section, which dwmcore writes.
struct MILCMD_EXPRESSION_SETNODESINFO
{
    UINT type;                  // MilCmdExpressionSetNodesInfo
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hNodeSection; // +0x08 a shared section
    UINT cbNodes;               // +0x0C at least 4
    UINT ibNodes;               // +0x10
    UINT maxStack;              // +0x14 (10240 reserves its value stack by it; ours grows)
    HMIL_RESOURCE hCacheSection;// +0x18 a shared section, or 0
    UINT cbCache;               // +0x1C at least 8 per entry
    UINT ibCache;               // +0x20
    UINT fClearCache;           // +0x24 the cache zeroed
    UINT cCacheEntries;         // +0x28 nonzero with a cache section only
    UINT fMustRecompute;        // +0x2C computed every frame, not once
    UINT outputType;            // +0x30 MilExpressionType
};
static_assert(sizeof(MILCMD_EXPRESSION_SETNODESINFO) == 52, "MILCMD_EXPRESSION_SETNODESINFO");

// A node of an expression's program, 4 to 68 bytes: the operator, then its operands. The program runs on a stack of
// values; the expression's value is what is left on it.
namespace MilExpressionOp
{
    enum Enum : UINT
    {
        Scalar = 0,             // a constant: its floats follow (8, 12, 16, 20, 28, 68 bytes)
        Vector2 = 1,
        Vector3 = 2,
        Vector4 = 3,
        Matrix3x2 = 4,
        Matrix4x4 = 5,
        Reference = 6,          // a resource's property (MilExpressionReferenceNode, 28 bytes)
        Absolute = 7,           // 7..22, 24..26, 29: operators, 4 bytes
        Negate = 8,
        Add = 9,
        Subtract = 10,
        Multiply = 11,
        Divide = 12,
        Modulus = 13,
        Min = 14,
        Max = 15,
        Clamp = 16,
        Scale = 17,
        Transform = 18,
        MakeVector2 = 19,
        MakeVector3 = 20,
        MakeVector4 = 21,
        MakeMatrix4x4 = 22,
        TranslateMatrix = 24,
        ScaleMatrix = 25,
        AxisAngleRotateMatrix = 26,
        Swizzle = 27,           // 16 bytes: MilExpressionSwizzle at +4
        SwizzleMatrix = 28,     // 24 bytes: MilExpressionSwizzle at +8
        MakeMatrix3x2 = 29,
    };
}

// A swizzle's or a target's mask: cIndices indices into the source's floats, by kind (MilExpressionMaskKind).
struct MilExpressionSwizzle
{
    BYTE cIndices;              // +0x00
    BYTE reserved[3];
    UINT kind;                  // +0x04 MilExpressionMaskKind
    UINT64 data;                // +0x08 kind 1: the low byte
};
static_assert(sizeof(MilExpressionSwizzle) == 16, "MilExpressionSwizzle");

// A reference node: the property's value, read from the resource or from the expression's cache.
namespace MilExpressionReference
{
    enum Enum : UINT
    {
        CacheFirst = 1,         // the cache's value, else the property's, which the cache keeps
        Live = 2,               // the property's, kept in the cache; the cache's when it cannot be read
    };
}

struct MilExpressionReferenceNode
{
    UINT op;                    // MilExpressionOp::Reference
    HMIL_RESOURCE hSource;      // +0x04 a resource of the expression's channel
    UINT property;              // +0x08
    UINT reserved[2];
    UINT kind;                  // +0x14 MilExpressionReference
    UINT ibCache;               // +0x18 its cache entry
};
static_assert(sizeof(MilExpressionReferenceNode) == 28, "MilExpressionReferenceNode");

// The keyframe animation's keyframes (MilKeyframe records) in a shared section, read at once.
namespace MilKeyframeStopBehavior
{
    enum Enum : UINT
    {
        LeaveCurrentValue = 0,
        SetToInitialValue = 1,
        SetToFinalValue = 2,
    };
}

struct MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA
{
    UINT type;                  // MilCmdKeyframeAnimationSetKeyframeData
    HMIL_RESOURCE handle;
    UINT valueType;             // +0x08 MilExpressionType: a scalar or a vector
    UINT cKeyframes;            // +0x0C at least 1
    HMIL_RESOURCE hSection;     // +0x10 a shared section
    UINT ibKeyframes;           // +0x14
    UINT cbKeyframes;           // +0x18 at least 48 per keyframe
    float delay;                // +0x1C seconds before the first keyframe's time runs
    INT iterations;             // +0x20 the repeats after the first run (0: once; negative: for ever)
    UINT stopBehavior;          // +0x24 MilKeyframeStopBehavior
};
static_assert(sizeof(MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA) == 40, "MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA");

namespace MilKeyframeValueKind
{
    enum Enum : UINT
    {
        Scalar = 1,
        Vector2 = 2,
        Vector3 = 3,
        Vector4 = 4,
        Expression = 5,         // the value of the animation's expression at this index (ADDEXPRESSIONRESOURCES)
    };
}

// The interpolation from the keyframe before, and its parameters. The Xaml ones' mode: 0 in, 1 out, 2 in and out.
namespace MilKeyframeInterpolation
{
    enum Enum : UINT
    {
        Linear = 0,
        CubicBezier = 1,        // x1, y1, x2, y2 (x clamped to [0, 1])
        Step = 2,               // steps, first step, last step, flags (1: the first is a single frame, 2: the last)
        XamlBack = 0x10001,     // mode, amplitude
        XamlBounce = 0x10002,   // mode, bounces, bounciness
        XamlCircle = 0x10003,   // mode
        XamlElastic = 0x10004,  // mode, oscillations, springiness
        XamlExponential = 0x10005, // mode, exponent
        XamlPower = 0x10006,    // mode, power
        XamlSine = 0x10007,     // mode
    };
}

struct MilKeyframe
{
    float time;                 // +0x00 seconds
    UINT interpolation;         // +0x04 MilKeyframeInterpolation; 10240 has the first two
    float rgBezier[4];          // +0x08 the interpolation's parameters
    UINT valueKind;             // +0x18 MilKeyframeValueKind
    UINT reserved;
    float rgf[4];               // +0x20 the value; for an expression its index (a UINT)
};
static_assert(sizeof(MilKeyframe) == 48, "MilKeyframe");

// The expressions keyframes take their values from: cExpressions base expression handles follow.
struct MILCMD_KEYFRAMEANIMATION_ADDEXPRESSIONRESOURCES
{
    UINT type;                  // MilCmdKeyframeAnimationAddExpressionResources
    HMIL_RESOURCE handle;
    UINT cExpressions;          // +0x08
};
static_assert(sizeof(MILCMD_KEYFRAMEANIMATION_ADDEXPRESSIONRESOURCES) == 12,
              "MILCMD_KEYFRAMEANIMATION_ADDEXPRESSIONRESOURCES");

namespace MilKeyframePlayback
{
    enum Enum : UINT
    {
        Stop = 0,
        Play = 1,
        Pause = 2,
    };
}

struct MILCMD_KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE
{
    UINT type;                  // MilCmdKeyframeAnimationUpdatePlaybackState
    HMIL_RESOURCE handle;
    UINT state;                 // +0x08 MilKeyframePlayback
    UINT64 qpcBegin;            // +0x0C when it began, unless fNow
    UINT fNow;                  // +0x14 at the frame's time
};
static_assert(sizeof(MILCMD_KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE) == 24, "MILCMD_KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE");

// The resource's notifications go to callbackId, through the channel the command came on (MilMessageClass::
// ExpressionStateChange, PropertyChange).
struct MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID
{
    UINT type;                  // MilCmdNotificationResourceSetCallbackId
    HMIL_RESOURCE handle;
    UINT callbackId;            // +0x08 0: none
};
static_assert(sizeof(MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID) == 12, "MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID");

// The visual's properties whose changes its application is told of: bit n for property n (MilAnimatedProperty::
// VisualOffset, VisualSize).
struct MILCMD_VISUAL_SETPROPERTYCHANGEMASK
{
    UINT type;                  // MilCmdVisualSetPropertyChangeMask
    HMIL_RESOURCE handle;
    UINT mask;                  // +0x08
};
static_assert(sizeof(MILCMD_VISUAL_SETPROPERTYCHANGEMASK) == 12, "MILCMD_VISUAL_SETPROPERTYCHANGEMASK");

// OpenDWM's 19041 per-property setters (dispatched through MilProperties::Set).
struct MILCMD_RESOURCE_SETSCALARPROPERTY
{
    UINT type;                  // MilCmdResourceSetScalarProperty
    HMIL_RESOURCE handle;
    UINT property;              // +0x08 MilAnimatedProperty
    float value;                // +0x0C
};
static_assert(sizeof(MILCMD_RESOURCE_SETSCALARPROPERTY) == 16, "MILCMD_RESOURCE_SETSCALARPROPERTY");

struct MILCMD_RESOURCE_SETVALUEPROPERTY
{
    UINT type;                  // MilCmdResourceSetValueProperty
    HMIL_RESOURCE handle;
    UINT property;              // +0x08 MilAnimatedProperty
    UINT valueType;             // +0x0C MilExpressionType
    float rgf[16];              // +0x10
};
static_assert(sizeof(MILCMD_RESOURCE_SETVALUEPROPERTY) == 80, "MILCMD_RESOURCE_SETVALUEPROPERTY");

// 19041's GEOMETRY_SETTRANSFORM (0xA2): a transform resource instead of an inline 3x2 double matrix.
struct MILCMD_GEOMETRY_SETTRANSFORMRESOURCE
{
    UINT type;                  // MilCmdGeometrySetTransformResource
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hTransform;   // +0x08 a 2D or 3D transform, or 0
};
static_assert(sizeof(MILCMD_GEOMETRY_SETTRANSFORMRESOURCE) == 12, "MILCMD_GEOMETRY_SETTRANSFORMRESOURCE");

struct MILCMD_EFFECTGROUP_SETTRANSFORM3D
{
    UINT type;                  // MilCmdEffectGroupSetTransform3D
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hTransform3D; // +0x08 a 3D or 2D transform, or 0
};
static_assert(sizeof(MILCMD_EFFECTGROUP_SETTRANSFORM3D) == 12, "MILCMD_EFFECTGROUP_SETTRANSFORM3D");

struct MILCMD_EFFECTGROUP_SETFLAGS
{
    UINT type;                  // MilCmdEffectGroupSetFlags
    HMIL_RESOURCE handle;
    UINT flags;                 // +0x08
};
static_assert(sizeof(MILCMD_EFFECTGROUP_SETFLAGS) == 12, "MILCMD_EFFECTGROUP_SETFLAGS");

// Followed by cbChildren bytes of child transform handles to append.
struct MILCMD_TRANSFORMGROUP_APPEND
{
    UINT type;                  // MilCmdTransformGroupAppend
    HMIL_RESOURCE handle;
    UINT cbChildren;            // +0x08
};
static_assert(sizeof(MILCMD_TRANSFORMGROUP_APPEND) == 12, "MILCMD_TRANSFORMGROUP_APPEND");

struct MILCMD_TRANSFORM3DGROUP_APPEND
{
    UINT type;                  // MilCmdTransform3DGroupAppend
    HMIL_RESOURCE handle;
    UINT cbChildren;            // +0x08
};
static_assert(sizeof(MILCMD_TRANSFORM3DGROUP_APPEND) == 12, "MILCMD_TRANSFORM3DGROUP_APPEND");

struct MILCMD_VISUAL_SETVISIBLE
{
    UINT type;                  // MilCmdVisualSetVisible
    HMIL_RESOURCE handle;
    UINT fVisible;              // +0x08 nonzero: visible, 0: hidden
};
static_assert(sizeof(MILCMD_VISUAL_SETVISIBLE) == 12, "MILCMD_VISUAL_SETVISIBLE");

struct MILCMD_RECTANGLEGEOMETRY_SETMODE
{
    UINT type;                  // MilCmdRectangleGeometrySetMode
    HMIL_RESOURCE handle;
    UINT fUseInset;             // +0x08 nonzero: right/bottom are insets from the visual's layout size
    UINT fUseCornerRadius;      // +0x0C nonzero: uniform corner radius
};
static_assert(sizeof(MILCMD_RECTANGLEGEOMETRY_SETMODE) == 16, "MILCMD_RECTANGLEGEOMETRY_SETMODE");

// 19041 Visual Layer & clips (0x4F62..0x4F71).
struct MILCMD_VISUALREFERENCECONTROLLER
{
    UINT type;                  // MilCmdVisualReferenceController
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hVisual;      // +0x08 a visual, or 0
};
static_assert(sizeof(MILCMD_VISUALREFERENCECONTROLLER) == 12, "MILCMD_VISUALREFERENCECONTROLLER");

struct MILCMD_SPRITEVISUAL_SETBRUSH
{
    UINT type;                  // MilCmdSpriteVisualSetBrush
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hBrush;       // +0x08 a composition brush (TYPE_COMPOSITIONBRUSH), or 0
};
static_assert(sizeof(MILCMD_SPRITEVISUAL_SETBRUSH) == 12, "MILCMD_SPRITEVISUAL_SETBRUSH");

struct MILCMD_COLORBRUSH_SETCOLOR
{
    UINT type;                  // MilCmdColorBrushSetColor
    HMIL_RESOURCE handle;
    D3DCOLORVALUE color;        // +0x08 RGBA floats (sRGB)
};
static_assert(sizeof(MILCMD_COLORBRUSH_SETCOLOR) == 24, "MILCMD_COLORBRUSH_SETCOLOR");

struct MILCMD_SURFACEBRUSH_SETSURFACE
{
    UINT type;                  // MilCmdSurfaceBrushSetSurface
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hSurface;     // +0x08 a composition surface bitmap, a primitive group, or 0
    int rcSource[4];            // +0x0C left, top, right, bottom in texels (all 0: full surface)
};
static_assert(sizeof(MILCMD_SURFACEBRUSH_SETSURFACE) == 28, "MILCMD_SURFACEBRUSH_SETSURFACE");

struct MILCMD_SURFACEBRUSH_SETSTRETCH
{
    UINT type;                  // MilCmdSurfaceBrushSetStretch
    HMIL_RESOURCE handle;
    UINT stretch;               // +0x08 MilCompositionStretch
};
static_assert(sizeof(MILCMD_SURFACEBRUSH_SETSTRETCH) == 12, "MILCMD_SURFACEBRUSH_SETSTRETCH");

struct MILCMD_SURFACEBRUSH_SETALIGNMENT
{
    UINT type;                  // MilCmdSurfaceBrushSetAlignment
    HMIL_RESOURCE handle;
    UINT fVertical;             // +0x08 0: horizontal, 1: vertical
    float ratio;                // +0x0C [0, 1]
};
static_assert(sizeof(MILCMD_SURFACEBRUSH_SETALIGNMENT) == 16, "MILCMD_SURFACEBRUSH_SETALIGNMENT");

struct MILCMD_SURFACEBRUSH_SETTRANSFORM
{
    UINT type;                  // MilCmdSurfaceBrushSetTransform
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hTransform;   // +0x08 a 2D transform, or 0
};
static_assert(sizeof(MILCMD_SURFACEBRUSH_SETTRANSFORM) == 12, "MILCMD_SURFACEBRUSH_SETTRANSFORM");

struct MILCMD_SURFACEBRUSH_SETSNAPTOPIXELS
{
    UINT type;                  // MilCmdSurfaceBrushSetSnapToPixels
    HMIL_RESOURCE handle;
    BYTE fSnap;                 // +0x08 the rest of the four bytes means nothing
    BYTE rgUnused[3];
};
static_assert(sizeof(MILCMD_SURFACEBRUSH_SETSNAPTOPIXELS) == 12, "MILCMD_SURFACEBRUSH_SETSNAPTOPIXELS");

struct MILCMD_SURFACEBRUSH_SETINTERPOLATION
{
    UINT type;                  // MilCmdSurfaceBrushSetInterpolation
    HMIL_RESOURCE handle;
    UINT mode;                  // +0x08 MilBitmapInterpolationMode
};
static_assert(sizeof(MILCMD_SURFACEBRUSH_SETINTERPOLATION) == 12, "MILCMD_SURFACEBRUSH_SETINTERPOLATION");

struct MILCMD_NINEGRIDBRUSH_SETSOURCE
{
    UINT type;                  // MilCmdNineGridBrushSetSource
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hSource;      // +0x08 a composition brush, or 0
};
static_assert(sizeof(MILCMD_NINEGRIDBRUSH_SETSOURCE) == 12, "MILCMD_NINEGRIDBRUSH_SETSOURCE");

struct MILCMD_NINEGRIDBRUSH_SETINSET
{
    UINT type;                  // MilCmdNineGridBrushSetInset
    HMIL_RESOURCE handle;
    UINT propId;                // +0x08 0/1 bottom, 3/4 left, 5/6 right, 8/9 top (inset / scale)
    float value;                // +0x0C
};
static_assert(sizeof(MILCMD_NINEGRIDBRUSH_SETINSET) == 16, "MILCMD_NINEGRIDBRUSH_SETINSET");

struct MILCMD_NINEGRIDBRUSH_SETHOLLOW
{
    UINT type;                  // MilCmdNineGridBrushSetHollow
    HMIL_RESOURCE handle;
    UINT fHollow;               // +0x08
};
static_assert(sizeof(MILCMD_NINEGRIDBRUSH_SETHOLLOW) == 12, "MILCMD_NINEGRIDBRUSH_SETHOLLOW");

struct MILCMD_MASKBRUSH_SETSOURCE
{
    UINT type;                  // MilCmdMaskBrushSetSource
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hSource;      // +0x08 a composition brush, or 0
};
static_assert(sizeof(MILCMD_MASKBRUSH_SETSOURCE) == 12, "MILCMD_MASKBRUSH_SETSOURCE");

struct MILCMD_MASKBRUSH_SETMASK
{
    UINT type;                  // MilCmdMaskBrushSetMask
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hMask;        // +0x08 a composition brush, or 0
};
static_assert(sizeof(MILCMD_MASKBRUSH_SETMASK) == 12, "MILCMD_MASKBRUSH_SETMASK");

struct MILCMD_EFFECTBRUSH_SETINPUT
{
    UINT type;                  // MilCmdEffectBrushSetInput
    HMIL_RESOURCE handle;
    UINT index;                 // +0x08 input slot (0..7)
    HMIL_RESOURCE hBrush;       // +0x0C a composition brush, or 0
};
static_assert(sizeof(MILCMD_EFFECTBRUSH_SETINPUT) == 16, "MILCMD_EFFECTBRUSH_SETINPUT");

struct MILCMD_EFFECTBRUSH_SETPROPERTYSET
{
    UINT type;                  // MilCmdEffectBrushSetPropertySet
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hPropertySet; // +0x08 a property bag (TYPE_PROPERTYBAG), or 0
};
static_assert(sizeof(MILCMD_EFFECTBRUSH_SETPROPERTYSET) == 12, "MILCMD_EFFECTBRUSH_SETPROPERTYSET");

struct MILCMD_EFFECTTEMPLATE
{
    UINT type;                  // MilCmdEffectTemplate
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hSection;     // +0x08 the shared section that holds the description (docs/EffectGraph.md)
    UINT ibDescription;         // +0x0C
    UINT cbDescription;         // +0x10 read while the command runs: the sender may use the memory again after it
};
static_assert(sizeof(MILCMD_EFFECTTEMPLATE) == 20, "MILCMD_EFFECTTEMPLATE");

struct MILCMD_EFFECTBRUSH_SETTEMPLATE
{
    UINT type;                  // MilCmdEffectBrushSetTemplate
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hTemplate;    // +0x08 an effect template (TYPE_EFFECTTEMPLATE), or 0
};
static_assert(sizeof(MILCMD_EFFECTBRUSH_SETTEMPLATE) == 12, "MILCMD_EFFECTBRUSH_SETTEMPLATE");

// Followed by MilRectF[] rectangles.
struct MILCMD_REGIONGEOMETRY_SETRECTS
{
    UINT type;                  // MilCmdRegionGeometrySetRects
    HMIL_RESOURCE handle;
    UINT fAppend;               // +0x08 0: replace, 1: append
};
static_assert(sizeof(MILCMD_REGIONGEOMETRY_SETRECTS) == 12, "MILCMD_REGIONGEOMETRY_SETRECTS");

// 19041's value types that are one of OpenDWM's with another meaning, for a keyframe animation's interpolation.
namespace MilExpressionKind
{
    enum Enum : UINT
    {
        None = 0,
        Boolean = 1,            // 17, a scalar
        Color = 2,              // 70, a vector4
        Quaternion = 3,         // 71, a vector4
        Path = 4,               // 11: OpenDWM's {path index, path index, progress}, a vector3
    };
}

// 19041 BASEEXPRESSION_SETTARGET (0x1A): adds the translated MilExpressionType outputType that 19041 moved here from
// EXPRESSION_SETNODESINFO / KEYFRAMEANIMATION_SETKEYFRAMEDATA.
struct MILCMD_BASEEXPRESSION_SETTARGET19041
{
    UINT type;                  // MilCmdBaseExpressionSetTarget19041
    HMIL_RESOURCE handle;
    UINT fHasTarget;            // +0x08
    HMIL_RESOURCE hTarget;      // +0x0C
    UINT property;              // +0x10 mapped MilAnimatedProperty (or PropertyBag id)
    UINT64 maskData;            // +0x14
    USHORT cMask;               // +0x1C
    USHORT maskKind;            // +0x1E
    UINT outputType;            // +0x20 MilExpressionType
    UINT outputKind;            // +0x24 MilExpressionKind
};
static_assert(sizeof(MILCMD_BASEEXPRESSION_SETTARGET19041) == 40, "MILCMD_BASEEXPRESSION_SETTARGET19041");

// OpenDWM's interactions (docs/CMilInteractionDuce.md, docs/dcomp-plan.md D6-input): where the mouse input that lands on
// a visual goes. 19041's commands, reduced to what the drag regions use.
struct MILCMD_INTERACTION_SETINPUTSINK
{
    UINT type;                  // MilCmdInteractionSetInputSink
    HMIL_RESOURCE handle;
    UINT64 hSink;               // +0x08 a composition input sink handle of this process, or 0: none. The interaction
                                // keeps a duplicate of it
    UINT64 hwnd;                // +0x10 the window the sink's mouse queue routes to, or 0
    UINT pointerQueues;         // +0x18 1 << MilInteractionInput::Touch, Pen: the sink has a queue for these
    UINT pad;
};
static_assert(sizeof(MILCMD_INTERACTION_SETINPUTSINK) == 32, "MILCMD_INTERACTION_SETINPUTSINK");

// An interaction's mouse configuration (19041 win32kbase CVisualMarshaler::RedirectMouseToHwnd 0x1C009B7A8 sets 0x100
// for DCompositionAttachMouseDragToHwnd, 0x803F for the wheel's).
namespace MilInteractionMouse
{
    enum Enum : UINT
    {
        Wheel = 0x3F,           // the wheel, by direction (MilInteractionInput's flags), when WheelToo is set
        WheelToo = 0x8000,
        ButtonDown = 0x100,     // a button going down on the visual goes to the sink's window
        Move = 0x400,           // ... and the mouse there otherwise: its moves, a button going up
    };
}

struct MILCMD_INTERACTION_SETMOUSECONFIGURATION
{
    UINT type;                  // MilCmdInteractionSetMouseConfiguration
    HMIL_RESOURCE handle;
    UINT flags;                 // +0x08 MilInteractionMouse
};
static_assert(sizeof(MILCMD_INTERACTION_SETMOUSECONFIGURATION) == 12, "MILCMD_INTERACTION_SETMOUSECONFIGURATION");

struct MILCMD_VISUAL_SETINTERACTION
{
    UINT type;                  // MilCmdVisualSetInteraction
    HMIL_RESOURCE handle;       // the visual
    HMIL_RESOURCE hInteraction; // +0x08 an interaction (TYPE_INTERACTION), or 0: none
};
static_assert(sizeof(MILCMD_VISUAL_SETINTERACTION) == 12, "MILCMD_VISUAL_SETINTERACTION");

struct MILCMD_VISUAL_SETWINDOWBACKGROUNDTREATMENT
{
    UINT type;                  // MilCmdVisualSetWindowBackgroundTreatment
    HMIL_RESOURCE handle;       // the visual
    HMIL_RESOURCE hBrush;       // +0x08 a composition brush (TYPE_COMPOSITIONBRUSH), or 0: none
};
static_assert(sizeof(MILCMD_VISUAL_SETWINDOWBACKGROUNDTREATMENT) == 12, "MILCMD_VISUAL_SETWINDOWBACKGROUNDTREATMENT");

// The node's slots are MilNodeSlots' (CMilNode.h).
struct MILCMD_RESOURCE_SETUINT
{
    UINT type;                  // MilCmdResourceSetUInt
    HMIL_RESOURCE handle;       // a resource with a node
    UINT slot;
    UINT value;
};
static_assert(sizeof(MILCMD_RESOURCE_SETUINT) == 16, "MILCMD_RESOURCE_SETUINT");

struct MILCMD_RESOURCE_SETREFERENCE
{
    UINT type;                  // MilCmdResourceSetReference
    HMIL_RESOURCE handle;       // a resource with a node
    UINT slot;
    HMIL_RESOURCE hReference;   // +0x0C 0: none
};
static_assert(sizeof(MILCMD_RESOURCE_SETREFERENCE) == 16, "MILCMD_RESOURCE_SETREFERENCE");

struct MILCMD_RESOURCE_SETARRAY
{
    UINT type;                  // MilCmdResourceSetArray
    HMIL_RESOURCE handle;       // a resource with a node
    UINT slot;
    UINT fAppend;               // +0x0C after the array's, or in their place
    UINT cbArray;               // +0x10 what follows: handles, or bytes
};
static_assert(sizeof(MILCMD_RESOURCE_SETARRAY) == 20, "MILCMD_RESOURCE_SETARRAY");

// 19041 CExpression reference entry (24 bytes, EXPRESSION_SETREFERENCEINFO 0x95).
struct MilExpressionReferenceInfo19041
{
    UINT property;              // +0x00 19041 property id (mapped per source resource type on query)
    UINT targetType;            // +0x04
    UINT mode;                  // +0x08 1 = CacheFirst, 2 = Live
    UINT ibCache;               // +0x0C byte offset in cache section
    UINT fApplyTargetMask;      // +0x10 1 = apply target's subchannel mask
    UINT sourceIndex;           // +0x14 index into sources array (EXPRESSION_SETSOURCES)
};
static_assert(sizeof(MilExpressionReferenceInfo19041) == 24, "MilExpressionReferenceInfo19041");

// Followed by cRefs * MilExpressionReferenceInfo19041.
struct MILCMD_EXPRESSION_SETREFERENCEINFO
{
    UINT type;                  // MilCmdExpressionSetReferenceInfo
    HMIL_RESOURCE handle;
    UINT cRefs;                 // +0x08
    UINT cTotal;                // +0x0C
};
static_assert(sizeof(MILCMD_EXPRESSION_SETREFERENCEINFO) == 16, "MILCMD_EXPRESSION_SETREFERENCEINFO");

// Followed by cSources * HMIL_RESOURCE.
struct MILCMD_EXPRESSION_SETSOURCES
{
    UINT type;                  // MilCmdExpressionSetSources
    HMIL_RESOURCE handle;
    UINT cSources;              // +0x08
    UINT cTotal;                // +0x0C
};
static_assert(sizeof(MILCMD_EXPRESSION_SETSOURCES) == 16, "MILCMD_EXPRESSION_SETSOURCES");

// 19041 EXPRESSION_SETNODESINFO (0x94, 44 bytes; exact wire layout).
struct MILCMD_EXPRESSION_SETNODESINFO19041
{
    UINT type;                  // MilCmdExpressionSetNodesInfo19041
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hNodeSection; // +0x08
    UINT cbNodes;               // +0x0C
    UINT ibNodes;               // +0x10
    HMIL_RESOURCE hCacheSection;// +0x14
    UINT cbCache;               // +0x18
    UINT ibCache;               // +0x1C
    UINT fClearCache;           // +0x20
    UINT cCacheEntries;         // +0x24
    UINT fMustRecompute;        // +0x28
};
static_assert(sizeof(MILCMD_EXPRESSION_SETNODESINFO19041) == 44, "MILCMD_EXPRESSION_SETNODESINFO19041");

namespace MilKeyframeDirection
{
    enum Enum : UINT
    {
        Normal = 0,
        Reverse = 1,
        Alternate = 2,
        AlternateReverse = 3,
        Driven = 4,             // no time of its own: hDriver's value is the progress, 0..1, over the keyframes
    };
}

// What the target shows during the delay.
namespace MilKeyframeDelayBehavior
{
    enum Enum : UINT
    {
        TargetsOwnValue = 0,
        InitialValue = 1,       // 10240's keyframe animations too
    };
}

// 19041 KEYFRAMEANIMATION_SETKEYFRAMEDATA (0xE6 -> 52 bytes). Keyframes use 19041's 48-byte KeyframeData layout and
// the outputType already set by BASEEXPRESSION_SETTARGET.
struct MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041
{
    UINT type;                  // MilCmdKeyframeAnimationSetKeyframeData19041
    HMIL_RESOURCE handle;
    UINT cKeyframes;            // +0x08
    HMIL_RESOURCE hSection;     // +0x0C
    UINT ibKeyframes;           // +0x10
    UINT cbKeyframes;           // +0x14
    float delay;                // +0x18 seconds
    float iterationCount;       // +0x1C 1.0 once, < 0 forever
    UINT direction;             // +0x20 MilKeyframeDirection
    UINT stopBehavior;          // +0x24 MilKeyframeStopBehavior
    UINT colorSpace;            // +0x28 CompositionColorSpace: 0 auto, 1 HSL, 2 RGB, 3 linear HSL, 4 linear RGB
    HMIL_RESOURCE hDriver;      // +0x2C the TYPE_ANIMATION bound to its KeyframeProgress (direction Driven only), or 0
    UINT delayBehavior;         // +0x30 MilKeyframeDelayBehavior
};
static_assert(sizeof(MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041) == 52, "MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041");

struct MILCMD_KEYFRAMEANIMATION_SETFLOAT
{
    UINT type;                  // MilCmdKeyframeAnimationSetPlaybackRate or MilCmdKeyframeAnimationSetProgress
    HMIL_RESOURCE handle;
    float value;                // +0x08
};
static_assert(sizeof(MILCMD_KEYFRAMEANIMATION_SETFLOAT) == 12, "MILCMD_KEYFRAMEANIMATION_SETFLOAT");

// The paths a path animation's keyframes name by index, in one or more commands before the keyframes: MilKeyframePath
// entries follow.
struct MILCMD_KEYFRAMEANIMATION_SETPATHDATA
{
    UINT type;                  // MilCmdKeyframeAnimationSetPathData
    HMIL_RESOURCE handle;
    UINT fAppend;               // +0x08 not the first of the commands
    UINT cPaths;                // +0x0C the paths of all of them
};
static_assert(sizeof(MILCMD_KEYFRAMEANIMATION_SETPATHDATA) == 16, "MILCMD_KEYFRAMEANIMATION_SETPATHDATA");

struct MilKeyframePath
{
    HMIL_RESOURCE hSection;     // a shared section
    UINT ibPath;
    UINT cbPath;                // PATHGEOMETRY_SETPATH's segments (VectorShape::AddPath)
};

struct MILCMD_KEYFRAMEANIMATION_SETPROGRESSBEHAVIOR
{
    UINT type;                  // MilCmdKeyframeAnimationSetProgressBehavior
    HMIL_RESOURCE handle;
    UINT fWithDelay;            // +0x08 SetProgress's progress is over the delay and the keyframes
};
static_assert(sizeof(MILCMD_KEYFRAMEANIMATION_SETPROGRESSBEHAVIOR) == 12, "MILCMD_KEYFRAMEANIMATION_SETPROGRESSBEHAVIOR");

struct MILCMD_KEYFRAMEANIMATION_SETSEEKSTATE
{
    UINT type;                  // MilCmdKeyframeAnimationSetSeekState
    HMIL_RESOURCE handle;
    UINT64 qpc;                 // +0x08 when it was at the position, unless fNow
    INT64 position;             // +0x10 100 ns
    UINT fNow;                  // +0x18 at the frame's time
};
static_assert(sizeof(MILCMD_KEYFRAMEANIMATION_SETSEEKSTATE) == 28, "MILCMD_KEYFRAMEANIMATION_SETSEEKSTATE");

struct MILCMD_NATURALANIMATION_SETMOTION
{
    UINT type;                  // MilCmdNaturalAnimationSetBounceParameters or ..SetSpringParameters
    HMIL_RESOURCE handle;
    float rgParameters[2];      // +0x08 acceleration, restitution; or damping ratio, period in seconds
};
static_assert(sizeof(MILCMD_NATURALANIMATION_SETMOTION) == 16, "MILCMD_NATURALANIMATION_SETMOTION");

struct MILCMD_NATURALANIMATION_SETCOMMONPARAMETERS
{
    UINT type;                  // MilCmdNaturalAnimationSetCommonParameters
    HMIL_RESOURCE handle;
    float delay;                // +0x08 seconds
    UINT delayBehavior;         // +0x0C MilKeyframeDelayBehavior
    UINT stopBehavior;          // +0x10 MilKeyframeStopBehavior
    UINT fNow;                  // +0x14 it begins with its first frame
    UINT64 qpcBegin;            // +0x18
};
static_assert(sizeof(MILCMD_NATURALANIMATION_SETCOMMONPARAMETERS) == 32, "MILCMD_NATURALANIMATION_SETCOMMONPARAMETERS");

struct MILCMD_BASEEXPRESSION_ADDINITIALVALUEEXPRESSIONS
{
    UINT type;                  // MilCmdBaseExpressionAddInitialValueExpressions
    HMIL_RESOURCE handle;
    UINT cExpressions;          // +0x08 base expression handles follow
};
static_assert(sizeof(MILCMD_BASEEXPRESSION_ADDINITIALVALUEEXPRESSIONS) == 12, "MILCMD_BASEEXPRESSION_ADDINITIALVALUEEXPRESSIONS");

// The conditional expression and the interaction tracker (docs/CMilInteractionTrackerDuce.md).
namespace MilConditionalSelection
{
    enum Enum : UINT
    {
        First = 1,              // the value of the first condition that holds
        Sum = 2,                // of all that do
    };
}

namespace MilInertiaModifierKind
{
    enum Enum : UINT
    {
        RestingValue = 1,       // where it comes to rest
        Motion = 2,             // its acceleration
        NaturalMotion = 3,      // a natural animation
    };
}

namespace MilTrackerClamping { enum Enum : UINT { Auto = 0, Disabled = 1 }; }
namespace MilTrackerPositionUpdate { enum Enum : UINT { Default = 0, AllowScaleAnimation = 1 }; }

struct MilInteractionTrackerState
{
    enum Enum : UINT { Idle = 0, Interacting = 1, Inertia = 2, CustomAnimation = 3 };
};

struct MilInteractionTrackerShift
{
    UINT axis;                  // 0 x, 1 y
    float shift;
    float from;                 // only a position at least here is shifted
};

struct MILCMD_CONDITIONALEXPRESSION_ADDCONDITIONS
{
    UINT type;                  // MilCmdConditionalExpressionAddConditions
    HMIL_RESOURCE handle;
    UINT cConditions;           // +0x08 pairs of base expression handles follow: a condition and its value
};
static_assert(sizeof(MILCMD_CONDITIONALEXPRESSION_ADDCONDITIONS) == 12, "MILCMD_CONDITIONALEXPRESSION_ADDCONDITIONS");

struct MILCMD_CONDITIONALEXPRESSION_SETDEFAULT
{
    UINT type;                  // MilCmdConditionalExpressionSetDefault
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hDefault;     // +0x08 a base expression: the value when no condition holds; or 0
};
static_assert(sizeof(MILCMD_CONDITIONALEXPRESSION_SETDEFAULT) == 12, "MILCMD_CONDITIONALEXPRESSION_SETDEFAULT");

struct MILCMD_CONDITIONALEXPRESSION_SETSELECTION
{
    UINT type;                  // MilCmdConditionalExpressionSetSelection
    HMIL_RESOURCE handle;
    UINT selection;             // +0x08 MilConditionalSelection
};
static_assert(sizeof(MILCMD_CONDITIONALEXPRESSION_SETSELECTION) == 12, "MILCMD_CONDITIONALEXPRESSION_SETSELECTION");

struct MILCMD_INTERACTIONTRACKER_REQUESTPOSITION
{
    UINT type;                  // MilCmdInteractionTrackerSetRequestedPosition, ..DeltaPosition
    HMIL_RESOURCE handle;
    float x, y;                 // +0x08
    UINT clamping;              // +0x10 MilTrackerClamping
    UINT update;                // +0x14 MilTrackerPositionUpdate; a delta: 0
    INT requestId;              // +0x18
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_REQUESTPOSITION) == 28, "MILCMD_INTERACTIONTRACKER_REQUESTPOSITION");

struct MILCMD_INTERACTIONTRACKER_REQUESTSCALE
{
    UINT type;                  // MilCmdInteractionTrackerSetRequestedScale, ..ApplyScaleImpulse
    HMIL_RESOURCE handle;
    float value;                // +0x08 the scale, or the velocity
    float rgCenter[2];          // +0x0C the content's point it is about
    INT requestId;              // +0x14
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_REQUESTSCALE) == 24, "MILCMD_INTERACTIONTRACKER_REQUESTSCALE");

struct MILCMD_INTERACTIONTRACKER_REQUESTANIMATION
{
    UINT type;                  // MilCmdInteractionTrackerSetPositionAnimation, ..ScaleAnimation
    HMIL_RESOURCE handle;
    UINT fNotify;               // +0x08 the application is told of the state
    HMIL_RESOURCE hAnimation;   // +0x0C a base expression, or 0: stop
    float rgCenter[2];          // +0x10 a scale's
    UINT reserved;
    INT requestId;              // +0x1C
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_REQUESTANIMATION) == 32, "MILCMD_INTERACTIONTRACKER_REQUESTANIMATION");

struct MILCMD_INTERACTIONTRACKER_POSITIONIMPULSE
{
    UINT type;                  // MilCmdInteractionTrackerApplyPositionImpulse
    HMIL_RESOURCE handle;
    float x, y;                 // +0x08 pixels a second
    INT requestId;              // +0x10
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_POSITIONIMPULSE) == 20, "MILCMD_INTERACTIONTRACKER_POSITIONIMPULSE");

struct MILCMD_INTERACTIONTRACKER_APPLYPOSITIONSHIFT
{
    UINT type;                  // MilCmdInteractionTrackerApplyPositionShift
    HMIL_RESOURCE handle;
    UINT cShifts;               // +0x08 MilInteractionTrackerShifts follow
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_APPLYPOSITIONSHIFT) == 12, "MILCMD_INTERACTIONTRACKER_APPLYPOSITIONSHIFT");

struct MILCMD_INTERACTIONTRACKER_SETCALLBACKMASK
{
    UINT type;                  // MilCmdInteractionTrackerSetCallbackMask
    HMIL_RESOURCE handle;
    UINT mask;                  // +0x08 MilInteractionTrackerCallback's
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_SETCALLBACKMASK) == 12, "MILCMD_INTERACTIONTRACKER_SETCALLBACKMASK");

struct MILCMD_INTERACTIONTRACKER_SETDECAYRATES
{
    UINT type;                  // MilCmdInteractionTrackerSetDecayRates
    HMIL_RESOURCE handle;
    float rgRates[3];           // +0x08 the part of the velocity lost in a second: x's, y's, the scale's
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_SETDECAYRATES) == 20, "MILCMD_INTERACTIONTRACKER_SETDECAYRATES");

struct MILCMD_INTERACTIONTRACKER_SETINERTIAMODIFIERS
{
    UINT type;                  // MilCmdInteractionTrackerSetInertiaModifiers
    HMIL_RESOURCE handle;
    UINT modifier;              // +0x08 x, y, scale, or the position as a vector2
    HMIL_RESOURCE hCondition;   // +0x0C a conditional expression, or 0
    UINT cbKinds;               // +0x10 a MilInertiaModifierKind for each of its conditions follows
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_SETINERTIAMODIFIERS) == 20, "MILCMD_INTERACTIONTRACKER_SETINERTIAMODIFIERS");

struct MILCMD_INTERACTIONTRACKER_SETCENTERPOINT
{
    UINT type;                  // MilCmdInteractionTrackerSetCenterPointX, ..Y
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hCondition;   // +0x08 a conditional expression, or 0
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_SETCENTERPOINT) == 12, "MILCMD_INTERACTIONTRACKER_SETCENTERPOINT");

struct MILCMD_INTERACTIONTRACKER_DWMSTARTED
{
    UINT type;                  // MilCmdInteractionTrackerDwmStarted
    HMIL_RESOURCE handle;
    UINT fRestore;              // +0x08 the last DWM's values follow
    float x, y, scale;          // +0x0C
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_DWMSTARTED) == 24, "MILCMD_INTERACTIONTRACKER_DWMSTARTED");

struct MILCMD_INTERACTIONTRACKER_SETBINDING
{
    UINT type;                  // MilCmdInteractionTrackerSetBinding
    HMIL_RESOURCE handle;       // the tracker whose state and values both take
    HMIL_RESOURCE hOther;       // +0x08
    UINT axes;                  // +0x0C 1 x, 2 y, 4 the scale; 0: no longer bound
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_SETBINDING) == 16, "MILCMD_INTERACTIONTRACKER_SETBINDING");

// A user's input that moves trackers (docs/CMilInteractionTrackerDuce.md).
struct MILCMD_INTERACTION_SETPROCESS
{
    UINT type;                  // MilCmdInteractionSetProcess
    HMIL_RESOURCE handle;
    UINT processId;             // +0x08 the application's
};
static_assert(sizeof(MILCMD_INTERACTION_SETPROCESS) == 12, "MILCMD_INTERACTION_SETPROCESS");

// The input an interaction takes, and what it does with it (19041's DwmInteractionTypeTouchPrimitiveType).
namespace MilInteractionInput
{
    enum Enum : UINT
    {
        Touch = 1,
        Touchpad = 2,
        Pen = 3,
        MouseWheel = 5,
        Count = 6,
        // the flags
        PositionX = 0x3,        // a wheel's: up, down
        PositionY = 0xC,
        Scale = 0x30,
        Tap = 0x40,
        Hold = 0x80,
    };
}

struct MILCMD_INTERACTION_SETPOINTERCONFIGURATION
{
    UINT type;                  // MilCmdInteractionSetPointerConfiguration
    HMIL_RESOURCE handle;
    UINT input;                 // +0x08 MilInteractionInput
    UINT group;                 // +0x0C 0 or 1: it takes what either has
    UINT flags;                 // +0x10
};
static_assert(sizeof(MILCMD_INTERACTION_SETPOINTERCONFIGURATION) == 20, "MILCMD_INTERACTION_SETPOINTERCONFIGURATION");

struct MILCMD_INTERACTION_SETRAILS
{
    UINT type;                  // MilCmdInteractionSetRails
    HMIL_RESOURCE handle;
    UINT rgfRails[2];           // +0x08 a contact that begins along the axis stays on it
};
static_assert(sizeof(MILCMD_INTERACTION_SETRAILS) == 16, "MILCMD_INTERACTION_SETRAILS");

struct MILCMD_INTERACTION_SETHOVERSOURCE
{
    UINT type;                  // MilCmdInteractionSetHoverSource
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hSource;      // +0x08 TYPE_HOVERPOINTERSOURCE, or 0
};
static_assert(sizeof(MILCMD_INTERACTION_SETHOVERSOURCE) == 12, "MILCMD_INTERACTION_SETHOVERSOURCE");

// The application gives a contact to the interaction (VisualInteractionSource.TryRedirectForManipulation).
struct MILCMD_INTERACTION_CAPTURE
{
    UINT type;                  // MilCmdInteractionCapture
    HMIL_RESOURCE handle;
    UINT pointerId;             // +0x08
    UINT reserved;
    UINT64 time;                // +0x10 microseconds: what the contact did before is not the interaction's
};
static_assert(sizeof(MILCMD_INTERACTION_CAPTURE) == 24, "MILCMD_INTERACTION_CAPTURE");

struct MILCMD_INTERACTIONSOURCE_SETMODIFIERS
{
    UINT type;                  // MilCmdInteractionSourceSetModifiers
    HMIL_RESOURCE handle;
    HMIL_RESOURCE rghCenter[2]; // +0x08 conditional expressions, or 0: the scale's center point, x and y
    HMIL_RESOURCE rghDelta[3];  // +0x10 x, y and the scale of the frame
};
static_assert(sizeof(MILCMD_INTERACTIONSOURCE_SETMODIFIERS) == 28, "MILCMD_INTERACTIONSOURCE_SETMODIFIERS");

struct MILCMD_INTERACTIONSOURCE_SETSETTINGS
{
    UINT type;                  // MilCmdInteractionSourceSetSettings
    HMIL_RESOURCE handle;
    UINT rgfInertia[3];         // +0x08 x, y, the scale: it goes on after the contact
    UINT rgChaining[3];         // +0x14 whether what is past a limit moves an ancestor's tracker: 0 when it begins there,
                                // 1 always, 2 never
};
static_assert(sizeof(MILCMD_INTERACTIONSOURCE_SETSETTINGS) == 32, "MILCMD_INTERACTIONSOURCE_SETSETTINGS");

struct MILCMD_INTERACTIONTRACKER_SETSOURCES
{
    UINT type;                  // MilCmdInteractionTrackerSetSources
    HMIL_RESOURCE handle;
    UINT cSources;              // +0x08, then a MilInteractionTrackerSource each
};
static_assert(sizeof(MILCMD_INTERACTIONTRACKER_SETSOURCES) == 12, "MILCMD_INTERACTIONTRACKER_SETSOURCES");

struct MilInteractionTrackerSource
{
    HMIL_RESOURCE hSource;
    HMIL_RESOURCE hInteraction;
};

#pragma pack(pop)

#pragma pack(push, 4)

// 3D resources (Flip3D). The matrices are row-vector 4x4 float matrices (D3DMATRIX layout).

struct MILCMD_SCENE3D
{
    UINT type;                  // MilCmdScene3D
    HMIL_RESOURCE handle;
    MilPointAndSizeD viewport;  // +0x08
    HMIL_RESOURCE hModels;      // +0x28 a Model3DGroup, or 0
    HMIL_RESOURCE hCamera;      // +0x2C a camera, or 0
    HMIL_RESOURCE hViewportAnimations;  // +0x30 a rect value resource, or 0
};
static_assert(sizeof(MILCMD_SCENE3D) == 52, "MILCMD_SCENE3D");

struct MILCMD_MATRIXCAMERA
{
    UINT type;                  // MilCmdMatrixCamera
    HMIL_RESOURCE handle;
    D3DMATRIX viewMatrix;       // +0x08
    D3DMATRIX projectionMatrix; // +0x48
    HMIL_RESOURCE hTransform;   // +0x88 a Transform3D, or 0
};
static_assert(sizeof(MILCMD_MATRIXCAMERA) == 140, "MILCMD_MATRIXCAMERA");

// Followed by cbChildren bytes of Model3D handles.
struct MILCMD_MODEL3DGROUP
{
    UINT type;                  // MilCmdModel3DGroup
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hTransform;   // +0x08 a Transform3D, or 0
    UINT cbChildren;            // +0x0C
};
static_assert(sizeof(MILCMD_MODEL3DGROUP) == 16, "MILCMD_MODEL3DGROUP");

struct MILCMD_AMBIENTLIGHT
{
    UINT type;                  // MilCmdAmbientLight
    HMIL_RESOURCE handle;
    D3DCOLORVALUE color;        // +0x08
    HMIL_RESOURCE hTransform;   // +0x18 a Transform3D, or 0
    HMIL_RESOURCE hColorAnimations;     // +0x1C a colour value resource, or 0
};
static_assert(sizeof(MILCMD_AMBIENTLIGHT) == 32, "MILCMD_AMBIENTLIGHT");

struct MILCMD_GEOMETRYMODEL3D
{
    UINT type;                  // MilCmdGeometryModel3D
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hTransform;   // +0x08 a Transform3D, or 0
    HMIL_RESOURCE hGeometry;    // +0x0C a Geometry3D, or 0
    HMIL_RESOURCE hMaterial;    // +0x10 a brush, or 0 (guess: name; the brush the mesh is filled with)
};
static_assert(sizeof(MILCMD_GEOMETRYMODEL3D) == 20, "MILCMD_GEOMETRYMODEL3D");

// Followed by the four arrays, in this order.
struct MILCMD_MESHGEOMETRY3D
{
    UINT type;                  // MilCmdMeshGeometry3D
    HMIL_RESOURCE handle;
    UINT cbPositions;           // +0x08 D2DVector3[], a multiple of 12
    UINT cbTextureCoordinates;  // +0x0C MilPoint2D[], a multiple of 16
    UINT cbIndices;             // +0x10 UINT[]
    UINT cbColors;              // +0x14 DWORD[] (blend colours)
};
static_assert(sizeof(MILCMD_MESHGEOMETRY3D) == 24, "MILCMD_MESHGEOMETRY3D");

struct MILCMD_MATRIXTRANSFORM3D
{
    UINT type;                  // MilCmdMatrixTransform3D
    HMIL_RESOURCE handle;
    D3DMATRIX matrix;           // +0x08
};
static_assert(sizeof(MILCMD_MATRIXTRANSFORM3D) == 72, "MILCMD_MATRIXTRANSFORM3D");

#pragma pack(pop)

#pragma pack(push, 4)

// Render target commands (CRenderTarget and subclasses). The window-settings and create layouts are read from
// CSlaveHWndRenderTarget's handlers; field names follow WPF's MILCMD_TARGET_* where the use matches (WPF).

struct MILCMD_TARGET_SETROOT
{
    UINT type;                  // MilCmdTargetSetRoot
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hRoot;        // +0x08 a visual, or 0
};
static_assert(sizeof(MILCMD_TARGET_SETROOT) == 12, "MILCMD_TARGET_SETROOT");

struct MILCMD_TARGET_SETCLEARCOLOR
{
    UINT type;                  // MilCmdTargetSetClearColor
    HMIL_RESOURCE handle;
    D3DCOLORVALUE clearColor;   // +0x08
};
static_assert(sizeof(MILCMD_TARGET_SETCLEARCOLOR) == 24, "MILCMD_TARGET_SETCLEARCOLOR");

// Followed by a blob the handlers ignore.
struct MILCMD_TARGET_INVALIDATE
{
    UINT type;                  // MilCmdTargetInvalidate
    HMIL_RESOURCE handle;
    RECT rc;                    // +0x08
};
static_assert(sizeof(MILCMD_TARGET_INVALIDATE) == 24, "MILCMD_TARGET_INVALIDATE");

// Opcode 27 (the handler is CRenderTarget::ProcessSetFlags, E_UNEXPECTED; the handle is a visual's).
struct MILCMD_TARGET_SETFLAGS
{
    UINT type;
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_TARGET_SETFLAGS) == 8, "MILCMD_TARGET_SETFLAGS");

// Opcode 72: render-target vtable +0x78 (guess: name).
struct MILCMD_TARGET_OP72
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT value;                 // +0x08
};
static_assert(sizeof(MILCMD_TARGET_OP72) == 12, "MILCMD_TARGET_OP72");

struct MILCMD_TARGET_UPDATEWINDOWSETTINGS
{
    UINT type;                  // MilCmdTargetUpdateWindowSettings
    HMIL_RESOURCE handle;
    RECT windowRect;            // +0x08
    UINT windowLayerType;       // +0x18 0..2 (WPF MilWindowLayerType)
    UINT transparencyMode;      // +0x1C MilTransparency flags, bits 0-2
    float constantAlpha;        // +0x20
    BOOL isChild;               // +0x24
    BOOL isRTL;                 // +0x28
    BOOL renderingEnabled;      // +0x2C
    D3DCOLORVALUE colorKey;     // +0x30 (guess: name; compared as four floats)
    UINT disableCookie;         // +0x40
};
static_assert(sizeof(MILCMD_TARGET_UPDATEWINDOWSETTINGS) == 68, "MILCMD_TARGET_UPDATEWINDOWSETTINGS");

struct MILCMD_HWNDTARGET_CREATE
{
    UINT type;                  // MilCmdHwndTargetCreate
    HMIL_RESOURCE handle;
    UINT64 hwnd;                // +0x08
    UINT64 reserved10;          // +0x10 (not read)
    D3DCOLORVALUE clearColor;   // +0x18
    UINT flags;                 // +0x28 MilRTInitialization
    BOOL fFlag2C;               // +0x2C (guess) stored as a byte at target +0x178
};
static_assert(sizeof(MILCMD_HWNDTARGET_CREATE) == 48, "MILCMD_HWNDTARGET_CREATE");

struct MILCMD_HWNDTARGET_RECREATEDISPLAYSET
{
    UINT type;                  // MilCmdHwndTargetRecreateDisplaySet
    HMIL_RESOURCE handle;
};
static_assert(sizeof(MILCMD_HWNDTARGET_RECREATEDISPLAYSET) == 8, "MILCMD_HWNDTARGET_RECREATEDISPLAYSET");

// Commands of layers 8 and 10 whose handlers are stubs in layer 5: only their size (MilCommandSizes) is checked, and
// the fields the dispatcher reads (a secondary handle at +0x08, or +0x0C for 53) are read by offset.
#pragma pack(push, 4)
struct MILCMD_TARGET_CAPTUREBITS
{
    UINT type;                  // MilCmdTargetCaptureBits
    HMIL_RESOURCE handle;
    MilPointAndSizeL rect;      // +0x08
    UINT format;                // +0x18 DXGI_FORMAT
    UINT64 hSection;            // +0x1C
};
static_assert(sizeof(MILCMD_TARGET_CAPTUREBITS) == 36, "MILCMD_TARGET_CAPTUREBITS");

struct MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS
{
    UINT type;                  // MilCmdMetaBitmapRenderTargetCaptureBits
    HMIL_RESOURCE handle;
    UINT uWidth;                // +0x08
    UINT uHeight;               // +0x0C
    UINT64 hSection;            // +0x10
    UINT flags;                 // +0x18 bit 0: render parameter 3 is 0, else 1. Bit 1 (PORT10, OpenDWM's, as 10240's):
                                // the slicer's result instead of a capture (docs/magnifier-plan.md §8)
    UINT reserved1C;
    BYTE params[0x28];          // +0x20 MAGN_UPDATE_TEXTURES_PARAM
};
static_assert(sizeof(MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS) == 72, "MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS");

// MAGN_ADAPTERTEXTURES (CMetaRenderTarget.h), by value.
struct MILCMD_MAGN_TEXTURES
{
    UINT cTextures;             // +0x00
    UINT format;                // +0x04 DXGI_FORMAT
    UINT uWidth;                // +0x08
    UINT uHeight;               // +0x0C
    BYTE rgTextures[0xC0];      // +0x10 8 MAGN_ADAPTERTEXTURE
};
static_assert(sizeof(MILCMD_MAGN_TEXTURES) == 0xD0, "MILCMD_MAGN_TEXTURES");

struct MILCMD_METABITMAPRENDERTARGET_CREATE
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT64 hwnd;                // +0x08
    MILCMD_MAGN_TEXTURES textures;  // +0x10
};
static_assert(sizeof(MILCMD_METABITMAPRENDERTARGET_CREATE) == 224, "MILCMD_METABITMAPRENDERTARGET_CREATE");

struct MILCMD_METABITMAPRENDERTARGET_SETTRANSFORM
{
    UINT type;
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hTransform;   // +0x08
};

struct MILCMD_METABITMAPRENDERTARGET_SETCOLORTRANSFORM
{
    UINT type;
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hColorTransform;  // +0x08
};

struct MILCMD_METABITMAPRENDERTARGET
{
    UINT type;
    HMIL_RESOURCE handle;
    MILCMD_MAGN_TEXTURES textures;  // +0x08
};
static_assert(sizeof(MILCMD_METABITMAPRENDERTARGET) == 216, "MILCMD_METABITMAPRENDERTARGET");

struct MILCMD_METABITMAPRENDERTARGET_SETFILTERLIST
{
    UINT type;
    HMIL_RESOURCE handle;
    HMIL_RESOURCE hFilterList;  // +0x08
};

// PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8): 10240's METABITMAPRENDERTARGET_SETSLICER, the same 32 bytes.
struct MILCMD_METABITMAPRENDERTARGET_SETSLICER
{
    UINT type;                  // MilCmdMetaBitmapRenderTargetSetSlicer
    HMIL_RESOURCE handle;
    RECT rcSource;              // +0x08 in the desktop target's coordinates (the screen's)
    UINT cSlices;               // +0x18
    UINT cFramesBetween;        // +0x1C presented frames let pass between two slices
};
static_assert(sizeof(MILCMD_METABITMAPRENDERTARGET_SETSLICER) == 32, "MILCMD_METABITMAPRENDERTARGET_SETSLICER");

// PORT10: OpenDWM's FlipEx content (docs/win10-plan.md §4, "Windowed DX content on 10240"): 10240's
// WINDOWNODE_SETCOMPOSITIONSURFACE (dwmredir CompositionEngine::WindowNode_SetCompositionSurface 0x18000C0A8), the same
// 16 bytes. The handle is a composition surface of this process (win32k opened it for the DWM): dwmcore closes it once it
// has read it. 0 unbinds.
struct MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE
{
    UINT type;                  // MilCmdWindowNodeSetCompositionSurface
    HMIL_RESOURCE handle;       // the window node
    UINT64 hSurface;            // +0x08
};
static_assert(sizeof(MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE) == 16, "MILCMD_WINDOWNODE_SETCOMPOSITIONSURFACE");
#pragma pack(pop)
#pragma pack(push, 4)
// The window node commands (docs/CWindowNode.md), the sizes checked by the dispatcher.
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

// Followed by cRects RECTs.
struct MILCMD_WINDOWNODE_ADDDIRTYREGION
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT cRects;                // +0x08
};
static_assert(sizeof(MILCMD_WINDOWNODE_ADDDIRTYREGION) == 12, "MILCMD_WINDOWNODE_ADDDIRTYREGION");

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
    UINT reserved24;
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

struct MILCMD_WINDOWNODE_SETSOURCEMODIFICATIONS
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT flags;                 // +0x08 MilSourceModification: 2 colour key
    UINT colorKeyMin;           // +0x0C
    UINT colorKeyMax;           // +0x10
};
static_assert(sizeof(MILCMD_WINDOWNODE_SETSOURCEMODIFICATIONS) == 20, "MILCMD_WINDOWNODE_SETSOURCEMODIFICATIONS");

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

struct MILCMD_WINDOWNODE_SETMAXIMIZEDCLIPMARGINS
{
    UINT type;
    HMIL_RESOURCE handle;
    MARGINS margins;            // +0x08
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
    BYTE reserved14[8];
    ULARGE_INTEGER token;       // +0x1C
    UINT flags;                 // +0x24 0x20: validate the content, 0x40: no accumulation context
    RECT rcDirty;               // +0x28
    UINT reserved38;
};
static_assert(offsetof(MILCMD_WINDOWNODE_NOTIFYDXIMMEDIATEUPDATE, rcDirty) == 0x28, "NOTIFYDXIMMEDIATEUPDATE");
static_assert(sizeof(MILCMD_WINDOWNODE_NOTIFYDXIMMEDIATEUPDATE) == 60, "NOTIFYDXIMMEDIATEUPDATE");

// The sprite commands (docs/CMilGdiSpriteBitmap.md).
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

struct MILCMD_GDISPRITEBITMAP_UNMAPSECTION
{
    UINT type;
    HMIL_RESOURCE handle;
};

struct MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY
{
    UINT type;
    HMIL_RESOURCE handle;
    UINT flags;                 // +0x08 1: dirty region, 2: visible region, 4: replace
    UINT64 id;                  // +0x0C
};
static_assert(sizeof(MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY) == 20, "MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY");
#pragma pack(pop)

#pragma pack(push, 4)
// The flip chain commands (docs/CFlipChain.md). Several carry pointers into the sender, which runs in this process.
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
#pragma pack(pop)


#pragma pack(pop)

#pragma pack(push, 4)

// Transport, partition and channel commands handled by CComposition.

struct MILCMD_TRANSPORT_ROUNDTRIPREQUEST
{
    UINT type;                  // MilCmdTransportRoundTripRequest
    UINT requestId;             // +0x04
};
static_assert(sizeof(MILCMD_TRANSPORT_ROUNDTRIPREQUEST) == 8, "MILCMD_TRANSPORT_ROUNDTRIPREQUEST");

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

struct MILCMD_PARTITION_VARIABLEPAYLOAD
{
    UINT type;                  // MilCmdPartitionVariablePayload (no fields read)
};
static_assert(sizeof(MILCMD_PARTITION_VARIABLEPAYLOAD) == 4, "MILCMD_PARTITION_VARIABLEPAYLOAD");

struct MILCMD_CHANNEL_REQUESTTIER
{
    UINT type;                  // MilCmdChannelRequestTier
    UINT fReturnCommonMinimum;  // +0x04 echoed at +0x08 of the TierChange message
};
static_assert(sizeof(MILCMD_CHANNEL_REQUESTTIER) == 8, "MILCMD_CHANNEL_REQUESTTIER");

struct MILCMD_SPRITE_NOTIFYDIRTY
{
    UINT type;                  // MilCmdSpriteNotifyDirty
    UINT64 hSprite;             // +0x04
    UINT64 param;               // +0x0C
};
static_assert(sizeof(MILCMD_SPRITE_NOTIFYDIRTY) == 20, "MILCMD_SPRITE_NOTIFYDIRTY");

#pragma pack(pop)

// ---------------------------------------------------------------------------------------------------------------------
// The composition timing the vblank scheduler publishes (CPartitionVerticalBlankScheduler +0x4778, through an MROW;
// dwmredir copies the 316 bytes to DwmGetCompositionTimingInfo callers). The public DWM_TIMING_INFO (packed, 292 bytes)
// followed by 24 bytes.

// The SDK's dwmapi.h cannot be included (src/DWMAPI.h shadows it on the include path): its two types, packed as there.
#pragma pack(push, 1)
typedef struct _UNSIGNED_RATIO
{
    UINT32 uiNumerator;
    UINT32 uiDenominator;
} UNSIGNED_RATIO;

typedef struct _DWM_TIMING_INFO
{
    UINT32 cbSize;
    UNSIGNED_RATIO rateRefresh;
    UINT64 qpcRefreshPeriod;
    UNSIGNED_RATIO rateCompose;
    UINT64 qpcVBlank;
    UINT64 cRefresh;
    UINT cDXRefresh;
    UINT64 qpcCompose;
    UINT64 cFrame;
    UINT cDXPresent;
    UINT64 cRefreshFrame;
    UINT64 cFrameSubmitted;
    UINT cDXPresentSubmitted;
    UINT64 cFrameConfirmed;
    UINT cDXPresentConfirmed;
    UINT64 cRefreshConfirmed;
    UINT cDXRefreshConfirmed;
    UINT64 cFramesLate;
    UINT cFramesOutstanding;
    UINT64 cFrameDisplayed;
    UINT64 qpcFrameDisplayed;
    UINT64 cRefreshFrameDisplayed;
    UINT64 cFrameComplete;
    UINT64 qpcFrameComplete;
    UINT64 cFramePending;
    UINT64 qpcFramePending;
    UINT64 cFramesDisplayed;
    UINT64 cFramesComplete;
    UINT64 cFramesPending;
    UINT64 cFramesAvailable;
    UINT64 cFramesDropped;
    UINT64 cFramesMissed;
    UINT64 cRefreshNextDisplayed;
    UINT64 cRefreshNextPresented;
    UINT64 cRefreshesDisplayed;
    UINT64 cRefreshesPresented;
    UINT64 cRefreshStarted;
    ULONGLONG cPixelsReceived;
    ULONGLONG cPixelsDrawn;
    UINT64 cBuffersEmpty;
} DWM_TIMING_INFO;

struct _DWM_TIMING_INFO_EX
{
    DWM_TIMING_INFO info;               // +0x000
    UINT64 cDXPresentConfirmedLast;     // +0x124 info.cDXPresentConfirmed of this frame (guess: name)
    UINT64 cDXPresentConfirmedPrevious; // +0x12C the same of the previous frame (guess: name)
    UINT64 reserved;                    // +0x134 (not written)
};
#pragma pack(pop)
static_assert(sizeof(DWM_TIMING_INFO) == 292, "DWM_TIMING_INFO");
static_assert(offsetof(DWM_TIMING_INFO, qpcCompose) == 48, "DWM_TIMING_INFO");
static_assert(offsetof(DWM_TIMING_INFO, cFramesLate) == 112, "DWM_TIMING_INFO");
static_assert(offsetof(DWM_TIMING_INFO, cFramesOutstanding) == 120, "DWM_TIMING_INFO");
static_assert(sizeof(_DWM_TIMING_INFO_EX) == 316, "_DWM_TIMING_INFO_EX");
