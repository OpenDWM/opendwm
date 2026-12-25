#pragma once

// The dwmredir and dwmcore exports and private user32 entry points the lifecycle calls (docs/dwm.md sections 5 and 7).
// Their import libraries come from src/import/*.def.

#include <windows.h>
#include <dwmapi.h>
#include <evntprov.h>

#include "LpcTypes.h"

struct CompositionInfo;
struct IPortMessage;
struct StartupInfo;

struct HMIL_CONNECTIONMANAGER__;
struct HMIL_CONNECTION__;
struct MIL_CHANNEL__;
struct MIL_MESSAGE;

// _DWM_ASSESSMENT_INPUT, docs/dwm.md section 7.
struct DWM_ASSESSMENT_INPUT
{
    DWORD cbSize;               // +0x00 0x28
    DWORD dwVersion;            // +0x04 0
    BOOL fWithTransparency;     // +0x08 (guess: name)
    UINT cDisplays;             // +0x0C
    UINT cTotalPixels;          // +0x10
    UINT cBytesPerPixel;        // +0x14 4
    UINT cxDisplay;             // +0x18
    UINT cyDisplay;             // +0x1C
    UINT uTier0;                // +0x20
    UINT uTier1;                // +0x24
};
static_assert(sizeof(DWM_ASSESSMENT_INPUT) == 0x28, "DWM_ASSESSMENT_INPUT layout");

// What WinSqmAddToStream takes.
struct SQM_STREAM_ENTRY
{
    DWORD dwType;               // 1 number, 2 string
    union
    {
        const WCHAR *pszValue;
        DWORD dwValue;
    };
};
static_assert(sizeof(SQM_STREAM_ENTRY) == 0x10, "SQM_STREAM_ENTRY layout");

// What WinSqmAddToStreamEx takes. CWmiEdidInfo::RecordEdidInfo is its one caller.
struct SQM_STREAM_ENTRY_EX
{
    DWORD cbEntry;              // 0x10 (guess: the size)
    DWORD dwType;               // 1 number, 2 string
    union
    {
        const WCHAR *pszValue;
        DWORD dwValue;
    };
};
static_assert(sizeof(SQM_STREAM_ENTRY_EX) == 0x10, "SQM_STREAM_ENTRY_EX layout");

// WNODE_SINGLE_INSTANCE up to its variable data, from wmistr.h, which needs more of the DDK than this project has.
struct WNODE_SINGLE_INSTANCE_HEAD
{
    DWORD dwBufferSize;         // +0x00
    DWORD dwProviderId;         // +0x04
    DWORD dwVersion;            // +0x08
    BYTE rgbHeaderRest[0x24];
    DWORD dwOffsetInstanceName; // +0x30
    DWORD dwInstanceIndex;      // +0x34
    DWORD dwDataBlockOffset;    // +0x38
    DWORD dwSizeDataBlock;      // +0x3C
};
static_assert(sizeof(WNODE_SINGLE_INSTANCE_HEAD) == 0x40, "WNODE_SINGLE_INSTANCE_HEAD layout");

// SHLWAPI's SHGetSignatureInfo, by ordinal 559.
struct SIGNATURE_INFO
{
    DWORD cbSize;               // +0x00 0x58
    BYTE rgbReserved[12];
    DWORD dwFlags;              // +0x10 bit 0: pszProgram is set, bit 1: pszPublisher is set
    WCHAR *pszProgram;          // +0x18 (guess: name)
    DWORD cchProgram;           // +0x20
    WCHAR *pszPublisher;        // +0x28 (guess: name)
    DWORD cchPublisher;         // +0x30
    BYTE rgbTail[0x24];
};
static_assert(sizeof(SIGNATURE_INFO) == 0x58, "SIGNATURE_INFO layout");

const int c_nMilMarshalTypeCrossMachine = 4;    // MilMarshalType: the only value dwm.exe tests
const int c_nMilScheduleTypeVerticalBlank = 3;  // MilScheduleType

extern "C" {
HRESULT WINAPI DwmInitializeTransport(const StartupInfo *pStartupInfo, CompositionInfo *pCompositionInfo);
HRESULT WINAPI DwmShutdownTransport(CompositionInfo *pCompositionInfo);
HRESULT WINAPI DwmRedirectionManagerDispatchMessage(IPortMessage *pMessage, const REMOTE_PORT_VIEW *pView);
HRESULT WINAPI DwmRedirectionManagerFailMessage(IPortMessage *pMessage, HRESULT hr);
HRESULT WINAPI DwmRedirectionManagerEnableMMCSS(bool fEnable);
HRESULT WINAPI DwmRedirectionManagerPlayingVideo(bool fPlaying);
HRESULT WINAPI DwmRedirectionManagerLockMemoryAllocations(bool fLock);
HRESULT WINAPI DwmRedirectionManagerShouldRemainOnHibernate(bool *pfRemain);
HRESULT WINAPI DwmRedirectionManagerShutdown();
// PORT10: OpenDWM's own (dwmredir's src/platform/UserKeys.h; platform/UserKeys.h here).
BOOL DwmRedirectionManagerOpenUserKey(BOOL fPolicy, HKEY *phKey);
void DwmRedirectionManagerSetUserKeys(HKEY hkeyPreferences, HKEY hkeyPolicies);

HRESULT WINAPI MilConnection_CreateChannel(HMIL_CONNECTION__ *hConnection, MIL_CHANNEL__ *pParent, MIL_CHANNEL__ **ppChannel);
HRESULT WINAPI MilConnection_DestroyChannel(MIL_CHANNEL__ *pChannel);
HRESULT WINAPI MilConnection_HandleSfmEventOnPartition(HMIL_CONNECTION__ *hConnection, MIL_CHANNEL__ *pChannel);
HRESULT WINAPI MilConnection_ClearSfmEventOnPartition(HMIL_CONNECTION__ *hConnection, MIL_CHANNEL__ *pChannel);
HRESULT WINAPI MilChannel_GetMarshalType(MIL_CHANNEL__ *pChannel, int *pnMarshalType);
HRESULT WINAPI MilCompositionEngine_UpdateSchedulerSettings(int nPriority, int nScheduleType);

HRESULT WINAPI MilResource_SendCommand(void *pvCommand, UINT cbCommand, MIL_CHANNEL__ *pChannel);
HRESULT WINAPI MilChannel_CommitChannel(MIL_CHANNEL__ *pChannel);
HRESULT WINAPI MilComposition_WaitForNextMessage(MIL_CHANNEL__ *pChannel, DWORD nCount, void *const *pHandles, int bWaitAll,
                                                 DWORD dwMilliseconds, DWORD *pdwResult);
HRESULT WINAPI MilComposition_PeekNextMessage(MIL_CHANNEL__ *pChannel, MIL_MESSAGE *pMessage, unsigned __int64 cbMessage,
                                              int *pfGotMessage);
HRESULT WINAPI DwmVersionCheck(UINT uVersion);

BOOL WINAPI DwmStartRedirection(BOOL fStart);
BOOL WINAPI DwmStopRedirection();

// Private user32, docs/dwm.md section 7.
HDESK WINAPI OpenThreadDesktop(DWORD dwThreadId, DWORD dwFlags, BOOL fInherit, ACCESS_MASK desiredAccess);
BOOL WINAPI RegisterGhostWindow(HWND hWndGhost, HWND hWndHung);
BOOL WINAPI RegisterFrostWindow(HWND hWndGhost, HWND hWndHung);
HWND WINAPI GhostWindowFromHungWindow(HWND hWndHung);
HWND WINAPI HungWindowFromGhostWindow(HWND hWndGhost);
BOOL WINAPI RegisterErrorReportingDialog(HWND hWnd, DWORD dwProcessId);
HICON WINAPI InternalGetWindowIcon(HWND hWnd, UINT uType);
BOOL WINAPI EndTask(HWND hWnd, BOOL fShutdown, BOOL fForce);

// dwmapi, by ordinal 118 and 119, and delay-loaded.
HRESULT WINAPI DwmpGetAssessment(const DWM_ASSESSMENT_INPUT *pInput, DWORD *pdwScore);
HRESULT WINAPI DwmpGetAssessmentUsage(HWND hWnd, DWORD *pdwPolicy);
HRESULT WINAPI DwmpRegisterThumbnail(HWND hWndDestination, HWND hWndSource, BOOL fGhost, int nReserved, HTHUMBNAIL *phThumbnail);

HRESULT WINAPI SHGetSignatureInfo(const WCHAR *pszFile, DWORD dwFlags, SIGNATURE_INFO *pInfo);

// WINSTA, delay-loaded.
BOOLEAN WINAPI WinStationGetConnectionProperty(ULONG uSessionId, const GUID *pPropertyType, void **ppProperty);
BOOLEAN WINAPI WinStationFreePropertyValue(void *pProperty);
BOOLEAN WINAPI WinStationQueryInformationW(HANDLE hServer, ULONG uSessionId, int infoClass, void *pvInfo, ULONG cbInfo,
                                           ULONG *pcbReturned);

// ADVAPI32, delay-loaded.
ULONG WINAPI WmiOpenBlock(GUID *pGuid, ULONG dwDesiredAccess, HANDLE *phBlock);
ULONG WINAPI WmiCloseBlock(HANDLE hBlock);
ULONG WINAPI WmiQuerySingleInstanceW(HANDLE hBlock, const WCHAR *pszInstanceName, ULONG *pcbBuffer, void *pvBuffer);

// ntdll
ULONG WINAPI WinSqmIsOptedIn();
void WINAPI WinSqmAddToStream(void *hSession, DWORD dwDataPointId, DWORD cEntries, const SQM_STREAM_ENTRY *pEntries);
void WINAPI WinSqmAddToStreamEx(void *hSession, DWORD dwDataPointId, DWORD cEntries, const SQM_STREAM_ENTRY_EX *pEntries, DWORD dwFlags);
void WINAPI WinSqmIncrementDWORD(void *hSession, DWORD dwDataPointId, DWORD dwIncrement);
ULONG WINAPI EtwEventWriteNoRegistration(const GUID *pProviderId, const EVENT_DESCRIPTOR *pDescriptor, ULONG cData, void *pData);

// gdi32, which the SDK declares only in d3dkmthk.h. D3DKMT_SCHEDULINGPRIORITYCLASS: 2 normal, 5 realtime.
NTSTATUS WINAPI D3DKMTSetProcessSchedulingPriorityClass(HANDLE hProcess, int nPriorityClass);
}
