// PORT10: the DirectComposition decoder (DCompDecoder.h; docs/dcomp-plan.md §5.1, D2).

#include "platform/DCompDecoder.h"

#include <string.h>

#include "CComposition.h"
#include "CMILRefCountBase.h"
#include "CMilAnimationDuce.h"
#include "CMilExpressionValue.h"
#include "CMilSharedSectionDuce.h"
#include "CMilVisual.h"
#include "CMilSlaveHandleTable.h"
#include "CSlaveHWndRenderTarget.h"
#include "IMilServerChannel.h"
#include "MilProperties.h"
#include "SharedVisuals.h"
#include "WPF.h"
#include "platform/AppMessages.h"
#include "platform/DCompDump.h"
#include "platform/Log.h"
#include "platform/Platform.h"

namespace
{
using namespace DCompDecoder;
using namespace DCompStream;

const UINT c_cMaxChannels = 0x10000 - DCompDecoder::c_firstChannelId;
const UINT c_cOpcodeSlots = 705;            // the build's opcodes 0..703 (19041 reaches 0x2A2), then the others
const UINT c_cTypeSlots = 256;              // the build's resource types 0..254 (19041 reaches 205), then the others
const UINT c_cMaxLogged = 40;

// A MilExpressionType's kind in CoreMessaging's messages (D7e4, AppMessages.h): 0 a scalar .. 5 a 4x4 matrix; ~0u for
// none.
UINT ValueKind(UINT valueType)
{
    switch (valueType)
    {
    case MilExpressionType::Scalar: return 0;
    case MilExpressionType::Vector2: return 1;
    case MilExpressionType::Vector3: return 2;
    case MilExpressionType::Vector4: return 3;
    case MilExpressionType::Matrix3x2: return 4;
    case MilExpressionType::Matrix4x4: return 5;
    default: return ~0u;
    }
}

// A composition input sink's queue for an input: its type, 0 for none, and the window it routes to. 19041 win32kbase
// NtQueryCompositionInputQueueAndTransform (0x1C0073480; the DWM's only; CInputSink::QueryInputQueueForInputType
// 0x1C007377C): {type, pad, window @+8, routing} in 56 bytes, the sink's transform in 64. The input types are the kernel's
// (dwmcore CInputSinkStruct::GetInputType 0x18001D958): 1 the mouse, the first queue, where
// CVisualMarshaler::RedirectMouseToHwnd (0x1C009B7A8) puts its window; 3 touch; 4 a pen.
typedef LONG(WINAPI *PFN_QueryInputQueueAndTransform)(HANDLE hSink, UINT inputType, void *pQueue, void *pTransform);

UINT QueryInputSinkQueue(HANDLE hSink, UINT inputType, HWND *phwnd)
{
    *phwnd = nullptr;
    PFN_QueryInputQueueAndTransform pfn =
        PLATFORM_CALL(QueryCompositionInputQueueAndTransform, PFN_QueryInputQueueAndTransform);
    if (!hSink || !pfn)
        return 0;
    BYTE queue[56] = {};
    BYTE transform[64] = {};
    if (pfn(hSink, inputType, queue, transform) < 0)
        return 0;
    memcpy(phwnd, queue + 8, sizeof(*phwnd));
    UINT type;
    memcpy(&type, queue, sizeof(type));
    return type;
}

// A kernel channel's server end: no connection, so no flushes reach a client. Its animations' and WinRT expressions'
// notifications go to the application's two CoreMessaging conversations (D3, AppMessages.h) once CHANNEL_SETCALLBACKID
// / CHANNEL_SETCONNECTIONID named them: kind 0 for CNotificationResource (CBaseExpression / CPropertyChangeResource,
// WinRT Compositor), kind != 0 for legacy CAnimation (10240 CComposition::Channel_SetCallbackId 0x18004C324, 19041
// CComposition::Channel_SetConnectionId 0x1800D507C).
class KernelChannel : public IMilServerChannel, public CMILRefCountBase
{
public:
    KernelChannel(CComposition *pComposition, CMilSlaveHandleTable *pTable)
        : m_pComposition(pComposition), m_pTable(pTable), m_notificationConversation(0), m_animationConversation(0)
    {
        m_cRef = 1;
    }
    ~KernelChannel() override { m_pTable->Release(); }

    void SetConversation(bool fAnimation, UINT64 conversation)
    {
        if (fAnimation)
            m_animationConversation = conversation;
        else
            m_notificationConversation = conversation;
    }

    HRESULT PostMessageToChannel(const MIL_MESSAGE *pMessage) override
    {
        if (pMessage->type == MilMessageClass::AnimationTimeEvent)
        {
            if (m_animationConversation)
            {
                AppMessages::SendTimeEvent(m_animationConversation, pMessage->animationTimeEvent.callbackId,
                                           pMessage->animationTimeEvent.rgValue[0],
                                           pMessage->animationTimeEvent.rgValue[1]);
            }
        }
        else if (pMessage->type == MilMessageClass::AnimationHandoffValue)
        {
            if (m_animationConversation)
            {
                AppMessages::SendHandoffValue(m_animationConversation, pMessage->animationHandoffValue.callbackId,
                                              pMessage->animationHandoffValue.value);
            }
        }
        else if (pMessage->type == MilMessageClass::ExpressionStateChange)
        {
            // The value's floats are copied here (they last as long as the call); its kind is the value type's place
            // among scalar, vector2-4, 3x2 and 4x4 matrix.
            if (m_notificationConversation)
            {
                const auto &change = pMessage->expressionStateChange;
                UINT kind = ValueKind(change.valueType);
                if (kind != ~0u)
                {
                    AppMessages::SendStateChange(m_notificationConversation, change.callbackId,
                                                 static_cast<int>(change.event), kind, change.pValue,
                                                 GetExpressionTypeChannelCount(change.valueType));
                }
            }
        }
        else if (pMessage->type == MilMessageClass::PropertyChange)
        {
            if (m_notificationConversation)
            {
                const auto &change = pMessage->propertyChange;
                UINT kind = ValueKind(change.valueType);
                if (kind == 1 || kind == 2)
                {
                    AppMessages::SendPropertyChange(m_notificationConversation, change.callbackId, change.property,
                                                    kind, change.rgf, GetExpressionTypeChannelCount(change.valueType));
                }
            }
        }
        else if (pMessage->type == MilMessageClass::InteractionTrackerChange)
        {
            if (m_notificationConversation)
            {
                const auto &change = pMessage->interactionTrackerChange;
                const MilInteractionTrackerValues *p = change.pValues;
                AppMessages::SendTrackerChange(m_notificationConversation, change.callbackId, change.callback,
                                               change.requestId, p ? p->rgrgf[0] : nullptr,
                                               (p ? (p->fPositionRests ? 1 : 0) | (p->fScaleRests ? 2 : 0) |
                                                        (p->fImpulse ? 4 : 0)
                                                  : 0) |
                                                   (change.fFromBinding ? 8 : 0));
            }
        }
        return S_OK;
    }
    void SignalFinishedFlush(HRESULT hr) override { UNREFERENCED_PARAMETER(hr); }
    CMilSlaveHandleTable *GetChannelTable() override { return m_pTable; }
    CComposition *GetComposition() override { return m_pComposition; }
    void SetServerSideFlushEvent(HANDLE hEvent) override { UNREFERENCED_PARAMETER(hEvent); }
    MilMarshalType::Enum GetMarshalType() override { return m_pComposition->GetMarshalType(); }
    ULONG AddRef() override { return CMILRefCountBase::AddRef(); }
    ULONG Release() override { return CMILRefCountBase::Release(); }
    HRESULT SubmitBatch(CMilCommandBatch **ppBatch) override
    {
        UNREFERENCED_PARAMETER(ppBatch);
        return E_NOTIMPL;
    }

private:
    CComposition *m_pComposition;
    CMilSlaveHandleTable *m_pTable;         // a reference
    UINT64 m_notificationConversation;      // kind 0: CNotificationResource / WinRT Compositor, 0: none
    UINT64 m_animationConversation;         // kind != 0: legacy CAnimation, 0: none
};

CComposition *s_pComposition;               // a reference while channels are open on it
KernelChannel **s_rgpChannels;              // by kernel channel id
UINT s_cChannelSlots;
BYTE *s_pbCommand;                          // the command being built
UINT s_cbCommandBuffer;

DCompDecoder::Counts s_counts;
UINT64 s_rgUnsupported[c_cOpcodeSlots];
UINT64 s_rgFailed[c_cOpcodeSlots];
UINT64 s_rgUnknown[c_cOpcodeSlots];
UINT s_rgLastLine[c_cOpcodeSlots];
UINT64 s_rgUncreatedType[c_cTypeSlots];     // creations of each build type the decoder does not create
UINT s_cLogged;

UINT Slot(UINT opcode)
{
    return opcode < c_cOpcodeSlots - 1 ? opcode : c_cOpcodeSlots - 1;
}

UINT TypeSlot(UINT type)
{
    return type < c_cTypeSlots - 1 ? type : c_cTypeSlots - 1;
}

UINT U32(const BYTE *p)
{
    UINT u;
    memcpy(&u, p, sizeof(u));
    return u;
}

// The first problems are logged, not every one.
bool ShouldLog()
{
    return s_cLogged++ < c_cMaxLogged;
}

KernelChannel *Find(UINT channel)
{
    return channel < s_cChannelSlots ? *(s_rgpChannels + channel) : nullptr;
}

void Close(UINT channel)
{
    KernelChannel *pChannel = Find(channel);
    if (!pChannel)
        return;
    pChannel->GetChannelTable()->ReleaseHandleTableEntries(s_pComposition);
    HRESULT hr = s_pComposition->DetachDecoderChannel(DCompDecoder::c_firstChannelId + channel);
    if (FAILED(hr) && ShouldLog())
        PlatformLog::Write(L"dcomp: detaching channel %u failed 0x%08X", channel, (UINT)hr);
    pChannel->Release();
    *(s_rgpChannels + channel) = nullptr;
}

// Detaches every channel from the composition they were opened on. The DWM's visuals in their shared visuals (D5a) let go
// of them first.
void CloseAll()
{
    SharedVisuals::Reset();
    for (UINT i = 0; i < s_cChannelSlots; ++i)
        Close(i);
    if (s_pComposition)
        s_pComposition->Release();
    s_pComposition = nullptr;
}

// The composition the channels live on: a new one (another desktop composition) loses the old one's channels.
void UseComposition(CComposition *pComposition)
{
    if (pComposition == s_pComposition)
        return;
    if (s_pComposition)
    {
        PlatformLog::Write(L"dcomp: the desktop composition changed; its channels are gone");
        CloseAll();
    }
    s_pComposition = pComposition;
    s_pComposition->AddRef();
}

KernelChannel *Open(UINT channel)
{
    if (channel >= c_cMaxChannels)
    {
        if (ShouldLog())
            PlatformLog::Write(L"dcomp: channel %u is out of range", channel);
        return nullptr;
    }
    if (channel >= s_cChannelSlots)
    {
        UINT cSlots = s_cChannelSlots ? s_cChannelSlots : 64;
        while (cSlots <= channel)
            cSlots *= 2;
        void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(KernelChannel *) * cSlots);
        if (!pv)
            return nullptr;
        if (s_rgpChannels)
        {
            memcpy(pv, s_rgpChannels, sizeof(KernelChannel *) * s_cChannelSlots);
            WPF::g_pProcessHeap->Free(s_rgpChannels);
        }
        s_rgpChannels = static_cast<KernelChannel **>(pv);
        s_cChannelSlots = cSlots;
    }
    Close(channel);         // the kernel reuses a closed channel's id

    CMilSlaveHandleTable *pTable = HeapNew<CMilSlaveHandleTable>();
    if (!pTable)
        return nullptr;
    pTable->AddRef();
    KernelChannel *pChannel = HeapNew<KernelChannel>(s_pComposition, pTable);
    if (!pChannel)
    {
        pTable->Release();
        return nullptr;
    }
    HRESULT hr = s_pComposition->AttachDecoderChannel(DCompDecoder::c_firstChannelId + channel, pChannel);
    if (FAILED(hr))
    {
        if (ShouldLog())
            PlatformLog::Write(L"dcomp: attaching channel %u failed 0x%08X", channel, (UINT)hr);
        pChannel->Release();
        return nullptr;
    }
    *(s_rgpChannels + channel) = pChannel;
    ++s_counts.opened;
    return pChannel;
}

BYTE *CommandBuffer(UINT cb)
{
    if (cb > s_cbCommandBuffer)
    {
        UINT cbNew = cb < 256 ? 256 : (cb + 255) & ~255u;
        void *pv = WPF::g_pProcessHeap->Alloc(cbNew);
        if (!pv)
            return nullptr;
        if (s_pbCommand)
            WPF::g_pProcessHeap->Free(s_pbCommand);
        s_pbCommand = static_cast<BYTE *>(pv);
        s_cbCommandBuffer = cbNew;
    }
    return s_pbCommand;
}

// Runs our command on our channel; a failed check is counted with its line, under the build's opcode.
HRESULT Run(KernelChannel *pChannel, UINT opcode, const BYTE *pbOurs, UINT cbOurs)
{
    UINT line = 0;
    HRESULT hr = s_pComposition->ProcessDecodedCommand(pChannel, pbOurs, cbOurs, &line);
    ++s_counts.decoded;
    if (FAILED(hr))
    {
        ++s_counts.failed;
        ++*(s_rgFailed + Slot(opcode));
        *(s_rgLastLine + Slot(opcode)) = line;
        if (ShouldLog())
            PlatformLog::Write(L"dcomp: command 0x%X failed 0x%08X (line %u)", opcode, (UINT)hr, line);
    }
    return hr;
}

// One command of an application channel's batch, with its row and the channel it runs on.
struct Command
{
    const Format &format;
    const OpRow &row;
    KernelChannel *pChannel;
    UINT channel;
    UINT opcode;
    const BYTE *pCommand;
    UINT cbCommand;

    UINT UInt(UINT ib) const { return U32(pCommand + ib); }
    UINT Handle() const { return UInt(4); }
    UINT BlobSize() const { return cbCommand - row.cbCommand; }
};

HRESULT Run(const Command &c, const BYTE *pbOurs, UINT cbOurs)
{
    return Run(c.pChannel, c.opcode, pbOurs, cbOurs);
}

template <typename T>
HRESULT Run(const Command &c, const T &ours)
{
    return Run(c, reinterpret_cast<const BYTE *>(&ours), sizeof(ours));
}

void CountUnsupported(UINT opcode)
{
    ++s_counts.unsupported;
    ++*(s_rgUnsupported + Slot(opcode));
}

// Our command of the row's size, with room for the blob: our opcode and the handle, the rest zero. nullptr without memory.
BYTE *BeginCommand(const Command &c)
{
    BYTE *pb = CommandBuffer(c.row.cbOurs + c.BlobSize());
    if (!pb)
        return nullptr;
    memset(pb, 0, c.row.cbOurs);
    memcpy(pb, &c.row.ourOpcode, sizeof(UINT));
    memcpy(pb + 4, c.pCommand + 4, sizeof(UINT));
    return pb;
}

// Copies the row's moves from iFirst on and the blob into our command, and runs it.
Result RunWithMoves(const Command &c, BYTE *pb, UINT iFirst)
{
    for (UINT i = iFirst; i < ARRAYSIZE(c.row.rgMoves); ++i)
    {
        const Move &move = c.row.rgMoves[i];
        if (move.cb)
            memcpy(pb + move.ibTo, c.pCommand + move.ibFrom, move.cb);
    }
    const UINT cbBlob = c.BlobSize();
    if (cbBlob)
        memcpy(pb + c.row.cbOurs, c.pCommand + c.row.cbCommand, cbBlob);
    Run(c, pb, c.row.cbOurs + cbBlob);
    return Decoded;
}

// ---- one function per action of the rows (DCompStream.h) -----------------------------------------------------------

// {conversation, item, kind, process id} (10240's CComposition::Channel_SetCallbackId 0x18004C324): attach
// both kind 0 (CNotificationResource / WinRT Compositor) and kind != 0 (legacy CAnimation); skipping kind 0
// drops expression/property callbacks and leaves the client's ALPC connection pending on teardown.
Result DecodeCallbackId(const Command &c)
{
    UINT conversation = c.UInt(4);
    bool fAnimation = c.UInt(12) != 0;
    AppMessages::AttachClient(conversation, c.UInt(16));
    c.pChannel->SetConversation(fAnimation, conversation);
    ++s_counts.decoded;
    return Decoded;
}

// 19041 CHANNEL_SETCONNECTIONID {pad @+4, UINT64 connectionId @+8, BYTE kind @+16, UINT pid @+20}
// (19041 dwmcore CComposition::Channel_SetConnectionId 0x1800D507C): attach both kind 0 (WinRT Compositor /
// CNotificationResource, CChannelContext+68) and kind != 0 (legacy CAnimation, CChannelContext+72).
Result DecodeConnectionId(const Command &c)
{
    UINT64 connectionId;
    memcpy(&connectionId, c.pCommand + 8, sizeof(connectionId));
    bool fAnimation = c.pCommand[16] != 0;
    AppMessages::AttachClient(connectionId, c.UInt(20));
    c.pChannel->SetConversation(fAnimation, connectionId);
    ++s_counts.decoded;
    return Decoded;
}

// 19041 COMPILEDEFFECTTEMPLATE (32B): the description's section and size.
Result DecodeCompiledEffect(const Command &c)
{
    MILCMD_EFFECTTEMPLATE command = {c.row.ourOpcode, c.Handle(), c.UInt(8), c.UInt(12), c.UInt(16)};
    Run(c, command);
    return Decoded;
}

// COMPILEDEFFECTTEMPLATE's event at +24 (+28 of the item), which the kernel opens in this process and KernelFrame closes
// (rgOwned): clients wait on it for the effect's compilation, after which the description's memory is theirs again.
void SignalEffectCompiled(const BYTE *pCommand)
{
    HANDLE hEvent = nullptr;
    memcpy(&hEvent, pCommand + 24, sizeof(hEvent));
    if (hEvent)
        SetEvent(hEvent);
}

// {handle, type} (10240, 12B) or {handle} (19041 delete, 8B): OpenDWM's type, or nothing for a type the
// decoder does not create. A created resource gets the build's defaults (DCompStream::TypeRow).
Result DecodeCreateOrDelete(const Command &c)
{
    BYTE *pb = BeginCommand(c);
    if (!pb)
        return Dropped;
    const TypeRow *pType = nullptr;
    UINT ourType = TYPE_NULL;
    if (c.row.action == ActDelete && c.row.cbCommand == 8)
    {
        ourType = c.pChannel->GetChannelTable()->GetObjectType(c.Handle());
        if (ourType == TYPE_NULL)
        {
            ++s_counts.uncreated;
            return Dropped;
        }
    }
    else
    {
        pType = c.format.FindType(c.UInt(8));
        if (!pType)
        {
            // Every command on it is dropped too, and a brush or visual that names it shows nothing: the first of
            // each type is logged.
            ++s_counts.uncreated;
            if (!s_rgUncreatedType[TypeSlot(c.UInt(8))]++)
                PlatformLog::Write(L"dcomp: resource type %u is not created (first: channel %u handle %u)",
                                   c.UInt(8), c.channel, c.Handle());
            return Dropped;
        }
        ourType = pType->ourType;
    }
    memcpy(pb + 8, &ourType, sizeof(UINT));
    HRESULT hr = Run(c, pb, c.row.cbOurs);
    if (SUCCEEDED(hr) && c.row.action == ActCreate && pType && pType->pInit)
    {
        BYTE *pbInit = CommandBuffer(pType->cbInit);
        if (pbInit)
        {
            memcpy(pbInit, pType->pInit, pType->cbInit);
            memcpy(pbInit + 4, c.pCommand + 4, sizeof(UINT));
            Run(c, pbInit, pType->cbInit);
        }
    }
    return Decoded;
}

// {source channel, source handle, handle here}: run on the source channel as {handle, target channel,
// duplicate}. A resource the decoder did not create is not there to duplicate.
Result DecodeDuplicate(const Command &c)
{
    BYTE *pb = BeginCommand(c);
    if (!pb)
        return Dropped;
    UINT source = c.UInt(4);
    UINT hSource = c.UInt(8);
    KernelChannel *pSource = Find(source);
    if (!pSource || pSource->GetChannelTable()->GetObjectType(hSource) == TYPE_NULL)
    {
        ++s_counts.uncreated;
        if (ShouldLog())
            PlatformLog::Write(L"dcomp: duplicate of channel %u handle %u to channel %u handle %u dropped: %s",
                               source, hSource, c.channel, c.UInt(12),
                               pSource ? L"no resource there" : L"no such channel");
        return Dropped;
    }
    UINT target = c_firstChannelId + c.channel;
    memcpy(pb + 4, &hSource, sizeof(UINT));
    memcpy(pb + 8, &target, sizeof(UINT));
    memcpy(pb + 12, c.pCommand + 12, sizeof(UINT));
    Run(pSource, c.opcode, pb, c.row.cbOurs);
    return Decoded;
}

// Commands targeting an uncreated resource are dropped with it (DCompStream.h ActCreate). A copy whose first move gives our
// command another handle goes to that one.
bool TargetExists(const Command &c)
{
    const Move &first = c.row.rgMoves[0];
    const bool fOtherHandle = c.row.action == ActCopy && first.cb && first.ibTo == 4;
    return c.pChannel->GetChannelTable()->GetObjectType(c.UInt(fOtherHandle ? first.ibFrom : 4)) != TYPE_NULL;
}

Result DecodeCopy(const Command &c)
{
    BYTE *pb = BeginCommand(c);
    return pb ? RunWithMoves(c, pb, 0) : Dropped;
}

// {left, top, right, bottom} floats at +8: {x, y, width, height} doubles at +8. Then the radii, always, so that
// square corners replace rounded ones. The flag (10240's CGeometry: right and bottom as insets from a size the
// drawing passes in; 0 from dcomp's rectangle clips) is not kept.
Result DecodeRectangle(const Command &c)
{
    BYTE *pb = BeginCommand(c);
    if (!pb)
        return Dropped;
    float rgf[4];
    memcpy(rgf, c.pCommand + 8, sizeof(rgf));
    double rgd[4] = {rgf[0], rgf[1], (double)rgf[2] - rgf[0], (double)rgf[3] - rgf[1]};
    memcpy(pb + 8, rgd, sizeof(rgd));
    if (c.UInt(56))
        ++s_counts.partial;
    if (SUCCEEDED(Run(c, pb, c.row.cbOurs)))
    {
        MILCMD_RECTANGLEGEOMETRY_SETRADII radii = {MilCmdRectangleGeometrySetRadii, c.Handle()};
        memcpy(radii.radii, c.pCommand + 24, sizeof(radii.radii));
        Run(c, radii);
    }
    return Decoded;
}

// 19041 RECTANGLEGEOMETRY_SETRECTANGLE (44B): 8 corner radii floats at +8 (or uniform Vector2 when +41 != 0),
// BYTE fUseInset at +40, BYTE fUseCornerRadius at +41 (19041 CRectangleGeometry::ProcessSetRectangle 0x1800C8758).
Result DecodeRectangle19041(const Command &c)
{
    MILCMD_RECTANGLEGEOMETRY_SETMODE mode = {
        MilCmdRectangleGeometrySetMode, c.Handle(), c.pCommand[40] != 0 ? 1u : 0u, c.pCommand[41] != 0 ? 1u : 0u};
    if (SUCCEEDED(Run(c, mode)))
    {
        MILCMD_RECTANGLEGEOMETRY_SETRADII radii = {MilCmdRectangleGeometrySetRadii, c.Handle()};
        if (c.pCommand[41])
        {
            float r[2];
            memcpy(r, c.pCommand + 8, sizeof(r));
            for (UINT i = 0; i < 4; ++i)
            {
                radii.radii[i * 2] = r[0];
                radii.radii[i * 2 + 1] = r[1];
            }
        }
        else
        {
            memcpy(radii.radii, c.pCommand + 8, sizeof(radii.radii));
        }
        Run(c, radii);
    }
    return Decoded;
}

// rgMoves[0] widens cb/4 floats at ibFrom to doubles at ibTo; rgMoves[1..2] copy raw bytes.
Result DecodeFloatsToDoubles(const Command &c)
{
    BYTE *pb = BeginCommand(c);
    if (!pb)
        return Dropped;
    const Move &m0 = c.row.rgMoves[0];
    UINT cFloats = m0.cb / sizeof(float);
    for (UINT i = 0; i < cFloats; ++i)
    {
        float f;
        memcpy(&f, c.pCommand + m0.ibFrom + i * sizeof(float), sizeof(float));
        double d = static_cast<double>(f);
        memcpy(pb + m0.ibTo + i * sizeof(double), &d, sizeof(double));
    }
    return RunWithMoves(c, pb, 1);
}

// rgMoves[0] widens cb bytes at ibFrom to DWORDs at ibTo; rgMoves[1..2] copy raw bytes.
Result DecodeBytesToDwords(const Command &c)
{
    BYTE *pb = BeginCommand(c);
    if (!pb)
        return Dropped;
    const Move &m0 = c.row.rgMoves[0];
    for (UINT i = 0; i < m0.cb; ++i)
    {
        UINT u = c.pCommand[m0.ibFrom + i];
        memcpy(pb + m0.ibTo + i * sizeof(UINT), &u, sizeof(UINT));
    }
    return RunWithMoves(c, pb, 1);
}

// {opcode, handle, float value @+8} -> MILCMD_RESOURCE_SETSCALARPROPERTY; rgMoves[0].cb == 1 converts rad->deg.
Result DecodeSetScalarProperty(const Command &c)
{
    float value;
    memcpy(&value, c.pCommand + 8, sizeof(value));
    if (c.row.rgMoves[0].cb == 1)
        value *= 57.2957795f;
    // rgMoves[0].cb == 2: param is 19041's property id.
    const UINT property =
        c.row.rgMoves[0].cb == 2
            ? MilProperties::MapFrom19041(c.pChannel->GetChannelTable()->GetObjectType(c.Handle()), c.row.param)
            : c.row.param;
    MILCMD_RESOURCE_SETSCALARPROPERTY cmd = {MilCmdResourceSetScalarProperty, c.Handle(), property, value};
    Run(c, cmd);
    return Decoded;
}

// {opcode, handle, floats @+8} -> MILCMD_RESOURCE_SETVALUEPROPERTY (rgMoves[0].ibTo = MilExpressionType,
// rgMoves[0].cb = byte count of floats).
Result DecodeSetValueProperty(const Command &c)
{
    MILCMD_RESOURCE_SETVALUEPROPERTY cmd = {};
    cmd.type = MilCmdResourceSetValueProperty;
    cmd.handle = c.Handle();
    cmd.property = c.row.param;
    cmd.valueType = c.row.rgMoves[0].ibTo;
    if (c.row.rgMoves[0].cb && c.row.rgMoves[0].cb <= sizeof(cmd.rgf))
        memcpy(cmd.rgf, c.pCommand + c.row.rgMoves[0].ibFrom, c.row.rgMoves[0].cb);
    Run(c, cmd);
    return Decoded;
}

// 19041 ANIMATION_SETHANDOFF (56B aligned) -> OpenDWM's 48B MILCMD_ANIMATION_SETHANDOFF.
Result DecodeHandoff19041(const Command &c)
{
    MILCMD_ANIMATION_SETHANDOFF cmd = {};
    cmd.type = MilCmdAnimationSetHandoff;
    cmd.handle = c.Handle();
    cmd.handoffType = c.UInt(8);
    memcpy(&cmd.duration, c.pCommand + 16, sizeof(cmd.duration));
    cmd.hSource = c.UInt(24);
    memcpy(&cmd.value, c.pCommand + 28, sizeof(cmd.value));
    cmd.fSourcePaused = c.pCommand[32] ? 1u : 0u;
    memcpy(&cmd.sourceOffset, c.pCommand + 40, sizeof(cmd.sourceOffset));
    memcpy(&cmd.qpcSourceReference, c.pCommand + 48, sizeof(cmd.qpcSourceReference));
    Run(c, cmd);
    return Decoded;
}

// 19041 BASEANIMATION_ADDBINDING / REMOVEBINDING {hAnim, hTarget, property}: maps 19041 target property ids.
Result DecodeBindAnimation(const Command &c)
{
    BYTE *pb = BeginCommand(c);
    if (!pb)
        return Dropped;
    UINT hTarget = c.UInt(8);
    MIL_RESOURCE_TYPE targetType = c.pChannel->GetChannelTable()->GetObjectType(hTarget);
    if (targetType == TYPE_NULL)
    {
        ++s_counts.uncreated;
        return Dropped;
    }
    UINT prop = MilProperties::MapFrom19041(targetType, c.UInt(12));
    memcpy(pb + 8, &hTarget, sizeof(UINT));
    memcpy(pb + 12, &prop, sizeof(UINT));
    Run(c, pb, c.row.cbOurs);
    return Decoded;
}

// 19041 TRANSFORM(3D)GROUP Set/AppendChildren: {opcode, handle, cbChildren @+8, handles @+12, 4B trailing pad}.
Result DecodeTransformGroup19041(const Command &c)
{
    UINT cbChildren = c.UInt(8);
    if (cbChildren > c.cbCommand - 12 || (cbChildren & 3))
    {
        ++s_counts.badSize;
        return Unknown;
    }
    BYTE *pbGroup = CommandBuffer(12 + cbChildren);
    if (!pbGroup)
        return Dropped;
    memcpy(pbGroup, &c.row.ourOpcode, sizeof(UINT));
    memcpy(pbGroup + 4, c.pCommand + 4, sizeof(UINT));
    memcpy(pbGroup + 8, &cbChildren, sizeof(UINT));
    if (cbChildren)
        memcpy(pbGroup + 12, c.pCommand + 12, cbChildren);
    Run(c, pbGroup, 12 + cbChildren);
    return Decoded;
}

// 19041 VISUAL_SETHEATMAPMODE (32B; CVisual::ProcessSetHeatMapMode 0x1801AE3BC): color @+8 (16B), mode @+24 (1 or 2 = enabled).
Result DecodeHeatMap19041(const Command &c)
{
    MILCMD_VISUAL_SETHEATMAPMODE cmd = {};
    cmd.type = MilCmdVisualSetHeatMapMode;
    cmd.handle = c.Handle();
    memcpy(&cmd.color, c.pCommand + 8, sizeof(cmd.color));
    cmd.fEnable = c.UInt(24) != 0 ? 1u : 0u;
    Run(c, cmd);
    return Decoded;
}

// 19041 VISUAL_SETRENDEROPTIONS (0x1AC, 48B; win32kbase CVisualMarshaler::EmitRenderOptions 0x1C00793C0):
// +8 flags: 0x02 Interp @+12, 0x08 Border @+16, 0x10 Composite @+28, 0x20 Opacity @+32,
//           0x40 Backface @+36, 0x80 TransformMode @+40.
Result DecodeRenderOptions19041(const Command &c)
{
    UINT inFlags = c.UInt(8);
    MILCMD_VISUAL_SETMODES cmd = {};
    cmd.type = MilCmdVisualSetModes;
    cmd.handle = c.Handle();
    if (inFlags & 0x02) { cmd.flags |= MilVisualModeFlags::Interpolation; cmd.interpolationMode = c.UInt(12); }
    if (inFlags & 0x08) { cmd.flags |= MilVisualModeFlags::Border;        cmd.borderMode = c.UInt(16); }
    if (inFlags & 0x10) { cmd.flags |= MilVisualModeFlags::Composite;     cmd.compositeMode = c.UInt(28); }
    if (inFlags & 0x20) { cmd.flags |= MilVisualModeFlags::Opacity;       cmd.opacityMode = c.UInt(32); }
    if (inFlags & 0x40) { cmd.flags |= MilVisualModeFlags::Backface;      cmd.backfaceVisibility = c.UInt(36); }
    if (inFlags & 0x80) { cmd.flags |= MilVisualModeFlags::TransformMode; cmd.transformMode = c.UInt(40); }
    Run(c, cmd);
    return Decoded;
}

// 19041 PROPERTYSET_SETPROPERTYVALUE (24B+): {op, handle, propId @+8, hash @+12, exprType @+16, BYTE fAdd @+20}
// followed by value bytes at +24. Maps 19041 DCOMPOSITION_EXPRESSION_TYPE to OpenDWM's PropertyBag commands.
Result DecodePropertySet19041(const Command &c)
{
    UINT propId = c.UInt(8);
    UINT exprType = c.UInt(16);
    UINT update = c.pCommand[20] ? MilPropertyBagUpdate::Add : MilPropertyBagUpdate::Change;
    UINT cbVal = c.cbCommand - 24;
    UINT ourOp = 0;
    UINT cFloats = 0;
    float rgf[16] = {};
    switch (exprType)
    {
    case 0x11: // Bool -> Scalar (0.0 or 1.0)
        if (cbVal != 4) { ++s_counts.badSize; return Unknown; }
        ourOp = MilCmdPropertyBagSetScalarProperty;
        cFloats = 1;
        rgf[0] = c.UInt(24) ? 1.0f : 0.0f;
        break;
    case 0x12: // Scalar
        ourOp = MilCmdPropertyBagSetScalarProperty; cFloats = 1; break;
    case 0x23: // Vector2
        ourOp = MilCmdPropertyBagSetVector2Property; cFloats = 2; break;
    case 0x34: // Vector3
        ourOp = MilCmdPropertyBagSetVector3Property; cFloats = 3; break;
    case 0x45: // Vector4
    case 0x46: // Color
    case 0x47: // Quaternion
        ourOp = MilCmdPropertyBagSetVector4Property; cFloats = 4; break;
    case 0x68: // Matrix3x2
        ourOp = MilCmdPropertyBagSetMatrix3x2Property; cFloats = 6; break;
    case 0x109: // Matrix4x4
        ourOp = MilCmdPropertyBagSetMatrix4x4Property; cFloats = 16; break;
    default:
        CountUnsupported(c.opcode);
        return Dropped;
    }
    if (exprType != 0x11)
    {
        if (cbVal != cFloats * sizeof(float))
        {
            ++s_counts.badSize;
            return Unknown;
        }
        memcpy(rgf, c.pCommand + 24, cbVal);
    }
    BYTE rgbBag[80] = {};
    if (exprType == 0x47)
        update |= MilPropertyBagUpdate::Quaternion;
    MILCMD_PROPERTYBAG_SETPROPERTY hdr = {ourOp, c.Handle(), propId, update};
    memcpy(rgbBag, &hdr, sizeof(hdr));
    memcpy(rgbBag + sizeof(hdr), rgf, cFloats * sizeof(float));
    Run(c, rgbBag, static_cast<UINT>(sizeof(hdr) + cFloats * sizeof(float)));
    return Decoded;
}

// 19041 REGIONGEOMETRY (0x1EE, 0x249, 0x24A): cbRects @+8, MilRectF[] @+12 (may have trailing pad).
Result DecodeRegionRects19041(const Command &c)
{
    UINT cbRects = c.UInt(8);
    if (cbRects > c.cbCommand - 12 || (cbRects & 0xF))
    {
        ++s_counts.badSize;
        return Unknown;
    }
    BYTE *pbReg = CommandBuffer(12 + cbRects);
    if (!pbReg)
        return Dropped;
    MILCMD_REGIONGEOMETRY_SETRECTS hdr = {MilCmdRegionGeometrySetRects, c.Handle(), c.row.param};
    memcpy(pbReg, &hdr, sizeof(hdr));
    if (cbRects)
        memcpy(pbReg + sizeof(hdr), c.pCommand + 12, cbRects);
    Run(c, pbReg, static_cast<UINT>(sizeof(hdr) + cbRects));
    return Decoded;
}

// A geometry the decoder did not create (an ellipse, a path) clips nothing.
Result DecodeProxyGeometry19041(const Command &c)
{
    struct
    {
        MILCMD_GEOMETRYGROUP group;
        UINT hGeometry;
    } cmd = {{MilCmdGeometryGroup, c.Handle(), sizeof(UINT), 0}, c.UInt(8)};
    if (cmd.hGeometry && c.pChannel->GetChannelTable()->GetObjectType(cmd.hGeometry) == TYPE_NULL)
    {
        ++s_counts.uncreated;
        cmd.hGeometry = 0;
    }
    if (!cmd.hGeometry)
        cmd.group.cbChildren = 0;
    Run(c, reinterpret_cast<const BYTE *>(&cmd), sizeof(cmd.group) + cmd.group.cbChildren);
    return Decoded;
}

Result DecodeNodeUInts(const Command &c)
{
    const UINT cValues = c.row.action == ActNodeUInts ? c.row.rgMoves[0].cb / sizeof(UINT) : 1;
    for (UINT i = 0; i < cValues; ++i)
    {
        MILCMD_RESOURCE_SETUINT cmd = {MilCmdResourceSetUInt, c.Handle(), c.row.param + i, 1};
        if (c.row.action == ActNodeUInts)
            cmd.value = U32(c.pCommand + 8 + i * sizeof(UINT));
        else if (c.row.action == ActNodeByte)
            cmd.value = c.pCommand[8];
        Run(c, cmd);
    }
    return Decoded;
}

Result DecodeNodeReference(const Command &c)
{
    MILCMD_RESOURCE_SETREFERENCE cmd = {MilCmdResourceSetReference, c.Handle(), c.row.param, c.UInt(8)};
    Run(c, cmd);
    return Decoded;
}

Result DecodeNodeArray(const Command &c)
{
    MILCMD_RESOURCE_SETARRAY cmd = {MilCmdResourceSetArray, c.Handle(), c.row.param, 0, 0};
    const BYTE *pbArray = nullptr;
    if (c.row.action == ActNodeSection)
    {
        CMilSlaveResource *pSection = c.pChannel->GetChannelTable()->GetResource(c.UInt(8), TYPE_SHAREDSECTION);
        cmd.cbArray = c.UInt(16);
        pbArray = pSection ? static_cast<CMilSharedSectionDuce *>(pSection)->Resolve(c.UInt(12), cmd.cbArray)
                           : nullptr;
        if (!pbArray)
            cmd.cbArray = 0;
    }
    else if (c.row.action != ActNodeClear)
    {
        const bool fArray = c.row.action == ActNodeArray;
        const UINT ibArray = fArray ? 16 : 12;
        cmd.fAppend = fArray ? c.pCommand[8] != 0 : 1;
        cmd.cbArray = U32(c.pCommand + ibArray - sizeof(UINT));
        pbArray = c.pCommand + ibArray;
        if (!fArray)        // a count of handles
            cmd.cbArray = cmd.cbArray <= c.cbCommand / sizeof(UINT) ? cmd.cbArray * sizeof(UINT) : c.cbCommand;
        if (cmd.cbArray > c.cbCommand - ibArray)
        {
            ++s_counts.badSize;
            return Unknown;
        }
    }
    BYTE *pbNode = CommandBuffer(static_cast<UINT>(sizeof(cmd)) + cmd.cbArray);
    if (!pbNode)
        return Dropped;
    memcpy(pbNode, &cmd, sizeof(cmd));
    if (cmd.cbArray)
        memcpy(pbNode + sizeof(cmd), pbArray, cmd.cbArray);
    Run(c, pbNode, static_cast<UINT>(sizeof(cmd)) + cmd.cbArray);
    return Decoded;
}

Result DecodeSurfaceAlignment19041(const Command &c)
{
    MILCMD_SURFACEBRUSH_SETALIGNMENT cmd = {MilCmdSurfaceBrushSetAlignment, c.Handle(), c.row.param, 0.0f};
    memcpy(&cmd.ratio, c.pCommand + 8, sizeof(cmd.ratio));
    Run(c, cmd);
    return Decoded;
}

// 19041 sends NOTIFICATIONRESOURCE_SETCALLBACKID (0x115) and PROPERTYCHANGERESOURCE_SETPROPERTYIDSET (0x145)
// to many resource types (PropertySet, transforms, clips, brushes); forward only when the resource supports it.
Result DecodeNotification19041(const Command &c)
{
    BYTE *pb = BeginCommand(c);
    if (!pb)
        return Dropped;
    UINT h = c.Handle();
    CMilSlaveHandleTable *pTable = c.pChannel->GetChannelTable();
    MIL_RESOURCE_TYPE required = c.row.param ? TYPE_VISUAL : TYPE_NOTIFICATIONRESOURCE;
    if (!pTable->GetResource(h, required))
    {
        ++s_counts.decoded;
        return Decoded;
    }
    memcpy(pb + 8, c.pCommand + 8, 4);
    Run(c, pb, c.row.cbOurs);
    return Decoded;
}

// 19041 BASEEXPRESSION_SETTARGET (0x1A, 48B):
// +8 targetType, +12 hTarget, +16 prop, +24 maskData (8B), +32 cMask (1B), +34 maskKind (2B), +36 outputType19041.
Result DecodeBaseExpressionTarget19041(const Command &c)
{
    UINT hTarget = c.UInt(12);
    MIL_RESOURCE_TYPE targetType = TYPE_NULL;
    if (hTarget)
    {
        targetType = c.pChannel->GetChannelTable()->GetObjectType(hTarget);
        if (targetType == TYPE_NULL)
        {
            // Target is a 19041 resource type OpenDWM does not create (e.g. CCompositionSpotLight).
            ++s_counts.unsupported;
            return Dropped;
        }
    }
    UINT out19041 = c.UInt(36);
    UINT outType = 0;
    UINT outKind = out19041 == 11   ? MilExpressionKind::Path
                   : out19041 == 17 ? MilExpressionKind::Boolean
                   : out19041 == 70 ? MilExpressionKind::Color
                   : out19041 == 71 ? MilExpressionKind::Quaternion
                                    : MilExpressionKind::None;
    switch (out19041)
    {
    case 11: outType = MilExpressionType::Vector3; break;
    case 17: case 18: outType = MilExpressionType::Scalar; break;
    case 35: outType = MilExpressionType::Vector2; break;
    case 52: outType = MilExpressionType::Vector3; break;
    case 69: case 70: case 71: outType = MilExpressionType::Vector4; break;
    case 104: outType = MilExpressionType::Matrix3x2; break;
    case 265: outType = MilExpressionType::Matrix4x4; break;
    default: break;
    }
    MILCMD_BASEEXPRESSION_SETTARGET19041 cmd = {};
    cmd.type = MilCmdBaseExpressionSetTarget19041;
    cmd.handle = c.Handle();
    cmd.fHasTarget = hTarget ? 1u : 0u;
    cmd.hTarget = hTarget;
    cmd.property = hTarget ? MilProperties::MapFrom19041(targetType, c.UInt(16)) : 0u;
    memcpy(&cmd.maskData, c.pCommand + 24, sizeof(cmd.maskData));
    cmd.cMask = c.pCommand[32];
    memcpy(&cmd.maskKind, c.pCommand + 34, sizeof(cmd.maskKind));
    cmd.outputType = outType;
    cmd.outputKind = outKind;
    Run(c, cmd);
    return Decoded;
}

// {interaction, sink @+8}: the sink the kernel opened in this process for the command, or 0 (19041 win32kbase
// CInteractionMarshaler::EmitInputSink 0x1C007CE54), which KernelFrame closes after it (rgOwned): the
// interaction keeps a duplicate. With it, the window its mouse queue routes to, and whether it has touch and pen queues.
Result DecodeInputSink19041(const Command &c)
{
    MILCMD_INTERACTION_SETINPUTSINK cmd = {};
    cmd.type = MilCmdInteractionSetInputSink;
    cmd.handle = c.Handle();
    memcpy(&cmd.hSink, c.pCommand + 8, sizeof(cmd.hSink));
    const HANDLE hSink = reinterpret_cast<HANDLE>(static_cast<UINT_PTR>(cmd.hSink));
    HWND hwnd, hwndPointer;
    QueryInputSinkQueue(hSink, 1, &hwnd);
    cmd.hwnd = reinterpret_cast<UINT_PTR>(hwnd);
    if (QueryInputSinkQueue(hSink, 3, &hwndPointer))
        cmd.pointerQueues |= 1 << MilInteractionInput::Touch;
    if (QueryInputSinkQueue(hSink, 4, &hwndPointer))
        cmd.pointerQueues |= 1 << MilInteractionInput::Pen;
    Run(c, cmd);
    return Decoded;
}

// {interaction, count @+8, group @+12, input type @+16, values @+20} (19041 win32kbase
// CInteractionConfigurationGroup::EmitUpdateMouseConfiguration 0x1C007C1CC: one DWORD of input type 4; dwmcore
// CInteraction::ProcessUpdateConfiguration 0x180062088). The first group's (the interaction's own,
// CInteractionMarshaler +56: RedirectMouseToHwnd's flags) mouse configuration, not the second's.
// The others' values: {the least contacts, the most, flags}; ours takes what any of them does.
Result DecodeInteractionConfiguration19041(const Command &c)
{
    const UINT input = c.UInt(16), cValues = c.UInt(8);
    if (input && input < MilInteractionInput::Count && input != 4 && c.UInt(12) < 2 &&
        cValues <= (c.cbCommand - 20) / 12)
    {
        MILCMD_INTERACTION_SETPOINTERCONFIGURATION cmd = {MilCmdInteractionSetPointerConfiguration, c.Handle(),
                                                          input, c.UInt(12), 0};
        for (UINT i = 0; i < cValues; ++i)
            cmd.flags |= U32(c.pCommand + 20 + 12 * i + 8);
        Run(c, cmd);
        return Decoded;
    }
    if (input != 4 || c.UInt(12) != 0 || cValues != 1 || c.cbCommand < 24)
    {
        CountUnsupported(c.opcode);
        return Dropped;
    }
    MILCMD_INTERACTION_SETMOUSECONFIGURATION cmd = {MilCmdInteractionSetMouseConfiguration, c.Handle(), c.UInt(20)};
    Run(c, cmd);
    return Decoded;
}

// A command on a resource of the channel.
Result DecodeResourceCommand(const Command &c)
{
    if (!TargetExists(c))
    {
        ++s_counts.uncreated;
        return Dropped;
    }
    switch (c.row.action)
    {
    case ActCopy:
        return DecodeCopy(c);
    case ActRectangle:
        return DecodeRectangle(c);
    case ActRectangle19041:
        return DecodeRectangle19041(c);
    case ActFloatsToDoubles:
        return DecodeFloatsToDoubles(c);
    case ActBytesToDwords:
        return DecodeBytesToDwords(c);
    case ActSetScalarProperty:
        return DecodeSetScalarProperty(c);
    case ActSetValueProperty:
        return DecodeSetValueProperty(c);
    case ActHandoff19041:
        return DecodeHandoff19041(c);
    case ActBindAnimation:
        return DecodeBindAnimation(c);
    case ActTransformGroup19041:
        return DecodeTransformGroup19041(c);
    case ActHeatMap19041:
        return DecodeHeatMap19041(c);
    case ActRenderOptions19041:
        return DecodeRenderOptions19041(c);
    case ActPropertySet19041:
        return DecodePropertySet19041(c);
    case ActRegionRects19041:
        return DecodeRegionRects19041(c);
    case ActProxyGeometry19041:
        return DecodeProxyGeometry19041(c);
    case ActNodeUInts:
    case ActNodeByte:
    case ActNodeFlag:
        return DecodeNodeUInts(c);
    case ActNodeReference:
        return DecodeNodeReference(c);
    case ActNodeArray:
    case ActNodeAppend:
    case ActNodeClear:
    case ActNodeSection:
        return DecodeNodeArray(c);
    case ActSurfaceAlignment19041:
        return DecodeSurfaceAlignment19041(c);
    case ActNotification19041:
        return DecodeNotification19041(c);
    case ActBaseExpressionTarget19041:
        return DecodeBaseExpressionTarget19041(c);
    case ActInputSink19041:
        return DecodeInputSink19041(c);
    case ActInteractionConfiguration19041:
        return DecodeInteractionConfiguration19041(c);
    default:
        return Dropped;
    }
}

Result DecodeChannelCommand(const Command &c)
{
    switch (c.row.action)
    {
    case ActCallbackId:
        return DecodeCallbackId(c);
    case ActConnectionId:
        return DecodeConnectionId(c);
    case ActCompiledEffect:
        return DecodeCompiledEffect(c);
    case ActCreate:
    case ActDelete:
        return DecodeCreateOrDelete(c);
    case ActDuplicate:
        return DecodeDuplicate(c);
    default:
        return DecodeResourceCommand(c);
    }
}
}

void DCompDecoder::OpenChannel(CComposition *pComposition, UINT channel)
{
    UseComposition(pComposition);
    Open(channel);
}

void DCompDecoder::CloseChannel(CComposition *pComposition, UINT channel)
{
    UseComposition(pComposition);
    if (Find(channel))
    {
        Close(channel);
        ++s_counts.closed;
    }
}

DCompDecoder::Result DCompDecoder::Decode(CComposition *pComposition, const Format &format, UINT channel,
                                          const BYTE *pCommand, UINT cbCommand)
{
    ++s_counts.commands;
    DCompDump::Trace(channel, pCommand, cbCommand);
    UINT opcode = U32(pCommand);
    const OpRow *pRow = format.FindOp(opcode);
    if (!pRow)
    {
        ++s_counts.unknown;
        ++*(s_rgUnknown + Slot(opcode));
        if (ShouldLog())
            PlatformLog::Write(L"dcomp: unknown command 0x%X (%u bytes)", opcode, cbCommand);
        return Unknown;
    }
    if (pRow->fVariable ? cbCommand < pRow->cbCommand : cbCommand != pRow->cbCommand)
    {
        ++s_counts.badSize;
        if (ShouldLog())
            PlatformLog::Write(L"dcomp: command 0x%X has %u bytes, not %u", opcode, cbCommand, pRow->cbCommand);
        return Unknown;
    }

    switch (pRow->action)
    {
    case ActIgnore:
    case ActSynchronize:
        ++s_counts.ignored;
        return Dropped;
    case ActUnsupported:
        CountUnsupported(opcode);
        return Dropped;
    case ActForceRender:
    {
        CSlaveHWndRenderTarget *pDesktop = pComposition->GetDesktopTargetNoAddRef();
        if (pDesktop)
            pDesktop->m_fNeedsFullRender = true;
        ++s_counts.decoded;
        return Decoded;
    }
    default:
        break;
    }

    UseComposition(pComposition);
    KernelChannel *pChannel = Find(channel);
    if (!pChannel)
        pChannel = Open(channel);
    const Command command = {format, *pRow, pChannel, channel, opcode, pCommand, cbCommand};
    const Result result = pChannel ? DecodeChannelCommand(command) : Dropped;
    // Signalled whatever became of the command, so that its clients never stall.
    if (pRow->action == ActCompiledEffect)
        SignalEffectCompiled(pCommand);
    return result;
}

CMilVisual *DCompDecoder::FindVisual(UINT channel, UINT h)
{
    KernelChannel *pChannel = Find(channel);
    return pChannel ? static_cast<CMilVisual *>(pChannel->GetChannelTable()->GetResource(h, TYPE_VISUAL)) : nullptr;
}

UINT DCompDecoder::ChannelLimit()
{
    return s_cChannelSlots;
}

CMilSlaveHandleTable *DCompDecoder::ChannelTable(UINT channel)
{
    KernelChannel *pChannel = Find(channel);
    return pChannel ? pChannel->GetChannelTable() : nullptr;
}

const DCompDecoder::Counts &DCompDecoder::GetCounts()
{
    return s_counts;
}

UINT64 DCompDecoder::UnsupportedCount(UINT opcode)
{
    return *(s_rgUnsupported + Slot(opcode));
}

UINT64 DCompDecoder::FailedCount(UINT opcode)
{
    return *(s_rgFailed + Slot(opcode));
}

UINT64 DCompDecoder::UnknownCount(UINT opcode)
{
    return *(s_rgUnknown + Slot(opcode));
}

UINT DCompDecoder::LastFailedLine(UINT opcode)
{
    return *(s_rgLastLine + Slot(opcode));
}

void DCompDecoder::LogCounts()
{
    PlatformLog::Write(L"dcomp: channels %llu opened, %llu closed; %llu commands: %llu decoded (%llu failed), %llu "
                       L"ignored, %llu unsupported, %llu on resources not created, %llu unknown, %llu of a wrong size, "
                       L"%llu partly kept",
                       s_counts.opened, s_counts.closed, s_counts.commands, s_counts.decoded, s_counts.failed,
                       s_counts.ignored, s_counts.unsupported, s_counts.uncreated, s_counts.unknown, s_counts.badSize,
                       s_counts.partial);
    // D3: the composition's animations now, and how many of them still change.
    if (s_pComposition)
    {
        UINT cRunning = 0;
        for (UINT i = 0; i < s_pComposition->m_animations.GetCount(); ++i)
            cRunning += s_pComposition->m_animations[i]->IsAnimate() ? 1 : 0;
        PlatformLog::Write(L"dcomp: animations %u registered, %u running", s_pComposition->m_animations.GetCount(),
                           cRunning);
    }
}

void DCompDecoder::Reset()
{
    CloseAll();
    if (s_rgpChannels)
        WPF::g_pProcessHeap->Free(s_rgpChannels);
    s_rgpChannels = nullptr;
    s_cChannelSlots = 0;
    if (s_pbCommand)
        WPF::g_pProcessHeap->Free(s_pbCommand);
    s_pbCommand = nullptr;
    s_cbCommandBuffer = 0;
    memset(&s_counts, 0, sizeof(s_counts));
    memset(s_rgUnsupported, 0, sizeof(s_rgUnsupported));
    memset(s_rgFailed, 0, sizeof(s_rgFailed));
    memset(s_rgUnknown, 0, sizeof(s_rgUnknown));
    memset(s_rgLastLine, 0, sizeof(s_rgLastLine));
    memset(s_rgUncreatedType, 0, sizeof(s_rgUncreatedType));
    s_cLogged = 0;
}
