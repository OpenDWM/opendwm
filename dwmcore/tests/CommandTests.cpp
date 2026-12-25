// The resource graph and the command dispatcher. Batches are replayed into a
// same-thread composition through a fake server channel: every command is accepted, and the graph the
// commands build matches what they describe.

#include "Test.h"
#include "milcore.h"
#include "CComposition.h"
#include "CSameThreadComposition.h"
#include "CMilCommandBatch.h"
#include "CMilSlaveHandleTable.h"
#include "CMilSlaveResource.h"
#include "CWindowManager.h"
#include "CMilVisual.h"
#include "CMilSlaveRenderData.h"
#include "CMilTranslateTransformDuce.h"
#include "CMilSolidColorBrushDuce.h"
#include "CMilFilterEffectDuce.h"
#include "CMilRectangleGeometryDuce.h"
#include "CMilTransform3DDuce.h"
#include "CMilEffectGroupDuce.h"
#include "CMilSharedSectionDuce.h"
#include "CMilPrimitiveDuce.h"
#include "PrimitiveBufferBuilder.h"
#include "CBaseMatrixStack.h"
#include "Matrix3D.h"
#include "CSlaveHWndRenderTarget.h"
#include "CRenderTargetManager.h"
#include "TMilSlaveValue.h"
#include "Instrumentation.h"
#include "PixelFormat.h"
#include "MilImaging.h"
#include "WPF.h"
#include <wincodec.h>
#include "ServerHarness.h"
#include "Diff.h"

using namespace TestServer;

extern "C" HRESULT WINAPI WICCreateImagingFactory_Proxy(UINT SDKVersion, IWICImagingFactory **ppFactory);

namespace
{
    // A creatable type for each type a command names.
    MIL_RESOURCE_TYPE ConcreteType(MIL_RESOURCE_TYPE type)
    {
        switch (type)
        {
        case TYPE_RENDERTARGET:     return TYPE_HWNDRENDERTARGET;
        case TYPE_TILEBRUSH:        return TYPE_IMAGEBRUSH;
        case TYPE_TRANSFORM:        return TYPE_TRANSLATETRANSFORM;
        case TYPE_GEOMETRY:         return TYPE_RECTANGLEGEOMETRY;
        case TYPE_FILTEREFFECT:     return TYPE_SATURATIONEFFECT;
        case TYPE_BASEEXPRESSION:   return TYPE_EXPRESSION;
        case TYPE_NOTIFICATIONRESOURCE: return TYPE_EXPRESSION;
        default:                    return type;
        }
    }

    // A command of the row's size: zeros, the opcode, and handle 1 (the row's resource, when it has one).
    struct Command
    {
        UINT rgdw[64];
        UINT cb;

        explicit Command(const MilDispatchEntry &entry, UINT cbCommand)
        {
            memset(rgdw, 0, sizeof(rgdw));
            rgdw[0] = entry.opcode;
            rgdw[1] = entry.handleType != TYPE_NULL ? 1 : 0;
            cb = cbCommand;
        }
    };

    const MilDispatchEntry *DispatchTable(UINT *pc) { return CComposition::GetDispatchTable(pc); }

    // The resource commands whose zero-filled form the handler refuses; Command_CraftedCommandsAccepted sends them
    // with valid contents. 27 (CRenderTarget::ProcessSetFlags) always answers E_UNEXPECTED, in the original too.
    bool IsCrafted(UINT opcode)
    {
        // These reach dwmredir (the surface manager) or user32 (Sfm), which a host test does not have.
        if (opcode >= MilCmdGdiSpriteBitmap && opcode <= MilCmdDxFlipModelSurface)
            return true;
        switch (opcode)
        {
        case MilCmdBitmapSource: case MilCmdBitmapPixels: case MilCmdBitmapCompressedPixels:
        case MilCmdBitmapCompressedSource: case MilCmdBitmapSection: case MilCmdTargetSetFlags:
        case MilCmdVisualRemoveChild: case MilCmdVisualInsertChildAt: case MilCmdTargetOp72:
        case MilCmdGlyphCacheAddBitmaps: case MilCmdGlyphCacheRemoveBitmaps: case MilCmdGlyphRunAddRealization:
        case MilCmdGlyphRunRemoveRealization: case MilCmdPathGeometry: case MilCmdMetaBitmapRenderTarget:
        case MilCmdWindowNodeCreate: case MilCmdWindowNodeNotifyDxUpdate:
        case MilCmdWindowNodeNotifyDxImmediateUpdate:
        case MilCmdPrimitiveGroupAddPrimitives:     // needs a shared section (Command_PrimitiveGroup)
        case MilCmdAnimationAddBinding: case MilCmdAnimationRemoveBinding:     // need a target (Animation_Bindings)
        case MilCmdAnimationSetTrigger:             // needs a trigger (Animation_Trigger)
        case MilCmdExpressionSetNodesInfo:          // needs a shared section (Expression_Programs)
        case MilCmdExpressionSetReferenceInfo:      // needs non-zero cRefs/cTotal (Expression19041_ExpressionsAndKeyframes)
        case MilCmdExpressionSetSources:            // needs non-zero cSources/cTotal (Expression19041_ExpressionsAndKeyframes)
        case MilCmdExpressionSetNodesInfo19041:     // needs a shared section (Expression19041_ExpressionsAndKeyframes)
        case MilCmdKeyframeAnimationSetKeyframeData:    // needs a shared section (Keyframe_Animations)
        case MilCmdKeyframeAnimationSetKeyframeData19041: // needs a shared section (Expression19041_ExpressionsAndKeyframes)
        case MilCmdKeyframeAnimationUpdatePlaybackState:    // needs keyframes (Keyframe_Animations)
        case MilCmdKeyframeAnimationSetPathData:    // needs a shared section
        case MilCmdKeyframeAnimationSetSeekState:   // needs keyframes (Expression19041_KeyframePlayback)
        case MilCmdInteractionTrackerSetBinding:    // needs another tracker (Expression19041_InteractionTrackerBindings)
        case MilCmdEffectTemplate:                  // needs a shared section (Render_FilterEffectGraphs)
            return true;
        }
        return false;
    }

    // A 1x1 24bpp BMP file (58 bytes), padded to a DWORD multiple.
    void MakeBmp(BYTE (&bmp)[60])
    {
        memset(bmp, 0, sizeof(bmp));
        bmp[0] = 'B';
        bmp[1] = 'M';
        UINT cbFile = 58, offBits = 54, cbHeader = 40, sizeImage = 4;
        int width = 1, height = 1;
        WORD planes = 1, bpp = 24;
        memcpy(bmp + 2, &cbFile, 4);
        memcpy(bmp + 10, &offBits, 4);
        memcpy(bmp + 14, &cbHeader, 4);
        memcpy(bmp + 18, &width, 4);
        memcpy(bmp + 22, &height, 4);
        memcpy(bmp + 26, &planes, 2);
        memcpy(bmp + 28, &bpp, 2);
        memcpy(bmp + 34, &sizeImage, 4);
        bmp[54] = 0x10;
        bmp[55] = 0x20;
        bmp[56] = 0x30;
    }

    HRESULT SubmitOne(Server &server, MIL_RESOURCE_TYPE type, const void *pvCommand, UINT cbCommand,
                      const void *pvData = nullptr, UINT cbData = 0)
    {
        Batch batch;
        batch.Create(1, type);
        batch.AddWithData(pvCommand, cbCommand, pvData, cbData);
        return batch.Submit(server);
    }
}

// The dispatcher's table is the protocol's: same opcodes, sizes and handle types as milcore.h's.
TEST(Command_DispatchTableMatchesProtocol)
{
    UINT cEntries = 0;
    const MilDispatchEntry *pTable = DispatchTable(&cEntries);
    CHECK_EQ(cEntries, ARRAYSIZE(g_rgMilCommandInfo));
    for (UINT i = 0; i < cEntries && i < ARRAYSIZE(g_rgMilCommandInfo); i++)
    {
        CHECK_EQ(pTable[i].opcode, g_rgMilCommandInfo[i].opcode);
        CHECK_EQ(pTable[i].cbCommand, g_rgMilCommandInfo[i].cbCommand);
        CHECK_EQ(pTable[i].fVariable, g_rgMilCommandInfo[i].fVariable);
        if (pTable[i].handleType != g_rgMilCommandInfo[i].handleType)
            printf("    opcode %u: dispatcher handle type 0x%X, milcore.h 0x%X\n", pTable[i].opcode,
                   pTable[i].handleType, g_rgMilCommandInfo[i].handleType);
        CHECK_EQ(pTable[i].handleType, g_rgMilCommandInfo[i].handleType);
        if (i)
            CHECK(pTable[i - 1].opcode < pTable[i].opcode);
    }
}

// Every resource type the factory knows is created, with its class's IsOfType.
TEST(Command_CreateEveryType)
{
    for (UINT type = TYPE_SCENE3D; type <= TYPE_DXFLIPMODELSURFACE; type++)
    {
        Server server;
        if (!server.fReady)
            return;
        Batch batch;
        batch.Create(1, static_cast<MIL_RESOURCE_TYPE>(type));
        HRESULT hr = batch.Submit(server);
        bool fCreatable = server.Table()->GetObjectType(1) != TYPE_NULL;
        switch (type)
        {
        case TYPE_CAMERA: case TYPE_MODEL3D: case TYPE_LIGHT: case TYPE_GEOMETRY3D: case TYPE_GEOMETRY2D:
        case TYPE_TRANSFORM3D: case 0x0F: case TYPE_DRAWINGCONTEXT: case TYPE_RENDERTARGET: case TYPE_IMAGESOURCE:
        case TYPE_TRANSFORM: case TYPE_GEOMETRY: case TYPE_BRUSH: case TYPE_GRADIENTBRUSH: case TYPE_TILEBRUSH:
            CHECK_EQ(hr, UCEERR_MALFORMEDPACKET);
            CHECK(!fCreatable);
            break;
        case TYPE_GLYPHRUN:
            // CREATERESOURCE ignores glyph runs (GLYPHRUN_CREATE makes them).
            CHECK_EQ(hr, S_OK);
            CHECK(!fCreatable);
            break;
        default:
            if (hr != S_OK)
                printf("    type 0x%X: 0x%08X\n", type, static_cast<UINT>(hr));
            CHECK_EQ(hr, S_OK);
            CHECK(fCreatable);
            CMilSlaveResource *pResource = server.Table()->GetResource(1, static_cast<MIL_RESOURCE_TYPE>(type));
            CHECK(pResource != nullptr);
            break;
        }
    }
}

// Each command with a resource, zero-filled, on a resource of its type: accepted.
TEST(Command_EveryResourceCommandAccepted)
{
    UINT cEntries = 0;
    const MilDispatchEntry *pTable = DispatchTable(&cEntries);
    for (UINT i = 0; i < cEntries; i++)
    {
        const MilDispatchEntry &entry = pTable[i];
        if (entry.handleType == TYPE_NULL || IsCrafted(entry.opcode))
            continue;
        Server server;
        if (!server.fReady)
            return;
        Batch batch;
        batch.Create(1, ConcreteType(entry.handleType));
        Command cmd(entry, entry.cbCommand);
        batch.Add(cmd.rgdw, cmd.cb);
        HRESULT hr = batch.Submit(server);
        if (hr != S_OK)
            printf("    opcode %u: 0x%08X\n", entry.opcode, static_cast<UINT>(hr));
        CHECK_EQ(hr, S_OK);
    }
}

// The transport, partition and channel commands.
TEST(Command_CompositionCommands)
{
    Server server;
    if (!server.fReady)
        return;

    // Sync flush: answered after the batch.
    {
        Batch batch;
        MILCMD_TRANSPORT_SYNCFLUSH flush = { MilCmdTransportSyncFlush };
        batch.Add(&flush, sizeof(flush));
        CHECK_EQ(batch.Submit(server), S_OK);
        CHECK_EQ(server.channel.m_cFlushes, 1u);
        CHECK_EQ(server.channel.m_hrLastFlush, S_OK);
    }

    // Registration: the current rendering status {1, 1}; a second registration is a no-op.
    {
        Batch batch;
        MILCMD_PARTITION_REGISTERFORNOTIFICATIONS reg = { MilCmdPartitionRegisterForNotifications, TRUE };
        batch.Add(&reg, sizeof(reg));
        batch.Add(&reg, sizeof(reg));
        UINT cBefore = server.channel.m_cMessages;
        CHECK_EQ(batch.Submit(server), S_OK);
        CHECK_EQ(server.channel.m_cMessages, cBefore + 1);
        const MIL_MESSAGE &message = server.channel.m_rgMessages[cBefore];
        CHECK_EQ(message.type, MilMessageClass::RenderStatusChange);
        CHECK_EQ(message.renderStatusChange.oldStatus, 1);
        CHECK_EQ(message.renderStatusChange.newStatus, 1);
        CHECK_EQ(server.pComposition->m_notificationChannels.GetCount(), 1u);
    }

    // Tier request: a TierChange reply with the request's flag.
    {
        Batch batch;
        MILCMD_CHANNEL_REQUESTTIER tier = { MilCmdChannelRequestTier, 1 };
        batch.Add(&tier, sizeof(tier));
        UINT cBefore = server.channel.m_cMessages;
        CHECK_EQ(batch.Submit(server), S_OK);
        CHECK_EQ(server.channel.m_cMessages, cBefore + 1);
        CHECK_EQ(server.channel.m_rgMessages[cBefore].type, MilMessageClass::TierChange);
        CHECK_EQ(server.channel.m_rgMessages[cBefore].tierChange.fRequested, 1u);
    }

    // Variable payload: a 4096-byte DataReply.
    {
        Batch batch;
        MILCMD_PARTITION_VARIABLEPAYLOAD payload = { MilCmdPartitionVariablePayload };
        batch.Add(&payload, sizeof(payload));
        UINT cBefore = server.channel.m_cMessages;
        CHECK_EQ(batch.Submit(server), S_OK);
        CHECK_EQ(server.channel.m_rgMessages[cBefore].type, MilMessageClass::DataReply);
        CHECK_EQ(server.channel.m_rgMessages[cBefore].reply.cbData, 4096u);
    }

    // Round trip: queued.
    {
        Batch batch;
        MILCMD_TRANSPORT_ROUNDTRIPREQUEST roundTrip = { MilCmdTransportRoundTripRequest, 77 };
        batch.Add(&roundTrip, sizeof(roundTrip));
        CHECK_EQ(batch.Submit(server), S_OK);
        CHECK_EQ(server.pComposition->m_roundTrips.GetCount(), 1u);
        CHECK_EQ(server.pComposition->m_roundTrips[0].requestId, 77u);
        CHECK_EQ(server.pComposition->m_roundTrips[0].state, 1u);
    }

    // Create, duplicate (into the same channel), delete.
    {
        Batch batch;
        batch.Create(3, TYPE_DOUBLERESOURCE);
        MILCMD_CHANNEL_DUPLICATEHANDLE dup = { MilCmdChannelDuplicateHandle, 3, 1, 4 };
        batch.Add(&dup, sizeof(dup));
        MILCMD_CHANNEL_DELETERESOURCE del = { MilCmdChannelDeleteResource, 3, TYPE_DOUBLERESOURCE };
        batch.Add(&del, sizeof(del));
        CHECK_EQ(batch.Submit(server), S_OK);
        CHECK_EQ(server.Table()->GetObjectType(3), TYPE_NULL);
        CHECK(server.Table()->GetResource(4, TYPE_DOUBLERESOURCE) != nullptr);
    }

    // Deleting with the wrong type.
    {
        Batch batch;
        MILCMD_CHANNEL_DELETERESOURCE del = { MilCmdChannelDeleteResource, 4, TYPE_COLORRESOURCE };
        batch.Add(&del, sizeof(del));
        CHECK_EQ(batch.Submit(server), UCEERR_MALFORMEDPACKET);
    }

    // Duplicating into a channel that is not attached: E_INVALIDARG.
    {
        Batch batch;
        MILCMD_CHANNEL_DUPLICATEHANDLE dup = { MilCmdChannelDuplicateHandle, 4, 9, 5 };
        batch.Add(&dup, sizeof(dup));
        CHECK_EQ(batch.Submit(server), E_INVALIDARG);
    }
}

// The desktop target: created as type 0x19, made the window manager's desktop target and added to the render targets.
TEST(Command_DesktopTarget)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_DESKTOPRENDERTARGET);
    MILCMD_HWNDTARGET_CREATE create = {};
    create.type = MilCmdHwndTargetCreate;
    create.handle = 1;
    create.clearColor.a = 1.0f;
    create.flags = 0x10;
    batch.Add(&create, sizeof(create));
    CHECK_EQ(batch.Submit(server), S_OK);

    CSlaveHWndRenderTarget *pTarget =
        static_cast<CSlaveHWndRenderTarget *>(server.Table()->GetResource(1, TYPE_HWNDRENDERTARGET));
    CHECK(pTarget != nullptr);
    CHECK(server.pComposition->GetDesktopTargetNoAddRef() == pTarget);
    CHECK_EQ(server.pComposition->m_pRenderTargetManager->m_targets.GetCount(), 1u);
    if (pTarget)
        CHECK_EQ(pTarget->m_createFlags, 0x10u);

    Batch del;
    MILCMD_CHANNEL_DELETERESOURCE cmd = { MilCmdChannelDeleteResource, 1, TYPE_DESKTOPRENDERTARGET };
    del.Add(&cmd, sizeof(cmd));
    CHECK_EQ(del.Submit(server), S_OK);
    CHECK(server.pComposition->GetDesktopTargetNoAddRef() == nullptr);
    CHECK_EQ(server.pComposition->m_pRenderTargetManager->m_targets.GetCount(), 0u);
}

// A small tree: a root visual with a child that has an offset, a transform and render-data content; the graph holds
// the references and dependents the commands describe.
TEST(Command_VisualTreeGraph)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_VISUAL);
    batch.Create(2, TYPE_VISUAL);
    batch.Create(3, TYPE_TRANSLATETRANSFORM);
    batch.Create(4, TYPE_RENDERDATA);
    batch.Create(5, TYPE_SOLIDCOLORBRUSH);

    MILCMD_TRANSLATETRANSFORM translate = {};
    translate.type = MilCmdTranslateTransform;
    translate.handle = 3;
    translate.x = 10.0;
    translate.y = 20.0;
    batch.Add(&translate, sizeof(translate));

    MILCMD_VISUAL_INSERTCHILDAT insert = {};
    insert.type = MilCmdVisualInsertChildAt;
    insert.handle = 1;
    insert.hChild = 2;
    insert.index = 0;
    batch.Add(&insert, sizeof(insert));

    MILCMD_VISUAL_HANDLE setTransform = { MilCmdVisualSetTransform, 2, 3 };
    batch.Add(&setTransform, sizeof(setTransform));
    MILCMD_VISUAL_HANDLE setContent = { MilCmdVisualSetContent, 2, 4 };
    batch.Add(&setContent, sizeof(setContent));

    MILCMD_VISUAL_SETOFFSET offset = {};
    offset.type = MilCmdVisualSetOffset;
    offset.handle = 2;
    offset.offsetX = 3.0;
    offset.offsetY = 4.0;
    batch.Add(&offset, sizeof(offset));
    CHECK_EQ(batch.Submit(server), S_OK);

    CMilVisual *pRoot = static_cast<CMilVisual *>(server.Table()->GetResource(1, TYPE_VISUAL));
    CMilVisual *pChild = static_cast<CMilVisual *>(server.Table()->GetResource(2, TYPE_VISUAL));
    CMilTranslateTransformDuce *pTransform =
        static_cast<CMilTranslateTransformDuce *>(server.Table()->GetResource(3, TYPE_TRANSLATETRANSFORM));
    CMilSlaveRenderData *pContent = static_cast<CMilSlaveRenderData *>(server.Table()->GetResource(4, TYPE_RENDERDATA));
    CHECK(pRoot && pChild && pTransform && pContent);
    if (!pRoot || !pChild || !pTransform || !pContent)
        return;

    CHECK_EQ(pRoot->m_children.GetCount(), 1u);
    CHECK(pRoot->m_children[0] == pChild);
    CHECK(pChild->m_pParent == pRoot);
    CHECK(pChild->m_pTransform == pTransform);
    CHECK(pChild->m_pContent == pContent);
    CHECK_EQ(pChild->m_offsetX, 3.0f);
    CHECK_EQ(pChild->m_offsetY, 4.0f);
    // The transform and the content know the visual depends on them.
    CHECK(pTransform->m_dependents.GetCount() >= 1);
    CHECK(pContent->m_dependents.GetCount() >= 1);

    const CMILMatrix *pMatrix = nullptr;
    CHECK_EQ(pTransform->GetMatrix(&pMatrix), S_OK);
    if (pMatrix)
    {
        CHECK_EQ(pMatrix->m[12], 10.0f);
        CHECK_EQ(pMatrix->m[13], 20.0f);
    }

    // Removing the child drops the links.
    Batch remove;
    MILCMD_VISUAL_HANDLE removeChild = { MilCmdVisualRemoveChild, 1, 2 };
    remove.Add(&removeChild, sizeof(removeChild));
    CHECK_EQ(remove.Submit(server), S_OK);
    CHECK_EQ(pRoot->m_children.GetCount(), 0u);
    CHECK(pChild->m_pParent == nullptr);
}

// The commands whose contents the handlers check, with valid contents.
TEST(Command_CraftedCommandsAccepted)
{
    // Bitmaps.
    {
        Server server;
        if (!server.fReady)
            return;
        // The bitmap resource takes the client's reference on the bitmap.
        static UINT s_pixel = 0xFF102030;
        IMILBitmap *pBitmap = nullptr;
        CHECK_EQ(MILCreateBitmapFromMemory(1, 1, DXGI_FORMAT_B8G8R8A8_UNORM, true, ColorSpace_sRGB, 4, 4,
                                           reinterpret_cast<BYTE *>(&s_pixel), &pBitmap),
                 S_OK);
        MILCMD_BITMAP_SOURCE source = {};
        source.type = MilCmdBitmapSource;
        source.handle = 1;
        source.width = 1;
        source.height = 1;
        source.pixelFormat = MilPixelFormat::PBGRA32bpp;
        source.stride = 4;
        memcpy(&source.pBitmap, &pBitmap, sizeof(pBitmap));
        CHECK_EQ(SubmitOne(server, TYPE_BITMAPSOURCE, &source, sizeof(source)), S_OK);
    }
    {
        Server server;
        if (!server.fReady)
            return;
        MILCMD_BITMAP_PIXELS pixels = {};
        pixels.type = MilCmdBitmapPixels;
        pixels.handle = 1;
        pixels.width = 1;
        pixels.height = 1;
        pixels.pixelFormat = MilPixelFormat::PBGRA32bpp;
        pixels.stride = 4;
        pixels.cbPixels = 4;
        pixels.dpiX = pixels.dpiY = 96.0;
        UINT pixel = 0xFF102030;
        CHECK_EQ(SubmitOne(server, TYPE_BITMAPSOURCE, &pixels, sizeof(pixels), &pixel, sizeof(pixel)), S_OK);
    }
    {
        Server server;
        if (!server.fReady)
            return;
        BYTE bmp[60];
        MakeBmp(bmp);
        MILCMD_BITMAP_COMPRESSEDPIXELS compressed = { MilCmdBitmapCompressedPixels, 1, 96.0, 96.0 };
        CHECK_EQ(SubmitOne(server, TYPE_BITMAPSOURCE, &compressed, sizeof(compressed), bmp, sizeof(bmp)), S_OK);

        // The bitmap takes the client's stream reference and its buffer (a process-heap block, freed with it).
        void *pBuffer = WPF::g_pProcessHeap->Alloc(58);
        memcpy(pBuffer, bmp, 58);
        IWICImagingFactory *pFactory = nullptr;
        IWICStream *pStream = nullptr;
        CHECK_EQ(WICCreateImagingFactory_Proxy(WINCODEC_SDK_VERSION1, &pFactory), S_OK);
        if (!pFactory)
            return;
        CHECK_EQ(pFactory->CreateStream(&pStream), S_OK);
        CHECK_EQ(pStream->InitializeFromMemory(static_cast<BYTE *>(pBuffer), 58), S_OK);
        pFactory->Release();
        MILCMD_BITMAP_COMPRESSEDSOURCE source = {};
        source.type = MilCmdBitmapCompressedSource;
        source.handle = 1;
        source.pStream = pStream;
        source.pBuffer = pBuffer;
        source.cbBuffer = 58;
        source.dpiX = source.dpiY = 96.0;
        Batch batch;
        batch.Add(&source, sizeof(source));
        CHECK_EQ(batch.Submit(server), S_OK);
    }
    {
        Server server;
        if (!server.fReady)
            return;
        HANDLE hSection = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, nullptr);
        CHECK(hSection != nullptr);
        MILCMD_BITMAP_SECTION section = {};
        section.type = MilCmdBitmapSection;
        section.handle = 1;
        section.width = 1;
        section.height = 1;
        section.pixelFormat = MilPixelFormat::PBGRA32bpp;
        section.stride = 4;
        section.cbPixels = 4;
        section.hSection = reinterpret_cast<UINT64>(hSection);
        section.dpiX = section.dpiY = 96.0;
        CHECK_EQ(SubmitOne(server, TYPE_BITMAPSOURCE, &section, sizeof(section)), S_OK);
    }

    // Visual children.
    {
        Server server;
        if (!server.fReady)
            return;
        Batch batch;
        batch.Create(1, TYPE_VISUAL);
        batch.Create(2, TYPE_VISUAL);
        MILCMD_VISUAL_INSERTCHILDAT insert = { MilCmdVisualInsertChildAt, 1, 2, 0 };
        batch.Add(&insert, sizeof(insert));
        MILCMD_VISUAL_HANDLE remove = { MilCmdVisualRemoveChild, 1, 2 };
        batch.Add(&remove, sizeof(remove));
        CHECK_EQ(batch.Submit(server), S_OK);
    }

    // Opcode 72 on a window render target (S_OK; the slot of the HWND target answers E_NOTIMPL), and opcode 27,
    // E_UNEXPECTED always.
    {
        Server server;
        if (!server.fReady)
            return;
        MILCMD_TARGET_OP72 op72 = { MilCmdTargetOp72, 1, 0 };
        CHECK_EQ(SubmitOne(server, TYPE_WINDOWRENDERTARGET, &op72, sizeof(op72)), S_OK);
    }
    {
        Server server;
        if (!server.fReady)
            return;
        MILCMD_TARGET_OP72 op72 = { MilCmdTargetOp72, 1, 0 };
        CHECK_EQ(SubmitOne(server, TYPE_HWNDRENDERTARGET, &op72, sizeof(op72)), E_NOTIMPL);
        MILCMD_TARGET_SETFLAGS setFlags = { MilCmdTargetSetFlags, 2 };
        Batch batch;
        batch.Create(2, TYPE_VISUAL);
        batch.Add(&setFlags, sizeof(setFlags));
        CHECK_EQ(batch.Submit(server), E_UNEXPECTED);
    }

    // Glyphs: one 1x1 bitmap for glyph 7 of face 0, a run on the cache, a realization, then the removals.
    {
        Server server;
        if (!server.fReady)
            return;
        Batch batch;
        batch.Create(1, TYPE_GLYPHCACHE);
        MILCMD_GLYPHCACHE_BITMAPS add = { MilCmdGlyphCacheAddBitmaps, 1, 0, 1 };
        BYTE record[48] = {};
        UINT width = 6, height = 1, stride = 4;
        memcpy(record + 0x1C, &width, 4);
        memcpy(record + 0x20, &height, 4);
        memcpy(record + 0x24, &stride, 4);
        record[0x28] = 0xFF;
        WORD index = 7;
        memcpy(record + 0x2C, &index, 2);
        batch.AddWithData(&add, sizeof(add), record, sizeof(record));

        // One glyph: no positions (the first glyph is at the origin), its index, padding.
        MILCMD_GLYPHRUN_CREATE create = { MilCmdGlyphRunCreate, 2, 1, 1, 0 };
        WORD glyphData[2] = { 7, 0 };
        batch.AddWithData(&create, sizeof(create), glyphData, sizeof(glyphData));
        MILCMD_GLYPHRUN_ADDREALIZATION addRealization = { MilCmdGlyphRunAddRealization, 2, 0, 0 };
        batch.Add(&addRealization, sizeof(addRealization));
        MILCMD_GLYPHRUN_REMOVEREALIZATION removeRealization = { MilCmdGlyphRunRemoveRealization, 2, 0 };
        batch.Add(&removeRealization, sizeof(removeRealization));

        MILCMD_GLYPHCACHE_BITMAPS remove = { MilCmdGlyphCacheRemoveBitmaps, 1, 0, 1 };
        UINT indices = 7;
        batch.AddWithData(&remove, sizeof(remove), &indices, sizeof(indices));
        HRESULT hr = batch.Submit(server);
        if (FAILED(hr))
            printf("    glyphs: 0x%08X\n", static_cast<UINT>(hr));
        CHECK_EQ(hr, S_OK);
        CHECK(server.Table()->GetResource(2, TYPE_GLYPHRUN) != nullptr);
    }

    // A path geometry with no figures.
    {
        Server server;
        if (!server.fReady)
            return;
        MILCMD_PATHGEOMETRY path = { MilCmdPathGeometry, 1, 0, sizeof(MilPathGeometry) };
        MilPathGeometry data = {};
        data.Size = sizeof(MilPathGeometry);
        CHECK_EQ(SubmitOne(server, TYPE_PATHGEOMETRY, &path, sizeof(path), &data, sizeof(data)), S_OK);
    }
}

// PORT10: OpenDWM's visual layout (docs/dcomp-plan.md D2a; 10240's CVisual::ComputeLayoutSize 0x180028430). A child's
// offset and layout size follow its own properties and its parent's layout size, through every change and when it
// moves between parents.
TEST(Command_VisualLayout)
{
    Server server;
    if (!server.fReady)
        return;
    auto send = [&](UINT opcode, UINT h, double x, double y) {
        Batch batch;
        MILCMD_VISUAL_SETVECTOR cmd = {opcode, h, x, y};
        batch.Add(&cmd, sizeof(cmd));
        CHECK_EQ(batch.Submit(server), S_OK);
    };
    auto insert = [&](UINT hParent, UINT hChild) {
        Batch batch;
        MILCMD_VISUAL_INSERTCHILDAT cmd = {MilCmdVisualInsertChildAt, hParent, hChild, 0};
        batch.Add(&cmd, sizeof(cmd));
        CHECK_EQ(batch.Submit(server), S_OK);
    };
    {
        Batch batch;
        batch.Create(1, TYPE_VISUAL);
        batch.Create(2, TYPE_VISUAL);
        batch.Create(3, TYPE_WINDOWNODE);       // a window node is a visual: it takes the layout too
        CHECK_EQ(batch.Submit(server), S_OK);
    }
    CMilVisual *pParent = static_cast<CMilVisual *>(server.Table()->GetResource(1, TYPE_VISUAL));
    CMilVisual *pChild = static_cast<CMilVisual *>(server.Table()->GetResource(2, TYPE_VISUAL));
    CMilVisual *pGrandchild = static_cast<CMilVisual *>(server.Table()->GetResource(3, TYPE_VISUAL));
    CHECK(pParent && pChild && pGrandchild);
    if (!pParent || !pChild || !pGrandchild)
        return;

    // Set before the child has a parent: only the offset counts.
    send(MilCmdVisualSetSize, 1, 200.0, 100.0);
    send(MilCmdVisualSetRelativeSize, 2, 0.5, 0.5);
    send(MilCmdVisualSetRelativeOffset, 2, 0.5, 0.25);
    {
        Batch batch;
        MILCMD_VISUAL_SETOFFSET cmd = {MilCmdVisualSetOffset, 2, 10.0, 20.0, 5.0};
        batch.Add(&cmd, sizeof(cmd));
        CHECK_EQ(batch.Submit(server), S_OK);
    }
    CHECK_EQ(pParent->m_layout.layoutWidth, 200.0f);
    CHECK_EQ(pChild->m_offsetX, 10.0f);
    CHECK_EQ(pChild->m_offsetY, 20.0f);
    CHECK_EQ(pChild->m_layout.offsetZ, 5.0f);
    CHECK_EQ(pChild->m_layout.layoutWidth, 0.0f);

    // Inserted: offset + relative offset x the parent's layout size; size + relative size x the parent's.
    insert(1, 2);
    CHECK_EQ(pChild->m_offsetX, 110.0f);
    CHECK_EQ(pChild->m_offsetY, 45.0f);
    CHECK_EQ(pChild->m_layout.layoutWidth, 100.0f);
    CHECK_EQ(pChild->m_layout.layoutHeight, 50.0f);

    send(MilCmdVisualSetRelativeSize, 3, 1.0, 1.0);
    send(MilCmdVisualSetRelativeOffset, 3, 1.0, 0.0);
    insert(2, 3);
    CHECK_EQ(pGrandchild->m_offsetX, 100.0f);
    CHECK_EQ(pGrandchild->m_offsetY, 0.0f);
    CHECK_EQ(pGrandchild->m_layout.layoutWidth, 100.0f);

    // The parent's size changes: the whole subtree follows, and is dirty.
    pChild->m_dirtyFlags = 0;
    pGrandchild->m_dirtyFlags = 0;
    send(MilCmdVisualSetSize, 1, 400.0, 200.0);
    CHECK_EQ(pChild->m_offsetX, 210.0f);
    CHECK_EQ(pChild->m_offsetY, 70.0f);
    CHECK_EQ(pGrandchild->m_offsetX, 200.0f);
    CHECK_EQ(pGrandchild->m_layout.layoutHeight, 100.0f);
    CHECK((pChild->m_dirtyFlags & MilVisualDirtyFlags::Changed) != 0);
    CHECK((pGrandchild->m_dirtyFlags & MilVisualDirtyFlags::Changed) != 0);

    // A layout size is at least 0.
    send(MilCmdVisualSetSize, 2, -500.0, 10.0);
    CHECK_EQ(pChild->m_layout.layoutWidth, 0.0f);
    CHECK_EQ(pChild->m_layout.layoutHeight, 110.0f);
    CHECK_EQ(pGrandchild->m_offsetX, 0.0f);
    CHECK_EQ(pGrandchild->m_layout.layoutHeight, 110.0f);

    // Removed: the relative parts no longer count.
    {
        Batch batch;
        MILCMD_VISUAL_HANDLE cmd = {MilCmdVisualRemoveChild, 1, 2};
        batch.Add(&cmd, sizeof(cmd));
        CHECK_EQ(batch.Submit(server), S_OK);
    }
    CHECK_EQ(pChild->m_offsetX, 10.0f);
    CHECK_EQ(pChild->m_offsetY, 20.0f);
    CHECK_EQ(pChild->m_layout.layoutWidth, 0.0f);
    CHECK_EQ(pChild->m_layout.layoutHeight, 10.0f);
    CHECK_EQ(pGrandchild->m_layout.layoutHeight, 10.0f);
}

// PORT10: the extended VISUAL_SETOFFSET (docs/dcomp-plan.md §5.7). The original's handler (0x7FF4E0E2110) with Windows
// 7's 24-byte form, and ours with the extended form at z = 0, on visuals of the same tree: the same offsets and the
// same dirty flags on the visual and its parent, the same values again included (no change, no flags).
TEST(Diff_VisualSetOffsetExtended)
{
    typedef HRESULT (*PFN_PROCESSSETOFFSET)(CMilVisual *, CMilSlaveHandleTable *, const void *);
    PFN_PROCESSSETOFFSET pfnOrig = Orig<PFN_PROCESSSETOFFSET>(0x7FF4E0E2110);
    CHECK(pfnOrig != nullptr);
    if (!pfnOrig)
        return;
    Server server;
    if (!server.fReady)
        return;
    {
        Batch batch;
        for (UINT h = 1; h <= 4; h++)
            batch.Create(h, TYPE_VISUAL);
        MILCMD_VISUAL_INSERTCHILDAT insertA = {MilCmdVisualInsertChildAt, 1, 2, 0};
        MILCMD_VISUAL_INSERTCHILDAT insertB = {MilCmdVisualInsertChildAt, 3, 4, 0};
        batch.Add(&insertA, sizeof(insertA));
        batch.Add(&insertB, sizeof(insertB));
        CHECK_EQ(batch.Submit(server), S_OK);
    }
    CMilVisual *rgVisuals[5] = {};
    for (UINT h = 1; h <= 4; h++)
        rgVisuals[h] = static_cast<CMilVisual *>(server.Table()->GetResource(h, TYPE_VISUAL));
    CHECK(rgVisuals[1] && rgVisuals[2] && rgVisuals[3] && rgVisuals[4]);
    if (!rgVisuals[1] || !rgVisuals[2] || !rgVisuals[3] || !rgVisuals[4])
        return;

    const float rgValues[][2] = {
        {3.0f, 4.0f}, {3.0f, 4.0f}, {-0.0f, 0.0f}, {0.0f, 0.0f}, {1e30f, -7.5f}, {0.0f, -7.5f}, {0.0f, -7.5f},
    };
    UINT cDiffer = 0;
    for (UINT i = 0; i < ARRAYSIZE(rgValues); i++)
    {
        for (UINT h = 1; h <= 4; h++)
            rgVisuals[h]->m_dirtyFlags = 0;

        // Windows 7's form, to the original (tree 1-2).
        struct { UINT type; HMIL_RESOURCE handle; double x, y; } win7 = {MilCmdVisualSetOffset, 2, rgValues[i][0], rgValues[i][1]};
        static_assert(sizeof(win7) == 24, "Windows 7's VISUAL_SETOFFSET");
        CHECK_EQ(pfnOrig(rgVisuals[2], server.Table(), &win7), S_OK);

        // The extended form, to ours (tree 3-4).
        Batch batch;
        MILCMD_VISUAL_SETOFFSET ours = {MilCmdVisualSetOffset, 4, rgValues[i][0], rgValues[i][1], 0.0};
        batch.Add(&ours, sizeof(ours));
        CHECK_EQ(batch.Submit(server), S_OK);

        if (memcmp(&rgVisuals[2]->m_offsetX, &rgVisuals[4]->m_offsetX, 2 * sizeof(float)) != 0 &&
            !(rgVisuals[2]->m_offsetX == rgVisuals[4]->m_offsetX && rgVisuals[2]->m_offsetY == rgVisuals[4]->m_offsetY))
            cDiffer++;
        if (rgVisuals[2]->m_dirtyFlags != rgVisuals[4]->m_dirtyFlags || rgVisuals[1]->m_dirtyFlags != rgVisuals[3]->m_dirtyFlags)
        {
            printf("    %u: flags child %02X / %02X, parent %02X / %02X\n", i, rgVisuals[2]->m_dirtyFlags,
                   rgVisuals[4]->m_dirtyFlags, rgVisuals[1]->m_dirtyFlags, rgVisuals[3]->m_dirtyFlags);
            cDiffer++;
        }
    }
    CHECK_EQ(cDiffer, 0u);
}

// PORT10: OpenDWM's INSERTCHILDAT and REMOVECHILD, as 10240's (docs/dcomp-plan.md D2b): inserting a child that has
// another parent moves it, the old parent keeping its old place dirty; removing a visual that is not a child does
// nothing. Inserting a child under its own parent still fails, as in both originals.
TEST(Command_VisualMoveAndStrayRemove)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    for (UINT h = 1; h <= 3; h++)
        batch.Create(h, TYPE_VISUAL);
    MILCMD_VISUAL_INSERTCHILDAT insert = {MilCmdVisualInsertChildAt, 1, 3, 0};
    batch.Add(&insert, sizeof(insert));
    CHECK_EQ(batch.Submit(server), S_OK);
    CMilVisual *pOld = static_cast<CMilVisual *>(server.Table()->GetResource(1, TYPE_VISUAL));
    CMilVisual *pNew = static_cast<CMilVisual *>(server.Table()->GetResource(2, TYPE_VISUAL));
    CMilVisual *pChild = static_cast<CMilVisual *>(server.Table()->GetResource(3, TYPE_VISUAL));
    CHECK(pOld && pNew && pChild);
    if (!pOld || !pNew || !pChild)
        return;
    pChild->m_rcBounds = {0.0f, 0.0f, 10.0f, 10.0f};
    pOld->m_dirtyFlags = 0;

    Batch move;
    MILCMD_VISUAL_INSERTCHILDAT insertNew = {MilCmdVisualInsertChildAt, 2, 3, 0};
    move.Add(&insertNew, sizeof(insertNew));
    CHECK_EQ(move.Submit(server), S_OK);
    CHECK_EQ(pOld->m_children.GetCount(), 0u);
    CHECK_EQ(pNew->m_children.GetCount(), 1u);
    CHECK(pChild->m_pParent == pNew);
    CHECK(pOld->m_pAdditionalDirtyRects != nullptr);    // the child's old place

    Batch stray;
    MILCMD_VISUAL_HANDLE remove = {MilCmdVisualRemoveChild, 1, 3};
    stray.Add(&remove, sizeof(remove));
    CHECK_EQ(stray.Submit(server), S_OK);
    CHECK(pChild->m_pParent == pNew);

    Batch again;
    again.Add(&insertNew, sizeof(insertNew));
    CHECK_EQ(again.Submit(server), E_INVALIDARG);
}

// PORT10: OpenDWM's 3D transforms (docs/dcomp-plan.md D2c), with 10240's math: a translation; a rotation of 90 degrees
// about z through (10, 0, 0); a group of both, in order; Windows 7's matrix transform. A rotation's defaults are no
// angle about z, so a new one is the identity. A scale about (10, 20, 30); a new scale (10240's defaults: 1) is the
// identity; a group of a scale by a third and the translation, as the DirectComposition Effects sample's tiles.
TEST(Command_Transforms3D)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_TRANSLATETRANSFORM3D);
    batch.Create(2, TYPE_ROTATETRANSFORM3D);
    batch.Create(3, TYPE_TRANSFORM3DGROUP);
    batch.Create(4, TYPE_ROTATETRANSFORM3D);
    batch.Create(5, TYPE_SCALETRANSFORM3D);
    batch.Create(6, TYPE_SCALETRANSFORM3D);
    batch.Create(7, TYPE_SCALETRANSFORM3D);
    batch.Create(8, TYPE_TRANSFORM3DGROUP);
    MILCMD_SCALETRANSFORM3D scale = {MilCmdScaleTransform3D, 5, 2.0, 3.0, 4.0, 10.0, 20.0, 30.0};
    batch.Add(&scale, sizeof(scale));
    MILCMD_SCALETRANSFORM3D third = {MilCmdScaleTransform3D, 7, 1.0 / 3.0, 1.0 / 3.0, 1.0, 0.0, 0.0, 0.0};
    batch.Add(&third, sizeof(third));
    MILCMD_TRANSLATETRANSFORM3D translate = {MilCmdTranslateTransform3D, 1, 1.0, 2.0, 3.0};
    batch.Add(&translate, sizeof(translate));
    MILCMD_ROTATETRANSFORM3D rotate = {MilCmdRotateTransform3D, 2, 90.0, 0.0, 0.0, 2.0, 10.0, 0.0, 0.0};
    batch.Add(&rotate, sizeof(rotate));
    struct
    {
        MILCMD_TRANSFORM3DGROUP cmd;
        UINT rgh[2];
    } group = {{MilCmdTransform3DGroup, 3, 8}, {1, 2}}, scaled = {{MilCmdTransform3DGroup, 8, 8}, {7, 1}};
    batch.AddWithData(&group.cmd, sizeof(group.cmd), group.rgh, sizeof(group.rgh));
    batch.AddWithData(&scaled.cmd, sizeof(scaled.cmd), scaled.rgh, sizeof(scaled.rgh));
    CHECK_EQ(batch.Submit(server), S_OK);

    auto realize = [&](UINT h, CMILMatrix *pMatrix) {
        CMilTransform3DDuce *p = static_cast<CMilTransform3DDuce *>(server.Table()->GetResource(h, TYPE_TRANSFORM3D));
        CHECK(p != nullptr);
        if (p)
            CHECK_EQ(p->GetRealization(pMatrix), S_OK);
    };
    // A point through a matrix (row vector, w = 1).
    auto apply = [](const CMILMatrix &m, float x, float y, float z, float *pOut) {
        for (int c = 0; c < 3; c++)
            pOut[c] = x * m.m[c] + y * m.m[4 + c] + z * m.m[8 + c] + m.m[12 + c];
    };
    auto IsNearly = [](float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; };

    CMILMatrix m;
    float rgf[3];
    realize(1, &m);
    apply(m, 0.0f, 0.0f, 0.0f, rgf);
    CHECK(IsNearly(rgf[0], 1.0f) && IsNearly(rgf[1], 2.0f) && IsNearly(rgf[2], 3.0f));

    // (11, 0, 0) is 1 from the center along x: a quarter turn about z (the axis is normalized) takes it to (10, 1, 0).
    realize(2, &m);
    apply(m, 11.0f, 0.0f, 0.0f, rgf);
    CHECK(IsNearly(rgf[0], 10.0f) && IsNearly(rgf[1], 1.0f) && IsNearly(rgf[2], 0.0f));

    // The group: the translation first, then the rotation. (10, -2, -3) + (1, 2, 3) = (11, 0, 0) -> (10, 1, 0).
    realize(3, &m);
    apply(m, 10.0f, -2.0f, -3.0f, rgf);
    CHECK(IsNearly(rgf[0], 10.0f) && IsNearly(rgf[1], 1.0f) && IsNearly(rgf[2], 0.0f));

    realize(4, &m);
    CHECK(m.IsIdentity());

    // (11, 21, 31) is (1, 1, 1) from the center: scaled by (2, 3, 4) to (12, 23, 34).
    realize(5, &m);
    apply(m, 11.0f, 21.0f, 31.0f, rgf);
    CHECK(IsNearly(rgf[0], 12.0f) && IsNearly(rgf[1], 23.0f) && IsNearly(rgf[2], 34.0f));
    realize(6, &m);
    CHECK(m.IsIdentity());

    // The group: the scale first, then the translation. (3, 6, 9) -> (1, 2, 9) -> (2, 4, 12).
    realize(8, &m);
    apply(m, 3.0f, 6.0f, 9.0f, rgf);
    CHECK(IsNearly(rgf[0], 2.0f) && IsNearly(rgf[1], 4.0f) && IsNearly(rgf[2], 12.0f));
}

// PORT10: OpenDWM's 3D transform of components (docs/dcomp-plan.md D7a), with 10240's math: a new one is the identity;
// the matrix first, then a scale about the center; a rotation about an axis; an orientation (a quaternion); all of them,
// in 10240's order (matrix, Translate(-center), scale, axis rotation, orientation, Translate(center)).
TEST(Command_ComponentTransform3D)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    for (HMIL_RESOURCE h = 1; h <= 5; ++h)
        batch.Create(h, TYPE_COMPONENTTRANSFORM3D);
    const double c_noOrientation[4] = {0.0, 0.0, 0.0, 1.0};
    const double c_zAxis[3] = {0.0, 0.0, 1.0};
    const double c_noScale[3] = {1.0, 1.0, 1.0};
    const float c_identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    auto make = [&](HMIL_RESOURCE h) {
        MILCMD_COMPONENTTRANSFORM3D cmd = {MilCmdComponentTransform3D, h};
        memcpy(cmd.rgOrientation, c_noOrientation, sizeof(cmd.rgOrientation));
        memcpy(cmd.rgAxis, c_zAxis, sizeof(cmd.rgAxis));
        memcpy(cmd.rgScale, c_noScale, sizeof(cmd.rgScale));
        memcpy(cmd.rgMatrix, c_identity, sizeof(cmd.rgMatrix));
        return cmd;
    };
    MILCMD_COMPONENTTRANSFORM3D scaled = make(2);      // translate (1, 0, 0) first, then x2 about (10, 20, 30)
    scaled.rgMatrix[12] = 1.0f;
    scaled.rgCenter[0] = 10.0;
    scaled.rgCenter[1] = 20.0;
    scaled.rgCenter[2] = 30.0;
    scaled.rgScale[0] = scaled.rgScale[1] = scaled.rgScale[2] = 2.0;
    batch.Add(&scaled, sizeof(scaled));
    MILCMD_COMPONENTTRANSFORM3D turned = make(3);      // 90 degrees about z
    turned.angle = 90.0;
    batch.Add(&turned, sizeof(turned));
    MILCMD_COMPONENTTRANSFORM3D oriented = make(4);    // a quarter turn about z as a quaternion
    oriented.rgOrientation[2] = 0.70710678118654752;
    oriented.rgOrientation[3] = 0.70710678118654752;
    batch.Add(&oriented, sizeof(oriented));
    MILCMD_COMPONENTTRANSFORM3D all = make(5);         // x2, a quarter turn about z, another about x, about (1, 1, 0)
    all.rgCenter[0] = 1.0;
    all.rgCenter[1] = 1.0;
    all.rgScale[0] = all.rgScale[1] = all.rgScale[2] = 2.0;
    all.angle = 90.0;
    all.rgOrientation[0] = 0.70710678118654752;
    all.rgOrientation[3] = 0.70710678118654752;
    batch.Add(&all, sizeof(all));
    CHECK_EQ(batch.Submit(server), S_OK);

    auto realize = [&](HMIL_RESOURCE h, CMILMatrix *pMatrix) {
        CMilTransform3DDuce *p = static_cast<CMilTransform3DDuce *>(server.Table()->GetResource(h, TYPE_TRANSFORM3D));
        CHECK(p != nullptr);
        if (p)
            CHECK_EQ(p->GetRealization(pMatrix), S_OK);
    };
    auto apply = [](const CMILMatrix &m, float x, float y, float z, float *pOut) {
        for (int c = 0; c < 3; c++)
            pOut[c] = x * m.m[c] + y * m.m[4 + c] + z * m.m[8 + c] + m.m[12 + c];
    };
    auto IsNear = [](const float *pf, float x, float y, float z) {
        auto near1 = [](float a, float b) { return a - b < 1e-4f && b - a < 1e-4f; };
        return near1(pf[0], x) && near1(pf[1], y) && near1(pf[2], z);
    };

    CMILMatrix m;
    float rgf[3];
    realize(1, &m);
    CHECK(m.IsIdentity());
    // (10, 21, 31) -> (11, 21, 31), (1, 1, 1) from the center -> (12, 22, 32).
    realize(2, &m);
    apply(m, 10.0f, 21.0f, 31.0f, rgf);
    CHECK(IsNear(rgf, 12.0f, 22.0f, 32.0f));
    realize(3, &m);
    apply(m, 1.0f, 0.0f, 0.0f, rgf);
    CHECK(IsNear(rgf, 0.0f, 1.0f, 0.0f));
    realize(4, &m);
    apply(m, 1.0f, 0.0f, 0.0f, rgf);
    CHECK(IsNear(rgf, 0.0f, 1.0f, 0.0f));
    // (2, 1, 0): (1, 0, 0) from the center, x2 (2, 0, 0), about z (0, 2, 0), about x (0, 0, 2), back (1, 1, 2).
    realize(5, &m);
    apply(m, 2.0f, 1.0f, 0.0f, rgf);
    CHECK(IsNear(rgf, 1.0f, 1.0f, 2.0f));
}

// PORT10: OpenDWM's clips (docs/dcomp-plan.md D7a), as 10240's: a clip group is the intersection of its clips (an
// empty rectangle without any); its clips replace the group's or follow them (fAppend); a clip's transform applies to
// its shape, a rectangle's and a group's (after the intersection). A Windows 7 geometry takes no transform.
TEST(Command_ClipGroupsAndTransforms)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_RECTANGLEGEOMETRY);
    batch.Create(2, TYPE_RECTANGLEGEOMETRY);
    batch.Create(3, TYPE_GEOMETRYGROUP);
    batch.Create(4, TYPE_GEOMETRYGROUP);
    batch.Create(5, TYPE_GEOMETRYGROUP);
    batch.Create(6, TYPE_RECTANGLEGEOMETRY);
    batch.Create(7, TYPE_COMBINEDGEOMETRY);
    MILCMD_RECTANGLEGEOMETRY a = {MilCmdRectangleGeometry, 1, {0.0, 0.0, 100.0, 100.0}};
    MILCMD_RECTANGLEGEOMETRY b = {MilCmdRectangleGeometry, 2, {50.0, 50.0, 100.0, 100.0}};
    MILCMD_RECTANGLEGEOMETRY c = {MilCmdRectangleGeometry, 6, {0.0, 0.0, 10.0, 10.0}};
    batch.Add(&a, sizeof(a));
    batch.Add(&b, sizeof(b));
    batch.Add(&c, sizeof(c));
    struct
    {
        MILCMD_GEOMETRYGROUP cmd;
        UINT rgh[2];
    } both = {{MilCmdGeometryGroup, 3, 8, 0}, {1, 2}}, first = {{MilCmdGeometryGroup, 4, 4, 0}, {1}},
      then = {{MilCmdGeometryGroup, 4, 4, 1}, {2}};
    batch.AddWithData(&both.cmd, sizeof(both.cmd), both.rgh, 8);
    batch.AddWithData(&first.cmd, sizeof(first.cmd), first.rgh, 4);
    batch.AddWithData(&then.cmd, sizeof(then.cmd), then.rgh, 4);
    MILCMD_GEOMETRY_SETTRANSFORM scale = {MilCmdGeometrySetTransform, 6, 2.0, 0.0, 0.0, 2.0, 10.0, 20.0};
    batch.Add(&scale, sizeof(scale));
    MILCMD_GEOMETRY_SETTRANSFORM shift = {MilCmdGeometrySetTransform, 4, 1.0, 0.0, 0.0, 1.0, 5.0, 0.0};
    batch.Add(&shift, sizeof(shift));
    CHECK_EQ(batch.Submit(server), S_OK);

    auto bounds = [&](HMIL_RESOURCE h, float l, float t, float r, float b) {
        CMilGeometryDuce *p = static_cast<CMilGeometryDuce *>(server.Table()->GetResource(h, TYPE_GEOMETRY));
        CMilRectF rc;
        CHECK(p != nullptr);
        if (!p || FAILED(p->GetBoundsSafe(&rc)))
            return false;
        auto nearly = [](float x, float y) { return x - y < 1e-3f && y - x < 1e-3f; };
        return nearly(rc.left, l) && nearly(rc.top, t) && nearly(rc.right, r) && nearly(rc.bottom, b);
    };
    CHECK(bounds(3, 50.0f, 50.0f, 100.0f, 100.0f));      // the intersection
    CHECK(bounds(4, 55.0f, 50.0f, 105.0f, 100.0f));      // the same, appended, moved by 5
    CHECK(bounds(5, 0.0f, 0.0f, 0.0f, 0.0f));            // no clips
    CHECK(bounds(6, 10.0f, 20.0f, 30.0f, 40.0f));        // (0, 0, 10, 10) x2, moved by (10, 20)

    Batch refused;
    MILCMD_GEOMETRY_SETTRANSFORM combined = {MilCmdGeometrySetTransform, 7, 1.0, 0.0, 0.0, 1.0, 5.0, 0.0};
    refused.Add(&combined, sizeof(combined));
    CHECK_EQ(refused.Submit(server), UCEERR_MALFORMEDPACKET);
}

// PORT10: OpenDWM's 2D rotation and skew (docs/dcomp-plan.md D7a), with 10240's math: new ones are the identity; a
// rotation of 90 degrees about (10, 0), and of 450 (modulo 360); a skew of 45 degrees along x about (0, 10), and along y.
TEST(Command_RotateSkewTransforms)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_ROTATETRANSFORM);
    batch.Create(2, TYPE_SKEWTRANSFORM);
    batch.Create(3, TYPE_ROTATETRANSFORM);
    batch.Create(4, TYPE_ROTATETRANSFORM);
    batch.Create(5, TYPE_SKEWTRANSFORM);
    batch.Create(6, TYPE_SKEWTRANSFORM);
    MILCMD_ROTATETRANSFORM rotate = {MilCmdRotateTransform, 3, 90.0, 10.0, 0.0};
    batch.Add(&rotate, sizeof(rotate));
    MILCMD_ROTATETRANSFORM around = {MilCmdRotateTransform, 4, 450.0, 10.0, 0.0};
    batch.Add(&around, sizeof(around));
    MILCMD_SKEWTRANSFORM skewX = {MilCmdSkewTransform, 5, 45.0, 0.0, 0.0, 10.0};
    batch.Add(&skewX, sizeof(skewX));
    MILCMD_SKEWTRANSFORM skewY = {MilCmdSkewTransform, 6, 0.0, 45.0, 0.0, 0.0};
    batch.Add(&skewY, sizeof(skewY));
    CHECK_EQ(batch.Submit(server), S_OK);

    auto apply = [&](HMIL_RESOURCE h, float x, float y, float *pOut) {
        CMilTransformDuce *p = static_cast<CMilTransformDuce *>(server.Table()->GetResource(h, TYPE_TRANSFORM));
        const CMILMatrix *pMatrix = nullptr;
        CHECK(p != nullptr);
        if (!p || FAILED(p->GetMatrix(&pMatrix)) || !pMatrix)
        {
            pOut[0] = pOut[1] = -1e9f;
            return;
        }
        pOut[0] = x * pMatrix->m[0] + y * pMatrix->m[4] + pMatrix->m[12];
        pOut[1] = x * pMatrix->m[1] + y * pMatrix->m[5] + pMatrix->m[13];
    };
    auto IsNear = [](const float *pf, float x, float y) {
        return pf[0] - x < 1e-4f && x - pf[0] < 1e-4f && pf[1] - y < 1e-4f && y - pf[1] < 1e-4f;
    };

    float rgf[2];
    apply(1, 3.0f, 4.0f, rgf);
    CHECK(IsNear(rgf, 3.0f, 4.0f));
    apply(2, 3.0f, 4.0f, rgf);
    CHECK(IsNear(rgf, 3.0f, 4.0f));
    apply(3, 11.0f, 0.0f, rgf);            // 1 from the center along x -> 1 along y
    CHECK(IsNear(rgf, 10.0f, 1.0f));
    apply(4, 11.0f, 0.0f, rgf);
    CHECK(IsNear(rgf, 10.0f, 1.0f));
    apply(5, 0.0f, 20.0f, rgf);            // 10 below the center: x moves by 10
    CHECK(IsNear(rgf, 10.0f, 20.0f));
    apply(6, 3.0f, 0.0f, rgf);             // y moves by x
    CHECK(IsNear(rgf, 3.0f, 3.0f));
}

// PORT10: a visual's transform and opacity for the walkers (CMilVisual::HasTransform3D, GetTransform3D, GetRenderOpacity;
// docs/dcomp-plan.md D4). A Windows 7 visual keeps its 2D transform for the walkers and its opacity as it is. A 3D
// transform is kept whole, z and w included; an effect group adds its opacity (clamped to [0, 1]) and its 3D transform,
// applied before the visual's, without its depth unless the transform mode keeps it (VISUAL_SETMODES, 10240's default
// flattens). The matrix stack keeps a perspective's top divided by w at the plane's origin.
TEST(Command_VisualEffectAndTransform3D)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_VISUAL);
    batch.Create(2, TYPE_TRANSLATETRANSFORM);
    batch.Create(3, TYPE_TRANSLATETRANSFORM3D);
    batch.Create(4, TYPE_EFFECTGROUP);
    batch.Create(5, TYPE_TRANSLATETRANSFORM3D);
    MILCMD_TRANSLATETRANSFORM translate = {MilCmdTranslateTransform, 2, 1.0, 2.0};
    batch.Add(&translate, sizeof(translate));
    MILCMD_TRANSLATETRANSFORM3D translate3D = {MilCmdTranslateTransform3D, 3, 5.0, 6.0, 7.0};
    batch.Add(&translate3D, sizeof(translate3D));
    MILCMD_TRANSLATETRANSFORM3D effectTranslate = {MilCmdTranslateTransform3D, 5, 10.0, 0.0, 4.0};
    batch.Add(&effectTranslate, sizeof(effectTranslate));
    MILCMD_VISUAL_SETALPHA alpha = {MilCmdVisualSetAlpha, 1, 0.8};
    batch.Add(&alpha, sizeof(alpha));
    MILCMD_VISUAL_HANDLE setTransform = {MilCmdVisualSetTransform, 1, 2};
    batch.Add(&setTransform, sizeof(setTransform));
    CHECK_EQ(batch.Submit(server), S_OK);

    CMilVisual *pVisual = static_cast<CMilVisual *>(server.Table()->GetResource(1, TYPE_VISUAL));
    CMilTransformDuce *p2D = static_cast<CMilTransformDuce *>(server.Table()->GetResource(2, TYPE_TRANSFORM));
    CMilEffectGroupDuce *pEffect = static_cast<CMilEffectGroupDuce *>(server.Table()->GetResource(4, TYPE_EFFECTGROUP));
    CHECK(pVisual && p2D && pEffect);
    if (!pVisual || !p2D || !pEffect)
        return;
    CHECK_EQ(pEffect->m_opacity, 1.0);          // 10240's default
    CHECK(pVisual->m_pTransform == p2D);
    CHECK(pVisual->HasTransform() && !pVisual->HasTransform3D());
    CHECK_EQ(pVisual->GetRenderOpacity(), 0.8);

    auto submit = [&](const void *pv, UINT cb) {
        Batch one;
        one.Add(pv, cb);
        CHECK_EQ(one.Submit(server), S_OK);
    };
    CMILMatrix matrix;

    // A 3D transform: the 2D one goes, and the walkers get it whole.
    MILCMD_VISUAL_HANDLE set3D = {MilCmdVisualSetTransform, 1, 3};
    submit(&set3D, sizeof(set3D));
    CHECK(pVisual->m_pTransform == nullptr);
    CHECK(pVisual->HasTransform3D());
    CHECK_EQ(pVisual->GetTransform3D(&matrix), S_OK);
    CHECK(matrix.m[12] == 5.0f && matrix.m[13] == 6.0f && matrix.m[14] == 7.0f);

    // Back to the 2D transform, with an effect group of opacity 0.5 and a 3D translation: effect, then transform. The
    // effect's depth goes (z 4), until the transform mode keeps it.
    submit(&setTransform, sizeof(setTransform));
    MILCMD_EFFECTGROUP group = {MilCmdEffectGroup, 4, 0.5, 0, 5};
    submit(&group, sizeof(group));
    MILCMD_VISUAL_SETEFFECT setEffect = {MilCmdVisualSetEffect, 1, 4};
    submit(&setEffect, sizeof(setEffect));
    CHECK_EQ(pVisual->GetRenderOpacity(), 0.8 * 0.5);
    CHECK(pVisual->HasTransform3D());
    CHECK_EQ(pVisual->GetTransform3D(&matrix), S_OK);
    CHECK(matrix.m[12] == 11.0f && matrix.m[13] == 2.0f && matrix.m[14] == 0.0f);
    MILCMD_VISUAL_SETMODES keepDepth = {MilCmdVisualSetModes, 1, MilVisualModeFlags::TransformMode, 0, 0, 0, 0, 1};
    submit(&keepDepth, sizeof(keepDepth));
    pVisual->UpdateEffectiveModes();       // the pre-compute walk's
    CHECK_EQ(pVisual->GetTransform3D(&matrix), S_OK);
    CHECK_EQ(matrix.m[14], 4.0f);

    // The effect group's transform changes: the visual's follows.
    MILCMD_TRANSLATETRANSFORM3D moved = {MilCmdTranslateTransform3D, 5, 20.0, 0.0, 0.0};
    submit(&moved, sizeof(moved));
    CHECK_EQ(pVisual->GetTransform3D(&matrix), S_OK);
    CHECK_EQ(matrix.m[12], 21.0f);

    // An opacity above 1 counts as 1; the effect group without a transform leaves the 2D transform to the walkers.
    MILCMD_EFFECTGROUP opaque = {MilCmdEffectGroup, 4, 3.0, 0, 0};
    submit(&opaque, sizeof(opaque));
    CHECK_EQ(pVisual->GetRenderOpacity(), 0.8);
    CHECK(!pVisual->HasTransform3D());

    // A 3D transform as the effect itself.
    MILCMD_VISUAL_SETEFFECT setEffect3D = {MilCmdVisualSetEffect, 1, 5};
    submit(&setEffect3D, sizeof(setEffect3D));
    CHECK_EQ(pVisual->GetRenderOpacity(), 0.8);
    CHECK_EQ(pVisual->GetTransform3D(&matrix), S_OK);
    CHECK_EQ(matrix.m[12], 21.0f);

    // A perspective whose w is not 1 at z = 0 (Start's, D2g: depth 1000, about (6, 6)) is kept whole; pushed on the
    // walkers' stack it is divided by w at the plane's origin, which Windows 7's 2D readers then take as it is.
    Batch perspective;
    perspective.Create(6, TYPE_MATRIXTRANSFORM3D);
    MILCMD_MATRIXTRANSFORM3D depth = {MilCmdMatrixTransform3D, 6, {}};
    depth.matrix.m[0][0] = 1000.0f;
    depth.matrix.m[1][1] = 1000.0f;
    depth.matrix.m[2][3] = -1.0f;
    depth.matrix.m[3][0] = 5994.0f;
    depth.matrix.m[3][1] = 5994.0f;
    depth.matrix.m[3][3] = 999.0f;
    perspective.Add(&depth, sizeof(depth));
    MILCMD_VISUAL_SETEFFECT setPerspective = {MilCmdVisualSetEffect, 1, 6};
    perspective.Add(&setPerspective, sizeof(setPerspective));
    CHECK_EQ(perspective.Submit(server), S_OK);
    CHECK_EQ(pVisual->GetTransform3D(&matrix), S_OK);
    CHECK_EQ(matrix.m[15], 999.0f);
    CHECK_EQ(matrix.m[11], -1.0f);
    CBaseMatrixStack stack;
    CHECK_EQ(stack.PushProjective(&matrix), S_OK);
    const CBaseMatrix *pTop = stack.GetTopByReference();
    CHECK(pTop != nullptr);
    if (pTop)
    {
        CHECK(fabsf(pTop->m[0] - 1000.0f / 999.0f) < 1e-5f);
        CHECK(fabsf(pTop->m[5] - 1000.0f / 999.0f) < 1e-5f);
        CHECK(fabsf(pTop->m[12] - 7.0f) < 1e-4f);      // 6 and the 2D transform's (1, 2)
        CHECK(fabsf(pTop->m[13] - 8.0f) < 1e-4f);
        CHECK_EQ(pTop->m[15], 1.0f);
        CHECK(!Matrix3D::IsProjective(*pTop));
    }
    stack.Pop();

    MILCMD_VISUAL_SETEFFECT clear = {MilCmdVisualSetEffect, 1, 0};
    submit(&clear, sizeof(clear));
    CHECK(!pVisual->HasTransform3D());
    CHECK(pVisual->m_pTransform == p2D);
}

// PORT10: OpenDWM's 4x4 transforms (Matrix3D, docs/dcomp-plan.md D4). A rotation about y under a perspective makes w vary
// over the plane: its bounds are the projected corners', those of a plane reaching behind the eye are cut at w = 0, and
// a matrix stack's offsets under such a top move w as a product with it does. A rotation by 180 degrees about y faces
// away (10240's CMILMatrix::IsFacingUser).
TEST(Command_Matrix3D)
{
    // A perspective of depth 100 (w = 1 - z / 100) after a rotation by angle about y.
    auto rotatedInPerspective = [](float angle, CBaseMatrix *pMatrix) {
        CBaseMatrix rotation;
        rotation.SetToIdentity();
        rotation.m[0] = cosf(angle);
        rotation.m[2] = -sinf(angle);
        rotation.m[8] = sinf(angle);
        rotation.m[10] = cosf(angle);
        CBaseMatrix perspective;
        perspective.SetToIdentity();
        perspective.m[11] = -1.0f / 100.0f;
        pMatrix->SetToMultiplyResult(rotation, perspective);
    };
    CMILMatrix matrix;
    rotatedInPerspective(0.5f, &matrix);
    CHECK(Matrix3D::IsProjective(matrix));
    CHECK(!Matrix3D::KeepsPlane(matrix));
    CHECK(Matrix3D::IsFacingUser(matrix));

    // The bounds are those of the projected corners.
    CMilRectF rc(0.0f, -10.0f, 20.0f, 10.0f), rcOut;
    Matrix3D::TransformBounds(matrix, rc, &rcOut);
    MilPoint2F rgCorners[4];
    CHECK(Matrix3D::TransformRectToQuad(matrix, rc, rgCorners));
    float rRight = rgCorners[1].X > rgCorners[2].X ? rgCorners[1].X : rgCorners[2].X;
    float rBottom = rgCorners[2].Y > rgCorners[3].Y ? rgCorners[2].Y : rgCorners[3].Y;
    CHECK(fabsf(rcOut.left - 0.0f) < 1e-5f && fabsf(rcOut.right - rRight) < 1e-4f);
    CHECK(fabsf(rcOut.bottom - rBottom) < 1e-4f);
    CHECK(rgCorners[1].Y > -10.0f);      // the far edge (z = -20 sin 0.5, w above 1) is shorter

    // A plane reaching behind the eye (w = 1 + x sin 0.5 / 100 is 0 at x = -209): cut at w = 0, its front part bounded but
    // huge.
    CMilRectF rcWide(-1000.0f, -10.0f, 20.0f, 10.0f);
    Matrix3D::TransformBounds(matrix, rcWide, &rcOut);
    CHECK(!rcOut.IsEmpty() && rcOut.left < -1e4f);
    CHECK(!Matrix3D::TransformRectToQuad(matrix, rcWide, rgCorners));

    // A matrix stack's offset under it moves w as the product does.
    CBaseMatrixStack stack;
    CHECK_EQ(stack.Push(&matrix, false), S_OK);
    CHECK_EQ(stack.PushOffset(5.0f, 0.0f), S_OK);
    CBaseMatrix offset, product;
    Matrix3D::SetToTranslation(&offset, 5.0f, 0.0f, 0.0f);
    product.SetToMultiplyResult(offset, matrix);
    const CBaseMatrix *pTop = stack.GetTopByReference();
    CHECK(pTop && memcmp(pTop->m, product.m, sizeof(product.m)) == 0);
    stack.Pop();
    stack.Pop();

    // Turned half way round, the plane shows its back.
    rotatedInPerspective(3.14159265f, &matrix);
    CHECK(!Matrix3D::IsFacingUser(matrix));
}

// PORT10: OpenDWM's shared section and primitive group (docs/dcomp-plan.md D2d; 10240's CSharedSection and
// CPrimitiveGroup). The group copies its buffer from the section's view; a buffer that is not there or does not fit
// leaves it without content and fails nothing, as in 10240; the commands' own checks fail at their lines.
TEST(Command_PrimitiveGroup)
{
    Server server;
    if (!server.fReady)
        return;
    PrimitiveBufferBuilder buffer;
    buffer.State(1);
    const float red[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    buffer.Primitive(0.0f, 0.0f, 10.0f, 10.0f, PrimitiveBufferBuilder::c_identity, red);
    buffer.Primitive(20.0f, 0.0f, 30.0f, 10.0f, PrimitiveBufferBuilder::c_identity, red);
    buffer.State(0, PrimitiveBuffer::c_stateClip);
    buffer.Primitive(0.0f, 0.0f, 5.0f, 5.0f, PrimitiveBufferBuilder::c_identity);
    UINT cb = 0;
    HANDLE hSection = buffer.WriteSection(4096, 128, &cb);
    CHECK(hSection != nullptr);
    CHECK_EQ(cb, 60u + 2 * 144 + 2 * 148 + 48);

    Batch batch;
    batch.Create(1, TYPE_SHAREDSECTION);
    batch.Create(2, TYPE_PRIMITIVEGROUP);
    batch.Create(3, TYPE_VISUAL);
    batch.Create(4, TYPE_SHAREDSECTION);
    MILCMD_SHAREDSECTION section = {MilCmdSharedSection, 1, reinterpret_cast<UINT64>(hSection), 4096};
    batch.Add(&section, sizeof(section));
    MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES add = {MilCmdPrimitiveGroupAddPrimitives, 2, 1, cb, 128};
    batch.Add(&add, sizeof(add));
    MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT bounds = {MilCmdPrimitiveGroupSetBoundsRect, 2, 0.0f, 0.0f, 30.0f, 10.0f};
    batch.Add(&bounds, sizeof(bounds));
    MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, 3, 2};
    batch.Add(&setContent, sizeof(setContent));
    CHECK_EQ(batch.Submit(server), S_OK);
    CloseHandle(hSection);      // the sender's; the view keeps the section

    CMilSharedSectionDuce *pSection =
        static_cast<CMilSharedSectionDuce *>(server.Table()->GetResource(1, TYPE_SHAREDSECTION));
    CMilPrimitiveGroupDuce *pGroup =
        static_cast<CMilPrimitiveGroupDuce *>(server.Table()->GetResource(2, TYPE_PRIMITIVEGROUP));
    CMilVisual *pVisual = static_cast<CMilVisual *>(server.Table()->GetResource(3, TYPE_VISUAL));
    CHECK(pSection && pGroup && pVisual);
    if (!pSection || !pGroup || !pVisual)
        return;
    CHECK(pSection->m_pbView != nullptr);
    CHECK_EQ(pSection->m_cbView, 4096u);
    CHECK(pSection->Resolve(4000, 96) != nullptr);
    CHECK(pSection->Resolve(4000, 97) == nullptr);
    CHECK_EQ(pGroup->m_cStates, 2u);
    CHECK_EQ(pGroup->m_cbPrimitives, 2u * 148 + 48);
    CHECK(pVisual->m_pContent == pGroup);
    CMilRectF rcBounds;
    CHECK_EQ(pVisual->GetContentBounds(nullptr, &rcBounds, nullptr), S_OK);
    CHECK_EQ(rcBounds.right, 30.0f);
    CHECK_EQ(rcBounds.bottom, 10.0f);

    auto submit = [&](const void *pv, UINT cbCommand, const void *pvData = nullptr, UINT cbData = 0) {
        Batch one;
        one.AddWithData(pv, cbCommand, pvData, cbData);
        return one.Submit(server);
    };

    // Bounds that are not well ordered are ignored; dirty rectangles fail nothing.
    MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT inverted = {MilCmdPrimitiveGroupSetBoundsRect, 2, 5.0f, 0.0f, 1.0f, 10.0f};
    CHECK_EQ(submit(&inverted, sizeof(inverted)), S_OK);
    CHECK_EQ(pGroup->GetBounds().right, 30.0f);
    MILCMD_PRIMITIVEGROUP_SETDIRTYRECT dirty = {MilCmdPrimitiveGroupSetDirtyRect, 2, 1};
    float rgDirty[4] = {0.0f, 0.0f, 5.0f, 5.0f};
    CHECK_EQ(submit(&dirty, sizeof(dirty), rgDirty, sizeof(rgDirty)), S_OK);
    MILCMD_PRIMITIVEGROUP_SETDIRTYRECT dirtyShort = {MilCmdPrimitiveGroupSetDirtyRect, 2, 3};
    CHECK_EQ(submit(&dirtyShort, sizeof(dirtyShort), rgDirty, sizeof(rgDirty)), S_OK);

    // A buffer whose parts do not fit its allocation, or past the view, or in a section without a view: no content.
    MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES cut = {MilCmdPrimitiveGroupAddPrimitives, 2, 1, cb - 4, 128};
    CHECK_EQ(submit(&cut, sizeof(cut)), S_OK);
    CHECK_EQ(pGroup->m_cStates, 0u);
    CHECK_EQ(submit(&add, sizeof(add)), S_OK);
    CHECK_EQ(pGroup->m_cStates, 2u);
    MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES past = {MilCmdPrimitiveGroupAddPrimitives, 2, 1, cb, 4096 - 100};
    CHECK_EQ(submit(&past, sizeof(past)), S_OK);
    CHECK_EQ(pGroup->m_cStates, 0u);
    MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES noView = {MilCmdPrimitiveGroupAddPrimitives, 2, 4, cb, 128};
    CHECK_EQ(submit(&noView, sizeof(noView)), S_OK);
    CHECK_EQ(pGroup->m_cStates, 0u);

    // The command's own checks: a section, and room for the header.
    MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES noSection = {MilCmdPrimitiveGroupAddPrimitives, 2, 0, cb, 128};
    CHECK_EQ(submit(&noSection, sizeof(noSection)), UCEERR_MALFORMEDPACKET);
    MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES tooSmall = {MilCmdPrimitiveGroupAddPrimitives, 2, 1, 59, 128};
    CHECK_EQ(submit(&tooSmall, sizeof(tooSmall)), UCEERR_MALFORMEDPACKET);
    MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES wrongType = {MilCmdPrimitiveGroupAddPrimitives, 2, 3, cb, 128};
    CHECK_EQ(submit(&wrongType, sizeof(wrongType)), UCEERR_MALFORMEDPACKET);

    // Render data again, then none.
    Batch renderData;
    renderData.Create(5, TYPE_RENDERDATA);
    MILCMD_VISUAL_HANDLE setRenderData = {MilCmdVisualSetContent, 3, 5};
    renderData.Add(&setRenderData, sizeof(setRenderData));
    CHECK_EQ(renderData.Submit(server), S_OK);
    CHECK(pVisual->m_pContent == server.Table()->GetResource(5, TYPE_RENDERDATA));
    MILCMD_VISUAL_HANDLE clear = {MilCmdVisualSetContent, 3, 0};
    CHECK_EQ(submit(&clear, sizeof(clear)), S_OK);
    CHECK(pVisual->m_pContent == nullptr);
}

// PORT10: OpenDWM's visual modes (VISUAL_SETMODES, VISUAL_SETMODESTODEFAULT; docs/dcomp-plan.md D4). Interpolation and
// composite mode become Windows 7's render options (flags 0x10 and 0x20, bits 9-11 and 12-15; destination invert and
// min blend OpenDWM's compositing modes with 10240's blend states); the opacity, backface, transform and border modes (D7c-edges) are the
// visual's own, and in force for it and the children that set none (UpdateEffectiveModes, the pre-compute walk's); a
// border mode of 0xFFFFFFFF is the parent's. Defaults: linear, source over, layer opacity, hard borders, the backface
// visibility visible again if it was set, the transform mode kept.
TEST(Command_VisualModes)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_VISUAL);
    batch.Create(2, TYPE_VISUAL);
    MILCMD_VISUAL_INSERTCHILDAT insert = {MilCmdVisualInsertChildAt, 1, 2, 0};
    batch.Add(&insert, sizeof(insert));
    const UINT flags = MilVisualModeFlags::Interpolation | MilVisualModeFlags::Composite | MilVisualModeFlags::Opacity |
                       MilVisualModeFlags::Backface | MilVisualModeFlags::TransformMode | MilVisualModeFlags::Border;
    MILCMD_VISUAL_SETMODES modes = {MilCmdVisualSetModes, 1, flags, MilBitmapInterpolationMode::NearestNeighbor,
                                    MilVisualCompositeMode::DestinationInvert, MilVisualOpacityMode::Multiply,
                                    MilVisualBackfaceVisibility::Hidden, 1, MilVisualBorderMode::Hard};
    batch.Add(&modes, sizeof(modes));
    CHECK_EQ(batch.Submit(server), S_OK);
    CMilVisual *pParent = static_cast<CMilVisual *>(server.Table()->GetResource(1, TYPE_VISUAL));
    CMilVisual *pChild = static_cast<CMilVisual *>(server.Table()->GetResource(2, TYPE_VISUAL));
    CHECK(pParent && pChild);
    if (!pParent || !pChild)
        return;

    CHECK_EQ(pParent->m_renderOptions & 0x30, 0x30u);
    CHECK_EQ((pParent->m_renderOptions >> 9) & 7, static_cast<DWORD>(MilBitmapInterpolationMode::NearestNeighbor));
    CHECK_EQ((pParent->m_renderOptions >> 12) & 0xF, static_cast<DWORD>(MilCompositingMode::DCompDestinationInvert));
    CHECK_EQ(pChild->m_renderOptions & 0x30, 0u);
    pParent->UpdateEffectiveModes();
    pChild->UpdateEffectiveModes();
    CHECK_EQ(pChild->m_modes.opacityMode, MilVisualModes::c_inheritMode);
    CHECK_EQ(pChild->m_modes.effectiveOpacityMode, static_cast<BYTE>(MilVisualOpacityMode::Multiply));
    CHECK_EQ(pChild->m_modes.effectiveBackfaceVisibility, static_cast<BYTE>(MilVisualBackfaceVisibility::Hidden));
    CHECK_EQ(pChild->m_modes.effectiveTransformMode, 1);
    CHECK(pParent->HasHardBorders() && pChild->HasHardBorders());
    CHECK_EQ(static_cast<UINT>(pChild->m_borderModes.own), static_cast<UINT>(MilVisualBorderModes::c_inherit));
    {
        // The child soft under its hard parent; then 0xFFFFFFFF with the flag: the parent's again.
        Batch soft;
        MILCMD_VISUAL_SETMODES childSoft = {MilCmdVisualSetModes, 2, MilVisualModeFlags::Border};
        childSoft.borderMode = MilVisualBorderMode::Soft;
        soft.Add(&childSoft, sizeof(childSoft));
        CHECK_EQ(soft.Submit(server), S_OK);
        pChild->UpdateEffectiveModes();
        CHECK(!pChild->HasHardBorders());
        Batch inherit;
        MILCMD_VISUAL_SETMODES childInherit = childSoft;
        childInherit.borderMode = 0xFFFFFFFF;
        inherit.Add(&childInherit, sizeof(childInherit));
        CHECK_EQ(inherit.Submit(server), S_OK);
        pChild->UpdateEffectiveModes();
        CHECK(pChild->HasHardBorders());
    }

    // Min blend: 10240's blend state (CMilVisual::CompositingModeOf).
    Batch minBlend;
    MILCMD_VISUAL_SETMODES blend = {MilCmdVisualSetModes, 1, MilVisualModeFlags::Composite, 0,
                                    MilVisualCompositeMode::MinBlend};
    minBlend.Add(&blend, sizeof(blend));
    CHECK_EQ(minBlend.Submit(server), S_OK);
    CHECK_EQ(pParent->m_renderOptions & 0x30, 0x20u);
    CHECK_EQ((pParent->m_renderOptions >> 12) & 0xF, static_cast<DWORD>(MilCompositingMode::DCompMinBlend));
    CHECK_EQ(pParent->m_modes.opacityMode, MilVisualModes::c_inheritMode);

    // Inherit: the composite flag with mode 5 (the kernel's for DCOMPOSITION_COMPOSITE_MODE_INHERIT) is the parent's.
    Batch inheritComposite;
    MILCMD_VISUAL_SETMODES inherited = {MilCmdVisualSetModes, 1, MilVisualModeFlags::Composite, 0,
                                        MilVisualCompositeMode::Inherit};
    inheritComposite.Add(&inherited, sizeof(inherited));
    CHECK_EQ(inheritComposite.Submit(server), S_OK);
    CHECK_EQ(pParent->m_renderOptions & 0x30, 0u);

    // The defaults.
    Batch defaults;
    MILCMD_VISUAL_SETMODES again = modes;
    defaults.Add(&again, sizeof(again));
    MILCMD_VISUAL_SETMODESTODEFAULT reset = {MilCmdVisualSetModesToDefault, 1};
    defaults.Add(&reset, sizeof(reset));
    CHECK_EQ(defaults.Submit(server), S_OK);
    CHECK_EQ((pParent->m_renderOptions >> 9) & 7, static_cast<DWORD>(MilBitmapInterpolationMode::Linear));
    CHECK_EQ((pParent->m_renderOptions >> 12) & 0xF, static_cast<DWORD>(MilCompositingMode::SourceOver));
    CHECK_EQ(pParent->m_modes.opacityMode, static_cast<BYTE>(MilVisualOpacityMode::Layer));
    CHECK_EQ(pParent->m_modes.backfaceVisibility, static_cast<BYTE>(MilVisualBackfaceVisibility::Visible));
    CHECK_EQ(pParent->m_modes.transformMode, 1);
    CHECK_EQ(static_cast<UINT>(pParent->m_borderModes.own), static_cast<UINT>(MilVisualBorderMode::Hard));
}

// PORT10: a rectangle geometry with corner radii (MILCMD_RECTANGLEGEOMETRY_SETRADII; docs/dcomp-plan.md D4) is one
// closed figure of lines, clockwise from the left side: each rounded corner a polyline on its quarter ellipse, each
// square corner its point. Radii back to 0 give Windows 7's rectangle again.
TEST(Command_RoundedRectangleShape)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_RECTANGLEGEOMETRY);
    MILCMD_RECTANGLEGEOMETRY rectangle = {MilCmdRectangleGeometry, 1, {0.0, 0.0, 100.0, 100.0}};
    batch.Add(&rectangle, sizeof(rectangle));
    MILCMD_RECTANGLEGEOMETRY_SETRADII radii = {MilCmdRectangleGeometrySetRadii, 1,
                                               {40.0f, 40.0f, 0.0f, 0.0f, 0.0f, 0.0f, 20.0f, 40.0f}};
    batch.Add(&radii, sizeof(radii));
    CHECK_EQ(batch.Submit(server), S_OK);
    CMilRectangleGeometryDuce *pGeometry =
        static_cast<CMilRectangleGeometryDuce *>(server.Table()->GetResource(1, TYPE_RECTANGLEGEOMETRY));
    CHECK(pGeometry != nullptr);
    if (!pGeometry)
        return;

    CShapeBase *pShape = nullptr;
    CHECK_EQ(pGeometry->GetShapeData(&pShape), S_OK);
    CHECK(pShape && pShape->GetFigureCount() == 1);
    if (pShape && pShape->GetFigureCount() == 1)
    {
        const IFigureData &figure = pShape->GetFigure(0);
        CHECK(figure.IsClosed());
        CHECK(figure.GetStartPoint().X == 0.0f && figure.GetStartPoint().Y == 40.0f);
        CMilRectF rcBounds;
        CHECK_EQ(pShape->GetTightBounds(rcBounds), S_OK);
        CHECK(rcBounds.left == 0.0f && rcBounds.top == 0.0f && rcBounds.right == 100.0f && rcBounds.bottom == 100.0f);

        // Every point on a side or on its corner's ellipse: top left 40 x 40 about (40, 40), bottom right 20 x 40
        // about (80, 60).
        UINT cSegments = 0;
        bool fLines = true, fOnOutline = true, fSquareCorners = false;
        figure.SetToFirstSegment();
        do
        {
            BYTE type;
            const MilPoint2F *pPoint;
            figure.GetCurrentSegment(type, pPoint);
            ++cSegments;
            fLines = fLines && type == MilCoreSeg::TypeLine;
            float x = pPoint->X, y = pPoint->Y;
            if (x < 40.0f && y < 40.0f)
                fOnOutline = fOnOutline && fabsf((x - 40) * (x - 40) / 1600 + (y - 40) * (y - 40) / 1600 - 1) < 1e-3f;
            else if (x > 80.0f && y > 60.0f)
                fOnOutline = fOnOutline && fabsf((x - 80) * (x - 80) / 400 + (y - 60) * (y - 60) / 1600 - 1) < 1e-3f;
            else
                fOnOutline = fOnOutline && (x == 0.0f || x == 100.0f || y == 0.0f || y == 100.0f);
            fSquareCorners = fSquareCorners || (x == 100.0f && y == 0.0f);
        } while (figure.SetToNextSegment());
        CHECK(fLines);
        CHECK(fOnOutline);
        CHECK(fSquareCorners);
        CHECK(cSegments > 32 && cSegments < 64);
    }

    Batch square;
    MILCMD_RECTANGLEGEOMETRY_SETRADII none = {MilCmdRectangleGeometrySetRadii, 1};
    square.Add(&none, sizeof(none));
    CHECK_EQ(square.Submit(server), S_OK);
    CHECK_EQ(pGeometry->GetShapeData(&pShape), S_OK);
    CHECK(pShape && pShape->IsAxisAlignedRectangle());
}

// PORT10: a primitive group's dirty rectangles (MILCMD_PRIMITIVEGROUP_SETDIRTYRECT; 10240's CPrimitiveGroup::
// ProcessSetDirtyRect, docs/dcomp-plan.md D4): each, out to whole pixels, is redrawn in the visual that shows the group
// (an additional dirty rectangle); a size that is not the count's redraws the visual. New primitives alone redraw nothing.
TEST(Command_PrimitiveGroupDirtyRects)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_VISUAL);
    batch.Create(2, TYPE_PRIMITIVEGROUP);
    MILCMD_VISUAL_HANDLE setContent = {MilCmdVisualSetContent, 1, 2};
    batch.Add(&setContent, sizeof(setContent));
    CHECK_EQ(batch.Submit(server), S_OK);
    CMilVisual *pVisual = static_cast<CMilVisual *>(server.Table()->GetResource(1, TYPE_VISUAL));
    CHECK(pVisual != nullptr);
    if (!pVisual)
        return;
    pVisual->m_dirtyFlags = 0;              // as a frame leaves it

    Batch rects;
    MILCMD_PRIMITIVEGROUP_SETDIRTYRECT dirty = {MilCmdPrimitiveGroupSetDirtyRect, 2, 2};
    const float rgf[8] = {0.5f, 0.5f, 10.2f, 10.8f, 20.0f, 30.0f, 40.0f, 50.0f};
    rects.AddWithData(&dirty, sizeof(dirty), rgf, sizeof(rgf));
    CHECK_EQ(rects.Submit(server), S_OK);
    CHECK(!(pVisual->m_dirtyFlags & MilVisualDirtyFlags::Changed));
    CHECK(pVisual->m_pAdditionalDirtyRects && pVisual->m_pAdditionalDirtyRects->GetCount() == 2);
    if (pVisual->m_pAdditionalDirtyRects && pVisual->m_pAdditionalDirtyRects->GetCount() == 2)
    {
        const MilRectF &rc = (*pVisual->m_pAdditionalDirtyRects)[0];
        CHECK(rc.left == 0.0f && rc.top == 0.0f && rc.right == 11.0f && rc.bottom == 11.0f);
    }

    Batch malformed;
    MILCMD_PRIMITIVEGROUP_SETDIRTYRECT three = {MilCmdPrimitiveGroupSetDirtyRect, 2, 3};
    malformed.AddWithData(&three, sizeof(three), rgf, sizeof(rgf));
    CHECK_EQ(malformed.Submit(server), S_OK);
    CHECK(pVisual->m_dirtyFlags & MilVisualDirtyFlags::Changed);
}

// PORT10: OpenDWM's filter effects (docs/FilterEffects.md; 10240's CFilterEffect and its fourteen effects). Each starts
// at 10240's defaults; its command must match its kind. Inputs: none reads the visual's drawing, an effect's, a handle
// nobody made (the graph cannot be drawn), removed again. The graph's geometry in effect space: a soft blur grows its
// input by three deviations, a hard one does not, an affine transform moves it, a flood is everywhere, the turbulence is
// its rectangle, the arithmetic composite follows its coefficients; what a blur and a transform read of their input;
// a cycle cannot be drawn. Animated properties (10240's SetProperty), a table's updates, and a visual's bounds through
// its effect (the pre-compute walk's GetFilterBounds).
namespace
{
    CMilFilterEffectDuce *Effect(Server &server, UINT h, MIL_RESOURCE_TYPE type)
    {
        return static_cast<CMilFilterEffectDuce *>(server.Table()->GetResource(h, type));
    }

    void SetInput(Batch &batch, HMIL_RESOURCE hEffect, UINT index, HMIL_RESOURCE hInput, UINT flags = 0,
                  RECT rcSource = {})
    {
        MILCMD_FILTEREFFECT_SETINPUTS inputs = {MilCmdFilterEffectSetInputs, hEffect, 0, 1};
        MilFilterEffectInput input = {index, hInput, rcSource, flags};
        batch.AddWithData(&inputs, sizeof(inputs), &input, sizeof(input));
    }

    bool SameRect(const CMilRectF &rc, float left, float top, float right, float bottom)
    {
        return rc.left == left && rc.top == top && rc.right == right && rc.bottom == bottom;
    }
}

TEST(Command_FilterEffects)
{
    Server server;
    if (!server.fReady)
        return;
    const MIL_RESOURCE_TYPE rgTypes[] = {TYPE_GAUSSIANBLUREFFECT, TYPE_SATURATIONEFFECT, TYPE_GAUSSIANBLUREFFECT,
                                         TYPE_LINEARTRANSFEREFFECT, TYPE_AFFINETRANSFORM2DEFFECT, TYPE_FLOODEFFECT,
                                         TYPE_TURBULENCEEFFECT, TYPE_ARITHMETICCOMPOSITEEFFECT, TYPE_TABLETRANSFEREFFECT,
                                         TYPE_COLORMATRIXEFFECT};
    Batch batch;
    for (UINT i = 0; i < ARRAYSIZE(rgTypes); ++i)
        batch.Create(1 + i, rgTypes[i]);
    batch.Create(20, TYPE_VISUAL);
    batch.Create(21, TYPE_COMPOSITIONSURFACEBITMAP);
    CHECK_EQ(batch.Submit(server), S_OK);
    CMilFilterEffectDuce *pBlur = Effect(server, 1, TYPE_GAUSSIANBLUREFFECT);
    CMilFilterEffectDuce *pGrey = Effect(server, 2, TYPE_SATURATIONEFFECT);
    CMilFilterEffectDuce *pHard = Effect(server, 3, TYPE_GAUSSIANBLUREFFECT);
    CMilFilterEffectDuce *pTransfer = Effect(server, 4, TYPE_LINEARTRANSFEREFFECT);
    CMilFilterEffectDuce *pAffine = Effect(server, 5, TYPE_AFFINETRANSFORM2DEFFECT);
    CMilFilterEffectDuce *pFlood = Effect(server, 6, TYPE_FLOODEFFECT);
    CMilFilterEffectDuce *pTurbulence = Effect(server, 7, TYPE_TURBULENCEEFFECT);
    CMilFilterEffectDuce *pArithmetic = Effect(server, 8, TYPE_ARITHMETICCOMPOSITEEFFECT);
    CMilFilterEffectDuce *pTable = Effect(server, 9, TYPE_TABLETRANSFEREFFECT);
    CMilFilterEffectDuce *pMatrix = Effect(server, 10, TYPE_COLORMATRIXEFFECT);
    CMilVisual *pVisual = static_cast<CMilVisual *>(server.Table()->GetResource(20, TYPE_VISUAL));
    CHECK(pBlur && pGrey && pHard && pTransfer && pAffine && pFlood && pTurbulence && pArithmetic && pTable && pMatrix &&
          pVisual);
    if (!pBlur || !pGrey || !pHard || !pTransfer || !pAffine || !pFlood || !pTurbulence || !pArithmetic || !pTable ||
        !pMatrix || !pVisual)
        return;

    // 10240's defaults.
    CHECK_EQ(pBlur->GetParameters().blur.standardDeviation, 3.0f);
    CHECK_EQ(pGrey->GetParameters().saturation.saturation, 0.5f);
    CHECK(pTransfer->GetParameters().linearTransfer.channels[2].intercept == 1.0f &&
          pTransfer->GetParameters().linearTransfer.channels[2].slope == 1.0f);
    CHECK(pAffine->GetParameters().affineTransform.matrix[0] == 1.0f &&
          pAffine->GetParameters().affineTransform.matrix[3] == 1.0f &&
          pAffine->GetParameters().affineTransform.sharpness == 1.0f);
    CHECK_EQ(pFlood->GetParameters().flood.color[3], 1.0f);
    CHECK(pTurbulence->GetParameters().turbulence.baseFrequency[0] == 0.01f &&
          pTurbulence->GetParameters().turbulence.octaves == 1u);
    CHECK_EQ(pArithmetic->GetParameters().arithmetic.coefficients[0], 1.0f);
    CHECK(pMatrix->GetParameters().colorMatrix.matrix[3][3] == 1.0f && pMatrix->GetParameters().colorMatrix.alphaMode == 1u);
    UINT cEntries = 0;
    const float *pEntries = pTable->GetTable(0, &cEntries);
    CHECK(cEntries == 2u && pEntries[0] == 0.0f && pEntries[1] == 1.0f);
    CHECK_EQ(pFlood->GetInputCount(), 0u);
    CHECK_EQ(pArithmetic->GetInputCount(), 2u);
    CHECK_EQ(pBlur->GetInputCount(), 1u);

    // A command of another kind's fails.
    Batch wrong;
    MILCMD_GAUSSIANBLUREFFECT blurOfGrey = {MilCmdGaussianBlurEffect, 2, 5.0f};
    wrong.Add(&blurOfGrey, sizeof(blurOfGrey));
    CHECK(FAILED(wrong.Submit(server)));

    // Inputs: none is the visual's drawing at 0; the blur reads the saturation, which reads the drawing.
    CHECK(pBlur->GetInput(0).kind == CMilFilterEffectDuce::InputKind::Content);
    CHECK(pBlur->GetInput(1).kind == CMilFilterEffectDuce::InputKind::None);
    Batch inputs;
    SetInput(inputs, 1, 0, 2);
    MILCMD_GAUSSIANBLUREFFECT hard = {MilCmdGaussianBlurEffect, 3, 2.0f, 0, 1};
    inputs.Add(&hard, sizeof(hard));
    MILCMD_AFFINETRANSFORM2DEFFECT scale = {MilCmdAffineTransform2DEffect, 5, {2.0f, 0.0f, 0.0f, 2.0f, 10.0f, 0.0f}};
    inputs.Add(&scale, sizeof(scale));
    MILCMD_TURBULENCEEFFECT turbulence = {MilCmdTurbulenceEffect, 7, {5.0f, 6.0f}, {0.1f, 0.1f}, {20.0f, 30.0f}, 2};
    inputs.Add(&turbulence, sizeof(turbulence));
    SetInput(inputs, 8, 1, 6);      // the arithmetic composite: the drawing (input 0) and a flood
    SetInput(inputs, 4, 0, 21, 0, {10, 20, 50, 40});    // the linear transfer: a surface's part
    CHECK_EQ(inputs.Submit(server), S_OK);
    CHECK(pBlur->GetInput(0).kind == CMilFilterEffectDuce::InputKind::Effect && pBlur->GetInput(0).pEffect == pGrey);
    CHECK(pArithmetic->GetInput(0).kind == CMilFilterEffectDuce::InputKind::None);     // set records only: 0 unset
    CHECK(pArithmetic->GetInput(1).kind == CMilFilterEffectDuce::InputKind::Effect);
    CHECK(pTransfer->GetInput(0).kind == CMilFilterEffectDuce::InputKind::Surface &&
          pTransfer->GetInput(0).rcSource.left == 10 && pTransfer->GetInput(0).rcSource.bottom == 40);

    // Geometry. The content: a 40-pixel square at the origin.
    const CMilRectF rcContent(0.0f, 0.0f, 40.0f, 40.0f);
    CMilRectF rc;
    CHECK(pBlur->GetBounds(rcContent, &rc) && SameRect(rc, -9.0f, -9.0f, 49.0f, 49.0f));
    CHECK(pHard->GetBounds(rcContent, &rc) && SameRect(rc, 0.0f, 0.0f, 40.0f, 40.0f));
    CHECK(pAffine->GetBounds(rcContent, &rc) && SameRect(rc, 10.0f, 0.0f, 90.0f, 80.0f));
    CHECK(pFlood->GetBounds(rcContent, &rc) && rc.IsInfinite());
    CHECK(pTurbulence->GetBounds(rcContent, &rc) && SameRect(rc, 5.0f, 6.0f, 25.0f, 36.0f));
    CHECK(pTransfer->GetBounds(rcContent, &rc) && SameRect(rc, 0.0f, 0.0f, 40.0f, 20.0f));    // the surface's part
    CHECK(pBlur->GetContentNeeded(CMilRectF(0.0f, 0.0f, 10.0f, 10.0f), &rc) && SameRect(rc, -9.0f, -9.0f, 19.0f, 19.0f));
    CHECK(pAffine->GetContentNeeded(CMilRectF(10.0f, 0.0f, 50.0f, 40.0f), &rc) && SameRect(rc, 0.0f, 0.0f, 20.0f, 20.0f));
    CHECK(pFlood->GetContentNeeded(CMilRectF(0.0f, 0.0f, 10.0f, 10.0f), &rc) && rc.IsEmpty());
    CHECK(pBlur->SpreadsPixels() && pAffine->SpreadsPixels() && !pGrey->SpreadsPixels() && !pFlood->SpreadsPixels());
    // The arithmetic composite: C1 alone, the intersection of nothing and the flood; C2 alone, input 0's (nothing);
    // with C3 too, the union (the flood's).
    CHECK(pArithmetic->GetBounds(rcContent, &rc) && rc.IsEmpty());
    Batch coefficients;
    MILCMD_ARITHMETICCOMPOSITEEFFECT arithmetic = {MilCmdArithmeticCompositeEffect, 8, {0.0f, 1.0f, 1.0f, 0.0f}};
    coefficients.Add(&arithmetic, sizeof(arithmetic));
    CHECK_EQ(coefficients.Submit(server), S_OK);
    CHECK(pArithmetic->GetBounds(rcContent, &rc) && rc.IsInfinite());

    // A cycle (the saturation reads the blur, which reads it), and a handle nobody made: no graph.
    Batch cycle;
    SetInput(cycle, 2, 0, 1);
    CHECK_EQ(cycle.Submit(server), S_OK);
    UINT64 cUndrawable = CMilFilterEffectDuce::GetUndrawableCount();
    CHECK(!pBlur->GetBounds(rcContent, &rc));
    CHECK(!pBlur->GetContentNeeded(rcContent, &rc));
    Batch unknown;
    SetInput(unknown, 2, 0, 99);
    CHECK_EQ(unknown.Submit(server), S_OK);
    CHECK(pGrey->GetInput(0).kind == CMilFilterEffectDuce::InputKind::Invalid);
    CHECK(!pGrey->GetBounds(rcContent, &rc));
    Batch removed;
    SetInput(removed, 2, 0, 0, 2);
    CHECK_EQ(removed.Submit(server), S_OK);
    CHECK(pGrey->GetInput(0).kind == CMilFilterEffectDuce::InputKind::Content);
    CHECK(pBlur->GetBounds(rcContent, &rc) && SameRect(rc, -9.0f, -9.0f, 49.0f, 49.0f));
    CHECK_EQ(CMilFilterEffectDuce::GetUndrawableCount(), cUndrawable);      // counted when drawn only

    // Animated properties: the blur's deviation (never below 0), a colour matrix element, a table entry; others fail.
    CHECK_EQ(pBlur->SetProperty(0, -2.0f), S_OK);
    CHECK_EQ(pBlur->GetParameters().blur.standardDeviation, 0.0f);
    CHECK_EQ(pMatrix->SetProperty(3 + 4 * 1 + 2, 0.5f), S_OK);
    CHECK_EQ(pMatrix->GetParameters().colorMatrix.matrix[1][2], 0.5f);
    CHECK_EQ(pTransfer->SetProperty(4, 0.25f), S_OK);       // the green slope
    CHECK_EQ(pTransfer->GetParameters().linearTransfer.channels[1].slope, 0.25f);
    CHECK(FAILED(pTransfer->SetProperty(2, 1.0f)));         // a disable flag is no float
    CHECK(FAILED(pFlood->SetProperty(0, 1.0f)));

    // A table: replaced, appended to, an entry animated; a fifth channel is malformed.
    Batch tables;
    MILCMD_TABLETRANSFEREFFECT_UPDATETABLE update = {MilCmdTableTransferEffectUpdateTable, 9, FALSE, 1};
    const float rgTable[3] = {0.25f, 0.5f, 1.0f};
    tables.AddWithData(&update, sizeof(update), rgTable, 2 * sizeof(float));
    update.fAppend = TRUE;
    tables.AddWithData(&update, sizeof(update), rgTable + 2, sizeof(float));
    CHECK_EQ(tables.Submit(server), S_OK);
    pEntries = pTable->GetTable(1, &cEntries);
    CHECK(cEntries == 3u && pEntries[0] == 0.25f && pEntries[2] == 1.0f);
    CHECK_EQ(pTable->SetProperty(0xF | (1 << 4) | (1 << 6), 0.75f), S_OK);
    CHECK_EQ(pTable->GetTable(1, &cEntries)[1], 0.75f);
    CHECK(FAILED(pTable->SetProperty(0xF | (1 << 4) | (3 << 6), 0.75f)));
    Batch fifth;
    update.channel = 4;
    fifth.AddWithData(&update, sizeof(update), rgTable, sizeof(float));
    CHECK(FAILED(fifth.Submit(server)));

    // A visual's bounds through its effect, its drawing kept as the graph's input (at the root: effect space is its own).
    Batch effect;
    MILCMD_VISUAL_SETEFFECT setEffect = {MilCmdVisualSetEffect, 20, 5};
    effect.Add(&setEffect, sizeof(setEffect));
    CHECK_EQ(effect.Submit(server), S_OK);
    CHECK(pVisual->GetFilterEffect() == pAffine);
    rc = rcContent;
    pVisual->GetFilterBounds(&rc);
    CHECK(SameRect(rc, 10.0f, 0.0f, 90.0f, 80.0f));
    CHECK(SameRect(pVisual->m_rcFilterInput, 0.0f, 0.0f, 40.0f, 40.0f));

    // A size that is not the count's.
    Batch malformed;
    MILCMD_FILTEREFFECT_SETINPUTS two = {MilCmdFilterEffectSetInputs, 1, 0, 2};
    MilFilterEffectInput input = {0, 2, {}, 0};
    malformed.AddWithData(&two, sizeof(two), &input, sizeof(input));
    CHECK_EQ(malformed.Submit(server), UCEERR_MALFORMEDPACKET);
}

// PORT10: where Windows.UI.Composition's image goes in its visual (10240's CPrimitive::CalculateDestinationRect
// 0x18011684C; docs/dcomp-plan.md D7c): a 40 x 30 source in each stretch, the rectangle cut to the visual and the
// transform from the visual's space to the source's.
TEST(Command_PrimitiveDestinationRect)
{
    struct Case
    {
        float width, height;
        UINT stretch;
        float horizontalRatio, verticalRatio;
        float rc[4];
        float m[6];
        bool fIdentity;
    } rgCases[] = {
        // None: the source's size, centred, then at the corner (the identity).
        {80, 60, MilCompositionStretch::None, 0.5f, 0.5f, {20, 15, 60, 45}, {1, 0, 0, 1, -20, -15}, false},
        {80, 60, MilCompositionStretch::None, 0.0f, 0.0f, {0, 0, 40, 30}, {1, 0, 0, 1, 0, 0}, true},
        // Fill: the visual; the same size, the identity.
        {80, 60, MilCompositionStretch::Fill, 0.5f, 0.5f, {0, 0, 80, 60}, {0.5f, 0, 0, 0.5f, 0, 0}, false},
        {40, 30, MilCompositionStretch::Fill, 0.5f, 0.5f, {0, 0, 40, 30}, {1, 0, 0, 1, 0, 0}, true},
        // Uniform: as wide as the visual, centred down; as high, centred across.
        {80, 80, MilCompositionStretch::Uniform, 0.5f, 0.5f, {0, 10, 80, 70}, {0.5f, 0, 0, 0.5f, 0, -5}, false},
        {100, 60, MilCompositionStretch::Uniform, 0.5f, 0.5f, {10, 0, 90, 60}, {0.5f, 0, 0, 0.5f, -5, 0}, false},
        // UniformToFill: as high as the visual, its left or its right part; as wide, its middle.
        {40, 60, MilCompositionStretch::UniformToFill, 0.0f, 0.5f, {0, 0, 40, 60}, {0.5f, 0, 0, 0.5f, 0, 0}, false},
        {40, 60, MilCompositionStretch::UniformToFill, 1.0f, 0.5f, {0, 0, 40, 60}, {0.5f, 0, 0, 0.5f, 20, 0}, false},
        {80, 40, MilCompositionStretch::UniformToFill, 0.5f, 0.5f, {0, 0, 80, 40}, {0.5f, 0, 0, 0.5f, 0, 5}, false},
    };
    for (const Case &c : rgCases)
    {
        CMilRectF rc;
        float m[6];
        bool fIdentity = !c.fIdentity;
        CMilPrimitiveDuce::CalculateDestinationRect(40.0f, 30.0f, c.width, c.height, c.stretch, c.horizontalRatio,
                                                    c.verticalRatio, &rc, m, &fIdentity);
        CHECK(rc.left == c.rc[0] && rc.top == c.rc[1] && rc.right == c.rc[2] && rc.bottom == c.rc[3]);
        bool fMatrix = true;
        for (UINT i = 0; i < 6; ++i)
            fMatrix = fMatrix && fabsf(m[i] - c.m[i]) < 1e-5f;
        CHECK(fMatrix);
        CHECK_EQ(fIdentity, c.fIdentity);
        if (!fMatrix || rc.left != c.rc[0] || rc.top != c.rc[1] || rc.right != c.rc[2] || rc.bottom != c.rc[3])
            printf("    stretch %u %gx%g: (%g, %g)-(%g, %g), {%g %g %g %g %g %g}\n", c.stretch, c.width, c.height,
                   rc.left, rc.top, rc.right, rc.bottom, m[0], m[1], m[2], m[3], m[4], m[5]);
    }
    // A stretch Windows.UI.Composition does not have: nowhere.
    CMilRectF rc;
    float m[6];
    bool fIdentity;
    CMilPrimitiveDuce::CalculateDestinationRect(40.0f, 30.0f, 80.0f, 60.0f, 7, 0.5f, 0.5f, &rc, m, &fIdentity);
    CHECK(rc.left == 0.0f && rc.top == 0.0f && rc.right == 0.0f && rc.bottom == 0.0f);
}
