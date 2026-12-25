#pragma once

// docs/CPartitionVerticalBlankScheduler.md: the frame loop of the desktop partition (MilScheduleType::VerticalBlank,
// d:\w7rtm\windows\dwm\core\uce\schedvblank.cpp). One thread waits for the vblank, decides whether this refresh is a
// render time, composes the partition, presents it, retires the frames the displays confirmed, adapts the compose
// rate (CTuningParameters) and publishes the timing (_DWM_TIMING_INFO_EX through an MROW). Frames live in a 16-entry
// ring; "UTC" times are CPartitionScheduler's 100 ns clock.

#include "CPartitionScheduler.h"
#include "Partition.h"
#include "CRateInfo.h"
#include "CFrameInfo.h"
#include "FRAME_TIME_INFO.h"
#include "CTuningParameters.h"
#include "CScheduleStatistics.h"
#include "CDiagnosticFeedback.h"
#include "CCompositionTimeLimits.h"
#include "CMrowReader.h"

class CPartitionVerticalBlankScheduler : public CPartitionScheduler
{

public:
    static const UINT c_cFrames = 16;
    static const UINT c_iNone = 0xFFFFFFFF;

    CPartitionVerticalBlankScheduler(CPartitionManager *pManager, int priority);
    ~CPartitionVerticalBlankScheduler() override;

    // Vtable (CPartitionVerticalBlankScheduler::`vftable' 0x7FF4E177E00).
    HRESULT Initialize() override;                                                      // +0x00
    HRESULT GetFeedbackReader(CMrowReader<_DWM_TIMING_INFO_EX> **ppReader) override;    // +0x10
    void RequestTuningSchemeChange(TUNING_SCHEME scheme, bool fEnable) override;        // +0x18
    HRESULT GetComposedEventId(UINT *pId) override;                                     // +0x20
protected:
    DWORD Run() override;                                                               // +0x28
private:
    HRESULT UpdateTimes() override;                                                     // +0x30
public:
    virtual void UpdateTuningScheme();                                                  // +0x40
protected:
    virtual HRESULT ProcessFrame();                                                     // +0x48

    HRESULT Reset();
    void WriteSharedTimingInfo();

private:
    WorkType WaitForWork();
    HRESULT WaitForVBlank();
    void EstimateNextVSync(UINT64 *pNext);
    bool IsRenderTime();
    HRESULT Render(FRAME_TIME_INFO *pFrameTime);
    HRESULT PresentFrame(CFrameInfo *pFrame, UINT index, bool fForce);
    HRESULT RecordStatistics();
    void ProcessPostCompose(FRAME_TIME_INFO *pFrameTime);
    void UpdateFrameTimeInfo(CFrameInfo *pFrame, FRAME_TIME_INFO *pFrameTime);
    void UpdateDwmTimingInfo();
    void TraceTime();
    void GetPresentStatistics();
    void GetPresentCount(CFrameInfo *pFrame);
    void EstimateDXRefreshCounts(CFrameInfo *pFrame);
    void GetDisplayRates();
    void ComputeVSyncInfo();
    void ComputeVSyncInfoFromDXStatistics();
    void ComputeVSyncInfoFromPreviousFrame();
    void ComputeFrameTime();
    UINT FindFirstOutstandingFrameIndex();
    void UpdateFrameIndices();
    HRESULT RetireFrames(bool fFlush);
    HRESULT RetireFrame(CFrameInfo *pFrame, UINT index, bool *pfRetired, bool fFlush);
    HRESULT ConfirmTokens(DynArray<ConfirmPresentHistoryToken *, 0> &tokens, LIST_ENTRY *pUnusedTokens,
                          DWORD presentId, UINT64 qpcConfirmed);

public:
    BYTE m_reserved68[8];                       // +0x68
    Partition *m_pPartition;                    // +0x70 the partition of the current work (WaitForWork)
    CRateInfo m_rateInfo;                       // +0x78
    CFrameInfo m_frames[16];                    // +0xC0
    bool m_fGlitchRecoveryPending;              // +0x4740 a retired frame glitched (CheckAndRecordGlitch)
    UINT m_iCurrent;                            // +0x4744 the frame being prepared
    UINT m_iPrevious;                           // +0x4748
    UINT m_iPresented;                          // +0x474C the last presented frame, or c_iNone
    UINT m_iRetired;                            // +0x4750 the last retired frame, or c_iNone
    CFrameInfo *m_pCurrent;                     // +0x4758 &m_frames[m_iCurrent]
    CFrameInfo *m_pPrevious;                    // +0x4760 &m_frames[m_iPrevious]
    UINT64 m_cRefreshBase;                      // +0x4768 the refresh the frame numbering restarted at
    UINT64 m_cFrameBase;                        // +0x4770 the frame number it restarted with
    _DWM_TIMING_INFO_EX m_timingInfo;           // +0x4778
    CLocalMrowWriter<_DWM_TIMING_INFO_EX> *m_pTimingWriter;    // +0x48B8 created by the first GetFeedbackReader
    bool m_fDirty;                              // +0x48C0 a new scheme or a reset is wanted (FRAME_TIME_INFO +0x25)
    bool m_fResetPending;                       // +0x48C1 the next UpdateTimes resets
    bool m_fReset;                              // +0x48C2 a reset happened (FRAME_TIME_INFO +0x26)
    HANDLE m_hComposedEvent;                    // +0x48C8 DwmComposedEvent_<id>, pulsed after each frame
    CTuningParameters *m_pTuning;               // +0x48D0 &m_tuning[m_scheme]
    CTuningParameters m_tuning[3];              // +0x48D8
    CScheduleStatistics m_statistics;           // +0x5118
    CDiagnosticFeedback m_diagnostics;          // +0x5530
    CCompositionTimeLimits m_timeLimits;        // +0x58B0
    bool m_fReserved5918;                       // +0x5918 cleared by the constructor and Initialize
    bool m_fFirstInitialize;                    // +0x5919
    UINT m_scheme;                              // +0x591C TUNING_SCHEME in use
    UINT m_schemeRequested;                     // +0x5920 the highest wanted scheme
    bool m_rgfSchemeWanted[3];                  // +0x5924 [0] always
    UINT m_cMissedRenderTimes;                  // +0x5928 refreshes IsRenderTime refused since the last render
    HRESULT m_hrUpdateTimes;                    // +0x592C
    UINT m_cDisplays;                           // +0x5930 the display set's (GetDisplayRates)
    UINT64 m_qpcDisplayPeriods[16];             // +0x5938 QPC ticks per refresh of each display
    UNSIGNED_RATIO m_qpcPerRefresh[16];         // +0x59B8 the same as a ratio
    UINT m_cOutstandingPresents;                // +0x5A38 presented and not retired
};
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_pPartition) == 0x70, "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_rateInfo) == 0x78, "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_frames) == 0xC0, "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_fGlitchRecoveryPending) == 0x4740,
              "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_pCurrent) == 0x4758, "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_timingInfo) == 0x4778, "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_pTimingWriter) == 0x48B8,
              "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_hComposedEvent) == 0x48C8,
              "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_tuning) == 0x48D8, "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_statistics) == 0x5118, "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_diagnostics) == 0x5530, "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_timeLimits) == 0x58B0, "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_scheme) == 0x591C, "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_rgfSchemeWanted) == 0x5924,
              "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_cDisplays) == 0x5930, "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_qpcPerRefresh) == 0x59B8,
              "CPartitionVerticalBlankScheduler layout");
static_assert(offsetof(CPartitionVerticalBlankScheduler, m_cOutstandingPresents) == 0x5A38,
              "CPartitionVerticalBlankScheduler layout");
static_assert(sizeof(CPartitionVerticalBlankScheduler) == 0x5A40, "CPartitionVerticalBlankScheduler layout");
