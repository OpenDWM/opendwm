#pragma once

// docs/CFlipChain.md: a D3D9Ex FlipEx application's flip chain (type 0x37): a ring of buffers with a pending, complete,
// displayed cycle, advanced by the composition's frames, and the timing the application reads back through two rows.

#include "CDeviceDependentResource.h"
#include "CMilSlaveBitmap.h"
#include "SharedBufferDataFlipChain.h"

class CBitmapOfDeviceBitmaps;
struct FRAME_TIME_INFO;

// What the client publishes (a row it creates, read through its vtable).
struct FLIPCHAIN_CLIENT_DATA
{
    UINT64 token;       // +0x00
    UINT value08;       // +0x08 the buffer it writes next
    UINT value0C;       // +0x0C
};

struct IFlipChainClientRow
{
    DECLARE_PROCESS_HEAP_DELETE

    virtual ~IFlipChainClientRow() {}                                               // +0x00
    virtual HRESULT GetReadPointer(int fWait, const FLIPCHAIN_CLIENT_DATA **ppData) = 0;  // +0x08
    virtual HRESULT ReleaseReadPointer(const FLIPCHAIN_CLIENT_DATA *pData) = 0;     // +0x10
};

// DWM_PRESENT_PARAMETERS (dwmapi.h, packed).
#pragma pack(push, 1)
struct DWM_PRESENT_PARAMETERS_DWM
{
    UINT32 cbSize;                  // +0x00
    BOOL fQueue;                    // +0x04
    UINT64 cRefreshStart;           // +0x08
    UINT cBuffer;                   // +0x10
    BOOL fUseSourceRate;            // +0x14
    UNSIGNED_RATIO rateSource;      // +0x18
    UINT cRefreshesPerFrame;        // +0x20
    UINT eSampling;                 // +0x24
};
#pragma pack(pop)
static_assert(sizeof(DWM_PRESENT_PARAMETERS_DWM) == 40, "DWM_PRESENT_PARAMETERS layout");

class CFlipChain : public CMilSlaveBitmap, public CDeviceDependentResource
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    // The buffer's place in the cycle (the PDB's CFlipChain::BufferState; names are guesses).
    enum BufferState
    {
        BufferFree = 0,
        BufferPending = 1,
        BufferComplete = 2,
        BufferDisplayPending = 3,   // the buffer the current frame shows
        BufferDisplayed = 4,        // UpdateTimingInfo: drawn in the frame
        BufferSkipped = 5,
        BufferLeavingDisplay = 6,
        BufferRetired = 7,
        BufferCompleteNoFrame = 8,  // completed with no frame in progress: times from the clock
    };

    struct Buffer
    {
        CBitmapOfDeviceBitmaps *pBitmap;    // +0x00 a reference
        ULARGE_INTEGER token;               // +0x08
        UINT64 qpcPending;                  // +0x10
        UINT64 qpcComplete;                 // +0x18
        UINT64 qpcDisplay;                  // +0x20
        UINT64 cRefreshDisplay;             // +0x28
        UINT64 cRefreshesLate;              // +0x30
        UINT64 qpcLate;                     // +0x38
        UINT64 cRefreshSource;              // +0x40
        int cRefreshesDuration;             // +0x48
        UINT frameKey;                      // +0x4C AddBuffer stores the source rate's denominator (guess)
        UINT64 cRefreshAtPending;           // +0x50
        UINT64 cRefreshAtComplete;          // +0x58
        UINT64 cRefreshFrame;               // +0x60
        UINT64 cRefreshConfirmed;           // +0x68
        UINT dxRefreshTarget;               // +0x70
        UINT dxRefreshConfirmed;            // +0x74
        bool fGlitch;                       // +0x78
        bool fConfirmed;                    // +0x79
        UINT state;                         // +0x7C BufferState
    };
    static_assert(sizeof(Buffer) == 128, "CFlipChain::Buffer layout");

    explicit CFlipChain(CComposition *pComposition);
    ~CFlipChain() override;

    // Vtables {for CMilSlaveResource} 0x7FF4E177B40, {for CDeviceDependentResource} 0x7FF4E180A80.
    HRESULT Initialize() override;                                                              // +0x28
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                                       // +0x30
    HRESULT Draw(CDrawingContext *pContext, MilBitmapWrapMode::Enum wrapMode) override;         // +0x58
    HRESULT GetBounds(CContentBounder *pBounder, CMilRectF *prcBounds) override;                // +0x60
    HRESULT GetBitmapSource(IMILBitmapSource **ppSource) override;                              // +0x70
    bool IsDynamic() override { return true; }                                                  // +0x78
    HRESULT ProcessSection(CMilSlaveHandleTable *pTable, const MILCMD_BITMAP_SECTION *pCmd) override  // +0x80
    {
        UNREFERENCED_PARAMETER(pTable);
        UNREFERENCED_PARAMETER(pCmd);
        return E_NOTIMPL;
    }
    virtual bool IsAnimate(bool *pfAnimate);                                                 // +0x88
    virtual bool UpdateAnimateValues(FRAME_TIME_INFO *pFrameTime);                           // +0x90

    // CDeviceDependentResource
    void ReleaseDeviceResources() override;

    HRESULT ProcessCreate(CMilSlaveHandleTable *pTable, const MILCMD_FLIPCHAIN_CREATE *pCmd);
    HRESULT ProcessInitializeSharedDataObjects(CMilSlaveHandleTable *pTable,
                                               const MILCMD_FLIPCHAIN_INITIALIZESHAREDDATAOBJECTS *pCmd);
    HRESULT ProcessRequestSharedHandle(CMilSlaveHandleTable *pTable, const MILCMD_FLIPCHAIN_REQUESTSHAREDHANDLE *pCmd);
    HRESULT ProcessUpdateMargins(CMilSlaveHandleTable *pTable, const MILCMD_FLIPCHAIN_UPDATEMARGINS *pCmd);
    HRESULT ProcessSetPresentParameters(CMilSlaveHandleTable *pTable,
                                        const MILCMD_FLIPCHAIN_SETPRESENTPARAMETERS *pCmd);
    HRESULT ProcessGetCompositionTimingInfo(CMilSlaveHandleTable *pTable,
                                            const MILCMD_FLIPCHAIN_GETCOMPOSITIONTIMINGINFO *pCmd);
    HRESULT ProcessModifyFrameDuration(CMilSlaveHandleTable *pTable, const MILCMD_FLIPCHAIN_MODIFYFRAMEDURATION *pCmd);
    HRESULT ProcessResetSourceFrameCounters(CMilSlaveHandleTable *pTable,
                                            const MILCMD_FLIPCHAIN_RESETSOURCEFRAMECOUNTERS *pCmd);

    bool DisplayBufferReady();
    bool UsesPresentParameters() const { return m_presentParameters.fQueue != 0; }
    void UpdatePending(ULARGE_INTEGER token, int duration);
    void ProcessPresentHistoryToken(ULARGE_INTEGER token, void *hSurface, const CMilRectF *prc);

private:
    void ReadSharedDataFromDwm();
    void WriteCompositionTimingInfo();
    HRESULT WriteSharedDataToDwm();
    void UpdateTimingInfo();
    void IncrementFramesDisplayed();
    UINT GetAvailableCompleteBuffers();
    UINT GetUnconfirmedBuffers();
    void MarkBufferPending(ULARGE_INTEGER token, int duration);
    void MarkBufferComplete(ULARGE_INTEGER token, void *hSurface, const CMilRectF *prc, BufferState state);
    void UpdateBufferState(UINT index, BufferState state, ULARGE_INTEGER token);
    void TraceBuffer(UINT index, bool fDuration);
    void TraceGlitch(const UINT64 &a, const UINT64 &b);
    HRESULT ResetBuffers();
    void Reset();
    void ResetSourceFrameCounters();
    void InitializeSerialNumberCounters(UINT value);
    HRESULT CacheSharedHandle(LUID luidAdapter, HMONITOR hMonitor, bool fMonitor, UINT uBuffer);
    HRESULT SurfaceIndexFromDisplayIds(LUID luidAdapter, HMONITOR hMonitor, bool fMonitor, UINT *puIndex);
    HRESULT CreateSurfaceIndexForDisplayIds(LUID luidAdapter, HMONITOR hMonitor, bool fMonitor, UINT *puIndex);
    HRESULT CreateBitmap(CBitmapOfDeviceBitmaps **ppBitmap);
    HRESULT AddBuffer(CBitmapOfDeviceBitmaps **ppBitmap);
    void CacheSharedHandlesForRect(UINT flags, const RECT *prc);
    HRESULT AddSharedSurfaceEntry(const SharedBufferDataFlipChain::SharedSurfaceEntry &entry, UINT *puIndex);
    HRESULT CreateBuffers(UINT cBuffers);
    HRESULT InitializeBuffers(const DWM_PRESENT_PARAMETERS_DWM *pParameters, bool fCreate);
    void UpdateRefreshesPerFrame();
    void AdvanceFrame(UINT cFrames);
    UINT ComputeDisplayFrameDeltaBasedOnRates(UINT64 *pcFrame);
    void ComputeSourceFrameTimesBasedOnRates(const ULARGE_INTEGER &token, UINT index);
    UINT FindDisplayFrameDeltaBasedOnDurations(UINT64 *pcFrame);
    void ComputeSourceFrameTimesBasedOnDurations(const ULARGE_INTEGER &token, UINT index, int duration);
    UINT GetDisplayFrameDelta(UINT64 *pcFrame);
    void RetireFrames();

    Buffer &BufferAt(UINT index) const { return m_buffers[index]; }

public:
    static ULONG s_ulTokenIdCounter;        // 0x7FF4E1890D4

    MARGINS m_margins;                      // +0x78
    UINT64 m_cRefreshLast;                  // +0x88 the frame's, when a buffer was last shown
    UINT64 m_qpcVBlankLast;                 // +0x90
    UINT64 m_utcVBlankLast;                 // +0x98
    UINT64 m_cRefreshStart;                 // +0xA0 DWM_PRESENT_PARAMETERS
    UINT64 m_cRefreshFirst;                 // +0xA8 of the first frame displayed
    UINT64 m_cRefreshCurrent;               // +0xB0
    bool m_fUseSourceRate;                  // +0xB8
    UINT m_eSampling;                       // +0xBC
    UINT m_cRefreshesPerFrame;              // +0xC0
    UNSIGNED_RATIO m_rateSource;            // +0xC4
    UNSIGNED_RATIO m_rateCompose;           // +0xCC
    UNSIGNED_RATIO m_rateRefresh;           // +0xD4
    UINT m_iDisplay;                        // +0xDC the buffer shown
    int m_iPrevious;                        // +0xE0 -1
    UINT m_iNextWrite;                      // +0xE4
    UINT m_iClientRead;                     // +0xE8
    UINT m_iPending;                        // +0xEC the last buffer marked pending
    UINT m_iComplete;                       // +0xF0 the last complete
    UINT m_iRetire;                         // +0xF4
    UINT64 m_qwF8;                          // +0xF8
    UINT64 m_qw100;                         // +0x100
    UINT m_cPending;                        // +0x108
    UINT64 m_cFramePrevious;                // +0x110
    UINT64 m_cFrameCurrent;                 // +0x118
    UINT64 m_cFrameDisplayedLast;           // +0x120 the last frame count glitches were counted to
    ULARGE_INTEGER m_tokenClient;           // +0x128
    UINT64 m_cFramesComplete;               // +0x130
    UINT64 m_cFramesDisplayed;              // +0x138
    UINT64 m_cFramesMissed;                // +0x140
    UINT64 m_cFramesDropped;                 // +0x148
    DynArray<Buffer, 0> m_buffers;          // +0x150
    UINT m_cResets;                         // +0x170
    ULARGE_INTEGER m_tokenPending;          // +0x178
    UINT64 m_qpcPending;                    // +0x180
    ULARGE_INTEGER m_tokenComplete;         // +0x188
    UINT64 m_qpcComplete;                   // +0x190
    ULARGE_INTEGER m_tokenDisplayed;        // +0x198
    UINT64 m_qpcDisplayed;                  // +0x1A0
    ULARGE_INTEGER m_tokenReset;            // +0x1A8
    ULONG m_tokenId;                        // +0x1B0
    CLocalMrowWriter<SharedBufferDataFlipChain> *m_pSharedWriter;   // +0x1B8
    IFlipChainClientRow *m_pClientRow;      // +0x1C0
    CLocalMrowWriter<_DWM_TIMING_INFO_EX> *m_pTimingWriter;         // +0x1C8
    DynArray<SharedBufferDataFlipChain::SharedSurfaceEntry, 0> m_surfaces;  // +0x1D0
    LUID m_luidFailed;                      // +0x1F0
    HMONITOR m_hMonitorFailed;              // +0x1F8
    _DWM_TIMING_INFO_EX m_timing;           // +0x200
    UINT64 m_cPixelsReceived;               // +0x340
    UINT64 m_cPixelsDrawn;                  // +0x348
    FRAME_TIME_INFO *m_pFrameTime;          // +0x350 during a call
    BYTE m_sharedFlags;                     // +0x358
#pragma pack(push, 1)
    struct : DWM_PRESENT_PARAMETERS_DWM {} m_presentParameters;     // +0x359 unaligned
#pragma pack(pop)
    bool m_fInitialized;                    // +0x381
    BYTE m_reserved382[6];
};
static_assert(offsetof(CFlipChain, m_margins) == 0x78, "CFlipChain layout");
static_assert(offsetof(CFlipChain, m_iDisplay) == 0xDC, "CFlipChain layout");
static_assert(offsetof(CFlipChain, m_cPending) == 0x108, "CFlipChain layout");
static_assert(offsetof(CFlipChain, m_buffers) == 0x150, "CFlipChain layout");
static_assert(offsetof(CFlipChain, m_tokenId) == 0x1B0, "CFlipChain layout");
static_assert(offsetof(CFlipChain, m_pSharedWriter) == 0x1B8, "CFlipChain layout");
static_assert(offsetof(CFlipChain, m_surfaces) == 0x1D0, "CFlipChain layout");
static_assert(offsetof(CFlipChain, m_timing) == 0x200, "CFlipChain layout");
static_assert(offsetof(CFlipChain, m_pFrameTime) == 0x350, "CFlipChain layout");
static_assert(offsetof(CFlipChain, m_presentParameters) == 0x359, "CFlipChain layout");
static_assert(offsetof(CFlipChain, m_fInitialized) == 0x381, "CFlipChain layout");
static_assert(sizeof(CFlipChain) == 0x388, "CFlipChain layout");
