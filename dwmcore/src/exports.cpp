// The 54 named exports (Globals.md section 2, src/dwmcore.def). The ones whose layer is not done yet are stubs
// (docs/Plan.md): `grep -rn "STUB (" src` lists them.

#include "NtDll.h"
#include "milcore.h"
#include "CTileBrushUtils.h"
#include <winternl.h>
#include "CMILFactory.h"
#include "Globals.h"
#include "Startup.h"
#include "CompositionEngine.h"
#include "CDisplayManager.h"
#include "CD3DDeviceTable.h"
#include "CMrowReader.h"
#include "DynArray.h"
#include "MilMath.h"
#include "CMilPointAndSize3F.h"
#include "CMilChannel.h"
#include "CMilConnection.h"
#include "CMilConnectionManager.h"
#include "CMilSurfaceManager.h"
#include "CMilCrossThreadTransport.h"
#include "CConnectionHelpers.h"
#include "CTransportHelpers.h"
#include "CTransportCmdPacker.h"
#include "CPalette.h"
#include "CBitmap.h"
#include "PixelFormat.h"

// The opaque handles of the exported API are these objects (Globals.md section 2.0).
static CMilChannel *AsChannel(MIL_CHANNEL__ *p) { return reinterpret_cast<CMilChannel *>(p); }
static CMilConnection *AsConnection(HMIL_CONNECTION__ *p) { return reinterpret_cast<CMilConnection *>(p); }
static CMilConnectionManager *AsConnectionManager(HMIL_CONNECTIONMANAGER__ *p)
{
    return reinterpret_cast<CMilConnectionManager *>(p);
}
static IMilCommandTransport *AsTransport(HMIL_COMMANDTRANSPORT__ *p) { return reinterpret_cast<IMilCommandTransport *>(p); }

// 0x7FF4E182150 MILINSTRUMENTATIONHRESULTLIST of MilTransport_Create: the expected transport failures (no trace).
static const HRESULT s_rgTransportCreateIgnore[] = { UCEERR_UNSUPPORTEDTRANSPORTVERSION, UCEERR_TRANSPORTUNAVAILABLE };


// ---------------------------------------------------------------------------------------------------------------------
// Channel commands (Globals.md 2.1)

// 0x7FF4E0D7080 MilChannel_CommitChannel
HRESULT MilChannel_CommitChannel(MIL_CHANNEL__ *pChannel)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 804);
    IFC(AsChannel(pChannel)->Commit(), 806);
Cleanup:
    return hr;
}

// 0x7FF4E0DBEFC MilChannel_BeginCommand
HRESULT MilChannel_BeginCommand(MIL_CHANNEL__ *pChannel, void *pvCommand, UINT cbCommand, UINT cbExtra)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 1031);
    if (!pvCommand || cbCommand < 4)
        IFCFAIL(E_INVALIDARG, 1035);
    IFC(AsChannel(pChannel)->BeginCommand(pvCommand, cbCommand, cbExtra), 1038);
Cleanup:
    return hr;
}

// 0x7FF4E0DBF3C MilChannel_AppendCommandData
HRESULT MilChannel_AppendCommandData(MIL_CHANNEL__ *pChannel, void *pvData, UINT cbData)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 1054);
    if (!pvData && cbData)
        IFCFAIL(E_INVALIDARG, 1058);
    IFC(AsChannel(pChannel)->AppendCommandData(pvData, cbData), 1061);
Cleanup:
    return hr;
}

// 0x7FF4E0DBF80 MilChannel_EndCommand
HRESULT MilChannel_EndCommand(MIL_CHANNEL__ *pChannel)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 1075);
    IFC(AsChannel(pChannel)->EndCommand(), 1077);
Cleanup:
    return hr;
}

// 0x7FF4E0D9EC4 MilResource_SendCommand
HRESULT MilResource_SendCommand(void *pvCommand, UINT cbCommand, MIL_CHANNEL__ *pChannel)
{
    HRESULT hr;
    if (!pvCommand && cbCommand)
        IFCFAIL(E_INVALIDARG, 1009);
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 1012);
    IFC(AsChannel(pChannel)->SendCommand(pvCommand, cbCommand), 1014);
Cleanup:
    return hr;
}

// 0x7FF4E10C584 MilChannel_SendSyncCommand
// The reply is not checked: NULL skips the copy.
HRESULT MilChannel_SendSyncCommand(const void *pvCommand, UINT cbCommand, MIL_CHANNEL__ *pChannel, MIL_MESSAGE *pReply,
                                   UINT cbReply)
{
    HRESULT hr;
    if (!pvCommand)
        IFCFAIL(E_INVALIDARG, 1437);
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 1438);
    IFC(AsChannel(pChannel)->SendSyncCommand(pvCommand, cbCommand, pReply, cbReply), 1445);
Cleanup:
    return hr;
}

// 0x7FF4E140CC4 MilChannel_FreeSyncCommandReplay
HRESULT MilChannel_FreeSyncCommandReplay(MIL_CHANNEL__ *pChannel, MIL_MESSAGE *pReply, UINT cbReply)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 1474);
    if (!pReply)
        IFCFAIL(E_INVALIDARG, 1475);
    IFC(AsChannel(pChannel)->FreeSyncCommandReplay(pReply, cbReply), 1480);
Cleanup:
    return hr;
}

// 0x7FF4E140D18 MilChannel_SetNotificationWindow
HRESULT MilChannel_SetNotificationWindow(MIL_CHANNEL__ *pChannel, HWND hwnd, UINT message)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 1498);
    IFC(AsChannel(pChannel)->SetNotificationWindow(hwnd, message), 1500);
Cleanup:
    return hr;
}

// 0x7FF4E101678 MilChannel_SetReceiveBroadcastMessages
// The channel then gets the broadcast notifications (type-11 packets).
HRESULT MilChannel_SetReceiveBroadcastMessages(MIL_CHANNEL__ *pChannel, bool fReceive)
{
    if (!pChannel)
    {
        DoStackCapture(E_INVALIDARG, 970);
        return E_INVALIDARG;
    }
    CMilChannel *pMilChannel = AsChannel(pChannel);
    pMilChannel->m_flags &= ~MilChannelFlag_ReceiveBroadcast;
    pMilChannel->m_flags |= fReceive ? MilChannelFlag_ReceiveBroadcast : 0;
    return S_OK;
}

// 0x7FF4E0D72C0 MilChannel_GetMarshalType
// The connection's (its transport's) marshal type; the call's result is not checked.
HRESULT MilChannel_GetMarshalType(MIL_CHANNEL__ *pChannel, MilMarshalType::Enum *pType)
{
    HRESULT hr = S_OK;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 988);
    if (!pType)
        IFCFAIL(E_INVALIDARG, 989);
    {
        MilMarshalType::Enum marshalType = static_cast<MilMarshalType::Enum>(0);
        AsChannel(pChannel)->GetConnection()->GetMarshalType(&marshalType);
        *pType = marshalType;
    }
Cleanup:
    return hr;
}

// 0x7FF4E114B90 MilComposition_SyncFlush
HRESULT MilComposition_SyncFlush(MIL_CHANNEL__ *pChannel)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 831);
    IFC(AsChannel(pChannel)->SyncFlush(false), 835);
Cleanup:
    return hr;
}

// 0x7FF4E0E3630 MilComposition_PeekNextMessage
// cbMessage is the size of *pMessage (at most 60 bytes are written).
HRESULT MilComposition_PeekNextMessage(MIL_CHANNEL__ *pChannel, MIL_MESSAGE *pMessage, unsigned __int64 cbMessage,
                                       int *pfMessageRetrieved)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 851);
    if (!pMessage)
        IFCFAIL(E_INVALIDARG, 852);
    if (!pfMessageRetrieved)
        IFCFAIL(E_INVALIDARG, 853);
    IFC(AsChannel(pChannel)->PeekNextMessage(pMessage, cbMessage, pfMessageRetrieved), 855);
Cleanup:
    return hr;
}

// 0x7FF4E0D70AC MilComposition_WaitForNextMessage
// At most 63 handles: the channel's own event is the 64th.
HRESULT MilComposition_WaitForNextMessage(MIL_CHANNEL__ *pChannel, DWORD nCount, void *const *pHandles, int bWaitAll,
                                          DWORD dwTimeout, DWORD *pdwResult)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 873);
    if (!pdwResult)
        IFCFAIL(E_INVALIDARG, 877);
    if (nCount && !pHandles)
        IFCFAIL(E_INVALIDARG, 882);
    if (nCount > MAXIMUM_WAIT_OBJECTS - 1)
        IFCFAIL(E_INVALIDARG, 887);
    IFC(AsChannel(pChannel)->WaitForNextMessage(nCount, pHandles, bWaitAll, dwTimeout, pdwResult), 896);
Cleanup:
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// Resources on a channel (Globals.md 2.2)

// 0x7FF4E0DB0C8 MilResource_CreateOrAddRefOnChannel
// *phResource 0: a new handle (CHANNEL_CREATERESOURCE); otherwise one more reference on it.
HRESULT MilResource_CreateOrAddRefOnChannel(MIL_CHANNEL__ *pChannel, MIL_RESOURCE_TYPE type, HMIL_RESOURCE *phResource)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 912);
    if (!phResource)
        IFCFAIL(E_INVALIDARG, 913);
    IFC(AsChannel(pChannel)->CreateOrAddRefOnChannel(type, phResource), 915);
Cleanup:
    return hr;
}

// 0x7FF4E0DAF70 MilResource_ReleaseOnChannel
// Handle 0 is refused (udwm releases it unconditionally in CResource's destructor: an E_INVALIDARG trace).
HRESULT MilResource_ReleaseOnChannel(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hResource, int *pfDeleted)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 952);
    if (!hResource)
        IFCFAIL(E_INVALIDARG, 953);
    IFC(AsChannel(pChannel)->ReleaseOnChannel(hResource, pfDeleted), 955);
Cleanup:
    return hr;
}

// 0x7FF4E0E17A0 MilResource_DuplicateHandle
HRESULT MilResource_DuplicateHandle(MIL_CHANNEL__ *pSourceChannel, HMIL_RESOURCE hOriginal, MIL_CHANNEL__ *pTargetChannel,
                                    HMIL_RESOURCE *phDuplicate)
{
    HRESULT hr;
    if (!pSourceChannel)
        IFCFAIL(E_INVALIDARG, 932);
    if (!pTargetChannel)
        IFCFAIL(E_INVALIDARG, 933);
    if (!phDuplicate)
        IFCFAIL(E_INVALIDARG, 934);
    IFC(AsChannel(pSourceChannel)->DuplicateHandle(hOriginal, AsChannel(pTargetChannel), phDuplicate), 936);
Cleanup:
    return hr;
}

// 0x7FF4E0F44E0 MilResource_SendCommandBitmapSource
// Uploads a bitmap source to the bitmap resource hResource. In the same process (marshal type <= 2) and with
// fByReference: as a reference to a CBitmap (BITMAP_SOURCE, fCached) or in a shared section (BITMAP_SECTION).
// Otherwise the pixels (and the palette) are streamed into a BITMAP_PIXELS command, row by row.
HRESULT MilResource_SendCommandBitmapSource(HMIL_RESOURCE hResource, IMILBitmapSource *pBitmapSource,
                                            int fByReference, int fCached, MIL_CHANNEL__ *pChannel)
{
    HRESULT hr;
    UINT line = 0;
    CMilChannel *pMilChannel = AsChannel(pChannel);
    IMILBitmapSource *pSource = nullptr;
    IMILPalette *pPalette = nullptr;
    HANDLE hSection = nullptr;
    void *pvView = nullptr;
    BYTE *pbRow = nullptr;
    UINT *pColors = nullptr;
    MilPixelFormat::Enum format;
    UINT width = 0;
    UINT height = 0;
    double dpiX = 0;
    double dpiY = 0;
    UINT stride = 0;
    UINT cbPixels = 0;
    BYTE command[0x38];
    UINT *pdw = reinterpret_cast<UINT *>(command);

    if (!pBitmapSource)
        IFCFAIL(E_INVALIDARG, 1155);
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 1156);

    IFC(pBitmapSource->GetPixelFormat(&format), 1159);
    pSource = pBitmapSource;
    pSource->AddRef();
    IFC(pSource->GetSize(&width, &height), 1168);
    IFC(pSource->GetResolution(&dpiX, &dpiY), 1171);

    {
        UINT bpp = GetPixelFormatSize(format);
        if (!bpp || width > 0x7FFFFFF8 / bpp)
            IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 1175);
        stride = (((width * bpp + 7) >> 3) + 3) & ~3u;
        if (height >= 0x7FFFFFFF / stride)
            IFCFAIL(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 1182);
        cbPixels = height * stride;
    }

    memset(command, 0, sizeof(command));
    pdw[1] = hResource;
    pdw[2] = width;
    pdw[3] = height;
    pdw[4] = format;
    pdw[5] = stride;
    pdw[6] = 0;

    if (fByReference)
    {
        MilMarshalType::Enum marshalType = static_cast<MilMarshalType::Enum>(0);
        pMilChannel->GetConnection()->GetMarshalType(&marshalType);
        if (marshalType <= MilMarshalType::CrossThread)
        {
            if (fCached)
            {
                // BITMAP_SOURCE: the server takes the CBitmap (its IMILBitmap) by pointer.
                CBitmap *pBitmap = nullptr;
                pdw[0] = MilCmdBitmapSource;
                hr = HrCreateBitmapFromSource(pSource, MilBitmapCreateCacheOption::CacheOnDemand, &pBitmap);
                if (FAILED(hr))
                {
                    line = 1215;
                    goto Fail;
                }
                IMILBitmap *pMilBitmap = pBitmap ? static_cast<IMILBitmap *>(pBitmap) : nullptr;
                memcpy(command + 0x1C, &pMilBitmap, sizeof(pMilBitmap));
                hr = pMilChannel->SendCommand(command, 0x24);
                if (FAILED(hr))
                {
                    line = 1223;
                    goto Fail;
                }
                goto Cleanup;
            }

            // BITMAP_SECTION: the pixels in a section the server maps.
            {
                pdw[0] = MilCmdBitmapSection;
                pdw[7] = cbPixels;
                memcpy(command + 0x28, &dpiX, sizeof(dpiX));
                memcpy(command + 0x30, &dpiY, sizeof(dpiY));

                LARGE_INTEGER cbMaximum;
                cbMaximum.QuadPart = cbPixels;
                NTSTATUS status = NtCreateSection(&hSection, SECTION_MAP_READ | SECTION_MAP_WRITE, nullptr, &cbMaximum,
                                                  PAGE_READWRITE, SEC_COMMIT, nullptr);
                if (status < 0)
                {
                    hr = status | 0x10000000;
                    line = 1255;
                    goto Fail;
                }
                LARGE_INTEGER offset;
                offset.QuadPart = 0;
                SIZE_T cbView = 0;
                status = NtMapViewOfSection(hSection, GetCurrentProcess(), &pvView, 0, 0, &offset, &cbView,
                                            2 /* ViewUnmap */, 0, PAGE_READWRITE);
                if (status < 0)
                {
                    hr = status | 0x10000000;
                    line = 1272;
                    goto Fail;
                }

                WICRect rect = { 0, 0, static_cast<INT>(width), static_cast<INT>(height) };
                hr = pSource->CopyPixels(&rect, stride, cbPixels, static_cast<BYTE *>(pvView));
                if (FAILED(hr))
                {
                    line = 1276;
                    goto Fail;
                }

                memcpy(command + 0x20, &hSection, sizeof(hSection));
                hr = pMilChannel->SendCommand(command, 0x38);
                if (FAILED(hr))
                {
                    line = 1285;
                    goto Fail;
                }
                // The record carries a duplicate (CMilChannel::SendHandleRecord); this handle is left open, like the
                // original (dwmcore.md §16.16).
                hSection = nullptr;
                goto Cleanup;
            }
        }
    }

    // BITMAP_PIXELS: the rows, then the palette's colours.
    {
        pdw[0] = MilCmdBitmapPixels;
        unsigned __int64 cbPixels64 = cbPixels;
        memcpy(command + 0x1C, &cbPixels64, sizeof(cbPixels64));
        memcpy(command + 0x24, &dpiX, sizeof(dpiX));
        memcpy(command + 0x2C, &dpiY, sizeof(dpiY));

        CPalette *pCPalette = HeapNew<CPalette>();
        pPalette = pCPalette ? static_cast<IMILPalette *>(pCPalette) : nullptr;
        if (!pPalette)
        {
            hr = E_OUTOFMEMORY;
            line = 1300;
            goto Fail;
        }
        pPalette->AddRef();

        UINT cColors = 0;
        hr = pSource->CopyPalette(pPalette);
        if (hr != WINCODEC_ERR_PALETTEUNAVAILABLE)
        {
            if (FAILED(hr))
            {
                line = 1324;
                goto Fail;
            }
            hr = pPalette->GetColorCount(&cColors);
            if (FAILED(hr))
            {
                line = 1325;
                goto Fail;
            }
            pdw[8] = cColors;
        }

        UINT cbExtra = stride * height;
        if (cColors)
        {
            unsigned __int64 cbColors = 4ull * cColors;
            if (cbColors > 0xFFFFFFFF)
            {
                hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
                line = 1333;
                goto Fail;
            }
            cbExtra += static_cast<UINT>(cbColors);
        }

        IFC(WPF::HrAlloc(0, stride, &pbRow), 1339);
        IFC(pMilChannel->BeginCommand(command, 0x34, cbExtra), 1341);

        {
            WICRect rect = { 0, 0, static_cast<INT>(width), 1 };
            for (UINT y = 0; y < height; y++, rect.Y++)
            {
                hr = pSource->CopyPixels(&rect, stride, stride, pbRow);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1353);
                    goto EndCommand;
                }
                hr = pMilChannel->AppendCommandData(pbRow, stride);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 1355);
                    goto EndCommand;
                }
            }
        }

        if (pdw[8])
        {
            UINT cPaletteColors = pdw[8];
            UINT cActual = 0;
            unsigned __int64 cbColors = 4ull * cPaletteColors;
            if (cbColors > 0xFFFFFFFF)
            {
                hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
                DoStackCapture(hr, 1364);
                goto EndCommand;
            }
            hr = WPF::HrAlloc(0, static_cast<UINT>(cbColors), &pColors);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1367);
                goto EndCommand;
            }
            hr = pPalette->GetColors(cPaletteColors, pColors, &cActual);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1370);
                goto EndCommand;
            }
            hr = pMilChannel->AppendCommandData(pColors, static_cast<UINT>(cbColors));
            if (FAILED(hr))
            {
                DoStackCapture(hr, 1372);
                goto EndCommand;
            }
        }

        IFC(pMilChannel->EndCommand(), 1376);
        goto Cleanup;

    EndCommand:
        // The open command is closed even after a failure.
        pMilChannel->EndCommand();
        goto Cleanup;
    }

Fail:
    DoStackCapture(hr, line);

Cleanup:
    if (pvView)
        NtUnmapViewOfSection(GetCurrentProcess(), pvView);
    if (hSection)
        CloseHandle(hSection);
    GpFree(pbRow);
    GpFree(pColors);
    if (pPalette)
        pPalette->Release();
    if (pSource)
        pSource->Release();
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// Composition engine and partition manager (Globals.md 2.3)

// 0x7FF4E100134 MilCompositionEngine_InitializePartitionManager
// dwmredir: priority 0, its DX event, MilScheduleType::Thread (dwm.exe switches to the vblank scheduler later).
HRESULT MilCompositionEngine_InitializePartitionManager(int priority, void *pv, MilScheduleType::Enum scheduleType)
{
    return EnsurePartitionManager(priority, pv, scheduleType);
}

// 0x7FF4E119C7C MilCompositionEngine_DeinitializePartitionManager
HRESULT MilCompositionEngine_DeinitializePartitionManager()
{
    ReleasePartitionManager();
    CD3DDeviceTable::GetD3DDeviceTable()->DestroyResources();
    g_DisplayManager.DecrementUseRef();
    return S_OK;
}

// 0x7FF4E101940 MilCompositionEngine_UpdateSchedulerSettings
HRESULT MilCompositionEngine_UpdateSchedulerSettings(int priority, MilScheduleType::Enum scheduleType)
{
    return UpdateSchedulerSettings(priority, scheduleType);
}

// 0x7FF4E112AC0 MilCompositionEngine_GetComposedEventId
HRESULT MilCompositionEngine_GetComposedEventId(UINT *pId)
{
    return GetCompositionEngineComposedEventId(pId);
}

// 0x7FF4E0FB34C MilCompositionEngine_GetFeedbackReader
// A CMrowReader<_DWM_TIMING_INFO_EX> the caller deletes through its vtable.
HRESULT MilCompositionEngine_GetFeedbackReader(void **ppReader)
{
    return GetCompositionEngineFeedbackReader(reinterpret_cast<CMrowReader<_DWM_TIMING_INFO_EX> **>(ppReader));
}

// 0x7FF4E140940 MilConnectionManager_NotifyHostEvent
// A broadcast notification of the class to the DWM's connection; HostEvent15 carries the value.
HRESULT MilConnectionManager_NotifyHostEvent(HMIL_CONNECTIONMANAGER__ *pManager, MilMessageClass::Enum messageClass,
                                             long value)
{
    HRESULT hr;
    UCE_RDP_HEADER *pPacket = nullptr;
    MIL_MESSAGE *pMessage = nullptr;

    if (!pManager)
        IFCFAIL(E_INVALIDARG, 227);

    IFC(CTransportCmdPacker::AllocateNotification(MilRdpControl::BroadcastNotification, messageClass, 0, &pPacket,
                                                  &pMessage, nullptr), 236);
    if (messageClass == MilMessageClass::HostEvent15)
        memcpy(pMessage->data, &value, sizeof(value));
    IFC(AsConnectionManager(pManager)->NotifyHostedDwmOfHostEvent(pPacket), 243);

Cleanup:
    GpFree(pPacket);
    return hr;
}

// 0x7FF4E140E80 SetMilPerfInstrumentationFlags
void SetMilPerfInstrumentationFlags(UINT flags)
{
    g_uMilPerfInstrumentationFlags = flags;
}

// ---------------------------------------------------------------------------------------------------------------------
// Connections, transports, connection managers (Globals.md 2.4)

// 0x7FF4E0FEB68 MilConnection_CreateChannel
// A channel with a parent shares its composition.
HRESULT MilConnection_CreateChannel(HMIL_CONNECTION__ *pConnection, MIL_CHANNEL__ *pParent, MIL_CHANNEL__ **ppChannel)
{
    HRESULT hr;
    CMilChannel *pChannel = nullptr;
    if (!ppChannel)
        IFCFAIL(E_INVALIDARG, 694);
    if (!pConnection)
        IFCFAIL(E_INVALIDARG, 697);
    IFC(AsConnection(pConnection)->CreateChannel(pParent ? AsChannel(pParent)->GetChannelId() : 0, &pChannel), 710);
    *ppChannel = reinterpret_cast<MIL_CHANNEL__ *>(pChannel);
Cleanup:
    return hr;
}

// 0x7FF4E118B20 MilConnection_DestroyChannel
HRESULT MilConnection_DestroyChannel(MIL_CHANNEL__ *pChannel)
{
    HRESULT hr;
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 789);
    IFC(AsChannel(pChannel)->Destroy(), 791);
Cleanup:
    return hr;
}

// 0x7FF4E0FFD6C MilConnection_HandleSfmEventOnPartition
HRESULT MilConnection_HandleSfmEventOnPartition(HMIL_CONNECTION__ *pConnection, MIL_CHANNEL__ *pChannel)
{
    HRESULT hr;
    if (!pConnection)
        IFCFAIL(E_INVALIDARG, 737);
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 740);
    IFC(AsConnection(pConnection)->HandleSFMEventOnPartition(AsChannel(pChannel)->GetChannelId(), TRUE), 744);
Cleanup:
    return hr;
}

// 0x7FF4E118F68 MilConnection_ClearSfmEventOnPartition
HRESULT MilConnection_ClearSfmEventOnPartition(HMIL_CONNECTION__ *pConnection, MIL_CHANNEL__ *pChannel)
{
    HRESULT hr;
    if (!pConnection)
        IFCFAIL(E_INVALIDARG, 769);
    if (!pChannel)
        IFCFAIL(E_INVALIDARG, 772);
    IFC(AsConnection(pConnection)->HandleSFMEventOnPartition(AsChannel(pChannel)->GetChannelId(), FALSE), 776);
Cleanup:
    return hr;
}

// 0x7FF4E100434 MilTransport_Create
// A client connection over a new transport. pParameters and cbParameters (at least 32, a multiple of 16) go together;
// without them the session's defaults are used. Failures are traced through MilInstrumentationCheckHR, which ignores
// the expected transport failures.
HRESULT MilTransport_Create(HMIL_CONNECTIONMANAGER__ *pManager, MIL_TRANSPORT_PARAMETERS *pParameters,
                            unsigned __int64 cbParameters, HMIL_CONNECTION__ **ppConnection)
{
    HRESULT hr;
    UINT line;
    bool fOwnParameters = false;
    IMilCommandTransport *pTransport = nullptr;
    CMilConnection *pConnection = nullptr;

    if (!pManager)
    {
        hr = E_INVALIDARG;
        line = 513;
        goto Fail;
    }
    if (!ppConnection)
    {
        hr = E_INVALIDARG;
        line = 523;
        goto Fail;
    }
    if ((pParameters != nullptr) != (cbParameters != 0))
    {
        hr = E_INVALIDARG;
        line = 532;
        goto Fail;
    }
    if (cbParameters - 1 <= 0x1E)
    {
        hr = E_INVALIDARG;
        line = 543;
        goto Fail;
    }
    if (!pParameters)
    {
        unsigned __int64 cbDefault = 0;
        hr = CConnectionHelpers::CreateTransportParameters(false, &pParameters, &cbDefault);
        if (FAILED(hr))
        {
            line = 557;
            goto Fail;
        }
        // Only the low byte is replaced in the binary.
        cbParameters = (cbParameters & ~0xFFull) | (cbDefault & 0xFF);
        fOwnParameters = true;
    }

    if (cbParameters & 0xF)
    {
        hr = E_INVALIDARG;
        line = 581;
        goto Fail;
    }

    hr = CTransportHelpers::GetDefaultTransportTypes(pParameters);
    if (FAILED(hr))
    {
        line = 593;
        goto Fail;
    }

    hr = CConnectionHelpers::CreatePacketTransport(AsConnectionManager(pManager), pParameters, &pTransport);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgTransportCreateIgnore,
                                  ARRAYSIZE(s_rgTransportCreateIgnore), hr, 607);
    }
    else
    {
        hr = CConnectionHelpers::CreateConnectionFromTransport(pTransport, pParameters, &pConnection);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgTransportCreateIgnore,
                                      ARRAYSIZE(s_rgTransportCreateIgnore), hr, 618);
        }
        else
        {
            *ppConnection = reinterpret_cast<HMIL_CONNECTION__ *>(pConnection);
            pConnection = nullptr;
        }
        if (pConnection)
            pConnection->Release();
    }
    if (pTransport)
        pTransport->Release();
    goto Cleanup;

Fail:
    MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgTransportCreateIgnore,
                              ARRAYSIZE(s_rgTransportCreateIgnore), hr, line);

Cleanup:
    if (fOwnParameters)
        GpFree(pParameters);
    return hr;
}

// 0x7FF4E140B5C MilTransport_CreateFromPacketTransport
// A client connection over a transport the caller made (MilCrossThreadPacketTransport_Create).
HRESULT MilTransport_CreateFromPacketTransport(HMIL_CONNECTIONMANAGER__ *pManager, HMIL_COMMANDTRANSPORT__ *pTransport,
                                               HMIL_CONNECTION__ **ppConnection)
{
    HRESULT hr;
    CMilConnection *pConnection = nullptr;
    if (!pManager)
        IFCFAIL(E_INVALIDARG, 435);
    if (!pTransport)
        IFCFAIL(E_INVALIDARG, 436);
    if (!ppConnection)
        IFCFAIL(E_INVALIDARG, 442);
    IFC(CConnectionHelpers::CreateConnectionFromTransport(AsTransport(pTransport), nullptr, &pConnection), 450);
    *ppConnection = reinterpret_cast<HMIL_CONNECTION__ *>(pConnection);
Cleanup:
    return hr;
}

// 0x7FF4E140BEC MilTransport_CreateTransportParameters
// The session's default parameters (the caller frees them), with their fConnected and generation.
HRESULT MilTransport_CreateTransportParameters(bool fLocal, int *pfConnected, UINT *pGeneration,
                                               MIL_TRANSPORT_PARAMETERS **ppParameters, unsigned __int64 *pcbParameters)
{
    HRESULT hr;
    if (!pfConnected)
        IFCFAIL(E_INVALIDARG, 467);
    if (!pGeneration)
        IFCFAIL(E_INVALIDARG, 468);
    if (!ppParameters)
        IFCFAIL(E_INVALIDARG, 469);
    if (!pcbParameters)
        IFCFAIL(E_INVALIDARG, 470);
    IFC(CConnectionHelpers::CreateTransportParameters(fLocal, ppParameters, pcbParameters), 476);
    *pfConnected = (*ppParameters)->fConnected;
    *pGeneration = (*ppParameters)->generation;
Cleanup:
    return hr;
}

// 0x7FF4E100050 MilTransport_CreateSurfaceManager
HRESULT MilTransport_CreateSurfaceManager(IMilRedirectedGDISurfaceManager **ppSurfaceManager)
{
    return CMilSurfaceManager::Create(ppSurfaceManager);
}

// 0x7FF4E1002C0 MilTransport_InitializeConnectionManager
HRESULT MilTransport_InitializeConnectionManager(IMilRedirectedGDISurfaceManager *pSurfaceManager,
                                                 HMIL_CONNECTIONMANAGER__ **ppManager)
{
    CMilConnectionManager *pManager = nullptr;
    HRESULT hr = CMilConnectionManager::CreateConnectionManager(pSurfaceManager, &pManager);
    if (FAILED(hr))
        DoStackCapture(hr, 171);
    else
        *ppManager = reinterpret_cast<HMIL_CONNECTIONMANAGER__ *>(pManager);
    return hr;
}

// 0x7FF4E11A558 MilTransport_ShutDownConnectionManager
HRESULT MilTransport_ShutDownConnectionManager(HMIL_CONNECTIONMANAGER__ *pManager)
{
    if (!pManager)
    {
        DoStackCapture(E_INVALIDARG, 196);
        return E_INVALIDARG;
    }
    AsConnectionManager(pManager)->Release();
    return S_OK;
}

// 0x7FF4E11A594 MilTransport_DisconnectTransport
// Closes the connection's transport and drops the caller's reference.
HRESULT MilTransport_DisconnectTransport(HMIL_CONNECTION__ *pConnection)
{
    if (!pConnection)
    {
        DoStackCapture(E_INVALIDARG, 642);
        return E_INVALIDARG;
    }
    AsConnection(pConnection)->GetTransport()->Close();
    AsConnection(pConnection)->Release();
    return S_OK;
}

// 0x7FF4E0DE1A0 MilTransport_AddRef
// The export points at a folded body (PDB: CMILCacheableResource::CacheRelease): `return vtbl[+0x08](pConnection)`.
ULONG MilTransport_AddRef(HMIL_CONNECTION__ *pConnection)
{
    return AsConnection(pConnection)->AddRef();
}

// 0x7FF4E119034 MilTransport_Release
ULONG MilTransport_Release(HMIL_CONNECTION__ *pConnection)
{
    return AsConnection(pConnection)->Release();
}

// 0x7FF4E140AE4 MilCrossThreadPacketTransport_Create
HRESULT MilCrossThreadPacketTransport_Create(HMIL_CONNECTIONMANAGER__ *pManager, MilMarshalType::Enum marshalType,
                                             HMIL_COMMANDTRANSPORT__ **ppTransport)
{
    HRESULT hr;
    CMilCrossThreadTransport *pTransport = nullptr;
    if (!pManager)
        IFCFAIL(E_INVALIDARG, 355);
    if (!ppTransport)
        IFCFAIL(E_INVALIDARG, 356);
    IFC(CMilCrossThreadTransport::CreatePacketTransport(AsConnectionManager(pManager)->GetServerConnectionManager(),
                                                        marshalType, &pTransport), 361);
    *ppTransport = reinterpret_cast<HMIL_COMMANDTRANSPORT__ *>(static_cast<IMilCommandTransport *>(pTransport));
Cleanup:
    return hr;
}

// 0x7FF4E140A04 MilTransport_Open
HRESULT MilTransport_Open(HMIL_COMMANDTRANSPORT__ *pTransport, IMilNotificationTransport *pNotify)
{
    HRESULT hr;
    if (!pTransport)
        IFCFAIL(E_INVALIDARG, 271);
    if (!pNotify)
        IFCFAIL(E_INVALIDARG, 272);
    IFC(AsTransport(pTransport)->Open(pNotify), 274);
Cleanup:
    return hr;
}

// 0x7FF4E140A58 MilTransport_Close
HRESULT MilTransport_Close(HMIL_COMMANDTRANSPORT__ *pTransport)
{
    if (!pTransport)
    {
        DoStackCapture(E_INVALIDARG, 299);
        return E_INVALIDARG;
    }
    AsTransport(pTransport)->Close();
    return S_OK;
}

// 0x7FF4E140A90 MilTransport_PostPacket
HRESULT MilTransport_PostPacket(HMIL_COMMANDTRANSPORT__ *pTransport, UCE_RDP_HEADER *pPacket)
{
    HRESULT hr;
    if (!pTransport)
        IFCFAIL(E_INVALIDARG, 327);
    if (!pPacket)
        IFCFAIL(E_INVALIDARG, 328);
    IFC(AsTransport(pTransport)->PostPacket(pPacket), 330);
Cleanup:
    return hr;
}

// 0x7FF4E140CA4 MilCommandTransport_AddRef
ULONG MilCommandTransport_AddRef(HMIL_COMMANDTRANSPORT__ *pTransport)
{
    return AsTransport(pTransport)->AddRef();
}

// 0x7FF4E140CB4 MilCommandTransport_Release
ULONG MilCommandTransport_Release(HMIL_COMMANDTRANSPORT__ *pTransport)
{
    return AsTransport(pTransport)->Release();
}

// 0x7FF4E0B44A8 MilConnection_RecordUCE
// The export points at a folded `xor eax, eax; ret` (PDB: CFillTessellator::SendGeometryModifiers).
extern "C" HRESULT MilConnection_RecordUCE()
{
    return S_OK;
}

// 0x7FF4E0B44CC MilCoreClientIsDwm
// The export points at a folded bare `ret` (PDB: CHwHWNDRenderTarget::UpdatePresentProperties); dwmredir declares it
// void and calls it before MilCompositionEngine_InitializePartitionManager.
void MilCoreClientIsDwm()
{
}

// ---------------------------------------------------------------------------------------------------------------------
// Player (Globals.md 2.5)

// 0x7FF4E140D58 MilPlayer_Create
// Not implemented in dwmcore.
HRESULT MilPlayer_Create(HMIL_PLAYER__ **ppPlayer)
{
    HRESULT hr = ppPlayer ? E_NOTIMPL : E_INVALIDARG;
    DoStackCapture(hr, ppPlayer ? 1521 : 1512);
    return hr;
}

// 0x7FF4E140D90 MilPlayer_Process
// Not implemented in dwmcore.
HRESULT MilPlayer_Process(HMIL_PLAYER__ *pPlayer, const BYTE *pb1, const BYTE *pb2, const BYTE *pb3, UINT cb)
{
    UNREFERENCED_PARAMETER(pb2);
    UNREFERENCED_PARAMETER(pb3);
    UNREFERENCED_PARAMETER(cb);
    HRESULT hr;
    UINT line;
    if (!pPlayer)
    {
        hr = E_INVALIDARG;
        line = 1538;
    }
    else if (!pb1)
    {
        hr = E_INVALIDARG;
        line = 1539;
    }
    else
    {
        hr = E_NOTIMPL;
        line = 1552;
    }
    DoStackCapture(hr, line);
    return hr;
}

// ---------------------------------------------------------------------------------------------------------------------
// Visual targets (Globals.md 2.6)

// 0x7FF4E1072E0 sub_7FF4E1072E0 (static initializer; destructor 0x7FF4E174BCC)
// The windows attached as visual targets.
static DynArray<HWND, 0> g_hwndMap;         // 0x7FF4E18FA58

// 0x7FF4E140E90 MilVisualTarget_AttachToHwnd
// E_ACCESSDENIED when the window is already attached.
HRESULT MilVisualTarget_AttachToHwnd(HWND hwnd)
{
    HRESULT hr;
    CCriticalSectionLock lock(&g_csCompositionEngine);

    if (g_hwndMap.Find(hwnd) < g_hwndMap.GetCount())
    {
        hr = E_ACCESSDENIED;
        DoStackCapture(hr, 53);
        return hr;
    }

    hr = g_hwndMap.Add(hwnd);
    if (FAILED(hr))
        DoStackCapture(hr, 44);
    return hr;
}

// 0x7FF4E140F6C MilVisualTarget_DetachFromHwnd
// E_INVALIDARG when the window is not attached.
HRESULT MilVisualTarget_DetachFromHwnd(HWND hwnd)
{
    CCriticalSectionLock lock(&g_csCompositionEngine);

    if (!g_hwndMap.Remove(hwnd))
    {
        DoStackCapture(E_INVALIDARG, 85);
        return E_INVALIDARG;
    }
    return S_OK;
}

// ---------------------------------------------------------------------------------------------------------------------
// Factory, version, utility (Globals.md 2.7)

// 0x7FF4E140840 MILCreateFactory
// The client must pass the factory version 0x1042EA27 (WINCODEC_ERR_UNSUPPORTEDVERSION otherwise).
extern "C" HRESULT MILCreateFactory(CMILFactory **ppFactory, int version)
{
    HRESULT hr;
    if (!ppFactory)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 44);
        return hr;
    }
    if (version != 0x1042EA27)
    {
        hr = WINCODEC_ERR_UNSUPPORTEDVERSION;
        DoStackCapture(hr, 52);
        return hr;
    }
    CMILFactory *pFactory = nullptr;
    hr = CMILFactory::Create(&pFactory);
    if (SUCCEEDED(hr))
    {
        *ppFactory = pFactory;
        pFactory = nullptr;
    }
    else
    {
        DoStackCapture(hr, 55);
    }
    if (pFactory)
        pFactory->Release();
    return hr;
}

// 0x7FF4E0FE2C4 MilVersionCheck
HRESULT MilVersionCheck(UINT uiVersion)
{
    if (uiVersion != MIL_SDK_VERSION)
    {
        DoStackCapture(WINCODEC_ERR_UNSUPPORTEDVERSION, 46);
        return WINCODEC_ERR_UNSUPPORTEDVERSION;
    }
    return S_OK;
}

// 0x7FF4E140DDC MilUtility_GetTileBrushMapping
void MilUtility_GetTileBrushMapping(const D3DMATRIX *pTransform, const D3DMATRIX *pRelativeTransform,
                                    MilStretch::Enum stretch, MilHorizontalAlignment::Enum alignX,
                                    MilVerticalAlignment::Enum alignY, MilBrushMappingMode::Enum viewportUnits,
                                    MilBrushMappingMode::Enum viewboxUnits, const MilPointAndSizeD *pShapeBounds,
                                    const MilPointAndSizeD *pContentBounds, MilPointAndSizeD *pViewport,
                                    MilPointAndSizeD *pViewbox, D3DMATRIX *pContentToViewport, int *pfBrushIsEmpty)
{
    CTileBrushUtils::CalculateTileBrushMapping(reinterpret_cast<const CMILMatrix *>(pTransform),
                                               reinterpret_cast<const CMILMatrix *>(pRelativeTransform), stretch, alignX, alignY,
                                               viewportUnits, viewboxUnits, pShapeBounds, pContentBounds, 1.0f, 1.0f, pViewport,
                                               pViewbox, nullptr, nullptr, reinterpret_cast<CMILMatrix *>(pContentToViewport),
                                               pfBrushIsEmpty);
}

// 0x7FF4E153EF0 MIL3DCalcBrushToIdealSampleSpace
HRESULT MIL3DCalcBrushToIdealSampleSpace(const CMatrix<CoordinateSpace::Local3D, CoordinateSpace::PageInPixels> *pWorldTransform,
                                         const CMilPointAndSize3F *pBounds,
                                         const CRectF<CoordinateSpace::BaseSampling> *pSampleBounds,
                                         CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::IdealSampling> *pOut)
{
    if (!pWorldTransform || !pBounds || !pSampleBounds || !pOut)
    {
        DoStackCapture(E_INVALIDARG, 41);
        return E_INVALIDARG;
    }

    CMultiOutSpaceMatrix<CoordinateSpace::Local3D> worldTransform(*pWorldTransform);
    Calc2DBoundsAndIdealSamplingEstimates(worldTransform, pBounds, pSampleBounds, pOut, nullptr, nullptr);
    return S_OK;
}

// 0x7FF4E153F40 MIL3DCalcProjected2DBounds
HRESULT MIL3DCalcProjected2DBounds(const CMatrix<CoordinateSpace::Local3D, CoordinateSpace::PageInPixels> *pWorldTransform,
                                   const CMilPointAndSize3F *pBounds, CRectF<CoordinateSpace::PageInPixels> *pOut)
{
    if (!pWorldTransform || !pBounds || !pOut)
    {
        DoStackCapture(E_INVALIDARG, 93);
        return E_INVALIDARG;
    }

    CalcProjectedBounds(*pWorldTransform, pBounds, pOut, nullptr);
    return S_OK;
}
