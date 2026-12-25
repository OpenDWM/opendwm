#pragma once

// docs/CPresentHistory.md: the composition's view of the DX present history (CComposition +0xF8). The window nodes with
// redirected DX content register here by surface id; each frame the SFM surface manager's present-history tokens are
// handed to their window (or kept for later), and the responses that wait for outstanding DX updates (async flushes,
// captures) are answered after the next present.

#include "DynArray.h"
#include "CGenericTableMap.h"

class CComposition;
class CWindowNode;
class IMilServerChannel;
class ResponseItem;
class CaptureBitsResponse;

class CPresentHistory
{
public:
    // The window registered for a surface id (the token's high DWORD).
    struct TokenToWindowRecord
    {
        ULONG id;                   // +0x00
        CWindowNode *pWindowNode;   // +0x08 no reference
    };

    // A token no window claimed yet; dropped after 100 frames.
    struct DeferredToken
    {
        ULARGE_INTEGER token;       // +0x00
        UINT cAttempts;             // +0x08
        UINT reserved;              // +0x0C
    };

    CPresentHistory();
    ~CPresentHistory();

    HRESULT ProcessPresentHistory();
    HRESULT ProcessPostPresentResponse();
    HRESULT QueuePostPresentResponse(ResponseItem *pResponse);
    HRESULT AddAsyncFlushResponse(IMilServerChannel *pChannel, UINT flushId, UINT tokenId);
    HRESULT AsyncFlushCompletion(IMilServerChannel *pChannel, UINT flushId, HRESULT hr);
    HRESULT AddCaptureBitsResponse(CaptureBitsResponse *pResponse);
    HRESULT RegisterForDxUpdates(CWindowNode *pWindowNode, ULONG id);
    void UnregisterForDxUpdates(ULONG id);
    bool AreDxUpdatesOutstanding();
    void FlushPresentHistory();

private:
    UINT ProcessDeferredTokens();
    bool ProcessPresentHistoryToken(ULARGE_INTEGER token, bool *pfProcessed);
    void ReleaseResponses();

public:
    CComposition *m_pComposition;                       // +0x00 set by CComposition::Initialize
    DynArray<DeferredToken, 0> m_deferredTokens;        // +0x08
    RTL_GENERIC_TABLE m_windows;                        // +0x28 TokenToWindowRecord
    HRESULT m_hrPresentHistory;                         // +0x70 the last GetPresentHistory
    UINT m_cFlushes;                                    // +0x74 FlushPresentHistory calls
    DynArray<ResponseItem *, 0> m_postPresentResponses; // +0x78 a reference on each
    UINT m_cCaptureFrames;                              // +0x98 frames since a capture was queued (0: none)
    UINT m_cCaptureFlushes;                             // +0x9C captures abandoned after 8 frames
};
static_assert(offsetof(CPresentHistory, m_windows) == 0x28, "CPresentHistory layout");
static_assert(offsetof(CPresentHistory, m_hrPresentHistory) == 0x70, "CPresentHistory layout");
static_assert(offsetof(CPresentHistory, m_postPresentResponses) == 0x78, "CPresentHistory layout");
static_assert(offsetof(CPresentHistory, m_cCaptureFrames) == 0x98, "CPresentHistory layout");
static_assert(sizeof(CPresentHistory) == 0xA0, "CPresentHistory layout");
