#include "FakeDwmcore.h"

static FakeCall s_calls[2048];
static UINT s_cCalls;
static UINT s_nextHandle;
static int s_refCounts[1024];       // per handle
static bool s_fInCommand;
static bool s_fOverflow;            // a call or a handle did not fit: the test's recording is incomplete
static BYTE s_rgbSyncReply[64];
static UINT s_cbSyncReply;          // 0: sync commands fail with E_NOTIMPL
static BYTE s_rgbLastSync[256];
static UINT s_cbLastSync;
static HRESULT s_hrCreate;
static HWND s_hwndDragTop;          // MilInput_HitTestMouse's one region (SetDragRegion)
static RECT s_rcDrag;
static bool s_fDragMoves;
static HANDLE s_hDragSink;
static HWND s_hwndLastDragQuery;

void FakeDwmcore::Reset()
{
    s_cCalls = 0;
    s_nextHandle = 1;
    memset(s_refCounts, 0, sizeof(s_refCounts));
    s_fInCommand = false;
    s_fOverflow = false;
    s_cbSyncReply = 0;
    s_cbLastSync = 0;
    s_hrCreate = S_OK;
    s_hwndDragTop = nullptr;
    s_hwndLastDragQuery = nullptr;
}

void FakeDwmcore::SetDragRegion(HWND hwndTop, const RECT &rc, HANDLE hSink, bool fMoves)
{
    s_hwndDragTop = hwndTop;
    s_rcDrag = rc;
    s_fDragMoves = fMoves;
    s_hDragSink = hSink;
}

HWND FakeDwmcore::LastDragQuery()
{
    return s_hwndLastDragQuery;
}

void FakeDwmcore::SetSyncReply(const void *pReply, UINT cb)
{
    s_cbSyncReply = pReply ? (cb < sizeof(s_rgbSyncReply) ? cb : (UINT)sizeof(s_rgbSyncReply)) : 0;
    if (s_cbSyncReply)
        memcpy(s_rgbSyncReply, pReply, s_cbSyncReply);
}

const BYTE *FakeDwmcore::LastSyncCommand(UINT *pcb)
{
    *pcb = s_cbLastSync;
    return s_rgbLastSync;
}

void FakeDwmcore::SetCreateResult(HRESULT hr)
{
    s_hrCreate = hr;
}

bool FakeDwmcore::Overflowed()
{
    return s_fOverflow;
}

UINT FakeDwmcore::GetCallCount()
{
    return s_cCalls;
}

const FakeCall &FakeDwmcore::GetCall(UINT i)
{
    return s_calls[i];
}

UINT FakeDwmcore::CountLiveHandles()
{
    UINT c = 0;
    for (UINT i = 0; i < ARRAYSIZE(s_refCounts); ++i)
        c += s_refCounts[i] > 0;
    return c;
}

static FakeCall *NewCall(FakeCallKind kind, MIL_CHANNEL__ *pChannel)
{
    if (s_cCalls >= ARRAYSIZE(s_calls))
    {
        s_fOverflow = true;
        return &s_calls[ARRAYSIZE(s_calls) - 1];
    }
    FakeCall *pCall = &s_calls[s_cCalls++];
    memset(pCall, 0, offsetof(FakeCall, data));     // Append writes the data
    pCall->kind = kind;
    pCall->pChannel = pChannel;
    return pCall;
}

static void Append(FakeCall *pCall, const void *pv, UINT cb)
{
    if (pCall->cb + cb <= sizeof(pCall->data))
        memcpy(pCall->data + pCall->cb, pv, cb);
    pCall->cb += cb;
}

extern "C" {

HRESULT MilResource_CreateOrAddRefOnChannel(MIL_CHANNEL__ *pChannel, MIL_RESOURCE_TYPE type, HMIL_RESOURCE *phResource)
{
    if (*phResource)
    {
        FakeCall *pCall = NewCall(FakeAddRef, pChannel);
        pCall->handle = *phResource;
        ++s_refCounts[*phResource];
        return S_OK;
    }

    if (FAILED(s_hrCreate))
        return s_hrCreate;
    FakeCall *pCall = NewCall(FakeCreate, pChannel);
    if (s_nextHandle >= ARRAYSIZE(s_refCounts))
    {
        s_fOverflow = true;
        return E_OUTOFMEMORY;
    }
    *phResource = s_nextHandle++;
    pCall->handle = *phResource;
    pCall->type = type;
    s_refCounts[*phResource] = 1;
    return S_OK;
}

HRESULT MilResource_ReleaseOnChannel(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hResource, int *pfDeleted)
{
    FakeCall *pCall = NewCall(FakeRelease, pChannel);
    pCall->handle = hResource;
    if (!hResource)
        return E_INVALIDARG;
    int cRef = --s_refCounts[hResource];
    if (pfDeleted)
        *pfDeleted = cRef == 0;
    return S_OK;
}

HRESULT MilResource_SendCommand(void *pvCommand, UINT cbCommand, MIL_CHANNEL__ *pChannel)
{
    FakeCall *pCall = NewCall(FakeCommand, pChannel);
    pCall->cbHeader = cbCommand;
    Append(pCall, pvCommand, cbCommand);
    return S_OK;
}

HRESULT MilChannel_BeginCommand(MIL_CHANNEL__ *pChannel, void *pvCommand, UINT cbCommand, UINT cbExtra)
{
    if (s_fInCommand)
        return E_UNEXPECTED;
    s_fInCommand = true;
    FakeCall *pCall = NewCall(FakeCommand, pChannel);
    pCall->cbHeader = cbCommand;
    pCall->cbDeclaredPayload = cbExtra;
    Append(pCall, pvCommand, cbCommand);
    return S_OK;
}

HRESULT MilChannel_AppendCommandData(MIL_CHANNEL__ *pChannel, void *pvData, UINT cbSize)
{
    UNREFERENCED_PARAMETER(pChannel);
    if (!s_fInCommand)
        return E_UNEXPECTED;
    Append(&s_calls[s_cCalls - 1], pvData, cbSize);
    return S_OK;
}

HRESULT MilChannel_EndCommand(MIL_CHANNEL__ *pChannel)
{
    UNREFERENCED_PARAMETER(pChannel);
    if (!s_fInCommand)
        return E_UNEXPECTED;
    s_fInCommand = false;
    return S_OK;
}

HRESULT MilResource_SendCommandBitmapSource(HMIL_RESOURCE hResource, IMILBitmapSource *pBitmapSource,
                                            BOOL fShareBitmap, BOOL fSystemMemory, MIL_CHANNEL__ *pChannel)
{
    UNREFERENCED_PARAMETER(fShareBitmap);
    UNREFERENCED_PARAMETER(fSystemMemory);
    FakeCall *pCall = NewCall(FakeBitmapSource, pChannel);
    pCall->handle = hResource;
    return pBitmapSource->GetSize(&pCall->bitmapWidth, &pCall->bitmapHeight);
}

// dwmcore's Master Input Thread: none in the host tests (MitHitTest's hit test is tested directly).
BOOL MilInput_Start(PFN_MilInputHitTest pfnHitTest, PFN_MilInputTopWindow pfnTopWindow, PFN_MilInputActive pfnActive)
{
    UNREFERENCED_PARAMETER(pfnHitTest);
    UNREFERENCED_PARAMETER(pfnTopWindow);
    UNREFERENCED_PARAMETER(pfnActive);
    return FALSE;
}

void MilInput_Stop()
{
}

void MilInput_RequestCursorUpdate()
{
}

// The region SetDragRegion gave: a duplicate of its sink, as dwmcore's.
static BOOL HitRegion(HWND hwndTop, POINT pt, MilInputTarget *pTarget)
{
    s_hwndLastDragQuery = hwndTop;
    *pTarget = {};
    if (!s_hwndDragTop || hwndTop != s_hwndDragTop || !PtInRect(&s_rcDrag, pt) ||
        !DuplicateHandle(GetCurrentProcess(), s_hDragSink, GetCurrentProcess(), &pTarget->hSink, 0, FALSE,
                         DUPLICATE_SAME_ACCESS))
        return FALSE;
    pTarget->hwnd = hwndTop;
    pTarget->rgTransform[0] = pTarget->rgTransform[5] = pTarget->rgTransform[10] = pTarget->rgTransform[15] = 1.0f;
    pTarget->rgTransform[12] = static_cast<float>(s_rcDrag.left);
    pTarget->rgTransform[13] = static_cast<float>(s_rcDrag.top);
    return TRUE;
}

BOOL MilInput_HitTestMouse(HWND hwndTop, POINT pt, BOOL fButtonDown, MilInputTarget *pTarget)
{
    if (!fButtonDown && !s_fDragMoves)
        return FALSE;
    return HitRegion(hwndTop, pt, pTarget);
}

// The drag region takes the wheel, touch and pen too, as the interaction c_interactionId; one that takes moves has no name.
BOOL MilInput_HitTestInteraction(HWND hwndTop, POINT pt, DWORD, DWORD, MilInputTarget *pTarget)
{
    const BOOL fHit = HitRegion(hwndTop, pt, pTarget);
    pTarget->id = s_fDragMoves ? 0 : FakeDwmcore::c_interactionId;
    return fHit;
}

HRESULT MilChannel_CommitChannel(MIL_CHANNEL__ *pChannel)
{
    NewCall(FakeCommit, pChannel);
    return S_OK;
}

HRESULT MilChannel_GetMarshalType(MIL_CHANNEL__ *, MilMarshalType::Enum *pType)
{
    *pType = MilMarshalType::CrossThread;
    return S_OK;
}
HRESULT MilChannel_SendSyncCommand(const void *pvCommand, UINT cbCommand, MIL_CHANNEL__ *, MIL_MESSAGE *pReply, UINT)
{
    s_cbLastSync = cbCommand < sizeof(s_rgbLastSync) ? cbCommand : (UINT)sizeof(s_rgbLastSync);
    memcpy(s_rgbLastSync, pvCommand, s_cbLastSync);
    if (!s_cbSyncReply)
        return E_NOTIMPL;
    memcpy(pReply, s_rgbSyncReply, s_cbSyncReply);
    return S_OK;
}
HRESULT MilChannel_FreeSyncCommandReplay(MIL_CHANNEL__ *, MIL_MESSAGE *, UINT) { return E_NOTIMPL; }
HRESULT MilConnection_CreateChannel(HMIL_CONNECTION__ *, MIL_CHANNEL__ *, MIL_CHANNEL__ **ppChannel)
{
    *ppChannel = g_pFakeChannel;
    return S_OK;
}

HRESULT MilConnection_DestroyChannel(MIL_CHANNEL__ *) { return S_OK; }

}
