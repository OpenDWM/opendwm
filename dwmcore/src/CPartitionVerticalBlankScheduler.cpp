// docs/CPartitionVerticalBlankScheduler.md.

#include "CPartitionVerticalBlankScheduler.h"
#include "CDisplay.h"
#include "CDisplayManager.h"
#include "CDisplaySet.h"
#include "CPartitionManager.h"
#include "Partition.h"
#include "PrivateImports.h"
#include "CompositionEngine.h"
#include "Instrumentation.h"
#include "milcore.h"
#include "EtwEvents.h"
#include "platform/AppMessages.h"
#include "platform/KernelFrame.h"

// The HRESULTs the checks of this file do not report (MILINSTRUMENTATIONHRESULTLIST).
static const HRESULT s_rgZombieIgnore[] = { UCEERR_PARTITION_ZOMBIED };                               // 0x7FF4E177DF8
static const HRESULT s_rgRunIgnore[] = { UCEERR_PARTITION_ZOMBIED, MILERR_QPC_TIME_WENT_BACKWARD };    // 0x7FF4E1808C0
static const HRESULT s_rgVBlankIgnore[] = { MILERR_NO_HARDWARE_DEVICE, MILERR_QPC_TIME_WENT_BACKWARD }; // 0x7FF4E177E58
static const HRESULT s_rgQpcIgnore[] = { MILERR_QPC_TIME_WENT_BACKWARD };                              // 0x7FF4E1823DC

template <UINT N>
static void CheckHR(const HRESULT (&rgIgnore)[N], HRESULT hr, UINT line)
{
    MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, rgIgnore, N, hr, line);
}

// 0x7FF4E101AB4 CPartitionVerticalBlankScheduler::CPartitionVerticalBlankScheduler
// The object is allocated zeroed; the tuning schemes start as the original's defaults.
CPartitionVerticalBlankScheduler::CPartitionVerticalBlankScheduler(CPartitionManager *pManager, int priority)
    : CPartitionScheduler(pManager, priority)
{
    for (UINT i = 0; i < c_cFrames; i++)
    {
        m_frames[i].m_unusedTokens.Flink = &m_frames[i].m_unusedTokens;
        m_frames[i].m_unusedTokens.Blink = &m_frames[i].m_unusedTokens;
    }
    m_pTimingWriter = nullptr;
    m_hComposedEvent = nullptr;
    m_pPartition = nullptr;
    m_schedulerType = MilScheduleType::VerticalBlank;
    m_fReserved5918 = false;
    m_pTuning = nullptr;
    memset(&m_timingInfo, 0, sizeof(m_timingInfo));
    m_iCurrent = 0;
    m_iPresented = c_iNone;
    m_iRetired = c_iNone;
    m_iPrevious = c_cFrames - 1;
    m_scheme = TUNING_SCHEME_DEFAULT;
    m_cFrameBase = 0;
    m_cRefreshBase = 0;
    m_pPrevious = &m_frames[c_cFrames - 1];
    m_pCurrent = &m_frames[0];
    m_fFirstInitialize = true;
    for (UINT i = 0; i < ARRAYSIZE(m_tuning); i++)
        memcpy(&m_tuning[i], GetTuningSchemeDefaults(i), sizeof(CTuningParameters));
    m_rgfSchemeWanted[0] = true;
    m_rgfSchemeWanted[1] = false;
    m_rgfSchemeWanted[2] = false;
    for (UINT i = 0; i < c_cFrames; i++)
        m_frames[i].Clear();
}

// 0x7FF4E11A494 CPartitionVerticalBlankScheduler::~CPartitionVerticalBlankScheduler
// A waiter on the composed event is released first.
CPartitionVerticalBlankScheduler::~CPartitionVerticalBlankScheduler()
{
    if (m_pTimingWriter)
        delete m_pTimingWriter;
    if (m_hComposedEvent)
    {
        SetEvent(m_hComposedEvent);
        CloseHandle(m_hComposedEvent);
        m_hComposedEvent = nullptr;
    }
}

// 0x7FF4E0E3DBC CPartitionVerticalBlankScheduler::Initialize
// Also the second half of Reset: the clock restarts only the first time or after a QPC failure; the frame numbering
// continues from the previous frame.
HRESULT CPartitionVerticalBlankScheduler::Initialize()
{
    HRESULT hr;
    m_cMissedRenderTimes = 0;
    m_fResetPending = false;
    m_fReset = false;
    m_fDirty = false;
    if (m_fFirstInitialize || FAILED(m_hrUpdateTimes))
    {
        m_pTuning = &m_tuning[m_scheme];
        hr = CPartitionScheduler::Initialize();
        if (FAILED(hr))
            return TraceHR(hr, 112);
        m_pPrevious->m_utcFrameTime = m_utcNow;
        m_pPrevious->m_utcVBlank = m_utcNow;
    }
    m_hrUpdateTimes = S_OK;
    m_cFrameBase = m_pPrevious->m_cFrame;
    m_cRefreshBase = m_pPrevious->m_cRefreshFrame;
    m_pPrevious->m_fResetIndices = true;

    hr = m_rateInfo.Initialize(m_qpcFrequency);
    if (FAILED(hr))
        return TraceHR(hr, 123);
    m_pTuning->Initialize(&m_rateInfo);
    if (m_fFirstInitialize)
    {
        m_pPrevious->m_refreshesPerFrame = m_rateInfo.m_refreshesPerFrame;
        m_fFirstInitialize = false;
    }
    m_diagnostics.Initialize(m_utcNow, m_utcStart + m_pTuning->m_settlingPeriod);
    m_timeLimits.Initialize(m_utcStart + m_pTuning->m_settlingPeriod);
    hr = m_statistics.Initialize(m_pTuning->m_cSamples);
    if (FAILED(hr))
        return TraceHR(hr, 141);
    m_rateInfo.SetHighestLegalRate(m_pTuning);
    m_pTuning->ComputeThresholds(&m_rateInfo);
    if (m_pTimingWriter)
        m_pTimingWriter->UpdateData(&m_timingInfo);
    m_cDisplays = 0;
    m_fReserved5918 = false;
    return hr;
}

// 0x7FF4E0E42F0 CPartitionVerticalBlankScheduler::Reset
// Retires every outstanding frame, lets the partition answer what waits on frames, and starts over.
HRESULT CPartitionVerticalBlankScheduler::Reset()
{
    ETW_EVENT0(EVTDESC_SCHEDULE_RESET_Start);
    HRESULT hr = RetireFrames(true);
    if (FAILED(hr))
        return TraceHR(hr, 1961);
    m_pPartition->Reset();
    hr = Initialize();
    m_fReset = true;
    ETW_EVENT0(EVTDESC_SCHEDULE_RESET_Stop);
    return hr;
}

// 0x7FF4E0FB420 CPartitionVerticalBlankScheduler::GetFeedbackReader
// The timing writer is created on the first request.
HRESULT CPartitionVerticalBlankScheduler::GetFeedbackReader(CMrowReader<_DWM_TIMING_INFO_EX> **ppReader)
{
    HRESULT hr;
    if (!m_pTimingWriter)
    {
        hr = CLocalMrowWriter<_DWM_TIMING_INFO_EX>::Create(&m_timingInfo, &m_pTimingWriter);
        if (FAILED(hr))
            return TraceHR(hr, 1089);
    }
    hr = m_pTimingWriter->GetReader(ppReader);
    if (FAILED(hr))
        return TraceHR(hr, 1092);
    return hr;
}

// 0x7FF4E0E4610 CPartitionVerticalBlankScheduler::RequestTuningSchemeChange
// Schemes 1 and 2 are wanted or not; the highest wanted one is applied by the next UpdateTuningScheme.
void CPartitionVerticalBlankScheduler::RequestTuningSchemeChange(TUNING_SCHEME scheme, bool fEnable)
{
    if ((UINT)(scheme - 1) <= 1 && m_rgfSchemeWanted[scheme] != fEnable)
    {
        m_rgfSchemeWanted[scheme] = fEnable;
        for (UINT i = 0; i < ARRAYSIZE(m_rgfSchemeWanted); i++)
        {
            if (m_rgfSchemeWanted[i])
                m_schemeRequested = i;
        }
        ETW_EVENT(Template_qqqq, EVTDESC_SCHEDULE_SCHEME, scheme, fEnable, m_scheme, m_schemeRequested);
    }
}

// 0x7FF4E112A6C CPartitionVerticalBlankScheduler::GetComposedEventId
// Opens DwmComposedEvent_<id> (created by dwm.exe) on the first request; it is pulsed after each frame.
HRESULT CPartitionVerticalBlankScheduler::GetComposedEventId(UINT *pId)
{
    HRESULT hr = S_OK;
    UINT id = DwmQueryCompositionId();
    if (!m_hComposedEvent)
    {
        hr = OpenComposedEvent(id, EVENT_MODIFY_STATE, &m_hComposedEvent);
        if (FAILED(hr))
            return TraceHR(hr, 1114);
    }
    *pId = id;
    return hr;
}

// 0x7FF4E0B2300 CPartitionVerticalBlankScheduler::UpdateTuningScheme
void CPartitionVerticalBlankScheduler::UpdateTuningScheme()
{
    if (m_schemeRequested != m_scheme)
    {
        ETW_EVENT(Template_qq, EVTDESC_SCHEDULE_SCHEME_Checkpoint, m_scheme, m_schemeRequested);
        m_fDirty = true;
        m_scheme = m_schemeRequested;
        m_pTuning = &m_tuning[(int)m_schemeRequested];
    }
}

// 0x7FF4E0B2090 CPartitionVerticalBlankScheduler::WaitForWork
WorkType CPartitionVerticalBlankScheduler::WaitForWork()
{
    ETW_EVENT0(EVTDESC_SCHEDULE_WFW_Start);
    WorkType work = m_pManager->GetWork(&m_pPartition);
    ETW_EVENT(Template_q, EVTDESC_SCHEDULE_WFW_Stop, work);
    return work;
}

// 0x7FF4E0B25DC CPartitionVerticalBlankScheduler::Run
// Per work item: wait for vblanks (presenting the previous frame when its time comes) until this refresh is a render
// time (render work) or the previous frame is out (present work), then compose and present the next frame. A zombie
// partition is dropped; a QPC that went backwards resets the scheduler (or, when it keeps happening, zombifies).
DWORD CPartitionVerticalBlankScheduler::Run()
{
    HRESULT hr = S_OK;
    // PORT10: the applications' messages begin and end with the loop, as 10240's session (its Run 0x180093840), on a
    // thread of their own (platform/AppMessages.h). Nothing on Windows 7.
    AppMessages::Start();
    m_rateInfo.Trace();
    m_pTuning->Trace();
    m_fDirty = true;
    m_pPartition = nullptr;
    for (;;)
    {
        ETW_EVENT0(EVTDESC_SCHEDULE_VBLANK_LOOP_Start);
        WorkType work = WaitForWork();
        if (work == WorkType_Render || work == WorkType_Present)
        {
            do
            {
                hr = WaitForVBlank();
                if (FAILED(hr))
                {
                    CheckHR(s_rgRunIgnore, hr, 323);
                    goto FrameDone;
                }
                hr = UpdateTimes();
                if (FAILED(hr))
                {
                    CheckHR(s_rgRunIgnore, hr, 326);
                    goto FrameDone;
                }
                hr = PresentFrame(m_pPrevious, m_iPrevious, IsRenderTime());
                if (FAILED(hr))
                {
                    CheckHR(s_rgRunIgnore, hr, 331);
                    goto FrameDone;
                }
            } while ((m_pPrevious->m_fValid && !m_pPrevious->m_fPresented) ||
                     (work == WorkType_Render && !IsRenderTime()));

            hr = ProcessFrame();
            if (FAILED(hr))
            {
                CheckHR(s_rgRunIgnore, hr, 338);
                goto FrameDone;
            }
            UpdateTuningScheme();
            if (m_pCurrent->m_fValid || m_pCurrent->m_fResetIndices)
                UpdateFrameIndices();

        FrameDone:
            if (FindFirstOutstandingFrameIndex() != c_iNone)
                m_pManager->ScheduleCompositionPass(m_pPartition);
            if (hr == UCEERR_PARTITION_ZOMBIED)
            {
                // Present or Compose zombified the partition, which completed its processing.
                m_pPartition = nullptr;
                hr = S_OK;
                m_pCurrent->m_fValid = false;
            }
            else
            {
                if (hr == MILERR_QPC_TIME_WENT_BACKWARD || m_hrUpdateTimes == MILERR_QPC_TIME_WENT_BACKWARD)
                {
                    ETW_EVENT0(EVTDESC_SCHEDULE_QPC_FAILURE);
                    hr = PresentFrame(m_pPrevious, m_iPrevious, true);
                    if (FAILED(hr))
                    {
                        CheckHR(s_rgRunIgnore, hr, 388);
                        break;
                    }
                    if (m_cQpcWentBackward > 10 || (m_cQpcWentBackward > 1 && m_elapsed < 36000000000ull))
                    {
                        MilShipAssert(86017, (HRESULT)GetChipSetInfo());
                        m_pManager->ZombifyPartitionAndCompleteProcessing(m_pPartition, MILERR_QPC_TIME_WENT_BACKWARD);
                        hr = S_OK;
                    }
                    else
                    {
                        hr = Reset();
                        if (FAILED(hr))
                        {
                            CheckHR(s_rgRunIgnore, hr, 416);
                            break;
                        }
                    }
                }
                if (m_pPartition)
                {
                    m_pManager->CompleteProcessing(m_pPartition);
                    m_pPartition = nullptr;
                }
            }
        }
        else if (work == WorkType_Zombie)
        {
            if (m_pPartition)
            {
                m_pManager->HandleZombiePartition(m_pPartition);
                m_pPartition = nullptr;
            }
        }

        ETW_EVENT0(EVTDESC_SCHEDULE_VBLANK_LOOP_Stop);
        if (FAILED(hr) || work == WorkType_None)
            break;
    }
    if (FAILED(hr))
        AssertW(nullptr, L"(((HRESULT)(hr)) >= 0)", L"CPartitionVerticalBlankScheduler::Run",
                L"d:\\w7rtm\\windows\\dwm\\core\\uce\\schedvblank.cpp", 0x1BC);
    AppMessages::Stop();        // PORT10
    return hr;
}

// 0x7FF4E0B2960 CPartitionVerticalBlankScheduler::ProcessFrame
// At a render time: plan the frame (its display time and deadlines), compose it, record the statistics, present it at
// once when the clock failed, adapt the compose rate, check the composition's time share, pulse the composed event
// and publish the timing.
HRESULT CPartitionVerticalBlankScheduler::ProcessFrame()
{
    HRESULT hr = S_OK;
    bool fRenderTime = IsRenderTime();
    ETW_EVENT0(EVTDESC_SCHEDULE_PROCESS_FRAME_Start);
    if (!fRenderTime)
        goto Done;

    ComputeFrameTime();
    m_pTuning->ComputeFrameDeadlines(m_pCurrent);
    {
        FRAME_TIME_INFO frameTime;
        UpdateFrameTimeInfo(m_pCurrent, &frameTime);
        m_fReset = false;
        hr = Render(&frameTime);
        if (FAILED(hr))
        {
            CheckHR(s_rgZombieIgnore, hr, 705);
        }
        else
        {
            m_cMissedRenderTimes = 0;
            m_hrUpdateTimes = CPartitionScheduler::UpdateTimes();
            if (FAILED(m_hrUpdateTimes))
                CheckHR(s_rgZombieIgnore, m_hrUpdateTimes, 723);
            TraceTime();
            m_pCurrent->m_utcRenderEnd = m_utcNow;
            m_pCurrent->m_renderDuration = m_pCurrent->m_utcRenderEnd - m_pCurrent->m_utcStart;
            frameTime.SwapArrayTokens(m_pCurrent->m_tokens);
            hr = RecordStatistics();
            if (FAILED(hr))
            {
                CheckHR(s_rgZombieIgnore, hr, 740);
            }
            else
            {
                hr = PresentFrame(m_pCurrent, m_iCurrent, FAILED(m_hrUpdateTimes));
                if (FAILED(hr))
                {
                    CheckHR(s_rgZombieIgnore, hr, 744);
                }
                else
                {
                    if (m_pCurrent->m_fValid && m_pTuning->AdjustRate(m_utcNow, &m_statistics, &m_rateInfo))
                    {
                        m_cFrameBase = m_pCurrent->m_cFrame;
                        m_cRefreshBase = m_pCurrent->m_cRefreshFrame;
                        m_pCurrent->m_fResetIndices = true;
                    }
                    m_timeLimits.CheckTimes(m_pCurrent->m_utcRenderEnd, m_pCurrent->m_renderDuration, m_cPresented);
                }
            }
        }

        if (m_hComposedEvent)
            PulseEvent(m_hComposedEvent);
        ProcessPostCompose(&frameTime);
        frameTime.GetListUnusedTokens(&m_pCurrent->m_unusedTokens);
        if (FAILED(hr))
        {
            CheckHR(s_rgZombieIgnore, hr, 795);
            return hr;
        }
        if (m_pPartition && m_pCurrent->m_fValid && !m_pCurrent->m_fPresented)
            m_pManager->ScheduleCompositionPass(m_pPartition);
        UpdateDwmTimingInfo();
        m_pPrevious->Trace();
    }
Done:
    ETW_EVENT(Template_qq, EVTDESC_SCHEDULE_PROCESS_FRAME, fRenderTime, m_pPrevious->m_fValid && !m_pPrevious->m_fPresented);
    ETW_EVENT0(EVTDESC_SCHEDULE_PROCESS_FRAME_Stop);
    return hr;
}

// 0x7FF4E0B3570 CPartitionVerticalBlankScheduler::WaitForVBlank
// The partition waits for the desktop's vblank. A wait that failed more than 0.5 ms before the estimated vsync, or ended
// more than half a period before it, did not wait (no target, or a failure): the thread sleeps until that vsync instead,
// which paces a partition without a display.
// BUG FIX: the original sleeps after every wait that ended more than 0.5 ms early. The estimate is only as good as the
// present statistics, and in a virtual machine it is often 0.5 to 1.5 ms late: the sleep of 1 ms then took a whole timer
// tick, and the frame two refreshes (docs/win10-19041-plan.md section 6, 2026-12-23). ComputeVSyncInfo rounds to the
// nearest vsync, so an early start counts as the one it is close to. 19041 sleeps only after a failed wait.
HRESULT CPartitionVerticalBlankScheduler::WaitForVBlank()
{
    ETW_EVENT0(EVTDESC_SCHEDULE_WFVB_Start);
    HRESULT hrWait = m_pPartition->WaitForVBlank();
    if (FAILED(hrWait))
        CheckHR(s_rgVBlankIgnore, hrWait, 203);
    UINT64 next;
    EstimateNextVSync(&next);
    if (FAILED(hrWait) && hrWait != MILERR_NO_HARDWARE_DEVICE)
        CheckHR(s_rgVBlankIgnore, hrWait, 211);

    HRESULT hr = CPartitionScheduler::UpdateTimes();
    m_hrUpdateTimes = hr;
    if (FAILED(hr))
    {
        CheckHR(s_rgVBlankIgnore, hr, 218);
        return hr;
    }
    TraceTime();
    if (m_utcNow + (FAILED(hrWait) ? 5000 : m_rateInfo.m_refreshPeriod / 2) < next)
        hr = MILERR_NO_HARDWARE_DEVICE;
    m_fResetPending = m_fDirty && SUCCEEDED(hr);
    m_pCurrent->m_fWaitFailed = FAILED(hr);
    DWORD msSlept = 0;
    if (m_pCurrent->m_fWaitFailed)
    {
        if (m_utcNow >= next)
            next = m_rateInfo.m_refreshPeriod * (m_utcNow / m_rateInfo.m_refreshPeriod + 1);
        msSlept = (DWORD)((next - m_utcNow) / 10000 + 1);
        Sleep(msSlept);
        hr = S_OK;
    }
    ETW_EVENT(Template_qq, EVTDESC_SCHEDULE_WFVB_Stop, m_pCurrent->m_fWaitFailed, msSlept);
    return hr;
}

// 0x7FF4E0B3690 CPartitionVerticalBlankScheduler::EstimateNextVSync
void CPartitionVerticalBlankScheduler::EstimateNextVSync(UINT64 *pNext)
{
    *pNext = 0;
    UINT64 period = m_rateInfo.m_refreshPeriod;
    UINT64 elapsed;
    if (m_pPrevious->m_cRefresh)
    {
        UINT64 vblank = m_pPrevious->m_utcVBlank;
        elapsed = m_utcNow - vblank;
        *pNext = vblank;
    }
    else
    {
        elapsed = m_utcNow;
    }
    *pNext += (elapsed / period + 1) * period;
}

// 0x7FF4E0B36D8 CPartitionVerticalBlankScheduler::UpdateTimes
// Starts the next frame record: a pending reset, the present statistics, the clock, the frames the displays
// confirmed, and the vsync this frame starts at.
HRESULT CPartitionVerticalBlankScheduler::UpdateTimes()
{
    HRESULT hr;
    if (m_fDirty && m_fResetPending)
    {
        hr = Reset();
        if (FAILED(hr))
        {
            CheckHR(s_rgQpcIgnore, hr, 922);
            goto Cleanup;
        }
    }
    m_frames[m_iCurrent].Clear();
    m_pCurrent->m_refreshesPerFrame = m_rateInfo.m_refreshesPerFrame;
    GetPresentStatistics();
    hr = CPartitionScheduler::UpdateTimes();
    m_hrUpdateTimes = hr;
    if (FAILED(hr))
    {
        CheckHR(s_rgQpcIgnore, hr, 938);
        goto Cleanup;
    }
    m_pCurrent->m_qpcStart = m_qpcNow;
    m_pCurrent->m_utcStart = m_utcNow;
    hr = RetireFrames(false);
    if (FAILED(hr))
    {
        CheckHR(s_rgQpcIgnore, hr, 943);
        goto Cleanup;
    }
    ComputeVSyncInfo();
    m_pCurrent->m_presentCounts[0] = m_pPrevious->m_presentCounts[0] + 1;
    m_pCurrent->m_startLateness = m_pCurrent->m_utcStart - m_pCurrent->m_utcVBlank;
Cleanup:
    m_pCurrent->Trace();
    return hr;
}

// 0x7FF4E0B32B0 CPartitionVerticalBlankScheduler::IsRenderTime
// From the previous frame's target refresh on, every refreshes-per-frame-th refresh; after more than 10 refused
// refreshes, any.
bool CPartitionVerticalBlankScheduler::IsRenderTime()
{
    UINT64 target = m_pPrevious->m_cRefreshFrame;
    int delta = (int)(m_pPrevious->m_refreshesPerFrame - m_pCurrent->m_refreshesPerFrame);
    if (delta > 0 && target > (UINT64)(__int64)delta)
        target -= delta;
    UINT64 refresh = m_pCurrent->m_cRefresh;
    bool fAligned = refresh >= target && refresh % m_rateInfo.m_refreshesPerFrame == 0;
    bool fOverdue = refresh >= target && m_cMissedRenderTimes > 10;
    bool fRender = fOverdue || fAligned;
    if (!fRender && refresh >= target)
        m_cMissedRenderTimes++;
    return fRender;
}

// 0x7FF4E0B2148 CPartitionVerticalBlankScheduler::Render
// Composes the current frame (m_fValid: something was drawn). A composition that wants a reset, or a new scheme,
// resets with the next frame when the device is fine.
HRESULT CPartitionVerticalBlankScheduler::Render(FRAME_TIME_INFO *pFrameTime)
{
    ETW_EVENT0(EVTDESC_SCHEDULE_RENDER_Start);
    m_pPartition->UsePresentHistory(true);
    HRESULT hr = m_pPartition->Compose(&m_pCurrent->m_fValid, pFrameTime);
    if (FAILED(hr))
        CheckHR(s_rgZombieIgnore, hr, 865);
    // PORT10: a frame with nothing to present ends its kernel frame now: ConfirmFrame, then DiscardFrame, as 10240's
    // CComposition::ProcessPostPresent (0x18004CB20) does (platform/KernelFrame.h). Nothing on Windows 7.
    if (FAILED(hr) || !m_pCurrent->m_fValid)
        KernelFrame::Discard(m_pCurrent);
    bool fNewScheme = pFrameTime->m_fNewScheme;
    bool fAny = fNewScheme || m_fDirty;
    m_fDirty |= fNewScheme;
    if (fAny && m_pPartition)
        m_fResetPending = m_pPartition->GetCompositionDeviceState() == 0;
    if (FAILED(hr))
    {
        m_pManager->ZombifyPartitionAndCompleteProcessing(m_pPartition, hr);
        hr = UCEERR_PARTITION_ZOMBIED;
        CheckHR(s_rgZombieIgnore, hr, 883);
    }
    else
    {
        if (!m_pCurrent->m_fValid || m_pCurrent->m_fPresented)
            m_pPartition->FlushChannels(false);
        ETW_EVENT(Template_q, EVTDESC_SCHEDULE_RENDER_Stop, m_pCurrent->m_fValid && !m_pCurrent->m_fPresented);
    }
    return hr;
}

// 0x7FF4E0B20E4 CPartitionVerticalBlankScheduler::PresentFrame
// Presents a composed frame once its render start time has come (or when forced). An occluded present
// (DXGI_STATUS_OCCLUDED) leaves the frame unpresented; a failure zombifies the partition.
HRESULT CPartitionVerticalBlankScheduler::PresentFrame(CFrameInfo *pFrame, UINT index, bool fForce)
{
    HRESULT hr = S_OK;
    if (pFrame->m_fValid && !pFrame->m_fPresented && (m_utcNow >= pFrame->m_utcRenderStart || fForce))
    {
        ETW_EVENT(Template_xxxxq, EVTDESC_SCHEDULE_PRESENT_Start, m_utcNow, pFrame->m_utcRenderStart, pFrame->m_cRefresh, pFrame->m_cRefreshFrameLast, fForce);
        FRAME_TIME_INFO frameTime;
        UpdateFrameTimeInfo(pFrame, &frameTime);
        hr = m_pPartition->Present(m_pManager, &frameTime);
        if (FAILED(hr))
            CheckHR(s_rgZombieIgnore, hr, 504);
        pFrame->m_hrPresent = hr;
        pFrame->m_fPresentFlag = frameTime.m_fNewScheme;
        pFrame->m_deviceState = m_pPartition->GetCompositionDeviceState();
        m_fDirty |= frameTime.m_fNewScheme;
        if (FAILED(hr))
        {
            KernelFrame::Discard(pFrame);       // PORT10: platform/KernelFrame.h. Nothing on Windows 7.
            m_pManager->ZombifyPartitionAndCompleteProcessing(m_pPartition, hr);
            hr = UCEERR_PARTITION_ZOMBIED;
            CheckHR(s_rgZombieIgnore, hr, 555);
        }
        else
        {
            // PORT10: the frame's batches go back to their applications (ConfirmFrame), presented or occluded: 10240's
            // CComposition::ProcessPostPresent (0x18004CB20) confirms after every present, so a client that waits for
            // its batches (WaitForChannel) is not held while the desktop is occluded (platform/KernelFrame.h). Nothing on
            // Windows 7.
            KernelFrame::Confirm(pFrame);
            pFrame->m_fPresented = hr != DXGI_STATUS_OCCLUDED;
            if (pFrame->m_fPresented)
            {
                m_cOutstandingPresents++;
                GetPresentCount(pFrame);
                m_iPresented = index;
                pFrame->m_qpcPresent = m_qpcNow;
                m_pPartition->FlushChannels(false);
                m_cPresented++;
            }
            ETW_EVENT0(EVTDESC_SCHEDULE_PRESENT_Stop);
        }
    }
    return hr;
}

// 0x7FF4E0B2248 CPartitionVerticalBlankScheduler::RecordStatistics
// After the settling period, every composed frame that is not presented yet.
HRESULT CPartitionVerticalBlankScheduler::RecordStatistics()
{
    HRESULT hr = S_OK;
    if (m_elapsed > m_pTuning->m_settlingPeriod && m_pCurrent->m_fValid && !m_pCurrent->m_fPresented)
    {
        DIAG_MEM_STATS *pStats = nullptr;
        hr = m_statistics.RecordSample(m_pCurrent);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1061);
        }
        else
        {
            m_pPartition->GetDesktopStats(&pStats);
            m_diagnostics.RecordStatistics(m_pCurrent, pStats);
        }
    }
    return hr;
}

// 0x7FF4E0B2330 CPartitionVerticalBlankScheduler::ProcessPostCompose
void CPartitionVerticalBlankScheduler::ProcessPostCompose(FRAME_TIME_INFO *pFrameTime)
{
    if (m_pPartition)
        m_pPartition->ProcessPostCompose(&pFrameTime->m_unusedTokens);
}

// 0x7FF4E0B3250 CPartitionVerticalBlankScheduler::UpdateFrameTimeInfo
// Hands over (and clears) the time-limit flag.
void CPartitionVerticalBlankScheduler::UpdateFrameTimeInfo(CFrameInfo *pFrame, FRAME_TIME_INFO *pFrameTime)
{
    pFrameTime->m_pFrame = pFrame;
    pFrameTime->m_schedulerType = m_schedulerType;
    pFrameTime->m_pRateInfo = &m_rateInfo;
    pFrameTime->m_refreshesPerFrame = m_rateInfo.m_refreshesPerFrame;
    pFrameTime->m_pTimingInfo = &m_timingInfo;
    bool fExceeded = m_timeLimits.m_fExceeded;
    m_timeLimits.m_fExceeded = false;
    pFrameTime->m_fTimeLimitExceeded = fExceeded;
    pFrameTime->m_fNewScheme = m_fDirty;
    pFrameTime->m_fReset = m_fReset;
}

// 0x7FF4E0B2418 CPartitionVerticalBlankScheduler::UpdateDwmTimingInfo
void CPartitionVerticalBlankScheduler::UpdateDwmTimingInfo()
{
    DWM_TIMING_INFO &info = m_timingInfo.info;
    info.qpcCompose = m_pCurrent->m_qpcStart;
    info.qpcVBlank = m_pCurrent->m_qpcVBlank;
    info.cRefresh = m_pCurrent->m_cRefresh;
    info.cDXPresent = m_pCurrent->m_presentCounts[0];
    info.cDXRefresh = m_pCurrent->m_dxRefreshCounts[0];
    info.cRefreshFrame = m_pCurrent->m_cRefreshFrame;
    info.cFrame = m_pCurrent->m_cFrame;
    info.rateRefresh = m_rateInfo.m_rateRefresh;
    info.qpcRefreshPeriod = m_rateInfo.m_qpcRefreshPeriod;
    info.rateCompose = m_rateInfo.m_rateCompose;
    info.cFramesLate = m_statistics.m_cGlitches;
    info.cFramesOutstanding = m_cOutstandingPresents;
    if (m_iPresented != c_iNone)
    {
        info.cFrameSubmitted = m_frames[m_iPresented].m_cFrame;
        info.cDXPresentSubmitted = m_frames[m_iPresented].m_presentCounts[0];
    }
    if (m_iRetired != c_iNone)
    {
        info.cFrameConfirmed = m_frames[m_iRetired].m_cFrame;
        info.cRefreshConfirmed = m_frames[m_iRetired].m_cRefreshFrame;
    }
    info.cDXPresentConfirmed = m_pCurrent->m_stats[0].PresentCount;
    info.cDXRefreshConfirmed = m_pCurrent->m_stats[0].PresentRefreshCount;
    m_timingInfo.cDXPresentConfirmedPrevious = m_timingInfo.cDXPresentConfirmedLast;
    m_timingInfo.cDXPresentConfirmedLast = info.cDXPresentConfirmed;
    WriteSharedTimingInfo();
}

// 0x7FF4E0B25B0 CPartitionVerticalBlankScheduler::WriteSharedTimingInfo
void CPartitionVerticalBlankScheduler::WriteSharedTimingInfo()
{
    if (m_pTimingWriter)
        m_pTimingWriter->UpdateData(&m_timingInfo);
}

// 0x7FF4E0B22E0 CPartitionVerticalBlankScheduler::TraceTime
void CPartitionVerticalBlankScheduler::TraceTime()
{
    ETW_EVENT(Template_xxxxx, EVTDESC_SCHEDULE_TIME, m_utcNow, m_elapsed, m_qpcNow, m_qpcPrevious, m_cPresented);
}

// 0x7FF4E0B3158 CPartitionVerticalBlankScheduler::GetPresentStatistics
// The desktop's statistics per display (the previous frame's when the call fails), and a refined refresh period.
void CPartitionVerticalBlankScheduler::GetPresentStatistics()
{
    ETW_EVENT0(EVTDESC_SCHEDULE_GETPRESENTSTATS_Start);
    memcpy(&m_pCurrent->m_cDisplays, &m_pPrevious->m_cDisplays,
           offsetof(CFrameInfo, m_hrPresent) - offsetof(CFrameInfo, m_cDisplays));
    m_pCurrent->m_cDisplays = CFrameInfo::c_cMaxDisplays;
    if (SUCCEEDED(m_pPartition->GetDesktopPresentStatistics(&m_pCurrent->m_cDisplays, m_pCurrent->m_stats)))
    {
        const DXGI_FRAME_STATISTICS &stats = m_pCurrent->m_stats[0];
        ETW_EVENT(Template_qqqxx, EVTDESC_SCHEDULE_GETPRESENTSTATS, stats.PresentCount, stats.PresentRefreshCount, stats.SyncRefreshCount,
                  stats.SyncQPCTime.QuadPart, stats.SyncGPUTime.QuadPart);
        m_rateInfo.AdjustPeriods(&m_pPrevious->m_stats[0], &m_pCurrent->m_stats[0]);
    }
    ETW_EVENT0(EVTDESC_SCHEDULE_GETPRESENTSTATS_Stop);
}

// 0x7FF4E0C30D4 CPartitionVerticalBlankScheduler::GetPresentCount
void CPartitionVerticalBlankScheduler::GetPresentCount(CFrameInfo *pFrame)
{
    if (pFrame->m_fPresented)
    {
        ETW_EVENT0(EVTDESC_SCHEDULE_GETPRESENTCOUNT_Start);
        UINT cDisplays = CFrameInfo::c_cMaxDisplays;
        m_pPartition->GetDesktopLastPresentCount(&cDisplays, pFrame->m_presentCounts);
        EstimateDXRefreshCounts(pFrame);
        ETW_EVENT0(EVTDESC_SCHEDULE_GETPRESENTCOUNT_Stop);
    }
}

// 0x7FF4E0C3154 CPartitionVerticalBlankScheduler::EstimateDXRefreshCounts
// The refresh each other display will show the frame at, from its last vsync and its period.
void CPartitionVerticalBlankScheduler::EstimateDXRefreshCounts(CFrameInfo *pFrame)
{
    if (!m_cPresented)
        return;
    if (m_cDisplays != pFrame->m_cDisplays)
        GetDisplayRates();
    for (UINT i = 1; i < pFrame->m_cDisplays; i++)
    {
        UINT64 count = pFrame->m_stats[i].SyncRefreshCount;
        if (m_qpcDisplayPeriods[i])
            count = (UINT)count + (pFrame->m_qpcFrameTime - (UINT64)pFrame->m_stats[i].SyncQPCTime.QuadPart) /
                                      m_qpcDisplayPeriods[i] + 1;
        pFrame->m_dxRefreshCounts[i] = (UINT)count;
    }
}

// 0x7FF4E0E3410 CPartitionVerticalBlankScheduler::GetDisplayRates
// The QPC ticks per refresh of each display (at most 16). The multiplication stays in 32 bits, as in the original.
void CPartitionVerticalBlankScheduler::GetDisplayRates()
{
    if (!m_pPartition)
        return;
    const CDisplaySet *pSet = nullptr;
    g_DisplayManager.GetCurrentDisplaySet(&pSet);
    if (pSet)
    {
        m_cDisplays = pSet->GetDisplayCount();
        for (UINT i = 0; i < m_cDisplays && i < 16; i++)
        {
            const DXGI_RATIONAL &rate = pSet->Display(i)->GetMode().RefreshRate;
            UINT uTicks = static_cast<UINT>(m_qpcFrequency) * rate.Denominator;
            m_qpcPerRefresh[i].uiNumerator = uTicks;
            m_qpcPerRefresh[i].uiDenominator = rate.Numerator;
            m_qpcDisplayPeriods[i] = uTicks / rate.Numerator;
        }
        pSet->Release();
    }
}

// 0x7FF4E0B37D0 CPartitionVerticalBlankScheduler::ComputeVSyncInfo
// The last vsync before the frame's start: from new DX statistics, else extrapolated from the previous frame's.
void CPartitionVerticalBlankScheduler::ComputeVSyncInfo()
{
    if (m_pCurrent->m_stats[0].SyncRefreshCount <= m_pPrevious->m_stats[0].SyncRefreshCount)
        ComputeVSyncInfoFromPreviousFrame();
    else
        ComputeVSyncInfoFromDXStatistics();
    CFrameInfo *pFrame = m_pCurrent;
    if (pFrame->m_qpcVBlank > pFrame->m_qpcStart || pFrame->m_utcVBlank > pFrame->m_utcStart)
    {
        m_pCurrent->m_qpcVBlank = m_pCurrent->m_qpcStart;
        m_pCurrent->m_utcVBlank = m_pCurrent->m_utcStart;
    }
    m_pCurrent->m_vblankDelta = m_pCurrent->m_utcVBlank - m_pPrevious->m_utcVBlank;
    m_pCurrent->m_cRefresh = m_pPrevious->m_cRefresh + m_pCurrent->m_cRefreshesSinceLast;
}

// 0x7FF4E0B4074 CPartitionVerticalBlankScheduler::ComputeVSyncInfoFromDXStatistics
void CPartitionVerticalBlankScheduler::ComputeVSyncInfoFromDXStatistics()
{
    CFrameInfo *pFrame = m_pCurrent;
    UINT64 period = m_rateInfo.m_qpcRefreshPeriod;
    UINT64 sync = (UINT64)pFrame->m_stats[0].SyncQPCTime.QuadPart;
    UINT64 n = ((period >> 1) + pFrame->m_qpcStart - sync) / period;
    pFrame->m_qpcVBlank = sync + period * n;
    m_pCurrent->m_dxRefreshCounts[0] = (UINT)n + m_pCurrent->m_stats[0].SyncRefreshCount;
    QPCToUTCTime(&m_pCurrent->m_qpcVBlank, &m_pCurrent->m_utcVBlank);
    UINT64 delta = m_pCurrent->m_qpcVBlank - m_pPrevious->m_qpcVBlank;
    UINT64 rounded;
    if (m_pPrevious->m_stats[0].SyncQPCTime.QuadPart)
        rounded = (period >> 1) + delta;
    else
        rounded = delta + period - 1;
    m_pCurrent->m_cRefreshesSinceLast = rounded / period;
}

// 0x7FF4E0F7570 CPartitionVerticalBlankScheduler::ComputeVSyncInfoFromPreviousFrame
void CPartitionVerticalBlankScheduler::ComputeVSyncInfoFromPreviousFrame()
{
    UINT64 period = m_rateInfo.m_qpcRefreshPeriod;
    CFrameInfo *pFrame = m_pCurrent;
    UINT64 previous = m_pPrevious->m_qpcVBlank;
    UINT64 n = ((period >> 1) + pFrame->m_qpcStart - previous) / period;
    pFrame->m_qpcVBlank = previous + period * n;
    m_pCurrent->m_dxRefreshCounts[0] = (UINT)n + m_pPrevious->m_stats[0].SyncRefreshCount;
    m_pCurrent->m_cRefreshesSinceLast = n;
    QPCToUTCTime(&m_pCurrent->m_qpcVBlank, &m_pCurrent->m_utcVBlank);
}

// 0x7FF4E0B387C CPartitionVerticalBlankScheduler::ComputeFrameTime
// The frame targets the refresh one compose period after the last vsync; its number counts compose periods since the
// last renumbering. After a glitch at full rate, the partition is reset and the frame aims one refresh later.
void CPartitionVerticalBlankScheduler::ComputeFrameTime()
{
    UINT64 period = m_rateInfo.m_refreshPeriod;
    m_pCurrent->m_cRefreshFrame = m_pCurrent->m_cRefresh + m_rateInfo.m_refreshesPerFrame;
    if (m_fGlitchRecoveryPending && m_rateInfo.m_refreshesPerFrame == 1)
    {
        m_pPartition->Reset();
        m_statistics.TraceGlitchRecoveryAttempt(++m_pCurrent->m_cRefreshFrame);
    }
    CFrameInfo *pFrame = m_pCurrent;
    m_fGlitchRecoveryPending = false;
    pFrame->m_cFrame = (pFrame->m_cRefreshFrame - m_cRefreshBase) / m_rateInfo.m_refreshesPerFrame;
    m_pCurrent->m_cFrame += m_cFrameBase;
    m_pCurrent->m_displayDelay = m_rateInfo.m_composePeriod + m_pCurrent->m_utcVBlank - m_pCurrent->m_utcStart;
    m_pCurrent->m_utcFrameTime = m_pCurrent->m_utcStart + m_pCurrent->m_displayDelay;
    UTCToQPCTime(&m_pCurrent->m_utcFrameTime, &m_pCurrent->m_qpcFrameTime);
    m_pCurrent->m_cRefreshFrameLast = m_pCurrent->m_cRefreshFrame - 1;
    m_pCurrent->m_utcRenderStart = m_pCurrent->m_utcFrameTime - period;
    if (m_pCurrent->m_utcRenderStart >= (period >> 1))
        m_pCurrent->m_utcRenderStart -= period >> 1;
    UpdateDwmTimingInfo();
}

// 0x7FF4E0B279C CPartitionVerticalBlankScheduler::FindFirstOutstandingFrameIndex
// The oldest presented frame that is not retired: after the last retired one, else searching back from the last
// presented one.
UINT CPartitionVerticalBlankScheduler::FindFirstOutstandingFrameIndex()
{
    UINT found = c_iNone;
    UINT retired = m_iRetired;
    if (retired == c_iNone)
    {
        UINT i = m_iPresented;
        if (i != c_iNone)
        {
            UINT stop = (i + 1) & (c_cFrames - 1);
            while (i != stop)
            {
                if (m_frames[i].m_fRetired)
                    break;
                if (m_frames[i].m_fPresented)
                    found = i;
                i = (i - 1) & (c_cFrames - 1);
            }
        }
    }
    else
    {
        for (UINT i = (retired + 1) & (c_cFrames - 1); i != retired && found == c_iNone;
             i = (i + 1) & (c_cFrames - 1))
        {
            if (m_frames[i].m_fPresented && !m_frames[i].m_fRetired)
                found = i;
        }
    }
    return found;
}

// 0x7FF4E0C3058 CPartitionVerticalBlankScheduler::UpdateFrameIndices
// The next ring entry becomes current (a presented or retired index pointing at it is dropped).
void CPartitionVerticalBlankScheduler::UpdateFrameIndices()
{
    UINT next = (m_iCurrent + 1) & (c_cFrames - 1);
    if (m_iRetired == next)
        m_iRetired = c_iNone;
    if (m_iPresented == next)
        m_iPresented = c_iNone;
    UINT current = m_iCurrent;
    m_iCurrent = next;
    m_iPrevious = current;
    m_pCurrent = &m_frames[next];
    m_pPrevious = &m_frames[current];
    m_pCurrent->Clear();
}

// 0x7FF4E0B3324 CPartitionVerticalBlankScheduler::RetireFrames
// From the oldest outstanding frame, while frames retire (fFlush: retire them regardless).
HRESULT CPartitionVerticalBlankScheduler::RetireFrames(bool fFlush)
{
    HRESULT hr = S_OK;
    UINT i = FindFirstOutstandingFrameIndex();
    if (i == c_iNone)
        return hr;
    for (;;)
    {
        bool fRetired;
        hr = RetireFrame(&m_frames[i], i, &fRetired, fFlush);
        if (FAILED(hr))
            return TraceHR(hr, 1506);
        i = (i + 1) & (c_cFrames - 1);
        if (!fRetired || i == m_iCurrent)
            break;
    }
    m_diagnostics.UpdateLateCount(m_cOutstandingPresents);
    return hr;
}

// 0x7FF4E0C3A50 CPartitionVerticalBlankScheduler::RetireFrame
// A presented frame retires when every display's present count reached it (or it is older than a second): the
// glitch check, the diagnostics and the confirmation of its present-history tokens follow.
HRESULT CPartitionVerticalBlankScheduler::RetireFrame(CFrameInfo *pFrame, UINT index, bool *pfRetired, bool fFlush)
{
    HRESULT hr = S_OK;
    bool fAll = true;
    if (pFrame->m_fPresented)
    {
        UINT64 qpcConfirmed = pFrame->m_qpcPresent + 1;
        for (UINT i = 0; fAll; i++)
        {
            if (i >= pFrame->m_cDisplays || i >= m_pCurrent->m_cDisplays)
                break;
            if (!pFrame->m_fConfirmedPerDisplay[i])
            {
                const DXGI_FRAME_STATISTICS &stats = m_pCurrent->m_stats[i];
                bool fConfirmed = pFrame->m_presentCounts[i] <= stats.PresentCount;
                pFrame->m_fConfirmedPerDisplay[i] = fConfirmed;
                fConfirmed = fConfirmed || m_pCurrent->m_utcStart - pFrame->m_utcRenderEnd > 10000000;
                pFrame->m_fConfirmedPerDisplay[i] = fConfirmed;
                if (fConfirmed)
                {
                    UINT64 qpc = pFrame->m_qpcPresent + 1;
                    if ((UINT64)stats.SyncQPCTime.QuadPart > qpc)
                        qpc = (UINT64)stats.SyncQPCTime.QuadPart;
                    pFrame->m_qpcConfirmedPerDisplay[i] = qpc;
                    pFrame->m_confirmedRefreshPerDisplay[i] = stats.PresentRefreshCount;
                }
                fAll = fAll && pFrame->m_fConfirmedPerDisplay[i];
                if (pFrame->m_qpcConfirmedPerDisplay[i] > qpcConfirmed)
                    qpcConfirmed = pFrame->m_qpcConfirmedPerDisplay[i];
            }
        }

        if (fAll || fFlush)
        {
            pFrame->m_qpcConfirmed = qpcConfirmed;
            pFrame->m_fRetired = true;
            m_cOutstandingPresents--;
            if (pFrame->m_cFrame > m_cFrameBase)
            {
                bool fGlitch = false;
                UINT64 qpcRefreshPeriod = m_rateInfo.m_qpcRefreshPeriod;
                hr = m_statistics.CheckAndRecordGlitch(pFrame, m_pCurrent, m_qpcFrequency, qpcRefreshPeriod, &fGlitch);
                if (FAILED(hr))
                    return TraceHR(hr, 1734);
                m_fGlitchRecoveryPending |= fGlitch;
            }
            // As the original (dwmcore.md §16.27): the QPC delay goes through QPCToUTCTime, which treats it as an
            // absolute time (the diagnostics get the clock offset, not the delay).
            UINT64 delay = qpcConfirmed - pFrame->m_qpcPresent;
            UINT64 utcDelay;
            QPCToUTCTime(&delay, &utcDelay);
            m_diagnostics.RetireFrame(pFrame->m_presentCounts[0], m_rateInfo.m_composePeriod, utcDelay);
            if (!fFlush)
                ConfirmTokens(pFrame->m_tokens, &pFrame->m_unusedTokens, pFrame->m_confirmedRefreshPerDisplay[0],
                              pFrame->m_qpcConfirmedPerDisplay[0]);
            // PORT10: the kernel frame retires with the statistics of the confirmation (10240
            // CPartitionVerticalBlankScheduler::RetireFrame 0x1800531B0: the frame's present count, the confirmed refresh
            // as both refresh counts, its QPC), or is discarded when flushed (platform/KernelFrame.h). Nothing on
            // Windows 7.
            if (fFlush)
            {
                KernelFrame::Discard(pFrame);
            }
            else
            {
                DXGI_FRAME_STATISTICS stats = {};
                stats.PresentCount = pFrame->m_presentCounts[0];
                stats.PresentRefreshCount = pFrame->m_confirmedRefreshPerDisplay[0];
                stats.SyncRefreshCount = pFrame->m_confirmedRefreshPerDisplay[0];
                stats.SyncQPCTime.QuadPart = (LONGLONG)pFrame->m_qpcConfirmedPerDisplay[0];
                KernelFrame::Retire(pFrame, stats);
            }
            m_iRetired = index;
        }
    }
    *pfRetired = fAll;
    return hr;
}

// 0x7FF4E0C3CC4 CPartitionVerticalBlankScheduler::ConfirmTokens
// Tells win32k when the frame was confirmed: once for the desktop (swap chain handle 0), then for each swap chain
// buffer and GDI surface the frame used, then for those it did not use (taken off the list).
HRESULT CPartitionVerticalBlankScheduler::ConfirmTokens(DynArray<ConfirmPresentHistoryToken *, 0> &tokens,
                                                         LIST_ENTRY *pUnusedTokens, DWORD refreshCount,
                                                         UINT64 qpcConfirmed)
{
    SFMDX_SWAPCHAIN_STATS stats;
    stats.presentId = 0;
    stats.presentRefreshCount = refreshCount;
    stats.syncRefreshCount = refreshCount;
    stats.fUnused = 0;
    stats.qpcSync = qpcConfirmed;
    UINT64 hDesktop = 0;
    SetLastError(0);
    if (!SfmDxSetSwapChainStats(&hDesktop, &stats))
        return TraceHR(HrFromLastError(), 1556);

    for (UINT i = 0; i < tokens.GetCount(); i++)
    {
        ConfirmPresentHistoryToken *pToken = tokens[i];
        if (pToken->kind == 0)
        {
            stats.presentId = (DWORD)pToken->value;
            ETW_EVENT(Template_xqqqx, EVTDESC_CONFIRM_SWAPCHAIN_BUFFER, pToken->handle, stats.fUnused, stats.presentId, refreshCount, qpcConfirmed);
            SetLastError(0);
            if (!SfmDxSetSwapChainStats(&pToken->handle, &stats))
                return TraceHR(HrFromLastError(), 1573);
        }
        else if (pToken->kind == 1)
        {
            SetLastError(0);
            if (!DwmHLsurfSetUpdatedId(pToken->value, &pToken->handle))
                return TraceHR(HrFromLastError(), 1579);
        }
    }

    stats.fUnused = 1;
    LIST_ENTRY *pEntry = pUnusedTokens->Flink;
    while (pEntry != pUnusedTokens)
    {
        ConfirmPresentHistoryToken *pToken = CONTAINING_RECORD(pEntry, ConfirmPresentHistoryToken, link);
        pEntry = pEntry->Flink;
        pToken->link.Blink->Flink = pToken->link.Flink;
        pToken->link.Flink->Blink = pToken->link.Blink;
        pToken->link.Flink = &pToken->link;
        pToken->link.Blink = &pToken->link;
        if (pToken->kind == 0)
        {
            stats.presentId = (DWORD)pToken->value;
            ETW_EVENT(Template_xqqqx, EVTDESC_CONFIRM_SWAPCHAIN_BUFFER, pToken->handle, stats.fUnused, stats.presentId, refreshCount, qpcConfirmed);
            SetLastError(0);
            if (!SfmDxSetSwapChainStats(&pToken->handle, &stats))
                return TraceHR(HrFromLastError(), 1611);
        }
        else if (pToken->kind == 1)
        {
            SetLastError(0);
            if (!DwmHLsurfSetUpdatedId(pToken->value, &pToken->handle))
                return TraceHR(HrFromLastError(), 1617);
        }
    }
    return S_OK;
}
