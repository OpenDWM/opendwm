// PORT10: the DirectComposition decoder on the D0 tapes (docs/dcomp-plan.md D2b): the genuine 10240 DWM's frame
// stream (shared/tapes10/d*.tape, recorded by tools/win10/tape10/), decoded into a same-thread composition as KernelFrame
// decodes it into the desktop's. D2's exit asks for 0 unknown commands, 0 sizes the rows do not allow, and 0 failed
// checks; until D2 ends, the test pins what the steps so far decode and prints the rest.

#include "Test.h"
#include "ServerHarness.h"
#include "CMilCompositionBrushDuce.h"
#include "CMilFilterEffectDuce.h"
#include "CMilProxyGeometryDuce.h"
#include "CMilRectangleGeometryDuce.h"
#include "CMilScaleTransform3DDuce.h"
#include "CMilVisual.h"
#include "CMilTransformGroupDuce.h"
#include "CMilPrimitiveGroupDuce.h"
#include "CMilPrimitiveColorDuce.h"
#include "CMilPrimitiveDuce.h"
#include "CMilHwndBitmapDuce.h"
#include "CMilInteractionDuce.h"
#include "CMilSharedSectionDuce.h"
#include "CSlaveHWndRenderTarget.h"
#include "PrimitiveBufferBuilder.h"
#include "platform/DCompDecoder.h"
#include "platform/DCompDump.h"
#include "platform/DCompStream.h"
#include "platform/DCompTargets.h"
#include "platform/Platform.h"
#include "CWindowNode.h"
#include "CMilPathGeometryDuce.h"
#include "CMilSlaveRenderData.h"
#include "CShapeBase.h"
#include "FakeCoreMessaging.h"
#include "FakeWin7Imports.h"
#include "CMilAnimationDuce.h"
#include "CMilExpressionValue.h"
#include "CMilPropertyBagDuce.h"
#include "platform/AppMessages.h"
#include "SharedVisuals.h"

#include "../../tools/win10/tape10/tape10.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

using namespace TestServer;

namespace
{
struct TapeTotals
{
    UINT64 headers, commands;
};

// The tape's DirectComposition headers (record type 6), in order: channels opened and closed, and each application
// batch's commands, to the decoder. False when the file cannot be read. The handles the recorded DWM got from the kernel
// (DCompStream::Format::rgOwned: shared sections, surfaces, input sinks) mean nothing in this process: they reach the
// decoder as 0, so a shared section has no view and its primitive groups no content.
bool DecodeTape(const char *pszPath, CComposition *pComposition, const DCompStream::Format &format, TapeTotals *pTotals)
{
    HANDLE hFile = CreateFileA(pszPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
        return false;
    DWORD cbFile = GetFileSize(hFile, nullptr);
    BYTE *pb = static_cast<BYTE *>(VirtualAlloc(nullptr, cbFile, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    DWORD cbRead = 0;
    bool fRead = pb && ReadFile(hFile, pb, cbFile, &cbRead, nullptr) && cbRead == cbFile;
    CloseHandle(hFile);
    if (!fRead || cbFile < sizeof(Tape10Header) ||
        reinterpret_cast<const Tape10Header *>(pb)->magic != TAPE10_MAGIC)
    {
        if (pb)
            VirtualFree(pb, 0, MEM_RELEASE);
        return false;
    }

    for (DWORD ib = sizeof(Tape10Header); ib + sizeof(Tape10Record) <= cbFile;)
    {
        const Tape10Record *pRecord = reinterpret_cast<const Tape10Record *>(pb + ib);
        if (pRecord->cbRecord < sizeof(Tape10Record) || pRecord->cbRecord > cbFile - ib)
            break;
        if (pRecord->type == Tape10DCompHeader)
        {
            const BYTE *p = pb + ib + sizeof(Tape10Record);
            const BYTE *pEnd = pb + ib + pRecord->cbRecord;
            const Tape10DCompBatch *pBatch = reinterpret_cast<const Tape10DCompBatch *>(p);
            UINT type, channel;
            memcpy(&type, pBatch->header + format.ibType, sizeof(type));
            memcpy(&channel, pBatch->header + format.ibChannel, sizeof(channel));
            ++pTotals->headers;
            if (type == format.typeOpened)
                DCompDecoder::OpenChannel(pComposition, channel);
            else if (type == format.typeClosed)
                DCompDecoder::CloseChannel(pComposition, channel);
            p += sizeof(Tape10DCompBatch);
            for (UINT iBlock = 0; iBlock < pBatch->cBlocks && p + 4 <= pEnd; ++iBlock)
            {
                UINT cbBlock;
                memcpy(&cbBlock, p, sizeof(cbBlock));
                const BYTE *pBlock = p + 4;
                p += 4 + ((cbBlock + 3) & ~3u);
                if (type != format.typeApplication || p > pEnd)
                    continue;
                for (UINT ibItem = 0; ibItem + 8 <= cbBlock;)
                {
                    UINT cbItem;
                    memcpy(&cbItem, pBlock + ibItem, sizeof(cbItem));
                    if (cbItem < 8 || (cbItem & 3) || cbItem > cbBlock - ibItem)
                        break;
                    ++pTotals->commands;
                    BYTE rgbItem[256];
                    const BYTE *pItem = pBlock + ibItem;
                    UINT opcode;
                    memcpy(&opcode, pItem + 4, sizeof(opcode));
                    for (const DCompStream::OwnedHandle &owned : format.rgOwned)
                    {
                        if (owned.opcode && opcode == owned.opcode && cbItem == owned.cbItem && cbItem <= sizeof(rgbItem))
                        {
                            memcpy(rgbItem, pItem, cbItem);
                            memset(rgbItem + owned.ibHandle, 0, sizeof(UINT64));
                            pItem = rgbItem;
                        }
                    }
                    DCompDecoder::Decode(pComposition, format, channel, pItem + 4, cbItem - 4);
                    ibItem += cbItem;
                }
            }
        }
        ib += pRecord->cbRecord;
    }
    VirtualFree(pb, 0, MEM_RELEASE);
    return true;
}

void PrintByOpcode(const char *pszWhat, UINT64 (*pfnCount)(UINT), bool fLine)
{
    bool fAny = false;
    for (UINT op = 0; op <= 704; ++op)
    {
        UINT64 c = pfnCount(op);
        if (!c)
            continue;
        if (!fAny)
            printf("    %s:", pszWhat);
        fAny = true;
        if (fLine)
            printf(" 0x%X x%llu (line %u)", op, c, DCompDecoder::LastFailedLine(op));
        else
            printf(" 0x%X x%llu", op, c);
    }
    if (fAny)
        printf("\n");
}
}

// Each D0 tape decodes with every command known and of a size its row allows, and every decoded command passes the
// dispatcher's checks; the unsupported commands are printed by opcode.
TEST(Platform_10240_DCompDecodeTapes)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(10240);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;

    char szPattern[MAX_PATH];
    sprintf_s(szPattern, "%s\\d*.tape", DWMCORE_TAPES_DIR);
    WIN32_FIND_DATAA find;
    HANDLE hFind = FindFirstFileA(szPattern, &find);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        printf("    no tapes in %s: skipped\n", DWMCORE_TAPES_DIR);
        return;
    }
    UINT cTapes = 0;
    do
    {
        if (strstr(find.cFileName, ".w7."))
            continue;               // the port tapes the message translator made
        char szPath[MAX_PATH];
        sprintf_s(szPath, "%s\\%s", DWMCORE_TAPES_DIR, find.cFileName);

        DCompDecoder::Reset();
        TapeTotals totals = {};
        {
            Server server;
            if (!server.fReady)
                break;
            bool fRead = DecodeTape(szPath, server.pComposition, *pFormat, &totals);
            CHECK(fRead);
            const DCompDecoder::Counts &counts = DCompDecoder::GetCounts();
            printf("    %s: %llu headers, %llu commands: %llu decoded (%llu failed), %llu ignored, %llu unsupported, "
                   "%llu on resources not created, %llu unknown, %llu of a wrong size, %llu partly kept; channels %llu "
                   "opened, %llu closed\n",
                   find.cFileName, totals.headers, counts.commands, counts.decoded, counts.failed, counts.ignored,
                   counts.unsupported, counts.uncreated, counts.unknown, counts.badSize, counts.partial, counts.opened,
                   counts.closed);
            PrintByOpcode("failed", DCompDecoder::FailedCount, true);
            PrintByOpcode("unsupported", DCompDecoder::UnsupportedCount, false);
            PrintByOpcode("unknown", DCompDecoder::UnknownCount, false);
            CHECK_EQ(counts.commands, totals.commands);
            CHECK(counts.commands > 0);
            CHECK_EQ(counts.unknown, 0ull);
            CHECK_EQ(counts.badSize, 0ull);
            CHECK_EQ(counts.partial, 0ull);
            CHECK_EQ(counts.failed, 0ull);
            DCompDecoder::Reset();      // the channels leave the composition before it goes
        }
        ++cTapes;
    } while (FindNextFileA(hFind, &find));
    FindClose(hFind);
    CHECK(cTapes > 0);
}

// 19041 DComp tapes (shared/tapes19041/d*.tape): every command is known and of a size its row allows.
TEST(Platform_19041_DCompDecodeTapes)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(19041);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;

    char szPattern[MAX_PATH];
    sprintf_s(szPattern, "%s\\d*.tape", DWMCORE_TAPES19041_DIR);
    WIN32_FIND_DATAA find;
    HANDLE hFind = FindFirstFileA(szPattern, &find);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        printf("    no 19041 tapes in %s: skipped\n", DWMCORE_TAPES19041_DIR);
        return;
    }
    UINT cTapes = 0;
    do
    {
        if (strstr(find.cFileName, ".w7."))
            continue;
        char szPath[MAX_PATH];
        sprintf_s(szPath, "%s\\%s", DWMCORE_TAPES19041_DIR, find.cFileName);

        DCompDecoder::Reset();
        TapeTotals totals = {};
        {
            Server server;
            if (!server.fReady)
                break;
            bool fRead = DecodeTape(szPath, server.pComposition, *pFormat, &totals);
            CHECK(fRead);
            const DCompDecoder::Counts &counts = DCompDecoder::GetCounts();
            printf("    19041 %s: %llu headers, %llu commands: %llu decoded (%llu failed), %llu ignored, %llu unsupported, "
                   "%llu on resources not created, %llu unknown, %llu of a wrong size, %llu partly kept; channels %llu "
                   "opened, %llu closed\n",
                   find.cFileName, totals.headers, counts.commands, counts.decoded, counts.failed, counts.ignored,
                   counts.unsupported, counts.uncreated, counts.unknown, counts.badSize, counts.partial, counts.opened,
                   counts.closed);
            PrintByOpcode("failed", DCompDecoder::FailedCount, true);
            PrintByOpcode("unsupported", DCompDecoder::UnsupportedCount, false);
            PrintByOpcode("unknown", DCompDecoder::UnknownCount, false);
            CHECK_EQ(counts.commands, totals.commands);
            CHECK(counts.commands > 0);
            CHECK_EQ(counts.unknown, 0ull);
            CHECK_EQ(counts.badSize, 0ull);
            DCompDecoder::Reset();
        }
        ++cTapes;
    } while (FindNextFileA(hFind, &find));
    FindClose(hFind);
    CHECK(cTapes > 0);
}

namespace
{
// A command of 10240's stream, as the decoder takes it (opcode first, no size DWORD).
struct KernelCommand
{
    UINT rgdw[64];      // the largest command the kernel emits is 184 bytes (COMPONENTTRANSFORM3D)
    UINT cb;

    KernelCommand(UINT opcode, UINT cbCommand) : cb(cbCommand)
    {
        CHECK(cbCommand <= sizeof(rgdw));
        memset(rgdw, 0, sizeof(rgdw));
        rgdw[0] = opcode;
    }
    template <typename T>
    KernelCommand &Set(UINT ib, T value)
    {
        CHECK(ib + sizeof(value) <= sizeof(rgdw));
        if (ib + sizeof(value) <= sizeof(rgdw))
            memcpy(reinterpret_cast<BYTE *>(rgdw) + ib, &value, sizeof(value));
        return *this;
    }
    KernelCommand &U(UINT ib, UINT value) { return Set(ib, value); }
    KernelCommand &F(UINT ib, float value) { return Set(ib, value); }
    KernelCommand &D(UINT ib, double value) { return Set(ib, value); }
    KernelCommand &Q(UINT ib, UINT64 value) { return Set(ib, value); }
};

DCompDecoder::Result Send(CComposition *pComposition, const DCompStream::Format &format, UINT channel,
                          const KernelCommand &cmd)
{
    return DCompDecoder::Decode(pComposition, format, channel, reinterpret_cast<const BYTE *>(cmd.rgdw), cmd.cb);
}

CMilSlaveResource *Resource(CComposition *pComposition, UINT channel, UINT h, MIL_RESOURCE_TYPE type)
{
    IMilServerChannel *pChannel = nullptr;
    if (FAILED(pComposition->GetAttachedChannel(DCompDecoder::c_firstChannelId + channel, &pChannel)))
        return nullptr;
    CMilSlaveResource *pResource = pChannel->GetChannelTable()->GetResource(h, type);
    pChannel->GetBatchDevice()->Release();
    return pResource;
}
}

// Each build's rows are in strictly increasing opcode order, as FindOp's binary search needs, and each resource type has
// one row.
TEST(Platform_DCompRowsInOrder)
{
    const DWORD rgBuilds[] = {10240, 19041};
    for (DWORD build : rgBuilds)
    {
        const DCompStream::Format *pFormat = DCompStream::ForBuild(build);
        CHECK(pFormat != nullptr);
        if (!pFormat)
            continue;
        for (UINT i = 1; i < pFormat->cOps; ++i)
        {
            if (!((pFormat->pOps + i - 1)->opcode < (pFormat->pOps + i)->opcode))
                printf("    build %lu row %u: opcode 0x%X after 0x%X\n", build, i, (pFormat->pOps + i)->opcode,
                       (pFormat->pOps + i - 1)->opcode);
            CHECK((pFormat->pOps + i - 1)->opcode < (pFormat->pOps + i)->opcode);
        }
        for (UINT i = 0; i < pFormat->cTypes; ++i)
        {
            for (UINT j = i + 1; j < pFormat->cTypes; ++j)
                CHECK((pFormat->pTypes + i)->type != (pFormat->pTypes + j)->type);
        }
    }
}

// 19041 decoder actions: float->double visuals/transforms, byte options, visible toggle, per-property setters,
// rectangle insets + radii, transform group Set/AppendChildren with 4B trailing pad, compiled effect event signaling,
// and 8-byte CHANNEL_DELETERESOURCE.
TEST(Platform_19041_DCompDecoderGraph)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(19041);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;
    DCompDecoder::Reset();
    {
        Server server;
        if (!server.fReady)
            return;
        CComposition *pComposition = server.pComposition;
        const DCompStream::Format &format = *pFormat;

        DCompDecoder::OpenChannel(pComposition, 3);
        // Create CVisual (195), CTranslateTransform (189), CScaleTransform (152), CTransformGroup (188),
        // CRectangleGeometry (138), CComponentTransform3D (28), CEffectGroup (56).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 1).U(8, 195)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 2).U(8, 189)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 3).U(8, 152)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 4).U(8, 188)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 5).U(8, 138)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 6).U(8, 28)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 7).U(8, 56)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 8).U(8, 138)), DCompDecoder::Decoded);

        // VISUAL_SETOFFSET (0x1A5, 20B, 3 floats), VISUAL_SETSIZE (0x1AD, 16B, 2 floats), VISUAL_SETOPTIONS (0x1A7,
        // 12B, 2 bytes), VISUAL_SETVISIBLE (0x1B2, 12B, 1 byte).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x1A5, 20).U(4, 1).F(8, 12.5f).F(12, 24.0f).F(16, 3.0f)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x1AD, 16).U(4, 1).F(8, 100.0f).F(12, 50.0f)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x1A7, 12).U(4, 1).Set<BYTE>(8, 1).Set<BYTE>(9, 1)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x1B2, 12).U(4, 1).Set<BYTE>(8, 0)),
                 DCompDecoder::Decoded);

        // Per-property setters on translate (0x29E/0x29F), scale (0x255/0x256), and transform group Set+Append with
        // 19041's 4-byte trailing pad (0x29C/0x29D).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x29E, 12).U(4, 2).F(8, 5.0f)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x29F, 12).U(4, 2).F(8, 6.0f)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x255, 12).U(4, 3).F(8, 2.0f)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x256, 12).U(4, 3).F(8, 3.0f)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x29C, 20).U(4, 4).U(8, 4).U(12, 2).U(16, 0)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x29D, 20).U(4, 4).U(8, 4).U(12, 3).U(16, 0)),
                 DCompDecoder::Decoded);

        // CRectangleGeometry insets (0x14E, 0x153, 0x151, 0x14D) + uniform corner radius (0x150, +41=1).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x14E, 12).U(4, 5).F(8, 10.0f)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x153, 12).U(4, 5).F(8, 20.0f)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x151, 12).U(4, 5).F(8, 60.0f)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x14D, 12).U(4, 5).F(8, 80.0f)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0x150, 44).U(4, 5).F(8, 4.0f).F(12, 8.0f).Set<BYTE>(40, 1).Set<BYTE>(41, 1)),
                 DCompDecoder::Decoded);

        // A CRectangleGeometry given as a position (0x14F) and a size (0x152), whichever comes first.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x152, 16).U(4, 8).F(8, 200.0f).F(12, 100.0f)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x14F, 16).U(4, 8).F(8, 15.0f).F(12, 25.0f)),
                 DCompDecoder::Decoded);

        // CProxyGeometry (135) clips by that geometry (0x148), or by nothing: without one, or with one of a type the
        // decoder does not create (CEllipseGeometry, 57: handle 11).
        for (UINT hProxy = 9; hProxy <= 10; ++hProxy)
        {
            CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, hProxy).U(8, 135)),
                     DCompDecoder::Decoded);
            CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x148, 12).U(4, hProxy).U(8, 8)),
                     DCompDecoder::Decoded);
        }
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x148, 12).U(4, 10).U(8, 11)), DCompDecoder::Decoded);

        // CComponentTransform3D rotation angle in radians (pi/2 -> 90 deg) + EffectGroup opacity & transform3D.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x046, 12).U(4, 6).F(8, 1.5707963f)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x209, 12).U(4, 7).F(8, 0.5f)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x20B, 12).U(4, 7).U(8, 6)), DCompDecoder::Decoded);

        CHECK_EQ(DCompDecoder::GetCounts().failed, 0ull);

        // COMPILEDEFFECTTEMPLATE (0x03B, 32B): signals the event at +24, also when there is no section to read.
        HANDLE hCompiled = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0x03B, 32).U(4, 99).Q(24, reinterpret_cast<UINT64>(hCompiled))),
                 DCompDecoder::Decoded);
        CHECK_EQ(WaitForSingleObject(hCompiled, 0), WAIT_OBJECT_0);
        CHECK_EQ(DCompDecoder::GetCounts().failed, 1ull);

        // Also on a channel that cannot be opened: the application waits for it.
        ResetEvent(hCompiled);
        CHECK_EQ(Send(pComposition, format, 0xFFFF,
                      KernelCommand(0x03B, 32).U(4, 99).Q(24, reinterpret_cast<UINT64>(hCompiled))),
                 DCompDecoder::Dropped);
        CHECK_EQ(WaitForSingleObject(hCompiled, 0), WAIT_OBJECT_0);
        CloseHandle(hCompiled);

        CMilVisual *pVisual = static_cast<CMilVisual *>(Resource(pComposition, 3, 1, TYPE_VISUAL));
        CHECK(pVisual != nullptr);
        CHECK_NEAR(pVisual->m_layout.offsetX, 12.5f, 1e-4f);
        CHECK_NEAR(pVisual->m_layout.offsetY, 24.0f, 1e-4f);
        CHECK_NEAR(pVisual->m_layout.offsetZ, 3.0f, 1e-4f);
        CHECK_NEAR(pVisual->m_layout.width, 100.0f, 1e-4f);
        CHECK_NEAR(pVisual->m_layout.height, 50.0f, 1e-4f);
        CHECK((pVisual->m_options & MilVisualOptions::TransparentForInput) != 0);
        CHECK((pVisual->m_options & MilVisualOptions::PixelSnapping) != 0);
        CHECK((pVisual->m_options & MilVisualOptions::Hidden) != 0);
        CHECK_NEAR(pVisual->GetRenderOpacity(), 0.0, 1e-6);

        CMilTransformGroupDuce *pGroup =
            static_cast<CMilTransformGroupDuce *>(Resource(pComposition, 3, 4, TYPE_TRANSFORMGROUP));
        CHECK(pGroup != nullptr && pGroup->m_cChildren == 2);

        CMilRectangleGeometryDuce *pRect =
            static_cast<CMilRectangleGeometryDuce *>(Resource(pComposition, 3, 5, TYPE_RECTANGLEGEOMETRY));
        CHECK(pRect != nullptr);
        CHECK(pRect->m_fUseInset && pRect->m_fUseCornerRadius);
        CHECK_NEAR(pRect->m_rect.X, 10.0, 1e-4);
        CHECK_NEAR(pRect->m_rect.Y, 20.0, 1e-4);
        CHECK_NEAR(pRect->m_rect.Width, 50.0, 1e-4);
        CHECK_NEAR(pRect->m_rect.Height, 60.0, 1e-4);
        CHECK_NEAR(pRect->m_rgRadii[0], 4.0f, 1e-4f);
        CHECK_NEAR(pRect->m_rgRadii[7], 8.0f, 1e-4f);

        CMilRectangleGeometryDuce *pSized =
            static_cast<CMilRectangleGeometryDuce *>(Resource(pComposition, 3, 8, TYPE_RECTANGLEGEOMETRY));
        CHECK(pSized != nullptr);
        CHECK(pSized->m_rect.X == 15.0 && pSized->m_rect.Y == 25.0);
        CHECK(pSized->m_rect.Width == 200.0 && pSized->m_rect.Height == 100.0);

        CMilProxyGeometryDuce *pProxy =
            static_cast<CMilProxyGeometryDuce *>(Resource(pComposition, 3, 9, TYPE_PROXYGEOMETRY));
        CHECK(pProxy != nullptr && pProxy->m_cChildren == 1 && pProxy->m_rgpChildren[0] == pSized);
        pProxy = static_cast<CMilProxyGeometryDuce *>(Resource(pComposition, 3, 10, TYPE_PROXYGEOMETRY));
        CHECK(pProxy != nullptr && pProxy->m_cChildren == 0);

        // 8-byte CHANNEL_DELETERESOURCE (0x02E) looks up the resource's type from the handle table.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02E, 8).U(4, 7)), DCompDecoder::Decoded);
        CHECK(Resource(pComposition, 3, 7, TYPE_EFFECTGROUP) == nullptr);
        CHECK_EQ(DCompDecoder::GetCounts().failed, 1ull);
        DCompDecoder::Reset();
    }
}

namespace
{
// 19041's NtQueryCompositionInputQueueAndTransform: the mouse queue (input type 1) routes to s_hwndQueue, and
// so do those of the other input types in s_queueTypes (1 << type).
HANDLE s_hQueriedSink;
UINT s_queueTypes;
HWND s_hwndQueue;

LONG WINAPI FakeQueryInputQueueAndTransform(HANDLE hSink, UINT inputType, void *pQueue, void *pTransform)
{
    s_hQueriedSink = hSink;
    memset(pQueue, 0, 56);
    memset(pTransform, 0, 64);
    if (!(s_queueTypes & (1 << inputType)))
        return 0;
    *static_cast<UINT *>(pQueue) = 2;
    memcpy(static_cast<BYTE *>(pQueue) + 8, &s_hwndQueue, sizeof(s_hwndQueue));
    return 0;
}
}

// 19041's interactions (DCompositionAttachMouseDragToHwnd): INTERACTION_SETINPUTSINK keeps a duplicate of the sink the
// kernel opened, the window its mouse queue names and which of touch and pen it has a queue for, INTERACTION_UPDATECONFIGURATION the interaction's own mouse
// configuration (others are dropped), VISUAL_SETINTERACTION the visual; deleting the interaction closes its duplicate.
TEST(Platform_19041_DCompInteraction)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(19041);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;
    Platform::SetOsBuildForTests(Platform::c_build19041);
    void **ppQuery = Platform::SlotForTests("NtQueryCompositionInputQueueAndTransform");
    CHECK(ppQuery != nullptr);
    if (!ppQuery)
    {
        BindPlatformFakes();
        return;
    }
    *ppQuery = (void *)&FakeQueryInputQueueAndTransform;
    s_hwndQueue = reinterpret_cast<HWND>(static_cast<ULONG_PTR>(0x50580));
    s_queueTypes = 1 << 1 | 1 << 3;
    s_hQueriedSink = nullptr;
    DCompDecoder::Reset();
    {
        Server server;
        if (!server.fReady)
        {
            BindPlatformFakes();
            return;
        }
        CComposition *pComposition = server.pComposition;
        const DCompStream::Format &format = *pFormat;
        DCompDecoder::OpenChannel(pComposition, 3);
        // CInteraction (87), CVisual (195).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 10).U(8, 87)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 11).U(8, 195)), DCompDecoder::Decoded);

        // The kernel's handle, which KernelFrame closes after the command.
        HANDLE hKernelSink = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0x0C9, 16).U(4, 10).Q(8, reinterpret_cast<UINT64>(hKernelSink))),
                 DCompDecoder::Decoded);
        CHECK(s_hQueriedSink == hKernelSink);
        CloseHandle(hKernelSink);

        // RedirectMouseToHwnd's drag: one mouse entry (input type 4) of group 0.
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0x0CC, 24).U(4, 10).U(8, 1).U(12, 0).U(16, 4).U(20, 0x100)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x1A3, 12).U(4, 11).U(8, 10)), DCompDecoder::Decoded);

        CMilInteractionDuce *pInteraction =
            static_cast<CMilInteractionDuce *>(Resource(pComposition, 3, 10, TYPE_INTERACTION));
        CMilVisual *pVisual = static_cast<CMilVisual *>(Resource(pComposition, 3, 11, TYPE_VISUAL));
        CHECK(pInteraction != nullptr && pVisual != nullptr);
        if (pInteraction)
        {
            HANDLE hSink = pInteraction->GetSink();
            CHECK(hSink != nullptr && hSink != hKernelSink);
            CHECK(pInteraction->GetWindow() == s_hwndQueue);
            CHECK_EQ(pInteraction->GetPointerQueues(), 1u << MilInteractionInput::Touch);
            CHECK(pInteraction->GetVisual() == pVisual);
            CHECK(pInteraction->TakesMouse());

            // The other input types' (the wheel's: 5) are kept, of either group; the mouse's second group's is not.
            CHECK_EQ(Send(pComposition, format, 3,
                          KernelCommand(0x0CC, 44).U(4, 10).U(8, 2).U(12, 0).U(16, 5).U(20, 1).U(24, 1).U(28, 3)
                              .U(32, 1).U(36, ~0u).U(40, 0x30)),
                     DCompDecoder::Decoded);
            CHECK_EQ(Send(pComposition, format, 3,
                          KernelCommand(0x0CC, 32).U(4, 10).U(8, 1).U(12, 1).U(16, 5).U(20, 1).U(24, 1).U(28, 0xC)),
                     DCompDecoder::Decoded);
            CHECK_EQ(pInteraction->GetInputFlags(MilInteractionInput::MouseWheel), 0x3Fu);
            CHECK(!pInteraction->GetInputFlags(MilInteractionInput::Touch));
            UINT64 cUnsupported = DCompDecoder::GetCounts().unsupported;
            CHECK_EQ(Send(pComposition, format, 3,
                          KernelCommand(0x0CC, 24).U(4, 10).U(8, 1).U(12, 1).U(16, 4).U(20, 0)),
                     DCompDecoder::Dropped);
            CHECK_EQ(DCompDecoder::GetCounts().unsupported, cUnsupported + 1);
            CHECK(pInteraction->TakesMouse());

            // Its mouse configuration cleared, then set again; the visual detached.
            CHECK_EQ(Send(pComposition, format, 3,
                          KernelCommand(0x0CC, 24).U(4, 10).U(8, 1).U(12, 0).U(16, 4).U(20, 0)),
                     DCompDecoder::Decoded);
            CHECK(!pInteraction->TakesMouse());
            CHECK_EQ(Send(pComposition, format, 3,
                          KernelCommand(0x0CC, 24).U(4, 10).U(8, 1).U(12, 0).U(16, 4).U(20, 0x100)),
                     DCompDecoder::Decoded);
            CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x1A3, 12).U(4, 11).U(8, 0)), DCompDecoder::Decoded);
            CHECK(pInteraction->GetVisual() == nullptr);
            CHECK(!pInteraction->TakesMouse());

            // Deleted: its duplicate closes.
            DWORD dwFlags = 0;
            CHECK(GetHandleInformation(hSink, &dwFlags));
            CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02E, 8).U(4, 10)), DCompDecoder::Decoded);
            CHECK(Resource(pComposition, 3, 10, TYPE_INTERACTION) == nullptr);
            CHECK(!GetHandleInformation(hSink, &dwFlags));
        }
        CHECK_EQ(DCompDecoder::GetCounts().failed, 0ull);
        DCompDecoder::Reset();
    }
    BindPlatformFakes();
}

// 19041's VISUAL_SETTRANSFORMPARENT (0x1B1, 16 bytes with byte +12 fAllowNonAncestor) + CVisualReferenceController
// (type 199, command 0x200): 0x1B1 arrives in the same batch BEFORE 0x200 sets the controller's visual, and deleting
// the target visual clears both the controller and the dependent visual cleanly.
TEST(Platform_19041_DCompTransformParent)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(19041);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;
    Platform::SetOsBuildForTests(Platform::c_build19041);
    DCompDecoder::Reset();
    {
        Server server;
        if (!server.fReady)
        {
            BindPlatformFakes();
            return;
        }
        CComposition *pComposition = server.pComposition;
        const DCompStream::Format &format = *pFormat;
        DCompDecoder::OpenChannel(pComposition, 3);
        // Two visuals (195) and one CVisualReferenceController (199).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 10).U(8, 195)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 11).U(8, 195)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 12).U(8, 199)), DCompDecoder::Decoded);

        // 0x1B1 BEFORE 0x200: visual 11 points to controller 12 with fAllowNonAncestor byte +12 = 1.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x1B1, 16).U(4, 11).U(8, 12).U(12, 1)),
                 DCompDecoder::Decoded);
        CMilVisual *pTarget = static_cast<CMilVisual *>(Resource(pComposition, 3, 10, TYPE_VISUAL));
        CMilVisual *pVisual = static_cast<CMilVisual *>(Resource(pComposition, 3, 11, TYPE_VISUAL));
        CHECK(pTarget != nullptr && pVisual != nullptr);
        if (pTarget && pVisual)
        {
            CHECK(pVisual->m_pTransformParent == nullptr);
            CHECK(pVisual->m_fTransformParentAllowNonAncestor);

            // 0x200 now populates controller 12 -> visual 10; visual 11 must immediately resolve m_pTransformParent.
            CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x200, 12).U(4, 12).U(8, 10)),
                     DCompDecoder::Decoded);
            CHECK(pVisual->m_pTransformParent == pTarget);

            // Deleting target visual 10 clears the weak reference and m_pTransformParent cleanly.
            CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02E, 8).U(4, 10)), DCompDecoder::Decoded);
            CHECK(pVisual->m_pTransformParent == nullptr);
        }
        CHECK_EQ(DCompDecoder::GetCounts().failed, 0ull);
        DCompDecoder::Reset();
    }
    BindPlatformFakes();
}

// 19041's VISUAL_SETWINDOWBACKGROUNDTREATMENT (0x1B3, 12 bytes): attaches a composition brush to the visual and clears
// it on handle 0.
TEST(Platform_19041_DCompWindowBackgroundTreatment)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(19041);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;
    Platform::SetOsBuildForTests(Platform::c_build19041);
    DCompDecoder::Reset();
    {
        Server server;
        if (!server.fReady)
        {
            BindPlatformFakes();
            return;
        }
        CComposition *pComposition = server.pComposition;
        const DCompStream::Format &format = *pFormat;
        DCompDecoder::OpenChannel(pComposition, 3);
        // Visual (195), CBackdropBrush (8), CEffectBrush (55).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 10).U(8, 195)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 11).U(8, 8)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x02D, 12).U(4, 12).U(8, 55)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x08F, 16).U(4, 12).U(8, 0).U(12, 11)),
                 DCompDecoder::Decoded);

        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x1B3, 12).U(4, 10).U(8, 12)), DCompDecoder::Decoded);
        CMilVisual *pVisual = static_cast<CMilVisual *>(Resource(pComposition, 3, 10, TYPE_VISUAL));
        CMilCompositionBrushDuce *pBrush =
            static_cast<CMilCompositionBrushDuce *>(Resource(pComposition, 3, 12, TYPE_COMPOSITIONBRUSH));
        CHECK(pVisual != nullptr && pBrush != nullptr);
        if (pVisual && pBrush)
        {
            CHECK(pVisual->m_pBackgroundTreatment == pBrush);
            CHECK(pVisual->HasWindowBackgroundTreatment());
            CHECK(pVisual->m_pBackgroundTreatment->HasBackdropBlur());

            CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x1B3, 12).U(4, 10).U(8, 0)), DCompDecoder::Decoded);
            CHECK(pVisual->m_pBackgroundTreatment == nullptr);
            CHECK(!pVisual->HasWindowBackgroundTreatment());
        }
        CHECK_EQ(DCompDecoder::GetCounts().failed, 0ull);
        DCompDecoder::Reset();
    }
    BindPlatformFakes();
}

// The decoder's actions on 10240's commands: a visual of the system channel duplicated into an application's, the
// application's visual inserted under it with an offset, a transform group of a translate and a manipulation transform
// (its components), a rectangle clip; render data, a type the decoder does not create.
TEST(Platform_10240_DCompDecoderGraph)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(10240);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;
    DCompDecoder::Reset();
    {
        Server server;
        if (!server.fReady)
            return;
        CComposition *pComposition = server.pComposition;
        const DCompStream::Format &format = *pFormat;

        DCompDecoder::OpenChannel(pComposition, 1);
        CHECK_EQ(Send(pComposition, format, 1, KernelCommand(0x12, 12).U(4, 5).U(8, 31)), DCompDecoder::Decoded);
        DCompDecoder::OpenChannel(pComposition, 3);
        // CHANNEL_DUPLICATEHANDLEONTARGET {source channel 1, its handle 5, here 9}.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x15, 16).U(4, 1).U(8, 5).U(12, 9)), DCompDecoder::Decoded);
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 2).U(8, 31));
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 4).U(8, 55));
        Send(pComposition, format, 3, KernelCommand(0xEF, 24).U(4, 4).D(8, 7.0).D(16, 8.0));
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 6).U(8, 60));
        // MANIPULATIONTRANSFORM_SETCOMPONENTS {translation (2, 3, 0), -, scale 1, center 0}.
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0xB0, 56).U(4, 6).F(8, 2.0f).F(12, 3.0f).F(32, 1.0f).F(36, 1.0f).F(40, 1.0f)),
                 DCompDecoder::Decoded);
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 3).U(8, 54));
        // TRANSFORMGROUP {cbChildren 8, 0} + {4, 6}.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xEE, 24).U(4, 3).U(8, 8).U(16, 4).U(20, 6)),
                 DCompDecoder::Decoded);
        Send(pComposition, format, 3, KernelCommand(0x2B, 12).U(4, 2).U(8, 3));
        Send(pComposition, format, 3, KernelCommand(0x27, 32).U(4, 2).D(8, 1.0).D(16, 2.0).D(24, 3.0));
        Send(pComposition, format, 3, KernelCommand(0x34, 16).U(4, 9).U(8, 2).U(12, 0));
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 7).U(8, 63));
        Send(pComposition, format, 3,
             KernelCommand(0x5C, 60).U(4, 7).F(8, 10.0f).F(12, 20.0f).F(16, 110.0f).F(20, 70.0f).F(24, 5.0f).F(52, 8.0f));
        Send(pComposition, format, 3, KernelCommand(0x2E, 12).U(4, 2).U(8, 7));
        // A blur (10240's type 10) of a saturation (15), the visual's effect: OpenDWM's filter effects (D4).
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 10).U(8, 10));
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 11).U(8, 15));
        Send(pComposition, format, 3, KernelCommand(0xD9, 20).U(4, 10).F(8, 2.0f));
        Send(pComposition, format, 3, KernelCommand(0xDE, 12).U(4, 11).F(8, 0.0f));
        Send(pComposition, format, 3, KernelCommand(0xB4, 16 + 28).U(4, 10).U(12, 1).U(16, 0).U(20, 11));
        Send(pComposition, format, 3, KernelCommand(0x2D, 12).U(4, 2).U(8, 10));
        // The rest of 10240's filter effects (D7d), each made (handles 30-39) and given a first field of 0.5; a table
        // transfer's green table {0.25, 0.75}.
        {
            const struct
            {
                UINT type, opcode, cb;
            } rgEffects[] = {{11, 0xDA, 24}, {14, 0xDD, 32}, {16, 0xDF, 48}, {17, 0xE0, 24}, {18, 0xE1, 28},
                             {19, 0xE2, 60}, {20, 0xE3, 28}, {21, 0xE4, 12}, {22, 0xE5, 12}, {23, 0xE6, 44}};
            for (UINT i = 0; i < ARRAYSIZE(rgEffects); ++i)
            {
                CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 30 + i).U(8, rgEffects[i].type)),
                         DCompDecoder::Decoded);
                CHECK_EQ(Send(pComposition, format, 3,
                              KernelCommand(rgEffects[i].opcode, rgEffects[i].cb).U(4, 30 + i).F(8, 0.5f)),
                         DCompDecoder::Decoded);
            }
            CHECK_EQ(Send(pComposition, format, 3,
                          KernelCommand(0xB8, 16 + 8).U(4, 36).U(8, 0).U(12, 1).F(16, 0.25f).F(20, 0.75f)),
                     DCompDecoder::Decoded);
            auto *pBrightness =
                static_cast<CMilFilterEffectDuce *>(Resource(pComposition, 3, 30, TYPE_BRIGHTNESSEFFECT));
            auto *pAffine =
                static_cast<CMilFilterEffectDuce *>(Resource(pComposition, 3, 39, TYPE_AFFINETRANSFORM2DEFFECT));
            auto *pTable = static_cast<CMilFilterEffectDuce *>(Resource(pComposition, 3, 36, TYPE_TABLETRANSFEREFFECT));
            CHECK(pBrightness && pAffine && pTable && Resource(pComposition, 3, 32, TYPE_TURBULENCEEFFECT) &&
                  Resource(pComposition, 3, 37, TYPE_COMPOSITEEFFECT) && Resource(pComposition, 3, 38, TYPE_BLENDEFFECT));
            if (pBrightness && pAffine && pTable)
            {
                CHECK_EQ(pBrightness->GetParameters().brightness.whitePoint[0], 0.5f);
                CHECK_EQ(pAffine->GetParameters().affineTransform.matrix[0], 0.5f);
                UINT cEntries = 0;
                const float *pEntries = pTable->GetTable(1, &cEntries);
                CHECK(cEntries == 2u && pEntries[0] == 0.25f && pEntries[1] == 0.75f);
            }
        }
        // A 3D scale (10240's type 26) by (2, 3, 1) about (10, 0, 0): OpenDWM's (the DirectComposition Effects sample).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 12).U(8, 26)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0xE8, 56).U(4, 12).D(8, 2.0).D(16, 3.0).D(24, 1.0).D(32, 10.0)),
                 DCompDecoder::Decoded);
        // A 2D rotation (57) by 90 degrees about (10, 0), a skew (58) of 45 degrees along x, a 3D transform of
        // components (29) scaling by 2 about (0, 0, 0), its matrix the identity (D7a).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 13).U(8, 57)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xF1, 32).U(4, 13).D(8, 90.0).D(16, 10.0)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 14).U(8, 58)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xF2, 40).U(4, 14).D(8, 45.0)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 15).U(8, 29)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0xEB, 184).U(4, 15).D(56, 1.0).D(80, 1.0).D(96, 2.0).D(104, 2.0).D(112, 2.0)
                          .F(120, 1.0f).F(140, 1.0f).F(160, 1.0f).F(180, 1.0f)),
                 DCompDecoder::Decoded);
        // A clip group (62) of the rectangle clip (handle 7), moved by (5, 0) (GEOMETRY_SETTRANSFORM) (D7a).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 16).U(8, 62)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xF5, 16 + 4).U(4, 16).U(8, 4).U(12, 0).U(16, 7)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0x5B, 56).U(4, 16).D(8, 1.0).D(32, 1.0).D(40, 5.0)),
                 DCompDecoder::Decoded);
        // A primitive colour (85) and a primitive group (84) with it as its colour resource, then without (D7c).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 17).U(8, 85)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0x85, 24).U(4, 17).F(8, 0.25f).F(12, 0.5f).F(16, 0.75f).F(20, 1.0f)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 18).U(8, 84)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x9E, 12 + 4).U(4, 18).U(8, 1).U(12, 17)),
                 DCompDecoder::Decoded);
        {
            auto *pColor = static_cast<CMilPrimitiveColorDuce *>(Resource(pComposition, 3, 17, TYPE_PRIMITIVECOLOR));
            auto *pPrimitives = static_cast<CMilPrimitiveGroupDuce *>(Resource(pComposition, 3, 18, TYPE_PRIMITIVEGROUP));
            CHECK(pColor && pPrimitives);
            if (pColor && pPrimitives)
            {
                CHECK(pColor->m_color.r == 0.25f && pColor->m_color.b == 0.75f && pColor->m_color.a == 1.0f);
                CHECK_EQ(pPrimitives->m_cColorResources, 1u);
                CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x9F, 8).U(4, 18)), DCompDecoder::Decoded);
                CHECK_EQ(pPrimitives->m_cColorResources, 0u);
            }
        }
        // VISUAL_SETRENDEROPTIONS (0x2F) with the border flag (0x40) and hard (1) at +16, then interpolation only: the
        // visual's border mode, then the parent's (D7c-edges).
        {
            auto *pVisual = static_cast<CMilVisual *>(Resource(pComposition, 3, 2, TYPE_VISUAL));
            CHECK(pVisual != nullptr);
            if (pVisual)
            {
                CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x2F, 52).U(4, 2).U(8, 0x40).U(16, 1)),
                         DCompDecoder::Decoded);
                CHECK_EQ(static_cast<UINT>(pVisual->m_borderModes.own), static_cast<UINT>(MilVisualBorderMode::Hard));
                CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x2F, 52).U(4, 2).U(8, 0x10).U(12, 1)),
                         DCompDecoder::Decoded);
                CHECK_EQ(static_cast<UINT>(pVisual->m_borderModes.own),
                         static_cast<UINT>(MilVisualBorderModes::c_inherit));
            }
        }
        // A primitive (100): a colour, then a surface state naming no surface, filled 2:1 with ratios (0.25, 0.75)
        // (D7c); its effect state waits for D7f.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 19).U(8, 100)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xC5, 24).U(4, 19).F(8, 1.0f).F(20, 1.0f)),
                 DCompDecoder::Decoded);
        {
            auto *pPrimitive = static_cast<CMilPrimitiveDuce *>(Resource(pComposition, 3, 19, TYPE_PRIMITIVE));
            CHECK(pPrimitive != nullptr);
            if (pPrimitive)
            {
                CHECK(pPrimitive->m_mode == MilPrimitiveMode::Color && pPrimitive->m_color.r == 1.0f &&
                      pPrimitive->m_color.a == 1.0f);
                CHECK_EQ(Send(pComposition, format, 3,
                              KernelCommand(0xC7, 104).U(4, 19).F(8, 0.25f).U(12, MilCompositionStretch::Fill)
                                  .F(28, 20.0f).F(32, 10.0f).D(52, 0.5).D(76, 0.25).F(100, 0.75f)),
                         DCompDecoder::Decoded);
                CHECK(pPrimitive->m_mode == MilPrimitiveMode::Color);    // no surface named: the mode stays
                CHECK(pPrimitive->m_stretch == MilCompositionStretch::Fill && pPrimitive->m_horizontalRatio == 0.25f &&
                      pPrimitive->m_verticalRatio == 0.75f);
                CHECK(pPrimitive->m_rcSource.right == 20.0f && pPrimitive->m_rcSource.bottom == 10.0f);
                CHECK(pPrimitive->m_rgSourceToSurface[0] == 0.5f && pPrimitive->m_rgSourceToSurface[3] == 0.25f);
            }
        }
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xC6, 12).U(4, 19)), DCompDecoder::Dropped);
        // The visual's opacity 0.5, its options (transparent for input, pixel snapping), a heat map in (0, 1, 0, 0.5) and
        // redraw regions (D7b); a telemetry command among them, ignored.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x41, 12).U(4, 2).F(8, 0.5f)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x30, 16).U(4, 2).U(8, 1).U(12, 1)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0x3D, 28).U(4, 2).F(12, 1.0f).F(20, 0.5f).U(24, 1)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x3E, 12).U(4, 2).U(8, 1)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x08, 44)), DCompDecoder::Dropped);
        // Render data (10240's type 33, which no application can make): not created, its creation and deletion dropped;
        // an unsupported command.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 8).U(8, 33)), DCompDecoder::Dropped);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x13, 12).U(4, 8).U(8, 33)), DCompDecoder::Dropped);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x3F, 12).U(4, 2)), DCompDecoder::Dropped);   // D5's
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x0D, 28)), DCompDecoder::Dropped);   // telemetry
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x99, 8)), DCompDecoder::Unknown);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x27, 24)), DCompDecoder::Unknown);   // a wrong size

        const DCompDecoder::Counts &counts = DCompDecoder::GetCounts();
        CHECK_EQ(counts.failed, 0ull);
        CHECK_EQ(counts.uncreated, 2ull);
        CHECK_EQ(counts.unsupported, 2ull);
        CHECK_EQ(counts.ignored, 2ull);
        CHECK_EQ(counts.unknown, 1ull);
        CHECK_EQ(counts.badSize, 1ull);

        CMilVisual *pTarget = static_cast<CMilVisual *>(Resource(pComposition, 1, 5, TYPE_VISUAL));
        CMilVisual *pDuplicate = static_cast<CMilVisual *>(Resource(pComposition, 3, 9, TYPE_VISUAL));
        CMilVisual *pVisual = static_cast<CMilVisual *>(Resource(pComposition, 3, 2, TYPE_VISUAL));
        CMilTransformGroupDuce *pGroup =
            static_cast<CMilTransformGroupDuce *>(Resource(pComposition, 3, 3, TYPE_TRANSFORMGROUP));
        CHECK(pTarget && pVisual && pGroup);
        CHECK(pDuplicate == pTarget);           // one visual, a handle in each channel
        if (pTarget && pVisual && pGroup)
        {
            CHECK_EQ(pTarget->m_children.GetCount(), 1u);
            CHECK(pVisual->m_pParent == pTarget);
            CHECK_EQ(pVisual->m_offsetX, 1.0f);
            CHECK_EQ(pVisual->m_offsetY, 2.0f);
            CHECK_EQ(pVisual->m_layout.offsetZ, 3.0f);
            CHECK(pVisual->m_pTransform == pGroup);
            CHECK_EQ(pGroup->m_cChildren, 2u);
            CHECK(pVisual->m_pClip != nullptr);
            CHECK_EQ(pVisual->m_opacity, 0.5f);
            CHECK_EQ(pVisual->m_options, static_cast<BYTE>(MilVisualOptions::TransparentForInput |
                                                            MilVisualOptions::PixelSnapping | MilVisualOptions::HeatMap |
                                                            MilVisualOptions::RedrawRegions));
            CHECK(pVisual->m_heatMapColor.r == 0.0f && pVisual->m_heatMapColor.g == 1.0f &&
                  pVisual->m_heatMapColor.b == 0.0f && pVisual->m_heatMapColor.a == 0.5f);
            const CMilFilterEffectDuce *pFilter = pVisual->GetFilterEffect();
            CHECK(pFilter && pFilter->GetParameters().blur.standardDeviation == 2.0f &&
                  pFilter->GetInput(0).kind == CMilFilterEffectDuce::InputKind::Effect);
            // The rectangle with its corner radii (top left x, bottom right y).
            CMilRectangleGeometryDuce *pClip =
                static_cast<CMilRectangleGeometryDuce *>(Resource(pComposition, 3, 7, TYPE_RECTANGLEGEOMETRY));
            CHECK(pClip != nullptr);
            if (pClip)
            {
                CHECK(pClip->m_rect.X == 10.0 && pClip->m_rect.Width == 100.0 && pClip->m_rect.Height == 50.0);
                CHECK(pClip->m_rgRadii[0] == 5.0f && pClip->m_rgRadii[7] == 8.0f && pClip->m_rgRadii[1] == 0.0f);
            }
            // The product of the translate and the manipulation transform's translation.
            const CMILMatrix *pMatrix = nullptr;
            CHECK_EQ(pGroup->GetMatrix(&pMatrix), S_OK);
            if (pMatrix)
            {
                CHECK_EQ(pMatrix->m[0], 1.0f);
                CHECK_EQ(pMatrix->m[5], 1.0f);
                CHECK_EQ(pMatrix->m[12], 9.0f);
                CHECK_EQ(pMatrix->m[13], 11.0f);
            }
        }
        CMilScaleTransform3DDuce *pScale3D =
            static_cast<CMilScaleTransform3DDuce *>(Resource(pComposition, 3, 12, TYPE_SCALETRANSFORM3D));
        CHECK(pScale3D != nullptr);
        if (pScale3D)
        {
            CMILMatrix scale;
            CHECK_EQ(pScale3D->GetRealization(&scale), S_OK);
            CHECK(scale.m[0] == 2.0f && scale.m[5] == 3.0f && scale.m[10] == 1.0f);
            CHECK(scale.m[12] == -10.0f && scale.m[13] == 0.0f && scale.m[14] == 0.0f);    // 10 - 10 x 2
        }
        auto *pRotate = static_cast<CMilTransformDuce *>(Resource(pComposition, 3, 13, TYPE_ROTATETRANSFORM));
        auto *pSkew = static_cast<CMilTransformDuce *>(Resource(pComposition, 3, 14, TYPE_SKEWTRANSFORM));
        auto *pComponents = static_cast<CMilTransform3DDuce *>(Resource(pComposition, 3, 15, TYPE_COMPONENTTRANSFORM3D));
        CHECK(pRotate && pSkew && pComponents);
        if (pRotate && pSkew && pComponents)
        {
            const CMILMatrix *pMatrix = nullptr;
            CHECK_EQ(pRotate->GetMatrix(&pMatrix), S_OK);       // (11, 0) -> (10, 1)
            CHECK(pMatrix && fabsf(11.0f * pMatrix->m[0] + pMatrix->m[12] - 10.0f) < 1e-4f &&
                  fabsf(11.0f * pMatrix->m[1] + pMatrix->m[13] - 1.0f) < 1e-4f);
            CHECK_EQ(pSkew->GetMatrix(&pMatrix), S_OK);         // x moves by y
            CHECK(pMatrix && fabsf(pMatrix->m[4] - 1.0f) < 1e-6f && pMatrix->m[1] == 0.0f);
            CMILMatrix components;
            CHECK_EQ(pComponents->GetRealization(&components), S_OK);
            CHECK(components.m[0] == 2.0f && components.m[5] == 2.0f && components.m[10] == 2.0f &&
                  components.m[15] == 1.0f && components.m[12] == 0.0f);
        }
        // The group's shape: the rectangle (10, 20)-(110, 70), moved by 5.
        auto *pClipGroup = static_cast<CMilGeometryDuce *>(Resource(pComposition, 3, 16, TYPE_GEOMETRYGROUP));
        CHECK(pClipGroup != nullptr);
        if (pClipGroup)
        {
            CMilRectF rc;
            CHECK_EQ(pClipGroup->GetBoundsSafe(&rc), S_OK);
            CHECK(rc.left == 15.0f && rc.top == 20.0f && rc.right == 115.0f && rc.bottom == 70.0f);
        }

        // The application's channel closes: it leaves the composition.
        DCompDecoder::CloseChannel(pComposition, 3);
        CHECK(Resource(pComposition, 3, 2, TYPE_VISUAL) == nullptr);
        CHECK(Resource(pComposition, 1, 5, TYPE_VISUAL) == pTarget);
        DCompDecoder::Reset();
    }
}

// PARTITION_FORCERENDER on the system channel, as NtDCompositionEnableDDASupport sends it when a Desktop Duplication
// client arrives (+8 set): the desktop renders all of its next frame. Before there is a desktop it does nothing.
TEST(Platform_10240_DCompForceRender)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(10240);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;
    Server server;
    if (!server.fReady)
        return;
    CComposition *pComposition = server.pComposition;
    const KernelCommand forceRender = KernelCommand(0x05, 20).U(8, 1);
    CHECK_EQ(Send(pComposition, *pFormat, 1, forceRender), DCompDecoder::Decoded);

    Batch batch;
    batch.Create(1, TYPE_DESKTOPRENDERTARGET);
    MILCMD_HWNDTARGET_CREATE create = {};
    create.type = MilCmdHwndTargetCreate;
    create.handle = 1;
    create.clearColor.a = 1.0f;
    create.flags = 0x10;
    batch.Add(&create, sizeof(create));
    CHECK_EQ(batch.Submit(server), S_OK);
    CSlaveHWndRenderTarget *pDesktop = pComposition->GetDesktopTargetNoAddRef();
    CHECK(pDesktop != nullptr);
    if (pDesktop)
    {
        pDesktop->m_fNeedsFullRender = false;
        CHECK_EQ(Send(pComposition, *pFormat, 1, forceRender), DCompDecoder::Decoded);
        CHECK(pDesktop->m_fNeedsFullRender);
    }
}

// An animation through the decoder (D3), in 10240's commands: a shared section of this process with the primitives (100 t
// + 10, then 200 at 1 s), an animation of a visual's x offset begun at a QPC time, an instance; then a seek, a blend
// handoff (its duration an unaligned QWORD) and a pause. The application's notifications go to its conversation, here
// CoreMessaging's fakes: the handoff value and the time event, to the callback id.
TEST(Platform_10240_DCompAnimation)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(10240);
    CHECK(pFormat != nullptr);
    bool fFakes = FakeCoreMessaging::Install();
    CHECK(fFakes);
    if (!pFormat || !fFakes)
    {
        BindPlatformFakes();
        return;
    }
    using FakeCoreMessaging::WaitFor;
    const FakeCoreMessaging::Record &record = FakeCoreMessaging::GetRecord();
    AppMessages::Start();
    DCompDecoder::Reset();
    {
        Server server;
        if (!server.fReady)
            return;
        CComposition *pComposition = server.pComposition;
        const DCompStream::Format &format = *pFormat;
        const INT64 f = pComposition->m_qpcFrequency.QuadPart;
        const UINT64 qpcBegin = 5000000000ull;
        auto Frame = [&](double seconds) {
            pComposition->SetFrameTime(qpcBegin + static_cast<INT64>(seconds * f));
            pComposition->UpdateAnimations();
        };

        HANDLE hSection = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, nullptr);
        BYTE *pb = hSection ? static_cast<BYTE *>(MapViewOfFile(hSection, FILE_MAP_WRITE, 0, 0, 4096)) : nullptr;
        CHECK(pb != nullptr);
        if (!pb)
            return;
        MilAnimationPrimitive rg[2] = {};
        rg[0].type = MilAnimationPrimitiveType::Cubic;
        rg[0].rgf[2] = 100.0f;
        rg[0].rgf[3] = 10.0f;
        rg[1].type = MilAnimationPrimitiveType::End;
        rg[1].time = f;
        rg[1].rgf[0] = 200.0f;
        memcpy(pb + 64, rg, sizeof(rg));

        pComposition->SetFrameTime(qpcBegin);
        DCompDecoder::OpenChannel(pComposition, 3);
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 2).U(8, 31));
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 3).U(8, 82));
        Send(pComposition, format, 3,
             KernelCommand(0xFB, 20).U(4, 3).Q(8, reinterpret_cast<UINT64>(hSection)).U(16, 4096));
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 4).U(8, 75)), DCompDecoder::Decoded);
        // SETPRIMITIVES {section 3, 64 bytes at 64}, BEGINTIME {qpcBegin, 0}, ADDBINDING {visual 2, property 0 (x)}.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x7A, 20).U(4, 4).U(8, 3).U(12, 64).U(16, 64)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x78, 24).U(4, 4).Q(8, qpcBegin)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x76, 16).U(4, 4).U(8, 2).U(12, 0)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x80, 8).U(4, 4)), DCompDecoder::Decoded);
        // The notifications: both conversations attach; kind 1 (5) receives legacy CAnimation time/handoff events,
        // while kind 0 (6) is kept separately for CNotificationResource. Time events at 0.1 s {values 0, 1}
        // (cleared once by 0x81), their callback id 2; telemetry.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x17, 20).U(4, 6).U(8, 2).U(12, 0).U(16, 0xD04)),
                 DCompDecoder::Decoded);
        CHECK(WaitFor([&] { return record.attachedConversation == 6; }));
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x17, 20).U(4, 5).U(8, 1).U(12, 1).U(16, 0xD04)),
                 DCompDecoder::Decoded);
        CHECK(WaitFor([&] { return record.attachedConversation == 5; }));
        CHECK_EQ(record.attachedProcess, 0xD04u);
        const KernelCommand events = KernelCommand(0x82, 24).U(4, 4).Q(8, f / 10).U(16, 0).U(20, 1);
        CHECK_EQ(Send(pComposition, format, 3, events), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x81, 8).U(4, 4)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, events), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x83, 12).U(4, 4).U(8, 2)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x7B, 24).U(4, 4)), DCompDecoder::Dropped);
        CloseHandle(hSection);      // KernelFrame's to close; the view keeps the section
        CMilAnimationDuce *pAnimation = static_cast<CMilAnimationDuce *>(Resource(pComposition, 3, 4, TYPE_ANIMATION));
        CHECK(pAnimation && pAnimation->m_callbackId == 2 && pAnimation->m_timeEvents.GetCount() == 1);

        CMilVisual *pVisual = static_cast<CMilVisual *>(Resource(pComposition, 3, 2, TYPE_VISUAL));
        CHECK(pVisual != nullptr);
        if (pVisual)
        {
            Frame(0.5);
            CHECK_NEAR(pVisual->m_layout.offsetX, 60.0f, 1e-3f);
            // The handoff value (none: 0), then the time event, to {conversation 5, callback id 2}.
            CHECK(WaitFor([&] { return record.cSent == 2; }));
            CHECK(record.rgSent[0].conversation == 5 && record.rgSent[0].item == 2 && record.rgSent[0].kind == 1);
            CHECK(record.rgSent[1].conversation == 5 && record.rgSent[1].item == 2 && record.rgSent[1].kind == 0);
            CHECK(record.rgSent[1].rgValue[0] == 0 && record.rgSent[1].rgValue[1] == 1);
            // SETSEEK {0.25 s, now}: at 0.75 s the time is 0.5 s again.
            CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x7F, 24).U(4, 4).Q(8, f / 4).Q(16, 0)),
                     DCompDecoder::Decoded);
            Frame(0.75);
            CHECK_NEAR(pVisual->m_layout.offsetX, 60.0f, 1e-3f);
            // SETHANDOFF {blend, 1 s at +12, no source, 30}: the curve from 30 to its end at 1 s (200).
            CHECK_EQ(Send(pComposition, format, 3,
                          KernelCommand(0x7D, 48).U(4, 4).U(8, MilAnimationHandoff::Blend).Q(12, f).F(24, 30.0f)),
                     DCompDecoder::Decoded);
            Frame(0.75);
            CHECK_NEAR(pVisual->m_layout.offsetX, (60.0 - 200.0) * (170.0 / 190.0) + 200.0, 1e-3);
            // SETPAUSED {TRUE} at 0.75 s: the time stays 0.5 s.
            CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x7E, 12).U(4, 4).U(8, 1)), DCompDecoder::Decoded);
            Frame(3.0);
            CHECK_NEAR(pVisual->m_layout.offsetX, (60.0 - 200.0) * (170.0 / 190.0) + 200.0, 1e-3);
            CHECK_EQ(record.cSent, 2u);         // each once
        }
        UnmapViewOfFile(pb);

        CHECK_EQ(DCompDecoder::GetCounts().failed, 0ull);
        DCompDecoder::CloseChannel(pComposition, 3);
        DCompDecoder::Reset();
    }
    AppMessages::Stop();
    BindPlatformFakes();
}

// D7e1: Windows.UI.Composition's animation objects in 10240's commands: a scalar bound to a visual's x offset, an
// animation bound to its y offset that waits for its trigger, a property bag's values; its tracing cookie dropped.
TEST(Platform_10240_DCompAnimationObjects)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(10240);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;
    DCompDecoder::Reset();
    {
        Server server;
        if (!server.fReady)
            return;
        CComposition *pComposition = server.pComposition;
        const DCompStream::Format &format = *pFormat;
        const INT64 f = pComposition->m_qpcFrequency.QuadPart;
        const UINT64 qpcBegin = 5000000000ull;
        auto Frame = [&](double seconds) {
            pComposition->SetFrameTime(qpcBegin + static_cast<INT64>(seconds * f));
            pComposition->UpdateAnimations();
        };
        HANDLE hSection = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, nullptr);
        BYTE *pb = hSection ? static_cast<BYTE *>(MapViewOfFile(hSection, FILE_MAP_WRITE, 0, 0, 4096)) : nullptr;
        CHECK(pb != nullptr);
        if (!pb)
            return;
        MilAnimationPrimitive cubic = {};
        cubic.type = MilAnimationPrimitiveType::Cubic;
        cubic.rgf[2] = 100.0f;
        cubic.rgf[3] = 10.0f;
        memcpy(pb, &cubic, sizeof(cubic));

        pComposition->SetFrameTime(qpcBegin);
        DCompDecoder::OpenChannel(pComposition, 3);
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 2).U(8, 31));
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 3).U(8, 82));
        Send(pComposition, format, 3,
             KernelCommand(0xFB, 20).U(4, 3).Q(8, reinterpret_cast<UINT64>(hSection)).U(16, 4096));
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 4).U(8, 75)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 5).U(8, 76)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 6).U(8, 83)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 7).U(8, 95)), DCompDecoder::Decoded);
        // SCALAR_SETVALUE {12.5}, ADDBINDING {visual 2, x}.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x84, 12).U(4, 5).F(8, 12.5f)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x76, 16).U(4, 5).U(8, 2).U(12, 0)),
                 DCompDecoder::Decoded);
        // SETTRIGGER {6}, SETPRIMITIVES {section 3, 32 bytes at 0}, ADDBINDING {visual 2, y}.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x7C, 12).U(4, 4).U(8, 6)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x7A, 20).U(4, 4).U(8, 3).U(12, 32).U(16, 0)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x76, 16).U(4, 4).U(8, 2).U(12, 1)),
                 DCompDecoder::Decoded);
        // SETSCALARPROPERTY {1, add, 3.5}, SETVECTOR3PROPERTY {2, add, (1, 2, 3)}, SETTRACINGCOOKIE.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xBE, 20).U(4, 7).U(8, 1).U(12, 0).F(16, 3.5f)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0xC0, 28).U(4, 7).U(8, 2).U(12, 0).F(16, 1.0f).F(20, 2.0f).F(24, 3.0f)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xC4, 12).U(4, 7).U(8, 0x1234)), DCompDecoder::Dropped);
        CloseHandle(hSection);      // KernelFrame's to close; the view keeps the section

        CMilVisual *pVisual = static_cast<CMilVisual *>(Resource(pComposition, 3, 2, TYPE_VISUAL));
        auto *pBag = static_cast<CMilPropertyBagDuce *>(Resource(pComposition, 3, 7, TYPE_PROPERTYBAG));
        CHECK(pVisual && pBag);
        if (pVisual && pBag)
        {
            Frame(1.0);
            CHECK_NEAR(pVisual->m_layout.offsetX, 12.5f, 0.0);
            CHECK_NEAR(pVisual->m_layout.offsetY, 0.0f, 0.0);
            // ANIMATIONTRIGGER_TRIGGER {qpcBegin + 1 s}: at 1.5 s, the animation's time is 0.5 s.
            CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xA2, 16).U(4, 6).Q(8, qpcBegin + f)),
                     DCompDecoder::Decoded);
            Frame(1.5);
            CHECK_NEAR(pVisual->m_layout.offsetY, 60.0f, 1e-3f);
            CHECK_EQ(pBag->m_properties.GetCount(), 2u);
            CMilExpressionValue value;
            CHECK_EQ(pBag->GetSourcePropertyValue(2, &value), S_OK);
            CHECK(value.type == MilExpressionType::Vector3 && value.rgf[2] == 3.0f);
            CHECK_EQ(pBag->GetSourcePropertyValue(1, &value), S_OK);
            CHECK(value.type == MilExpressionType::Scalar && value.rgf[0] == 3.5f);
        }
        UnmapViewOfFile(pb);

        CHECK_EQ(DCompDecoder::GetCounts().failed, 0ull);
        DCompDecoder::CloseChannel(pComposition, 3);
        DCompDecoder::Reset();
    }
}

// D7e2-D7e4: expressions and keyframe animations in 10240's commands: an expression from a property bag's value into
// another of its values, a keyframe animation into a visual's offset, with an expression among its resources; the
// expression's tracing cookie dropped. The application hears of the offset's changes, the animation's end and the
// expression's broken binding, through the channel's conversation.
TEST(Platform_10240_DCompExpressions)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(10240);
    CHECK(pFormat != nullptr);
    bool fFakes = FakeCoreMessaging::Install();
    CHECK(fFakes);
    if (!pFormat || !fFakes)
    {
        BindPlatformFakes();
        return;
    }
    using FakeCoreMessaging::WaitFor;
    const FakeCoreMessaging::Record &record = FakeCoreMessaging::GetRecord();
    AppMessages::Start();
    DCompDecoder::Reset();
    {
        Server server;
        if (!server.fReady)
            return;
        CComposition *pComposition = server.pComposition;
        const DCompStream::Format &format = *pFormat;
        const INT64 f = pComposition->m_qpcFrequency.QuadPart;
        const UINT64 qpcBegin = 5000000000ull;
        auto Frame = [&](double seconds) {
            pComposition->SetFrameTime(qpcBegin + static_cast<INT64>(seconds * f));
            pComposition->UpdateAnimations();
            pComposition->GetExpressionManager()->Update(pComposition);
        };
        HANDLE hSection = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, nullptr);
        BYTE *pb = hSection ? static_cast<BYTE *>(MapViewOfFile(hSection, FILE_MAP_WRITE, 0, 0, 4096)) : nullptr;
        CHECK(pb != nullptr);
        if (!pb)
            return;
        // The program at 0: the bag's property 1 (live, the cache's entry 0), times 2. The keyframes at 512: (0, 0, 0)
        // at 0 s, (10, 20, 30) at 1 s. The cache at 1024.
        const MilExpressionReferenceNode reference = {MilExpressionOp::Reference, 7, 1, {}, MilExpressionReference::Live,
                                                      0};
        const UINT rgProgram[3] = {MilExpressionOp::Scalar, 0x40000000, MilExpressionOp::Multiply};
        memcpy(pb, &reference, sizeof(reference));
        memcpy(pb + sizeof(reference), rgProgram, sizeof(rgProgram));
        MilKeyframe rgKeyframes[2] = {};
        rgKeyframes[0].valueKind = MilKeyframeValueKind::Vector3;
        rgKeyframes[1].time = 1.0f;
        rgKeyframes[1].valueKind = MilKeyframeValueKind::Vector3;
        rgKeyframes[1].rgf[0] = 10.0f;
        rgKeyframes[1].rgf[1] = 20.0f;
        rgKeyframes[1].rgf[2] = 30.0f;
        memcpy(pb + 512, rgKeyframes, sizeof(rgKeyframes));

        pComposition->SetFrameTime(qpcBegin);
        DCompDecoder::OpenChannel(pComposition, 3);
        // A visual 2, a section 3, a property bag 7 {1: 3.5, 2: 0}, an expression 8, a keyframe animation 9; the
        // conversation {5, item 1, kind 1, process 0xD04}.
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 2).U(8, 31));
        Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 3).U(8, 82));
        Send(pComposition, format, 3,
             KernelCommand(0xFB, 20).U(4, 3).Q(8, reinterpret_cast<UINT64>(hSection)).U(16, 4096));
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 7).U(8, 95)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 8).U(8, 90)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x12, 12).U(4, 9).U(8, 91)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xBE, 20).U(4, 7).U(8, 1).U(12, 0).F(16, 3.5f)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xBE, 20).U(4, 7).U(8, 2).U(12, 0).F(16, 0.0f)),
                 DCompDecoder::Decoded);
        // Both conversations attach: kind 0 (5) receives CNotificationResource / expression / property callbacks;
        // kind 1 (6) receives legacy CAnimation callbacks only.
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x17, 20).U(4, 5).U(8, 1).U(12, 0).U(16, 0xD04)),
                 DCompDecoder::Decoded);
        CHECK(WaitFor([&] { return record.attachedConversation == 5; }));
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0x17, 20).U(4, 6).U(8, 2).U(12, 1).U(16, 0xD04)),
                 DCompDecoder::Decoded);
        CHECK(WaitFor([&] { return record.attachedConversation == 6; }));
        // EXPRESSION_SETNODESINFO {section 3, 40 bytes at 0, a stack of 4; the cache: section 3, 72 bytes at 1024,
        // cleared, 1 entry; each frame; a scalar}, BASEEXPRESSION_SETTARGET {bag 7, property 2}, its tracing cookie,
        // NOTIFICATIONRESOURCE_SETCALLBACKID {11}.
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0xAC, 52).U(4, 8).U(8, 3).U(12, 40).U(16, 0).U(20, 4).U(24, 3).U(28, 72)
                          .U(32, 1024).U(36, 1).U(40, 1).U(44, 1).U(48, MilExpressionType::Scalar)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xA9, 32).U(4, 8).U(8, 1).U(12, 7).U(16, 2)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xAB, 12).U(4, 8).U(8, 0x1234)), DCompDecoder::Dropped);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xB2, 12).U(4, 8).U(8, 11)), DCompDecoder::Decoded);
        // KEYFRAMEANIMATION_SETKEYFRAMEDATA {vector3s, 2 at 512 of section 3}, ADDEXPRESSIONRESOURCES {1: 8},
        // SETTARGET {visual 2, its offset}, SETCALLBACKID {12}, UPDATEPLAYBACKSTATE {play, from qpcBegin}.
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0xAD, 40).U(4, 9).U(8, MilExpressionType::Vector3).U(12, 2).U(16, 3).U(20, 512)
                          .U(24, 96)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xAE, 16).U(4, 9).U(8, 1).U(12, 8)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0xA9, 32).U(4, 9).U(8, 1).U(12, 2).U(16, MilAnimatedProperty::VisualOffset)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xB2, 12).U(4, 9).U(8, 12)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xAF, 24).U(4, 9).U(8, 1).Q(12, qpcBegin)),
                 DCompDecoder::Decoded);
        // The visual's offset changes, to item 13 (0xB3: the property-change mask).
        CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xB2, 12).U(4, 2).U(8, 13)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 3,
                      KernelCommand(0xB3, 12).U(4, 2).U(8, 1u << MilAnimatedProperty::VisualOffset)),
                 DCompDecoder::Decoded);
        CloseHandle(hSection);      // KernelFrame's to close; the view keeps the section

        CMilVisual *pVisual = static_cast<CMilVisual *>(Resource(pComposition, 3, 2, TYPE_VISUAL));
        auto *pBag = static_cast<CMilPropertyBagDuce *>(Resource(pComposition, 3, 7, TYPE_PROPERTYBAG));
        CHECK(pVisual && pBag);
        if (pVisual && pBag)
        {
            Frame(0.0);
            CMilExpressionValue value;
            CHECK_EQ(pBag->GetSourcePropertyValue(2, &value), S_OK);
            CHECK_EQ(value.rgf[0], 7.0f);
            Frame(0.5);
            CHECK_NEAR(pVisual->m_layout.offsetY, 10.0f, 1e-3f);
            // The offset's change to {5, 13}: message 3, kind 2 (a vector3), the property, then its floats.
            CHECK(WaitFor([&] { return record.cSent == 1; }));
            const FakeCoreMessaging::Sent &moved = record.rgSent[0];
            CHECK(moved.conversation == 5 && moved.item == 13 && moved.message == 3 && moved.kind == 2);
            CHECK(moved.rgValue[0] == MilAnimatedProperty::VisualOffset && moved.cbBlob == 12);
            CHECK_NEAR(moved.rgf[2], 15.0f, 1e-3f);
            // At the end, the last offset, then the animation's to {5, 12}: message 0, kind 2, event 1 (completed),
            // the target's value.
            Frame(1.5);
            CHECK(WaitFor([&] { return record.cSent == 3; }));
            CHECK(record.rgSent[1].item == 13 && record.rgSent[1].rgf[0] == 10.0f);
            const FakeCoreMessaging::Sent &completed = record.rgSent[2];
            CHECK(completed.item == 12 && completed.message == 0 && completed.kind == 2);
            CHECK_EQ(completed.rgValue[0], static_cast<UINT>(MilExpressionEvent::Completed));
            CHECK(completed.cbBlob == 12 && completed.rgf[0] == 10.0f && completed.rgf[2] == 30.0f);
            // BASEEXPRESSION_SETBINDINGBROKEN: after the next frame's expressions, to {5, 11}: kind 0 (a scalar),
            // event 8, the bag's value as a double.
            CHECK_EQ(Send(pComposition, format, 3, KernelCommand(0xAA, 8).U(4, 8)), DCompDecoder::Decoded);
            Frame(2.0);
            CHECK(WaitFor([&] { return record.cSent == 4; }));
            const FakeCoreMessaging::Sent &broken = record.rgSent[3];
            CHECK(broken.item == 11 && broken.message == 0 && broken.kind == 0);
            CHECK_EQ(broken.rgValue[0], static_cast<UINT>(MilExpressionEvent::BindingBroken));
            CHECK_NEAR(broken.value, 7.0, 0.0);
        }
        UnmapViewOfFile(pb);

        CHECK_EQ(DCompDecoder::GetCounts().failed, 0ull);
        DCompDecoder::CloseChannel(pComposition, 3);
        DCompDecoder::Reset();
    }
    AppMessages::Stop();
    BindPlatformFakes();
}

// XAML's content through the decoder (D2d): a shared section of this process, a primitive group with its primitives,
// bounds and dirty rectangle, and a visual whose content it is, all in 10240's commands.
TEST(Platform_10240_DCompPrimitiveGroup)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(10240);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;
    PrimitiveBufferBuilder buffer;
    const float green[4] = {0.0f, 1.0f, 0.0f, 1.0f};
    buffer.State(1);
    buffer.Primitive(0.0f, 0.0f, 40.0f, 30.0f, PrimitiveBufferBuilder::c_identity, green);
    UINT cb = 0;
    HANDLE hSection = buffer.WriteSection(4096, 32, &cb);
    CHECK(hSection != nullptr);
    UINT64 h = reinterpret_cast<UINT64>(hSection);

    DCompDecoder::Reset();
    {
        Server server;
        if (!server.fReady)
            return;
        CComposition *pComposition = server.pComposition;
        const DCompStream::Format &format = *pFormat;
        DCompDecoder::OpenChannel(pComposition, 4);
        CHECK_EQ(Send(pComposition, format, 4, KernelCommand(0x12, 12).U(4, 1).U(8, 82)), DCompDecoder::Decoded);
        // SHAREDSECTION {section, size}; the handle stays ours (KernelFrame's on the VM).
        CHECK_EQ(Send(pComposition, format, 4,
                      KernelCommand(0xFB, 20).U(4, 1).U(8, static_cast<UINT>(h)).U(12, static_cast<UINT>(h >> 32))
                          .U(16, 4096)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 4, KernelCommand(0x12, 12).U(4, 2).U(8, 84)), DCompDecoder::Decoded);
        // ADDPRIMITIVES {section, size, offset}, SETBOUNDSRECT, SETDIRTYRECT {1} + a rectangle.
        CHECK_EQ(Send(pComposition, format, 4, KernelCommand(0x9B, 20).U(4, 2).U(8, 1).U(12, cb).U(16, 32)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 4,
                      KernelCommand(0xA1, 24).U(4, 2).F(8, 0.0f).F(12, 0.0f).F(16, 40.0f).F(20, 30.0f)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 4,
                      KernelCommand(0xA0, 28).U(4, 2).U(8, 1).F(12, 0.0f).F(16, 0.0f).F(20, 4.0f).F(24, 4.0f)),
                 DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 4, KernelCommand(0x12, 12).U(4, 3).U(8, 31)), DCompDecoder::Decoded);
        CHECK_EQ(Send(pComposition, format, 4, KernelCommand(0x31, 12).U(4, 3).U(8, 2)), DCompDecoder::Decoded);
        // CLEARSURFACERESOURCES (D2e).
        CHECK_EQ(Send(pComposition, format, 4, KernelCommand(0x9D, 8).U(4, 2)), DCompDecoder::Decoded);
        CloseHandle(hSection);

        CHECK_EQ(DCompDecoder::GetCounts().failed, 0ull);
        CMilPrimitiveGroupDuce *pGroup =
            static_cast<CMilPrimitiveGroupDuce *>(Resource(pComposition, 4, 2, TYPE_PRIMITIVEGROUP));
        CMilVisual *pVisual = static_cast<CMilVisual *>(Resource(pComposition, 4, 3, TYPE_VISUAL));
        CHECK(pGroup && pVisual);
        if (pGroup && pVisual)
        {
            CHECK_EQ(pGroup->m_cStates, 1u);
            CHECK_EQ(pGroup->m_cbPrimitives, 148u);
            CHECK_EQ(pGroup->GetBounds().right, 40.0f);
            CHECK_EQ(pGroup->GetBounds().bottom, 30.0f);
            CHECK(pVisual->m_pContent == pGroup);
        }
        DCompDecoder::CloseChannel(pComposition, 4);
        DCompDecoder::Reset();
    }
}

// D2f: a DirectComposition hwnd target under a window node, with dcomp's DWM channel calls faked (every target handle
// names the system channel's visual of the handle's kernel object: the test's events, mapped below). The bottom target's
// visual is not made yet when it attaches, and joins once the decoder makes it; the topmost one's is there already. Both
// lie over the client area, follow new bounds, and leave with their detach; every target handle is closed, and each
// reference's DWM batch is submitted at once (the kernel lets the reference go when that batch comes back).
namespace
{
HANDLE s_rghTargets[2];
UINT s_cDwmBatches;

LONG NTAPI FakeCreateDwmChannel(UINT *pChannel)
{
    *pChannel = 7;
    return 0;
}

LONG NTAPI FakeReferenceOnDwmChannel(UINT dwmChannel, HANDLE hResource, UINT type, UINT *pChannel, UINT *pHandle)
{
    if (dwmChannel != 7 || type != 31)
        return (LONG)0xC000000D;    // STATUS_INVALID_PARAMETER
    for (UINT i = 0; i < 2; ++i)
    {
        if (hResource == s_rghTargets[i])
        {
            *pChannel = 1;
            *pHandle = 5 + i;
            return 0;
        }
    }
    return (LONG)0xC0000008;        // STATUS_INVALID_HANDLE
}

LONG NTAPI FakeSubmitDwmBatch(UINT dwmChannel, UINT64 batch)
{
    CHECK_EQ(dwmChannel, 7u);
    CHECK_EQ(batch, 0ull);
    ++s_cDwmBatches;
    return 0;
}

bool IsHandleOpen(HANDLE h)
{
    DWORD flags;
    return GetHandleInformation(h, &flags) != FALSE;
}
}

TEST(Platform_10240_DCompTargets)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(10240);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppCreate = Platform::SlotForTests("ZwDCompositionCreateDwmChannel");
    void **ppReference = Platform::SlotForTests("ZwDCompositionReferenceSharedResourceOnDwmChannel");
    void **ppSubmit = Platform::SlotForTests("ZwDCompositionSubmitDWMBatch");
    CHECK(ppCreate && ppReference && ppSubmit);
    if (!ppCreate || !ppReference || !ppSubmit)
    {
        BindPlatformFakes();
        return;
    }
    *ppCreate = (void *)&FakeCreateDwmChannel;
    *ppReference = (void *)&FakeReferenceOnDwmChannel;
    *ppSubmit = (void *)&FakeSubmitDwmBatch;
    s_cDwmBatches = 0;
    DCompTargets::Reset();
    DCompDecoder::Reset();
    {
        Server server;
        if (server.fReady)
        {
            CComposition *pComposition = server.pComposition;
            DCompDecoder::OpenChannel(pComposition, 1);
            for (HANDLE &h : s_rghTargets)
                h = CreateEventW(nullptr, FALSE, FALSE, nullptr);

            Batch batch;
            batch.Create(1, TYPE_WINDOWNODE);
            MILCMD_WINDOWNODE_SETBOUNDS bounds = {MilCmdWindowNodeSetBounds, 1, {100, 100, 500, 400},
                                                  {110, 130, 490, 390}, {100, 100, 500, 400}};
            batch.Add(&bounds, sizeof(bounds));
            MILCMD_WINDOWNODE_ATTACHDCOMPTARGET bottom = {MilCmdWindowNodeAttachDCompTarget, 1, FALSE,
                                                          reinterpret_cast<UINT64>(s_rghTargets[0])};
            batch.Add(&bottom, sizeof(bottom));
            CHECK_EQ(batch.Submit(server), S_OK);
            CHECK(!IsHandleOpen(s_rghTargets[0]));
            CHECK_EQ(s_cDwmBatches, 1u);
            CWindowNode *pNode = static_cast<CWindowNode *>(server.Table()->GetResource(1, TYPE_WINDOWNODE));
            CHECK(pNode != nullptr);
            if (pNode)
            {
                CHECK_EQ(pNode->m_children.GetCount(), 0u);         // pending: the stream has not made it
                CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x12, 12).U(4, 6).U(8, 31)), DCompDecoder::Decoded);
                Batch topmost;
                MILCMD_WINDOWNODE_ATTACHDCOMPTARGET cmd = {MilCmdWindowNodeAttachDCompTarget, 1, TRUE,
                                                           reinterpret_cast<UINT64>(s_rghTargets[1])};
                topmost.Add(&cmd, sizeof(cmd));
                CHECK_EQ(topmost.Submit(server), S_OK);
                CHECK(!IsHandleOpen(s_rghTargets[1]));
                CHECK_EQ(s_cDwmBatches, 2u);
                CMilVisual *pTop = static_cast<CMilVisual *>(Resource(pComposition, 1, 6, TYPE_VISUAL));
                CHECK_EQ(pNode->m_children.GetCount(), 1u);     // its slot's visual, of the node's own
                CHECK(pTop && pNode->m_rgDCompTargets[1].pTarget == pTop);
                CHECK(pTop && pTop->m_pParent == pNode->m_rgDCompTargets[1].pVisual);

                // The bottom target's visual arrives: its slot goes below the topmost one. The slot's visual is placed
                // over the client area, from the content's origin; the target, in it, has the client area's size.
                CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x12, 12).U(4, 5).U(8, 31)), DCompDecoder::Decoded);
                CWindowNode::ResolvePendingDCompTargets();
                CMilVisual *pBottom = static_cast<CMilVisual *>(Resource(pComposition, 1, 5, TYPE_VISUAL));
                CMilVisual *rgpSlots[2] = {pNode->m_rgDCompTargets[0].pVisual, pNode->m_rgDCompTargets[1].pVisual};
                CHECK_EQ(pNode->m_children.GetCount(), 2u);
                CHECK(rgpSlots[0] && rgpSlots[1]);
                if (pBottom && pTop && rgpSlots[0] && pNode->m_children.GetCount() == 2)
                {
                    CHECK(pNode->m_children[0] == rgpSlots[0] && pNode->m_rgDCompTargets[0].pTarget == pBottom);
                    CHECK(pNode->m_children[1] == rgpSlots[1]);
                    CHECK(pBottom->m_pParent == rgpSlots[0]);
                    CHECK_EQ(rgpSlots[0]->m_offsetX, 10.0f);
                    CHECK_EQ(rgpSlots[0]->m_offsetY, 30.0f);
                    CHECK_EQ(pBottom->m_offsetX, 0.0f);
                    CHECK_EQ(pBottom->m_layout.layoutWidth, 380.0f);
                    CHECK_EQ(pBottom->m_layout.layoutHeight, 260.0f);
                }
                DCompDump::Dump();      // D2g's diagnostic walks both targets (its lines go to the log, if any)

                // A child window's node (D2h), as dwmredir connects it: its index counts the node's other children, so it
                // lands above the bottom target, and an index past them below the topmost one.
                Batch children;
                children.Create(7, TYPE_VISUAL);
                children.Create(8, TYPE_VISUAL);
                MILCMD_VISUAL_INSERTCHILDAT first = {MilCmdVisualInsertChildAt, 1, 7, 0};
                children.Add(&first, sizeof(first));
                MILCMD_VISUAL_INSERTCHILDAT past = {MilCmdVisualInsertChildAt, 1, 8, 5};
                children.Add(&past, sizeof(past));
                CHECK_EQ(children.Submit(server), S_OK);
                CHECK_EQ(pNode->m_children.GetCount(), 4u);
                if (pNode->m_children.GetCount() == 4)
                {
                    CHECK(pNode->m_children[0] == rgpSlots[0]);
                    CHECK(pNode->m_children[1] == server.Table()->GetResource(7, TYPE_VISUAL));
                    CHECK(pNode->m_children[2] == server.Table()->GetResource(8, TYPE_VISUAL));
                    CHECK(pNode->m_children[3] == rgpSlots[1]);
                }
                MILCMD_VISUAL_REMOVECHILD rgRemove[] = {{MilCmdVisualRemoveChild, 1, 7}, {MilCmdVisualRemoveChild, 1, 8}};
                Batch removed;
                removed.Add(&rgRemove[0], sizeof(rgRemove[0]));
                removed.Add(&rgRemove[1], sizeof(rgRemove[1]));
                CHECK_EQ(removed.Submit(server), S_OK);

                // The application's visuals under the targets (one each; the decoder puts a target's root there).
                Batch apps;
                apps.Create(11, TYPE_VISUAL);
                apps.Create(12, TYPE_VISUAL);
                CHECK_EQ(apps.Submit(server), S_OK);
                CMilVisual *rgpApps[2] = {static_cast<CMilVisual *>(server.Table()->GetResource(11, TYPE_VISUAL)),
                                          static_cast<CMilVisual *>(server.Table()->GetResource(12, TYPE_VISUAL))};
                CHECK(rgpApps[0] && rgpApps[1]);
                if (pBottom && pTop && rgpApps[0] && rgpApps[1])
                {
                    CHECK_EQ(pBottom->InsertChildAt(rgpApps[0], 0), S_OK);
                    CHECK_EQ(pTop->InsertChildAt(rgpApps[1], 0), S_OK);
                }

                // A clone of the node (D2h; dwmredir's GetClientNodeClone, for udwm's snapshots and peek), with a child of
                // its own and its bounds first, as dwmredir sends them: views of its own that draw the targets, below and
                // above the child, over the clone's client area; the targets stay with the node. A clip sent to the clone
                // is its view's.
                Batch cloned;
                cloned.Create(9, TYPE_WINDOWNODE);
                cloned.Create(10, TYPE_VISUAL);
                MILCMD_VISUAL_INSERTCHILDAT cloneChild = {MilCmdVisualInsertChildAt, 9, 10, 0};
                cloned.Add(&cloneChild, sizeof(cloneChild));
                MILCMD_WINDOWNODE_SETBOUNDS cloneBounds = {MilCmdWindowNodeSetBounds, 9, {100, 100, 500, 400},
                                                           {110, 130, 490, 390}, {100, 100, 500, 400}};
                cloned.Add(&cloneBounds, sizeof(cloneBounds));
                MILCMD_WINDOWNODE_COPYCOMPOSITOROWNEDRESOURCES copy = {MilCmdWindowNodeCopyCompositorOwnedResources, 9, 1};
                cloned.Add(&copy, sizeof(copy));
                struct
                {
                    RGNDATAHEADER rdh;
                    RECT rc;
                } cloneRegion = {{sizeof(RGNDATAHEADER), RDH_RECTANGLES, 1, sizeof(RECT), {0, 0, 10, 10}}, {0, 0, 10, 10}};
                MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP cloneClip = {MilCmdWindowNodeSetDCompTargetClip, 9, TRUE, TRUE};
                cloned.AddWithData(&cloneClip, sizeof(cloneClip), &cloneRegion, sizeof(cloneRegion));
                CHECK_EQ(cloned.Submit(server), S_OK);
                CWindowNode *pClone = static_cast<CWindowNode *>(server.Table()->GetResource(9, TYPE_WINDOWNODE));
                CHECK(pClone && pClone->m_children.GetCount() == 3);
                if (pClone && pClone->m_children.GetCount() == 3 && pBottom && pTop)
                {
                    CHECK(pClone->m_children[1] == server.Table()->GetResource(10, TYPE_VISUAL));
                    const CMilVisual *rgpTargets[2] = {pBottom, pTop};
                    for (UINT i = 0; i < 2; ++i)
                    {
                        CMilVisual *pView = pClone->m_children[i * 2];
                        CHECK(pView == pClone->m_rgDCompTargets[i].pVisual && !pClone->m_rgDCompTargets[i].pTarget);
                        CHECK(pView->m_pContent && pView->m_pContent->IsOfType(TYPE_RENDERDATA));
                        if (pView->m_pContent && pView->m_pContent->IsOfType(TYPE_RENDERDATA))
                        {
                            const CMilSlaveRenderData *pDraw = static_cast<CMilSlaveRenderData *>(pView->m_pContent);
                            CHECK(pDraw->m_resources.GetCount() == 2 && pDraw->m_resources[1] == rgpTargets[i]);
                        }
                        CHECK_EQ(pView->m_offsetX, 10.0f);
                        CHECK_EQ(pView->m_offsetY, 30.0f);
                        CHECK(pView->m_pClip == pClone->m_rgpDCompTargetClips[i]);
                    }
                    CHECK(pClone->m_rgpDCompTargetClips[0] == nullptr && pClone->m_rgpDCompTargetClips[1] != nullptr);
                    CHECK(pBottom->m_pParent == rgpSlots[0] && pTop->m_pParent == rgpSlots[1]);
                    CHECK(rgpApps[0]->m_pParent == pBottom && rgpApps[1]->m_pParent == pTop);

                    // The application takes its root away, a frame draws, and it sets a new one (SetRoot), through the
                    // target's command handlers as the decoder calls them (given the table the test's visuals are in):
                    // the view draws the target, so it shows the new root, and the target's change reaches it.
                    CMilVisual *pView = pClone->m_children[0];
                    Batch root;
                    root.Create(14, TYPE_VISUAL);
                    CHECK_EQ(root.Submit(server), S_OK);
                    const MILCMD_VISUAL_REMOVECHILD removeRoot = {MilCmdVisualRemoveChild, 5, 11};
                    CHECK_EQ(pBottom->ProcessRemoveChild(server.Table(), &removeRoot), S_OK);
                    pView->m_dirtyFlags = 0;                        // as a frame leaves it
                    const MILCMD_VISUAL_INSERTCHILDAT setRoot = {MilCmdVisualInsertChildAt, 5, 14, 0};
                    CHECK_EQ(pBottom->ProcessInsertChildAt(server.Table(), &setRoot), S_OK);
                    CHECK((pView->m_dirtyFlags & MilVisualDirtyFlags::Changed) != 0);
                    CHECK(pBottom->m_children.GetCount() == 1 &&
                          pBottom->m_children[0] == server.Table()->GetResource(14, TYPE_VISUAL));
                }

                // Each target's clip (D2g): the visible region of the client area in its space, one geometry of the
                // node's per target (the bottom one without the children of a WS_CLIPCHILDREN window, so it may differ);
                // none takes one off and leaves the other.
                struct
                {
                    RGNDATAHEADER rdh;
                    RECT rc;
                } rgRegions[2] = {{{sizeof(RGNDATAHEADER), RDH_RECTANGLES, 1, sizeof(RECT), {0, 0, 380, 260}},
                                   {0, 0, 380, 260}},
                                  {{sizeof(RGNDATAHEADER), RDH_RECTANGLES, 1, sizeof(RECT), {48, 275, 392, 315}},
                                   {48, 275, 392, 315}}};
                Batch clipped;
                for (UINT slot = 0; slot < 2; ++slot)
                {
                    MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP clip = {MilCmdWindowNodeSetDCompTargetClip, 1, slot ? TRUE : FALSE, TRUE};
                    clipped.AddWithData(&clip, sizeof(clip), &rgRegions[slot], sizeof(rgRegions[slot]));
                }
                CHECK_EQ(clipped.Submit(server), S_OK);
                CHECK(pNode->m_rgpDCompTargetClips[0] != nullptr && pNode->m_rgpDCompTargetClips[1] != nullptr);
                CHECK(pNode->m_rgpDCompTargetClips[0] != pNode->m_rgpDCompTargetClips[1]);
                if (rgpSlots[0] && rgpSlots[1] && pBottom && pTop)
                {
                    CHECK(rgpSlots[0]->m_pClip == pNode->m_rgpDCompTargetClips[0]);
                    CHECK(rgpSlots[1]->m_pClip == pNode->m_rgpDCompTargetClips[1]);
                    CHECK(pBottom->m_pClip == nullptr && pTop->m_pClip == nullptr);     // the targets have none of ours
                }
                for (UINT slot = 0; slot < 2; ++slot)
                {
                    if (!pNode->m_rgpDCompTargetClips[slot])
                        continue;
                    CShapeBase *pShape = nullptr;
                    CMilRectF rc;
                    CHECK_EQ(pNode->m_rgpDCompTargetClips[slot]->GetShapeData(&pShape), S_OK);
                    if (pShape && SUCCEEDED(pShape->GetTightBounds(rc)))
                    {
                        CHECK_EQ(rc.left, static_cast<float>(rgRegions[slot].rc.left));
                        CHECK_EQ(rc.top, static_cast<float>(rgRegions[slot].rc.top));
                        CHECK_EQ(rc.right, static_cast<float>(rgRegions[slot].rc.right));
                        CHECK_EQ(rc.bottom, static_cast<float>(rgRegions[slot].rc.bottom));
                    }
                }

                // A clone made now (udwm's snapshot as the window minimizes) keeps the clips and the place it was made
                // with, in geometries of its own: the node's clips change in place, and the visible region of a minimized
                // (or hidden) window is empty, as it moves away.
                Batch snapshot;
                snapshot.Create(13, TYPE_WINDOWNODE);
                MILCMD_WINDOWNODE_SETBOUNDS snapshotBounds = {MilCmdWindowNodeSetBounds, 13, {100, 100, 500, 400},
                                                              {110, 130, 490, 390}, {100, 100, 500, 400}};
                snapshot.Add(&snapshotBounds, sizeof(snapshotBounds));
                MILCMD_WINDOWNODE_COPYCOMPOSITOROWNEDRESOURCES snapshotCopy = {MilCmdWindowNodeCopyCompositorOwnedResources,
                                                                               13, 1};
                snapshot.Add(&snapshotCopy, sizeof(snapshotCopy));
                CHECK_EQ(snapshot.Submit(server), S_OK);
                CWindowNode *pSnapshot = static_cast<CWindowNode *>(server.Table()->GetResource(13, TYPE_WINDOWNODE));
                RGNDATAHEADER emptyRegion = {sizeof(RGNDATAHEADER), RDH_RECTANGLES, 0, 0, {0, 0, 0, 0}};
                Batch minimized;
                for (UINT slot = 0; slot < 2; ++slot)
                {
                    MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP clip = {MilCmdWindowNodeSetDCompTargetClip, 1, slot ? TRUE : FALSE, TRUE};
                    minimized.AddWithData(&clip, sizeof(clip), &emptyRegion, sizeof(emptyRegion));
                }
                MILCMD_WINDOWNODE_SETBOUNDS minimizedBounds = {MilCmdWindowNodeSetBounds, 1, {-32000, -32000, -31840, -31973},
                                                               {-31992, -31969, -31992, -31969}, {-32000, -32000, -31840, -31973}};
                minimized.Add(&minimizedBounds, sizeof(minimizedBounds));
                CHECK_EQ(minimized.Submit(server), S_OK);
                CHECK(pSnapshot && pSnapshot->m_children.GetCount() == 2);
                if (pSnapshot && pSnapshot->m_children.GetCount() == 2 && pBottom)
                {
                    CHECK_EQ(pBottom->m_layout.layoutWidth, 0.0f);      // the node's target: nothing left to show
                    for (UINT slot = 0; slot < 2; ++slot)
                    {
                        CMilVisual *pView = pSnapshot->m_children[slot];
                        CMilPathGeometryDuce *pClip = pSnapshot->m_rgpDCompTargetClips[slot];
                        CHECK(pClip != nullptr && pClip != pNode->m_rgpDCompTargetClips[slot]);
                        CHECK(pView->m_pClip == pClip);
                        CHECK_EQ(pView->m_offsetX, 10.0f);
                        CHECK_EQ(pView->m_offsetY, 30.0f);
                        CShapeBase *pShape = nullptr;
                        CMilRectF rc;
                        if (pClip && SUCCEEDED(pClip->GetShapeData(&pShape)) && pShape &&
                            SUCCEEDED(pShape->GetTightBounds(rc)))
                        {
                            CHECK_EQ(rc.left, static_cast<float>(rgRegions[slot].rc.left));
                            CHECK_EQ(rc.top, static_cast<float>(rgRegions[slot].rc.top));
                            CHECK_EQ(rc.right, static_cast<float>(rgRegions[slot].rc.right));
                            CHECK_EQ(rc.bottom, static_cast<float>(rgRegions[slot].rc.bottom));
                        }
                        else
                        {
                            CHECK(!"the snapshot's clip has its shape");
                        }
                    }
                }

                MILCMD_WINDOWNODE_SETDCOMPTARGETCLIP none = {MilCmdWindowNodeSetDCompTargetClip, 1, FALSE, FALSE};
                Batch unclipped;
                unclipped.AddWithData(&none, sizeof(none), nullptr, 0);
                CHECK_EQ(unclipped.Submit(server), S_OK);
                CHECK(pNode->m_rgpDCompTargetClips[0] == nullptr);
                CHECK(pNode->m_rgpDCompTargetClips[1] != nullptr);
                if (rgpSlots[0] && rgpSlots[1])
                {
                    CHECK(rgpSlots[0]->m_pClip == nullptr);
                    CHECK(rgpSlots[1]->m_pClip == pNode->m_rgpDCompTargetClips[1]);
                }

                // New bounds move both; a detach takes the topmost one away.
                Batch moved;
                MILCMD_WINDOWNODE_SETBOUNDS bounds2 = {MilCmdWindowNodeSetBounds, 1, {0, 0, 300, 200},
                                                       {0, 20, 300, 200}, {0, 0, 300, 200}};
                moved.Add(&bounds2, sizeof(bounds2));
                MILCMD_WINDOWNODE_DETACHDCOMPTARGET detach = {MilCmdWindowNodeDetachDCompTarget, 1, TRUE};
                moved.Add(&detach, sizeof(detach));
                CHECK_EQ(moved.Submit(server), S_OK);
                CHECK_EQ(pNode->m_children.GetCount(), 1u);
                CHECK(pNode->m_rgpDCompTargetClips[1] == nullptr);      // its clip went with it
                CHECK(!pNode->m_rgDCompTargets[1].pVisual && !pNode->m_rgDCompTargets[1].pTarget);
                if (pTop)
                    CHECK(pTop->m_pParent == nullptr && pTop->m_pClip == nullptr);
                if (rgpSlots[0] && pBottom)
                {
                    CHECK_EQ(rgpSlots[0]->m_offsetY, 20.0f);
                    CHECK_EQ(pBottom->m_layout.layoutHeight, 180.0f);
                }
            }
            DCompDecoder::CloseChannel(pComposition, 1);
        }
        DCompDecoder::Reset();
    }
    DCompTargets::Reset();
    BindPlatformFakes();
}

// IDCompositionDesktopDevice::CreateSurfaceFromHwnd: a decoded HWNDBITMAP shows the node of its window, made after it
// here, until the node is detached. As a visual's content its bounds are the node tree's without the node's own offset.
// A deleted bitmap leaves the window manager.
TEST(Platform_10240_DCompHwndBitmap)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(10240);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;
    DCompDecoder::Reset();
    {
        Server server(MilMarshalType::CrossThread);    // a window node is refused same-thread
        if (server.fReady)
        {
            CComposition *pComposition = server.pComposition;
            DCompDecoder::OpenChannel(pComposition, 1);
            const UINT64 hwnd = 0x10A2C;
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x12, 12).U(4, 3).U(8, 81)), DCompDecoder::Decoded);
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x91, 16).U(4, 3).Q(8, hwnd)), DCompDecoder::Decoded);
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x12, 12).U(4, 5).U(8, 31)), DCompDecoder::Decoded);
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x31, 12).U(4, 5).U(8, 3)), DCompDecoder::Decoded);
            CMilHwndBitmapDuce *pBitmap = static_cast<CMilHwndBitmapDuce *>(Resource(pComposition, 1, 3, TYPE_HWNDBITMAP));
            CMilVisual *pVisual = static_cast<CMilVisual *>(Resource(pComposition, 1, 5, TYPE_VISUAL));
            CHECK(pBitmap != nullptr && pVisual != nullptr);
            if (pBitmap && pVisual)
            {
                CHECK(pVisual->m_pContent == pBitmap);
                CHECK(pBitmap->GetNode() == nullptr);

                // The window's node at (100, 200), with a child of 50x40 at (5, 6) (a primitive: its bounds are its size).
                Batch batch;
                batch.Create(1, TYPE_WINDOWNODE);
                MILCMD_WINDOWNODE_CREATE create = {MilCmdWindowNodeCreate, 1, 0, hwnd, 0};
                batch.Add(&create, sizeof(create));
                MILCMD_VISUAL_SETOFFSET nodeOffset = {MilCmdVisualSetOffset, 1, 100.0, 200.0, 0.0};
                batch.Add(&nodeOffset, sizeof(nodeOffset));
                batch.Create(2, TYPE_VISUAL);
                batch.Create(4, TYPE_PRIMITIVE);
                MILCMD_VISUAL_SETCONTENT content = {MilCmdVisualSetContent, 2, 4};
                batch.Add(&content, sizeof(content));
                MILCMD_VISUAL_SETSIZE size = {MilCmdVisualSetSize, 2, 50.0, 40.0};
                batch.Add(&size, sizeof(size));
                MILCMD_VISUAL_SETOFFSET childOffset = {MilCmdVisualSetOffset, 2, 5.0, 6.0, 0.0};
                batch.Add(&childOffset, sizeof(childOffset));
                MILCMD_VISUAL_INSERTCHILDAT insert = {MilCmdVisualInsertChildAt, 1, 2, 0};
                batch.Add(&insert, sizeof(insert));
                CHECK_EQ(batch.Submit(server), S_OK);
                CWindowNode *pNode = static_cast<CWindowNode *>(server.Table()->GetResource(1, TYPE_WINDOWNODE));
                CHECK(pNode != nullptr && pBitmap->GetNode() == pNode);
                CMilRectF rc;
                CHECK_EQ(pVisual->GetContentBounds(nullptr, &rc, nullptr), S_OK);
                CHECK_EQ(rc.left, 5.0f);
                CHECK_EQ(rc.top, 6.0f);
                CHECK_EQ(rc.right, 55.0f);
                CHECK_EQ(rc.bottom, 46.0f);

                // The window goes: nothing to show.
                Batch detach;
                MILCMD_WINDOWNODE_DETACH cmdDetach = {MilCmdWindowNodeDetach, 1};
                detach.Add(&cmdDetach, sizeof(cmdDetach));
                CHECK_EQ(detach.Submit(server), S_OK);
                CHECK(pBitmap->GetNode() == nullptr);
                CHECK_EQ(pVisual->GetContentBounds(nullptr, &rc, nullptr), S_OK);
                CHECK(rc.right <= rc.left);
            }
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x13, 12).U(4, 5).U(8, 31)), DCompDecoder::Decoded);
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x13, 12).U(4, 3).U(8, 81)), DCompDecoder::Decoded);
            CHECK_EQ(server.pWindowManager->m_hwndBitmaps.GetCount(), 0u);
            DCompDecoder::CloseChannel(pComposition, 1);
        }
        DCompDecoder::Reset();
    }
}

// D5a: a visual of ours (udwm's thumbnail) in an application's tree, under the visual the application shares (the fakes
// above: a handle names the system channel's visual 5 or 6). The shared visual is made after the attach, as on the D0
// tapes: the visual joins it after the kernel frame that makes it, above its children; a second attach of the same visual
// replaces the first, at once when the shared visual is there. A shared visual the kernel deletes and replaces under its
// handle in one frame hands ours to the new one; one it deletes leaves ours waiting until its detach. A handle that names
// nothing attaches nothing, and every handle is closed. Windows 7 has no
// shared visuals: there the command only closes the handle.
TEST(Platform_10240_SharedVisuals)
{
    const DCompStream::Format *pFormat = DCompStream::ForBuild(10240);
    CHECK(pFormat != nullptr);
    if (!pFormat)
        return;
    Platform::SetOsBuildForTests(Platform::c_build10240);
    void **ppCreate = Platform::SlotForTests("ZwDCompositionCreateDwmChannel");
    void **ppReference = Platform::SlotForTests("ZwDCompositionReferenceSharedResourceOnDwmChannel");
    void **ppSubmit = Platform::SlotForTests("ZwDCompositionSubmitDWMBatch");
    CHECK(ppCreate && ppReference && ppSubmit);
    if (!ppCreate || !ppReference || !ppSubmit)
    {
        BindPlatformFakes();
        return;
    }
    *ppCreate = (void *)&FakeCreateDwmChannel;
    *ppReference = (void *)&FakeReferenceOnDwmChannel;
    *ppSubmit = (void *)&FakeSubmitDwmBatch;
    s_cDwmBatches = 0;
    DCompTargets::Reset();
    DCompDecoder::Reset();
    {
        Server server;
        if (server.fReady)
        {
            CComposition *pComposition = server.pComposition;
            DCompDecoder::OpenChannel(pComposition, 1);
            for (HANDLE &h : s_rghTargets)
                h = CreateEventW(nullptr, FALSE, FALSE, nullptr);

            // Attached before the shared visual exists: pending.
            Batch batch;
            batch.Create(1, TYPE_VISUAL);
            MILCMD_VISUAL_ATTACHTOSHAREDVISUAL attach = {MilCmdVisualAttachToSharedVisual, 1,
                                                         reinterpret_cast<UINT64>(s_rghTargets[0])};
            batch.Add(&attach, sizeof(attach));
            CHECK_EQ(batch.Submit(server), S_OK);
            CHECK(!IsHandleOpen(s_rghTargets[0]));
            CHECK_EQ(s_cDwmBatches, 1u);
            CMilVisual *pOurs = static_cast<CMilVisual *>(server.Table()->GetResource(1, TYPE_VISUAL));
            CHECK(pOurs != nullptr);
            CHECK_EQ(SharedVisuals::Count(), 1u);
            CHECK_EQ(SharedVisuals::PendingCount(), 1u);
            if (pOurs)
                CHECK(pOurs->m_pParent == nullptr);

            // The application's frame makes it, with a child of its own: ours goes on top.
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x12, 12).U(4, 5).U(8, 31)), DCompDecoder::Decoded);
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x12, 12).U(4, 7).U(8, 31)), DCompDecoder::Decoded);
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x34, 16).U(4, 5).U(8, 7).U(12, 0)),
                     DCompDecoder::Decoded);
            SharedVisuals::ResolvePending();
            CMilVisual *pShared = static_cast<CMilVisual *>(Resource(pComposition, 1, 5, TYPE_VISUAL));
            CMilVisual *pTheirs = static_cast<CMilVisual *>(Resource(pComposition, 1, 7, TYPE_VISUAL));
            CHECK(pShared && pTheirs);
            CHECK_EQ(SharedVisuals::PendingCount(), 0u);
            if (pShared && pTheirs && pOurs)
            {
                CHECK(pOurs->m_pParent == pShared);
                CHECK_EQ(pShared->m_children.GetCount(), 2u);
                if (pShared->m_children.GetCount() == 2)
                {
                    CHECK(pShared->m_children[0] == pTheirs);
                    CHECK(pShared->m_children[1] == pOurs);
                }
            }

            // Attached again to a shared visual not made yet: out of the first, pending on the second.
            Batch again;
            MILCMD_VISUAL_ATTACHTOSHAREDVISUAL attach2 = {MilCmdVisualAttachToSharedVisual, 1,
                                                          reinterpret_cast<UINT64>(s_rghTargets[1])};
            again.Add(&attach2, sizeof(attach2));
            CHECK_EQ(again.Submit(server), S_OK);
            CHECK(!IsHandleOpen(s_rghTargets[1]));
            CHECK_EQ(SharedVisuals::Count(), 1u);
            CHECK_EQ(SharedVisuals::PendingCount(), 1u);
            if (pShared && pOurs)
            {
                CHECK(pOurs->m_pParent == nullptr);
                CHECK_EQ(pShared->m_children.GetCount(), 1u);
            }

            // Back to the first, which exists: attached at once.
            s_rghTargets[0] = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            attach.hShared = reinterpret_cast<UINT64>(s_rghTargets[0]);
            Batch back;
            back.Add(&attach, sizeof(attach));
            CHECK_EQ(back.Submit(server), S_OK);
            CHECK(!IsHandleOpen(s_rghTargets[0]));
            CHECK_EQ(SharedVisuals::PendingCount(), 0u);
            if (pShared && pOurs)
                CHECK(pOurs->m_pParent == pShared);

            // The kernel deletes the shared visual and gives its handle to a new one in the same frame (a stale handle:
            // Alt+Tab's next thumbnail, whose registration reached the DWM before that frame): after the frame, ours is
            // under the new one.
            pShared->AddRef();
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x13, 12).U(4, 5).U(8, 31)), DCompDecoder::Decoded);
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x12, 12).U(4, 5).U(8, 31)), DCompDecoder::Decoded);
            SharedVisuals::ResolvePending();
            CMilVisual *pNewShared = static_cast<CMilVisual *>(Resource(pComposition, 1, 5, TYPE_VISUAL));
            CHECK(pNewShared != nullptr && pNewShared != pShared);
            CHECK_EQ(SharedVisuals::PendingCount(), 0u);
            if (pNewShared && pOurs)
                CHECK(pOurs->m_pParent == pNewShared);
            if (pShared)
                pShared->Release();
            pShared = pNewShared;

            // The application deletes its shared visual: after the frame ours is out of it, waiting, until the detach.
            CHECK_EQ(Send(pComposition, *pFormat, 1, KernelCommand(0x13, 12).U(4, 5).U(8, 31)), DCompDecoder::Decoded);
            SharedVisuals::ResolvePending();
            CHECK_EQ(SharedVisuals::Count(), 1u);
            CHECK_EQ(SharedVisuals::PendingCount(), 1u);
            if (pOurs)
                CHECK(pOurs->m_pParent == nullptr);
            Batch detach;
            MILCMD_VISUAL_DETACHFROMSHAREDVISUAL cmd = {MilCmdVisualDetachFromSharedVisual, 1};
            detach.Add(&cmd, sizeof(cmd));
            CHECK_EQ(detach.Submit(server), S_OK);
            CHECK_EQ(SharedVisuals::Count(), 0u);
            if (pOurs)
                CHECK(pOurs->m_pParent == nullptr);

            // A handle that names no shared visual: nothing attached, the handle closed, the command a success. (The
            // fakes forget the closed handles first: a new one may take a closed one's value.)
            s_rghTargets[0] = s_rghTargets[1] = nullptr;
            HANDLE hStray = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            attach.hShared = reinterpret_cast<UINT64>(hStray);
            Batch stray;
            stray.Add(&attach, sizeof(attach));
            CHECK_EQ(stray.Submit(server), S_OK);
            CHECK(!IsHandleOpen(hStray));
            CHECK_EQ(SharedVisuals::Count(), 0u);

            // Windows 7: no shared visuals.
            Platform::SetOsBuildForTests(7601);
            HANDLE hWin7 = CreateEventW(nullptr, FALSE, FALSE, nullptr);
            attach.hShared = reinterpret_cast<UINT64>(hWin7);
            Batch win7;
            win7.Add(&attach, sizeof(attach));
            CHECK_EQ(win7.Submit(server), S_OK);
            CHECK(!IsHandleOpen(hWin7));
            CHECK_EQ(SharedVisuals::Count(), 0u);
            Platform::SetOsBuildForTests(Platform::c_build10240);

            SharedVisuals::Reset();
            DCompDecoder::CloseChannel(pComposition, 1);
        }
        DCompDecoder::Reset();
    }
    DCompTargets::Reset();
    BindPlatformFakes();
}
