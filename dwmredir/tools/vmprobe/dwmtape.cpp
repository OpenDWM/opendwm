// The recording proxy (docs/plan.md, layer 0 step 8): installed as System32\dwmredir.dll, with the genuine DLL beside it as
// dwmredir_orig.dll. It forwards the 14 exports, and writes everything that crosses the genuine DLL's boundary to
// C:\dwm_test\tape\dwm-<pid>.tape, in the format of tests/TapeSpec.h:
// - its import table, for the imports in g_rgTapeImports;
// - IDwmRedirectionClient and the back-channel callback, through a wrapper object;
// - IDwmWindow and IDwmRedirectionManager, by patching the genuine vtables; only calls from outside the DLL are logged;
// - IPortMessage, through a wrapper, so a held reply is seen; the feedback reader's rows;
// - the shared surface ring (layer 7): what dwmcore writes through InitializeSharedHandleDataObjects' pointers during the flush that
//   follows it, and the rows of the flip chain reader it hands back, through a wrapper;
// - the same for the flip chain's SetPresentParameters and GetCompositionTimingInfo (layer 8), and the timing reader's rows.
// No CRT: only KERNEL32, which is what makes one binary safe to drop into a Windows 7 guest.

#include "../../tests/TapeSpec.h"

extern "C" void *__cdecl memcpy(void *d, const void *s, size_t n);
extern "C" void *__cdecl memset(void *d, int v, size_t n);
#pragma function(memcpy, memset)
extern "C" void *__cdecl memcpy(void *d, const void *s, size_t n) { BYTE *a = (BYTE *)d; const BYTE *b = (const BYTE *)s; while (n--) *a++ = *b++; return d; }
extern "C" void *__cdecl memset(void *d, int v, size_t n) { BYTE *a = (BYTE *)d; while (n--) *a++ = (BYTE)v; return d; }

extern "C" int _fltused = 1;

typedef ULONG_PTR U;
typedef U (*Fn10)(U, U, U, U, U, U, U, U, U, U);

namespace
{
    const DWORD c_cbBuffer = 1 << 20, c_cbFlush = 1 << 18;
    const UINT64 c_cbMaxTape = 1ull << 29;

    CRITICAL_SECTION s_cs;
    HANDLE s_hFile = INVALID_HANDLE_VALUE;
    BYTE *s_pb;
    DWORD s_cb, s_dwSeq, s_dwLastFlush;
    UINT64 s_cbWritten;
    HMODULE s_hOrig;
    FARPROC s_rgExports[ExpCount];
    Fn10 s_rgImportTargets[c_cTapeImports];
    Fn10 s_rgGetters[c_cIDwmWindowSlots + 2];
    DWORD s_tlsInside;      // nonzero: this thread is inside the genuine DLL, so vtable calls are the DLL's own

    void Flush()
    {
        DWORD cb = 0;
        if (s_cb && s_hFile != INVALID_HANDLE_VALUE)
            WriteFile(s_hFile, s_pb, s_cb, &cb, nullptr);
        s_cbWritten += s_cb;
        s_cb = 0;
        s_dwLastFlush = GetTickCount();
    }

    struct BlobOut { DWORD iArg, kind, cb; const void *pv; };

    void Write(DWORD type, DWORD id, DWORD argc, const U *rgArgs, U uRet, DWORD dwErr, const BlobOut *rgBlobs, int cBlobs)
    {
        if (!s_pb)
            return;
        DWORD cb = sizeof(TapeRecord) + argc * 8;
        int cUsed = 0;
        for (int i = 0; i < cBlobs; ++i)
        {
            if (rgBlobs[i].pv && rgBlobs[i].cb)
            {
                cb += sizeof(TapeBlob) + rgBlobs[i].cb;
                ++cUsed;
            }
        }
        EnterCriticalSection(&s_cs);
        if (s_cbWritten < c_cbMaxTape && cb < c_cbBuffer)
        {
            if (s_cb + cb > c_cbBuffer)
                Flush();
            TapeRecord *p = (TapeRecord *)(s_pb + s_cb);
            p->cbRecord = cb; p->type = type; p->id = id; p->tid = GetCurrentThreadId(); p->seq = s_dwSeq++;
            p->argc = argc; p->cBlobs = cUsed; p->dwLastError = dwErr; p->uReturn = uRet;
            BYTE *q = (BYTE *)(p + 1);
            memcpy(q, rgArgs, argc * 8);
            q += argc * 8;
            for (int i = 0; i < cBlobs; ++i)
            {
                if (rgBlobs[i].pv && rgBlobs[i].cb)
                {
                    TapeBlob *b = (TapeBlob *)q;
                    b->iArg = rgBlobs[i].iArg; b->kind = rgBlobs[i].kind; b->cb = rgBlobs[i].cb; b->dwReserved = 0;
                    q += sizeof(TapeBlob);
                    memcpy(q, rgBlobs[i].pv, rgBlobs[i].cb);
                    q += rgBlobs[i].cb;
                }
            }
            s_cb += cb;
            if (s_cb >= c_cbFlush || GetTickCount() - s_dwLastFlush > 2000)
                Flush();
        }
        LeaveCriticalSection(&s_cs);
    }

    // ---- the shared surface ring ------------------------------------------------------------------------------------

    // dwmcore's reader of a flip chain's row: slot 1 GetReadPointer, slot 2 ReleaseReadPointer, slot 0 the deleting destructor.
    struct FlipChainWrap { void **vtbl; U *inner; };
    U FlipChainSlot(FlipChainWrap *p, int slot, U a, U b)
    {
        Fn10 f = (Fn10)((void **)*p->inner)[slot];
        return f((U)p->inner, a, b, 0, 0, 0, 0, 0, 0, 0);
    }
    U F0(FlipChainWrap *p, U a) { U r = FlipChainSlot(p, 0, a, 0); HeapFree(GetProcessHeap(), 0, p); return r; }
    U F1(FlipChainWrap *p, U fWait, U *pp)
    {
        U r = FlipChainSlot(p, 1, fWait, (U)pp);
        const BYTE *pRow = pp ? (const BYTE *)*pp : nullptr;
        U args[1] = { fWait };
        BlobOut b[2] = { { c_iBlobFlipChainRow, 'o', pRow ? c_cbFlipChainRow : 0, pRow },
                         { c_iBlobEntries, 'o', pRow ? *(const UINT *)(pRow + 0x58) * c_cbFlipChainEntry : 0, pRow ? *(void *const *)(pRow + 0x60) : nullptr } };
        Write(TapeFlipChainRow, 1, 1, args, r, 0, b, 2);
        return r;
    }
    U F2(FlipChainWrap *p, U pRow)
    {
        U r = FlipChainSlot(p, 2, pRow, 0);
        Write(TapeFlipChainRow, 2, 0, nullptr, r, 0, nullptr, 0);
        return r;
    }
    U F3(FlipChainWrap *p, U a, U b) { return FlipChainSlot(p, 3, a, b); }
    U F4(FlipChainWrap *p) { return FlipChainSlot(p, 4, 0, 0); }
    U F5(FlipChainWrap *p) { return FlipChainSlot(p, 5, 0, 0); }
    void *s_rgFlipChainVtbl[6] = { (void *)&F0, (void *)&F1, (void *)&F2, (void *)&F3, (void *)&F4, (void *)&F5 };

    // dwmcore's reader of a flip chain's timing row (layer 8): the same slots.
    U T0(FlipChainWrap *p, U a) { U r = FlipChainSlot(p, 0, a, 0); HeapFree(GetProcessHeap(), 0, p); return r; }
    U T1(FlipChainWrap *p, U fWait, U *pp)
    {
        U r = FlipChainSlot(p, 1, fWait, (U)pp);
        const BYTE *pRow = pp ? (const BYTE *)*pp : nullptr;
        U args[1] = { fWait };
        BlobOut b = { c_iBlobTimingRow, 'o', pRow ? c_cbTimingRow : 0, pRow };
        Write(TapeTimingRow, 1, 1, args, r, 0, &b, 1);
        return r;
    }
    U T2(FlipChainWrap *p, U pRow)
    {
        U r = FlipChainSlot(p, 2, pRow, 0);
        Write(TapeTimingRow, 2, 0, nullptr, r, 0, nullptr, 0);
        return r;
    }
    void *s_rgTimingVtbl[6] = { (void *)&T0, (void *)&T1, (void *)&T2, (void *)&F3, (void *)&F4, (void *)&F5 };

    // The pointers of the last InitializeSharedHandleDataObjects that was sent, until the flush that runs it. One thread sends them.
    BYTE *s_pInitCounters;
    U *s_ppInitReader;
    LONG *s_phrInit;

    // The same for the last SetPresentParameters or GetCompositionTimingInfo (layer 8): its opcode, and its two pointers.
    UINT s_opFlushOut;
    void *s_pvFlushOut;
    LONG *s_phrFlushOut;

    void AfterSendCommand(const U *a, U r)
    {
        const BYTE *pCmd = (const BYTE *)a[0];
        if (a[1] == 64 && pCmd && *(const UINT *)pCmd == c_opInitializeSharedDataObjects && (int)r >= 0)
        {
            s_pInitCounters = *(BYTE *const *)(pCmd + 0x28);
            s_ppInitReader = *(U *const *)(pCmd + 0x30);
            s_phrInit = *(LONG *const *)(pCmd + 0x38);
        }
        else if (a[1] == 64 && pCmd && *(const UINT *)pCmd == c_opSetPresentParameters && (int)r >= 0)
        {
            s_opFlushOut = c_opSetPresentParameters;
            s_pvFlushOut = *(void *const *)(pCmd + 0x30);
            s_phrFlushOut = *(LONG *const *)(pCmd + 0x38);
        }
        else if (a[1] == 24 && pCmd && *(const UINT *)pCmd == c_opGetCompositionTimingInfo && (int)r >= 0)
        {
            s_opFlushOut = c_opGetCompositionTimingInfo;
            s_pvFlushOut = *(void *const *)(pCmd + 0x08);
            s_phrFlushOut = *(LONG *const *)(pCmd + 0x10);
        }
    }

    void AfterSyncFlushOut()
    {
        if (s_opFlushOut == c_opSetPresentParameters)
        {
            BlobOut b[2] = { { c_iBlobBufferCount, 'o', 4, s_pvFlushOut }, { c_iBlobInitHr, 'o', 4, s_phrFlushOut } };
            Write(TapeFlushOut, c_opSetPresentParameters, 0, nullptr, 0, 0, b, 2);
        }
        else if (s_opFlushOut == c_opGetCompositionTimingInfo)
        {
            U *pp = (U *)s_pvFlushOut;
            BlobOut b = { c_iBlobInitHr, 'o', 4, s_phrFlushOut };
            Write(TapeFlushOut, c_opGetCompositionTimingInfo, 0, nullptr, *pp, 0, &b, 1);
            if (*pp)
            {
                FlipChainWrap *w = (FlipChainWrap *)HeapAlloc(GetProcessHeap(), 0, sizeof(FlipChainWrap));
                if (w)
                {
                    w->vtbl = s_rgTimingVtbl;
                    w->inner = (U *)*pp;
                    *pp = (U)w;
                }
            }
        }
        s_opFlushOut = 0;
        s_pvFlushOut = nullptr;
        s_phrFlushOut = nullptr;
    }

    void AfterSyncFlush()
    {
        AfterSyncFlushOut();
        if (!s_ppInitReader)
            return;
        BlobOut b[2] = { { c_iBlobCounters, 'o', 24, s_pInitCounters }, { c_iBlobInitHr, 'o', 4, s_phrInit } };
        Write(TapeFlipChainInit, 0, 0, nullptr, *s_ppInitReader, 0, b, 2);
        if (*s_ppInitReader)
        {
            FlipChainWrap *w = (FlipChainWrap *)HeapAlloc(GetProcessHeap(), 0, sizeof(FlipChainWrap));
            if (w)
            {
                w->vtbl = s_rgFlipChainVtbl;
                w->inner = (U *)*s_ppInitReader;
                *s_ppInitReader = (U)w;
            }
        }
        s_pInitCounters = nullptr;
        s_ppInitReader = nullptr;
        s_phrInit = nullptr;
    }

    // ---- imports ------------------------------------------------------------------------------------------------

    DWORD BlobSize(const TapeBlobSpec &s, const U *a)
    {
        return s.iSizeArg >= 0 ? (DWORD)a[s.iSizeArg] * s.cbUnit : s.cb;
    }

    const DWORD c_cbMaxCopy = 0x10000;

    U DoImport(int n, U *a)
    {
        const TapeCallSpec &spec = g_rgTapeImports[n];
        BlobOut rg[c_cTapeMaxBlobs];
        BYTE *rgCopy[c_cTapeMaxBlobs] = {};
        HANDLE hHeap = GetProcessHeap();
        for (int i = 0; i < c_cTapeMaxBlobs; ++i)
        {
            const TapeBlobSpec &s = spec.rgBlobs[i];
            rg[i].iArg = 0; rg[i].kind = 0; rg[i].cb = 0; rg[i].pv = nullptr;
            if (s.iArg < 0 || !a[s.iArg])
                continue;
            rg[i].iArg = s.iArg; rg[i].kind = (BYTE)s.kind; rg[i].cb = BlobSize(s, a);
            if (rg[i].cb > c_cbMaxCopy)
                rg[i].cb = c_cbMaxCopy;
            if (s.kind == 'i' && rg[i].cb)      // copied now: the callee may change it
            {
                rgCopy[i] = (BYTE *)HeapAlloc(hHeap, 0, rg[i].cb);
                if (rgCopy[i])
                    memcpy(rgCopy[i], (void *)a[s.iArg], rg[i].cb);
                rg[i].pv = rgCopy[i];
            }
            else
                rg[i].pv = (void *)a[s.iArg];
        }
        U r = s_rgImportTargets[n](a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9]);
        DWORD dwErr = GetLastError();
        if (n == c_iTapeCompositionAttribute)
        {
            rg[0].iArg = c_iBlobCompositionData;
            rg[0].kind = 'o';
            rg[0].pv = *(void **)(a[1] + 8);
            rg[0].cb = *(DWORD *)(a[1] + 16);
        }
        Write(TapeImport, n, spec.argc, a, r, dwErr, rg, c_cTapeMaxBlobs);
        for (int i = 0; i < c_cTapeMaxBlobs; ++i)
        {
            if (rgCopy[i])
                HeapFree(hHeap, 0, rgCopy[i]);
        }
        if (n == c_iTapeSendCommand)
            AfterSendCommand(a, r);
        else if (n == c_iTapeSyncFlush)
            AfterSyncFlush();
        SetLastError(dwErr);
        return r;
    }

    // Ten arguments always: the caller cleans the stack on x64, so reading past what it pushed is harmless, and floating
    // point arguments stay in their registers because nothing here touches them before the call.
    template <int N> U Imp(U a0, U a1, U a2, U a3, U a4, U a5, U a6, U a7, U a8, U a9)
    {
        U a[10] = { a0, a1, a2, a3, a4, a5, a6, a7, a8, a9 };
        return DoImport(N, a);
    }

#define R10(b) (void *)&Imp<b+0>, (void *)&Imp<b+1>, (void *)&Imp<b+2>, (void *)&Imp<b+3>, (void *)&Imp<b+4>, (void *)&Imp<b+5>, (void *)&Imp<b+6>, (void *)&Imp<b+7>, (void *)&Imp<b+8>, (void *)&Imp<b+9>
    void *const s_rgImpThunks[80] = { R10(0), R10(10), R10(20), R10(30), R10(40), R10(50), R10(60), R10(70) };
    static_assert(c_cTapeImports <= 80, "add thunks");

    void Inside(int d) { TlsSetValue(s_tlsInside, (void *)((U)TlsGetValue(s_tlsInside) + d)); }

    // ---- the feedback reader --------------------------------------------------------------------------------------

    struct ReaderWrap { void **vtbl; U *inner; };
    U ReaderSlot(ReaderWrap *p, int slot, U a, U b)
    {
        Fn10 f = (Fn10)((void **)*p->inner)[slot];
        return f((U)p->inner, a, b, 0, 0, 0, 0, 0, 0, 0);
    }
    U R0(ReaderWrap *p, U a) { U r = ReaderSlot(p, 0, a, 0); HeapFree(GetProcessHeap(), 0, p); return r; }
    U R1(ReaderWrap *p, U a, U *pp)
    {
        U r = ReaderSlot(p, 1, a, (U)pp);
        U args[1] = { a };
        BlobOut b = { 0, 'o', (int)r >= 0 && pp && *pp ? c_cbTimingRow : 0, pp ? (void *)*pp : nullptr };
        Write(TapeReaderRow, 1, 1, args, r, 0, &b, 1);
        return r;
    }
    U R2(ReaderWrap *p, U a) { return ReaderSlot(p, 2, a, 0); }
    U R3(ReaderWrap *p, U a, U b) { return ReaderSlot(p, 3, a, b); }
    U R4(ReaderWrap *p) { return ReaderSlot(p, 4, 0, 0); }
    U R5(ReaderWrap *p) { return ReaderSlot(p, 5, 0, 0); }
    void *s_rgReaderVtbl[6] = { (void *)&R0, (void *)&R1, (void *)&R2, (void *)&R3, (void *)&R4, (void *)&R5 };

    U ImpFeedbackReader(U ppReader)
    {
        U a[10] = { ppReader };
        U r = DoImport(c_iTapeFeedbackReader, a);
        U *pp = (U *)ppReader;
        if ((int)r >= 0 && *pp)
        {
            ReaderWrap *w = (ReaderWrap *)HeapAlloc(GetProcessHeap(), 0, sizeof(ReaderWrap));
            if (w)
            {
                w->vtbl = s_rgReaderVtbl;
                w->inner = (U *)*pp;
                *pp = (U)w;
            }
        }
        return r;
    }

    // ---- IDwmRedirectionClient ------------------------------------------------------------------------------------

    struct ClientWrap { void **vtbl; U *inner; };
    ClientWrap s_client;
    U (*s_pfnBackChannel)(const void *);

    U DoClient(int slot, U *a)
    {
        BlobOut rg[3] = {};
        DWORD argc = 1;
        if (slot == 30)                                     // ProcessAsyncDwmMessage(cmd, pv, cb, fRemote)
        {
            rg[0] = { 1, 'i', (DWORD)a[2], (void *)a[1] };
            argc = 4;
        }
        else if (slot == 31)                                // ProcessSyncDwmMessage(cmd, pv, cb, fRemote, pid, view, phr, pcb)
        {
            rg[0] = { 1, 'i', (DWORD)a[2], (void *)a[1] };
            argc = 8;
        }
        else if (slot == 32)                                // ProcessBackChannelMessage
            rg[0] = { 0, 'i', 60, (void *)a[0] };
        else if (slot == 14)                                // BlurBehindChange
        {
            rg[0] = { 1, 'i', 20, (void *)a[1] };
            argc = 2;
        }
        else if (slot == 33)                                // UpdateScene
            argc = 0;
        else if (slot == 6 || slot == 9 || slot == 28 || slot == 29)
            argc = 2;
        Write(TapeClientBegin, slot, argc, a, 0, 0, rg, 3);
        void *pvSaved = TlsGetValue(s_tlsInside);
        TlsSetValue(s_tlsInside, nullptr);
        Fn10 f = (Fn10)((void **)*s_client.inner)[slot];
        U r = f((U)s_client.inner, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], 0);
        TlsSetValue(s_tlsInside, pvSaved);
        BlobOut o[3] = {};
        if (slot == 28)                                     // GetWindowBounds
            o[0] = { 1, 'o', 16, (void *)a[1] };
        else if (slot == 29)                                // GetClientVideoMemory
            o[0] = { 1, 'o', 8, (void *)a[1] };
        else if (slot == 31)
        {
            o[0] = { 1, 'o', (DWORD)a[2], (void *)a[1] };
            o[1] = { 6, 'o', 4, (void *)a[6] };
            o[2] = { 7, 'o', 4, (void *)a[7] };
        }
        Write(TapeClientEnd, slot, 0, nullptr, r, 0, o, 3);
        return r;
    }

    template <int N> U Cli(ClientWrap *, U a0, U a1, U a2, U a3, U a4, U a5, U a6, U a7)
    {
        U a[8] = { a0, a1, a2, a3, a4, a5, a6, a7 };
        return DoClient(N, a);
    }
#define C10(b) (void *)&Cli<b+0>, (void *)&Cli<b+1>, (void *)&Cli<b+2>, (void *)&Cli<b+3>, (void *)&Cli<b+4>, (void *)&Cli<b+5>, (void *)&Cli<b+6>, (void *)&Cli<b+7>, (void *)&Cli<b+8>, (void *)&Cli<b+9>
    void *s_rgClientVtbl[c_cClientSlots] = { C10(0), C10(10), C10(20), (void *)&Cli<30>, (void *)&Cli<31>, (void *)&Cli<32>, (void *)&Cli<33>, (void *)&Cli<34> };

    U BackChannelWrap(const void *pMsg)
    {
        BlobOut b = { 0, 'i', 60, pMsg };
        U a[1] = { (U)pMsg };
        Write(TapeClientBegin, c_iTapeBackChannelCallback, 1, a, 0, 0, &b, 1);
        void *pvSaved = TlsGetValue(s_tlsInside);
        TlsSetValue(s_tlsInside, nullptr);
        U r = s_pfnBackChannel(pMsg);
        TlsSetValue(s_tlsInside, pvSaved);
        Write(TapeClientEnd, c_iTapeBackChannelCallback, 0, nullptr, r, 0, nullptr, 0);
        return r;
    }

    // ---- the genuine vtables --------------------------------------------------------------------------------------

    U DoGetter(int slot, U self, U a0, U a1)
    {
        if (TlsGetValue(s_tlsInside))
            return s_rgGetters[slot](self, a0, a1, 0, 0, 0, 0, 0, 0, 0);
        U a[3] = { self, a0, a1 };
        Write(TapeGetterBegin, slot, 3, a, 0, 0, nullptr, 0);
        Inside(1);
        U r = s_rgGetters[slot](self, a0, a1, 0, 0, 0, 0, 0, 0, 0);
        Inside(-1);
        BlobOut o[2] = {};
        if (slot < (int)c_cIDwmWindowSlots)
        {
            const TapeGetterSpec &g = g_rgTapeGetters[slot];
            if (g.iOut >= 0)
                o[0] = { (DWORD)g.iOut, 'o', g.cbOut, (void *)(g.iOut ? a1 : a0) };
            if (g.iOut2 >= 0)
                o[1] = { (DWORD)g.iOut2, 'o', g.cbOut2, (void *)(g.iOut2 ? a1 : a0) };
        }
        Write(TapeGetterEnd, slot, 0, nullptr, r, 0, o, 2);
        return r;
    }
    template <int N> U Get(U self, U a0, U a1) { return DoGetter(N, self, a0, a1); }

    // GetContextualizedOpacity returns a double in xmm0.
    double GetOpacity(U self)
    {
        typedef double (*Fd)(U);
        if (TlsGetValue(s_tlsInside))
            return ((Fd)s_rgGetters[39])(self);
        U a[3] = { self, 0, 0 };
        Write(TapeGetterBegin, 39, 3, a, 0, 0, nullptr, 0);
        Inside(1);
        double d = ((Fd)s_rgGetters[39])(self);
        Inside(-1);
        U bits;
        memcpy(&bits, &d, 8);
        Write(TapeGetterEnd, 39, 0, nullptr, bits, 0, nullptr, 0);
        return d;
    }

#define G10(b) (void *)&Get<b+0>, (void *)&Get<b+1>, (void *)&Get<b+2>, (void *)&Get<b+3>, (void *)&Get<b+4>, (void *)&Get<b+5>, (void *)&Get<b+6>, (void *)&Get<b+7>, (void *)&Get<b+8>, (void *)&Get<b+9>
    void *const s_rgGetThunks[42] = { G10(0), G10(10), G10(20), (void *)&Get<30>, (void *)&Get<31>, (void *)&Get<32>, (void *)&Get<33>, (void *)&Get<34>, (void *)&Get<35>, (void *)&Get<36>, (void *)&Get<37>, (void *)&Get<38>, (void *)&GetOpacity, (void *)&Get<40>, (void *)&Get<41> };

    void PatchVtable(void **pvt, int first, int count)
    {
        DWORD dwOld;
        VirtualProtect(pvt, count * 8, PAGE_READWRITE, &dwOld);
        for (int i = 0; i < count; ++i)
        {
            s_rgGetters[first + i] = (Fn10)pvt[i];
            pvt[i] = s_rgGetThunks[first + i];
        }
        VirtualProtect(pvt, count * 8, dwOld, &dwOld);
    }

    // ---- IPortMessage ---------------------------------------------------------------------------------------------

    struct IPortMessageRaw { void **vtbl; };
    struct PortWrap { void **vtbl; IPortMessageRaw *inner; LONG cRef; };

    U PortForward(PortWrap *p, int slot, U a = 0)
    {
        return ((Fn10)p->inner->vtbl[slot])((U)p->inner, a, 0, 0, 0, 0, 0, 0, 0, 0);
    }
    U P0(PortWrap *p)
    {
        InterlockedIncrement(&p->cRef);
        return PortForward(p, 0);
    }
    U P1(PortWrap *p)
    {
        U r = PortForward(p, 1);
        if (InterlockedDecrement(&p->cRef) == 0)
            HeapFree(GetProcessHeap(), 0, p);
        return r;
    }
    U P2(PortWrap *p) { return PortForward(p, 2); }
    U P3(PortWrap *p)
    {
        const USHORT *pMsg = (const USHORT *)PortForward(p, 2);
        BlobOut b = { c_iBlobMessage, 'o', pMsg ? (DWORD)pMsg[1] : 0, pMsg };
        if (b.cb > c_cbTapeMaxPortMessage)
            b.cb = c_cbTapeMaxPortMessage;
        U a[1] = { (U)p->inner };
        Write(TapeHeldReply, 0, 1, a, 0, 0, &b, 1);
        return PortForward(p, 3);
    }
    U P4(PortWrap *p, U a) { return PortForward(p, 4, a); }
    void *s_rgPortVtbl[5] = { (void *)&P0, (void *)&P1, (void *)&P2, (void *)&P3, (void *)&P4 };

    // ---- start ----------------------------------------------------------------------------------------------------

    void PatchImports()
    {
        BYTE *pBase = (BYTE *)s_hOrig;
        IMAGE_NT_HEADERS64 *pNt = (IMAGE_NT_HEADERS64 *)(pBase + ((IMAGE_DOS_HEADER *)pBase)->e_lfanew);
        const IMAGE_DATA_DIRECTORY &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(pBase + dir.VirtualAddress); d->Name; ++d)
        {
            const char *pszDll = (const char *)(pBase + d->Name);
            ULONGLONG *pName = (ULONGLONG *)(pBase + d->OriginalFirstThunk), *pIat = (ULONGLONG *)(pBase + d->FirstThunk);
            for (; *pName; ++pName, ++pIat)
            {
                char szOrd[8] = {};
                const char *psz;
                if (IMAGE_SNAP_BY_ORDINAL64(*pName))
                {
                    UINT o = (UINT)IMAGE_ORDINAL64(*pName);
                    szOrd[0] = '#';
                    szOrd[1] = (char)('0' + o / 1000);
                    szOrd[2] = (char)('0' + o / 100 % 10);
                    szOrd[3] = (char)('0' + o / 10 % 10);
                    szOrd[4] = (char)('0' + o % 10);
                    psz = szOrd;
                }
                else
                    psz = (const char *)((IMAGE_IMPORT_BY_NAME *)(pBase + (DWORD)*pName))->Name;
                for (int i = 0; i < c_cTapeImports; ++i)
                {
                    if (lstrcmpiA(g_rgTapeImports[i].pszDll, pszDll) != 0 || lstrcmpA(g_rgTapeImports[i].pszName, psz) != 0)
                        continue;
                    s_rgImportTargets[i] = (Fn10)*pIat;
                    DWORD dwOld;
                    VirtualProtect(pIat, 8, PAGE_READWRITE, &dwOld);
                    *pIat = i == c_iTapeFeedbackReader ? (ULONGLONG)&ImpFeedbackReader : (ULONGLONG)s_rgImpThunks[i];
                    VirtualProtect(pIat, 8, dwOld, &dwOld);
                    break;
                }
            }
        }
    }

    void AppendDec(char *&p, DWORD v)
    {
        char t[12];
        int n = 0;
        do
        {
            t[n++] = (char)('0' + v % 10);
            v /= 10;
        } while (v);
        while (n)
            *p++ = t[--n];
    }

    void Start()
    {
        InitializeCriticalSection(&s_cs);
        s_tlsInside = TlsAlloc();
        s_hOrig = LoadLibraryW(L"dwmredir_orig.dll");
        if (!s_hOrig)
            ExitProcess(0xD7A9E001);
        for (int i = 0; i < ExpCount; ++i)
            s_rgExports[i] = GetProcAddress(s_hOrig, g_rgTapeExportNames[i]);

        CreateDirectoryA("C:\\dwm_test\\tape", nullptr);
        char sz[64] = "C:\\dwm_test\\tape\\dwm-", *p = sz + 21;
        AppendDec(p, GetCurrentProcessId());
        lstrcpyA(p, ".tape");
        s_hFile = CreateFileA(sz, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
        s_pb = (BYTE *)VirtualAlloc(nullptr, c_cbBuffer, MEM_COMMIT, PAGE_READWRITE);
        s_dwLastFlush = GetTickCount();
        TapeHeader h = { c_dwTapeMagic, c_dwTapeVersion, (UINT64)s_hOrig, GetCurrentProcessId(), 0 };
        DWORD cb;
        if (s_hFile != INVALID_HANDLE_VALUE)
            WriteFile(s_hFile, &h, sizeof(h), &cb, nullptr);

        BYTE *pBase = (BYTE *)s_hOrig;
        PatchImports();
        PatchVtable((void **)(pBase + (c_eaIDwmWindowVtable - c_eaTapeBase)), 0, c_cIDwmWindowSlots);
        PatchVtable((void **)(pBase + (c_eaManagerVtable - c_eaTapeBase)), c_cIDwmWindowSlots, 2);
    }

    // ---- exports --------------------------------------------------------------------------------------------------

    U Call(int e, U a = 0, U b = 0, U c = 0, U d = 0)
    {
        return ((Fn10)s_rgExports[e])(a, b, c, d, 0, 0, 0, 0, 0, 0);
    }

    U Simple(int e, DWORD argc, U a = 0, U b = 0)
    {
        U args[2] = { a, b };
        Write(TapeExportBegin, e, argc, args, 0, 0, nullptr, 0);
        Inside(1);
        U r = Call(e, a, b);
        Inside(-1);
        Write(TapeExportEnd, e, 0, nullptr, r, 0, nullptr, 0);
        return r;
    }

    void FlushNow()
    {
        EnterCriticalSection(&s_cs);
        Flush();
        LeaveCriticalSection(&s_cs);
    }

    DWORD MessageSize(const USHORT *p)
    {
        return p[1] > c_cbTapeMaxPortMessage ? c_cbTapeMaxPortMessage : p[1];
    }
}

extern "C" U T_DwmInitializeTransport(U si, U ci)
{
    U a[2] = { si, ci };
    BlobOut b = { 0, 'i', 0x38, (void *)si };
    Write(TapeExportBegin, ExpInitializeTransport, 2, a, 0, 0, &b, 1);
    Inside(1);
    U r = Call(ExpInitializeTransport, si, ci);
    Inside(-1);
    BlobOut o = { 1, 'o', 16, (void *)ci };
    Write(TapeExportEnd, ExpInitializeTransport, 0, nullptr, r, 0, &o, 1);
    return r;
}

extern "C" U T_DwmRedirectionManagerDispatchMessage(IPortMessageRaw *pMsg, U pView)
{
    PortWrap *w = (PortWrap *)HeapAlloc(GetProcessHeap(), 0, sizeof(PortWrap));
    if (!w)
        return Call(ExpDispatchMessage, (U)pMsg, pView);
    w->vtbl = s_rgPortVtbl;
    w->inner = pMsg;
    w->cRef = 1;
    const USHORT *p = (const USHORT *)((Fn10)pMsg->vtbl[2])((U)pMsg, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    U a[2] = { (U)pMsg, pView };
    // For a kernel message there is no port context, and dwm.exe passes &pContext->view, which is 0x8: not a pointer.
    const U *v = pView >= 0x10000 ? (const U *)pView : nullptr;
    DWORD cbView = 0;
    if (v && v[2] && v[1])
        cbView = v[1] > c_cbTapeMaxView ? c_cbTapeMaxView : (DWORD)v[1];
    BlobOut b[3] = { { c_iBlobMessage, 'i', MessageSize(p), p }, { c_iBlobView, 'i', v ? 24u : 0u, v }, { c_iBlobViewData, 'i', cbView, v ? (void *)v[2] : nullptr } };
    Write(TapeExportBegin, ExpDispatchMessage, 2, a, 0, 0, b, 3);
    Inside(1);
    U r = Call(ExpDispatchMessage, (U)w, pView);
    Inside(-1);
    BlobOut o[2] = { { c_iBlobMessage, 'o', MessageSize(p), p }, { c_iBlobViewData, 'o', cbView, v ? (void *)v[2] : nullptr } };
    Write(TapeExportEnd, ExpDispatchMessage, 0, nullptr, r, 0, o, 2);
    if (InterlockedDecrement(&w->cRef) == 0)
        HeapFree(GetProcessHeap(), 0, w);
    return r;
}

extern "C" U T_DwmRedirectionManagerEnableMMCSS(U f) { return Simple(ExpEnableMMCSS, 1, f); }

extern "C" U T_DwmRedirectionManagerFailMessage(IPortMessageRaw *pMsg, U hr)
{
    const USHORT *p = (const USHORT *)((Fn10)pMsg->vtbl[2])((U)pMsg, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    U a[2] = { (U)pMsg, hr };
    BlobOut b = { c_iBlobMessage, 'i', MessageSize(p), p };
    Write(TapeExportBegin, ExpFailMessage, 2, a, 0, 0, &b, 1);
    U r = Call(ExpFailMessage, (U)pMsg, hr);
    BlobOut o = { c_iBlobMessage, 'o', MessageSize(p), p };
    Write(TapeExportEnd, ExpFailMessage, 0, nullptr, r, 0, &o, 1);
    return r;
}

extern "C" U T_DwmRedirectionManagerInitialize(U ci, U client, U cb, U ppMgr)
{
    U a[4] = { ci, client, cb, ppMgr };
    BlobOut b = { 0, 'i', 16, (void *)ci };
    Write(TapeExportBegin, ExpInitialize, 4, a, 0, 0, &b, 1);
    U wrapped = client;
    if (client)
    {
        s_client.vtbl = s_rgClientVtbl;
        s_client.inner = (U *)client;
        wrapped = (U)&s_client;
    }
    s_pfnBackChannel = (U (*)(const void *))cb;
    Inside(1);
    U r = Call(ExpInitialize, ci, wrapped, cb ? (U)&BackChannelWrap : 0, ppMgr);
    Inside(-1);
    Write(TapeExportEnd, ExpInitialize, 0, nullptr, r, 0, nullptr, 0);
    return r;
}

extern "C" U T_DwmRedirectionManagerLockMemoryAllocations(U f) { return Simple(ExpLockMemoryAllocations, 1, f); }
extern "C" U T_DwmRedirectionManagerPlayingVideo(U f) { return Simple(ExpPlayingVideo, 1, f); }
extern "C" U T_DwmRedirectionManagerSetClientChannel(U c) { return Simple(ExpSetClientChannel, 1, c); }
extern "C" U T_DwmRedirectionManagerSetClientRenderTarget(U c, U h) { return Simple(ExpSetClientRenderTarget, 2, c, h); }

extern "C" U T_DwmRedirectionManagerShouldRemainOnHibernate(U pf)
{
    U a[1] = { pf };
    Write(TapeExportBegin, ExpShouldRemainOnHibernate, 1, a, 0, 0, nullptr, 0);
    Inside(1);
    U r = Call(ExpShouldRemainOnHibernate, pf);
    Inside(-1);
    BlobOut o = { 0, 'o', 1, (void *)pf };
    Write(TapeExportEnd, ExpShouldRemainOnHibernate, 0, nullptr, r, 0, &o, 1);
    return r;
}

extern "C" U T_DwmRedirectionManagerShutdown()
{
    U r = Simple(ExpShutdown, 0);
    FlushNow();
    return r;
}

extern "C" U T_DwmRedirectionManagerWaitForMultipleObjects(U n, U ph, U pi)
{
    U a[3] = { n, ph, pi };
    BlobOut b = { 1, 'i', (DWORD)n * 8, (void *)ph };
    Write(TapeExportBegin, ExpWaitForMultipleObjects, 3, a, 0, 0, &b, 1);
    Inside(1);
    U r = Call(ExpWaitForMultipleObjects, n, ph, pi);
    Inside(-1);
    BlobOut o = { 2, 'o', 4, (void *)pi };
    Write(TapeExportEnd, ExpWaitForMultipleObjects, 0, nullptr, r, 0, &o, 1);
    return r;
}

extern "C" U T_DwmShutdownTransport(U ci)
{
    U r = Simple(ExpShutdownTransport, 1, ci);
    FlushNow();
    return r;
}

extern "C" U T_DwmVersionCheck(U v) { return Simple(ExpVersionCheck, 1, v); }

extern "C" BOOL WINAPI TapeEntry(HINSTANCE, DWORD dwReason, void *)
{
    if (dwReason == DLL_PROCESS_ATTACH)
        Start();
    return TRUE;
}
