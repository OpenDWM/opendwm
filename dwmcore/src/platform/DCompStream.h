#pragma once

// PORT10: a build's DirectComposition stream, as dwmcore's platform layer reads it (docs/dcomp-plan.md §5.1): the
// header list KernelFrame walks, and the rows DCompDecoder translates each command with. Each build's is data
// (DComp<build>.inl), listed in DCompStream.cpp with the builds it was read from; a build without one has no stream,
// and its batches are not read (they still go back to their applications).

#include <windows.h>

namespace DCompStream
{
// What the decoder does with a command (DCompDecoder.cpp).
enum Action : BYTE
{
    ActUnknown,         // (a command without a row is unknown)
    ActCopy,            // OpenDWM's opcode, the handle, the payload by the row's moves; a blob follows as it came
    ActCreate,          // CHANNEL_CREATERESOURCE {handle, type}: OpenDWM's type by the type rows; a type without a row
                        // is not created, and the commands on it are dropped with it
    ActDelete,          // CHANNEL_DELETERESOURCE {handle, type}: the same
    ActDuplicate,       // CHANNEL_DUPLICATEHANDLEONTARGET {source channel, source handle, handle here}: OpenDWM's
                        // CHANNEL_DUPLICATEHANDLE on the source channel
    ActRectangle,       // a rectangle geometry's rectangle, left, top, right, bottom floats at +8: OpenDWM's
                        // RECTANGLEGEOMETRY, x, y, width, height doubles; its corner radii, eight floats at +24:
                        // OpenDWM's RECTANGLEGEOMETRY_SETRADII. The flag at +56 is not kept, and counted
    ActIgnore,          // dropped: nothing on screen depends on it (telemetry)
    ActUnsupported,     // dropped and counted: a later phase's (docs/dcomp-plan.md §6)
    ActSynchronize,     // PARTITION_SYNCHRONIZE: answered by KernelFrame
    ActForceRender,     // PARTITION_FORCERENDER: the desktop renders all of its next frame
    ActCallbackId,      // CHANNEL_SETCALLBACKID {conversation, item, kind, process id}: the application's conversation
                        // (AppMessages.h), which our channel sends its animations' messages to
    ActConnectionId,    // 19041 CHANNEL_SETCONNECTIONID {pad, UINT64 connectionId, BYTE kind, pid}: attaches through
                        // AppMessages (which resolves connectionId -> conversation)
    ActFloatsToDoubles, // rgMoves[0] widens cb/4 floats at ibFrom to doubles at ibTo; rgMoves[1..2] copy raw bytes
    ActBytesToDwords,   // rgMoves[0] widens cb bytes at ibFrom to DWORDs at ibTo; rgMoves[1..2] copy raw bytes
    ActSetScalarProperty,   // sets one animated float property (param = MilAnimatedProperty, rgMoves[0].cb == 1: rad->deg)
    ActSetValueProperty,    // sets one animated value property (param = MilAnimatedProperty, rgMoves[0].ibTo = valueType)
    ActRectangle19041,  // 19041 RECTANGLEGEOMETRY_SETRECTANGLE (44 bytes): 8 corner radii + inset/rounded flags
    ActHandoff19041,    // 19041 ANIMATION_SETHANDOFF (56 bytes aligned) -> OpenDWM's 48-byte MilCmdAnimationSetHandoff
    ActBindAnimation,   // 19041 BASEANIMATION_ADDBINDING / REMOVEBINDING: maps 19041 target property IDs to OpenDWM's
    ActTransformGroup19041, // 19041 TRANSFORM(3D)GROUP Set/AppendChildren: uses cbChildren at +8, trimming trailing pad
    ActCompiledEffect,  // 19041 COMPILEDEFFECTTEMPLATE: runs, then signals the compile-completed event at +24
    ActHeatMap19041,    // 19041 VISUAL_SETHEATMAPMODE (32 bytes): colour + mode!=0 -> OpenDWM's 28-byte command
    ActRenderOptions19041, // 19041 VISUAL_SETRENDEROPTIONS (48 bytes) -> OpenDWM's MilCmdVisualSetModes (36 bytes)
    ActPropertySet19041,// 19041 PROPERTYSET_SETPROPERTYVALUE (24B+) -> OpenDWM's MilCmdPropertyBagSet*Property
    ActRegionRects19041,// 19041 REGIONGEOMETRY (0x1EE, 0x249, 0x24A): cbRects @+8, MilRectF[] @+12 (param = fAppend)
    ActSurfaceAlignment19041, // 19041 SURFACEBRUSH_SET{HORIZONTAL,VERTICAL}ALIGNMENT (param = fVertical)
    ActNotification19041,     // 19041 NOTIFICATIONRESOURCE_SETCALLBACKID / PROPERTYCHANGERESOURCE_SETPROPERTYIDSET
    ActBaseExpressionTarget19041, // 19041 BASEEXPRESSION_SETTARGET (48B) -> MilCmdBaseExpressionSetTarget19041 (36B)
    ActInputSink19041,  // 19041 INTERACTION_SETINPUTSINK (16B): the sink the kernel opened in this process @+8, the
                        // window its mouse queue routes to and which other queues it has
                        // (NtQueryCompositionInputQueueAndTransform) -> MilCmdInteractionSetInputSink (32B)
    ActInteractionConfiguration19041,   // 19041 INTERACTION_UPDATECONFIGURATION (20B+): of an input type
                        // -> MilCmdInteractionSetMouseConfiguration (12B); the others are unsupported
    ActProxyGeometry19041, // 19041 PROXYGEOMETRY_SETGEOMETRY (12B): the geometry @+8, 0 for none -> the clips of
                        // OpenDWM's proxy, a MilCmdGeometryGroup of one or none
    // A slot of the resource's node (docs/CMilNode.md; param: the slot).
    ActNodeUInts,       // the DWORDs at +8 (rgMoves[0].cb bytes): MilCmdResourceSetUInt for each slot from param
    ActNodeByte,        // the byte at +8: MilCmdResourceSetUInt
    ActNodeFlag,        // the command itself: MilCmdResourceSetUInt of 1
    ActNodeReference,   // the handle at +8: MilCmdResourceSetReference
    ActNodeArray,       // {append flag, a byte @+8, size @+12, handles or bytes @+16}: MilCmdResourceSetArray
    ActNodeAppend,      // {size @+8, handles @+12}: MilCmdResourceSetArray, after the array's
    ActNodeClear,       // the command itself: MilCmdResourceSetArray of nothing
    ActNodeSection,     // {shared section @+8, offset @+12, size @+16}: its bytes, MilCmdResourceSetArray
};

// A field of the payload: from the build's command to OpenDWM's, byte offsets from the opcode.
struct Move
{
    USHORT ibFrom;
    USHORT ibTo;
    USHORT cb;
};

// A command of the build's stream. Sizes are command sizes: from the opcode, without the item's size DWORD.
struct OpRow
{
    UINT opcode;            // the build's
    UINT cbCommand;         // the build's size, or for fVariable the fixed part a blob follows
    bool fVariable;
    Action action;
    UINT ourOpcode;         // OpenDWM's (milcore.h)
    UINT cbOurs;            // OpenDWM's size, or the fixed part the blob follows
    Move rgMoves[3];        // OpenDWM's bytes not written are 0; the handle at +4 is copied
    UINT param;             // action-specific parameter (e.g. MilAnimatedProperty id)
};

// A resource type the decoder creates, and OpenDWM's type for it. The build's resources start at their defaults, which
// OpenDWM's resources of that type may not have: then pInit is OpenDWM's command that sets them, sent after the
// creation with the handle at +4 filled in.
struct TypeRow
{
    UINT type;
    UINT ourType;
    const void *pInit;
    UINT cbInit;
};

// A command that carries a handle the kernel opened in this process; whoever drops it closes the handle.
struct OwnedHandle
{
    UINT opcode, cbItem, ibHandle;      // offsets from the item's start (its size DWORD); 0: no more
};

// An offset a build's record does not have.
const UINT c_ibNone = ~0u;

// The kernel's composition surfaces (DCompSurfaces.h): the frame's surface update records, a surface's binding
// (QueryCompositionSurfaceBinding) and a swap chain's buffer handles (OpenCompositionSurfaceSwapChainHandleInfo). Offsets
// in bytes from each record's start.
struct SurfaceFormat
{
    // A surface update (CSM_SURFACE_UPDATE): the surface's LUID, the binding it is for (0: none), the buffer's attributes
    // (the alpha mode first), the realization it shows, the dirty region (an HRGN of this process, which the reader
    // deletes; 0 or 1: none) and a GPU fence value (0: none; c_ibNone: the build's updates carry none).
    UINT cbUpdate, ibLuid, ibBinding, ibAttributes, ibRealization, ibDirtyRegion, ibFence;
    // ibRealization c_ibNone: the update names only its realization's index, at ibUpdateIndex; the binding gives its
    // type, and the index alone names the buffer (19041).
    UINT ibUpdateIndex;
    // A realization (CSM_REALIZATION_INFO), in an update or a binding: its type, its index, and the LUID of the adapter
    // its buffer is on (which a buffer of the same index on another adapter differs by). typeDxHandle: a D3D texture
    // shared by NT handle.
    UINT typeDxHandle, ibRealizationIndex, ibRealizationAdapter;
    // A binding (CSM_BUFFER_INFO): its type, then the buffer information at ibBuffers: for a single buffer, a realization
    // (its NT handle at ibRealizationHandle); for a swap chain, its buffers' realization type at ibSwapChainType
    // (c_ibNone: always a DX handle), the buffer count at ibSwapChainCount and the buffers' records from
    // ibSwapChainBuffers, cbSwapChainBuffer bytes each, each with its adapter's LUID at ibSwapChainBufferAdapter.
    UINT cbBinding, ibBindingType, ibBuffers, ibRealizationHandle, ibSwapChainType, ibSwapChainCount,
        ibSwapChainBuffers, cbSwapChainBuffer, ibSwapChainBufferAdapter;
    UINT bindingSingle, bindingSwapChain;
    // 19041 composition swap chain (type 3, CCompositionSwapchainBuffer): same swap-chain handles path as bindingSwapChain,
    // plus a statistics handle at ibCompositionSwapChainStatsHandle in the binding info that the reader closes.
    UINT bindingCompositionSwapChain, ibCompositionSwapChainStatsHandle;
    // A swap chain's handles (CSM_SWAPCHAIN_HANDLE_INFO): a GPU fence (c_ibNone: none), the count, the buffers' NT
    // handles. Every handle is this process's; the reader closes them.
    UINT cbSwapChainHandles, ibSwapChainFence, ibSwapChainHandleCount, ibSwapChainHandles, cMaxSwapChainHandles;
    // The update's scroll (ScrollOptimization): a flag, then the rectangle {left, top, right, bottom} the scrolled
    // content fills in the new buffer.
    UINT ibScroll;
    // The attributes, from ibAttributes: the alpha mode at +0 (DXGI_ALPHA_MODE: 0 and 3 ignore the alpha, 2 straight),
    // the rotation (DXGI_MODE_ROTATION) at ibRotation, a source rectangle {left, top, right, bottom} at ibSourceRect, and
    // the swap chain's 3x2 matrix at ibMatrix; the last three hold when the DWORD at ibSourceMode is 0 (c_ibNone: when
    // the buffers are a swap chain's of more than one buffer).
    UINT ibRotation, ibSourceMode, ibSourceRect, ibMatrix;
    // The D3D device's IDXGIDeviceDWM, which releases a swap chain's fence on the GPU timeline (DCompSurfaces.cpp); a
    // zero GUID: the build has none, and the kernel releases fences.
    GUID iidDeviceDwm;
    // How the binding calls take the binding: by value (10240's dcomp.dll wrappers, HRESULTs) or by address (19041's
    // system calls, NTSTATUSes, which FAILED reads alike).
    bool fBindingByAddress;
};

struct Format
{
    // The header list (NtDCompositionGetConnectionBatch): a header's type, next, channel, data, data size.
    UINT ibType, ibNext, ibChannel, ibData, ibcbData;
    UINT typeOpened, typeClosed, typeApplication, typeDwm;
    // PARTITION_SYNCHRONIZE: its opcode, item size, and its event and flag from the item's start.
    UINT opSynchronize, cbSynchronize, ibSyncEvent, ibSyncFlag;
    OwnedHandle rgOwned[8];
    // The build's CVisual resource type (for NtDCompositionReferenceSharedResourceOnDwmChannel) and whether
    // NtDCompositionSubmitDWMBatch takes a third sync-object handle argument (19041: true).
    UINT typeVisual;
    bool fSubmitBatchHasSync;
    SurfaceFormat surfaces;
    // The commands, in opcode order, and the resource types created.
    const OpRow *pOps;
    UINT cOps;
    const TypeRow *pTypes;
    UINT cTypes;

    const OpRow *FindOp(UINT opcode) const;
    // The row of one of the build's types; nullptr when the decoder does not create it.
    const TypeRow *FindType(UINT type) const;
};

// The build's stream; nullptr when it has none.
const Format *ForBuild(DWORD build);

// The build's composition surfaces: its stream's, or those of a build whose stream is not read yet (19041's: P4); nullptr
// when it has none.
const SurfaceFormat *SurfacesForBuild(DWORD build);
}
