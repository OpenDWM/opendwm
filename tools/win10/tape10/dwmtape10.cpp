// dwmtape10.dll (docs/win10-plan.md, Phase 3; docs/dcomp-plan.md, D0): records the genuine 10240 DWM's port traffic
// and its DirectComposition frames.
//
// Loaded into the genuine dwm.exe by dwmlaunch.exe (an early APC, after the static imports are loaded and before the
// entry point). It swaps entries of import address tables for wrappers that write each call to
// C:\opendwm\tapes\dwm10-<pid>.tape (format: tape10.h) and then call the real function. No code is patched.
//   - The port: on 10240, dwmredir.dll owns the DWM's one port: CSessionPort::InitializePort creates
//     [\Sessions\<n>]\Windows\DwmApiPort, CPortBase::PortThreadInternal receives on it with NtReplyWaitReceivePort and
//     CSessionPort::ReplyToSyncMsg replies with NtReplyPort (10240 dwmredir 0x18000CF20, 0x180002CE0): dwmredir's two
//     ntdll imports.
//   - DirectComposition: dwmcore's dcomp.dll imports by ordinal (the token section 510; the connection, DWM channels and
//     frame calls 1000-1013) and dwmredir's 1014 (ReferenceSharedResourceOnDwmChannel, CreateDCompositionHwndTarget's
//     reference to an application's hwnd-target visual). A frame's batch list is written with every batch's commands.
//
// No CRT: KERNEL32 only. A failure to wrap is written as a note and leaves the DWM untouched.

#include "tape10.h"

extern "C" void *__cdecl memcpy(void *d, const void *s, size_t n);
extern "C" void *__cdecl memset(void *d, int v, size_t n);
#pragma function(memcpy, memset)
extern "C" void *__cdecl memcpy(void *d, const void *s, size_t n) { BYTE *a = (BYTE *)d; const BYTE *b = (const BYTE *)s; while (n--) *a++ = *b++; return d; }
extern "C" void *__cdecl memset(void *d, int v, size_t n) { BYTE *a = (BYTE *)d; while (n--) *a++ = (BYTE)v; return d; }

typedef LONG NTSTATUS;
typedef NTSTATUS (NTAPI *PFN_NtReplyWaitReceivePort)(HANDLE, PVOID *, PVOID, PVOID);
typedef NTSTATUS (NTAPI *PFN_NtReplyPort)(HANDLE, PVOID);
typedef NTSTATUS (NTAPI *PFN_DComp)(UINT64, UINT64, UINT64, UINT64, UINT64);

namespace
{
    const DWORD c_cbMaxMessage = 0x200;     // the port's maximum message (NtCreateWaitablePort(..., 0x200, ...))
    const UINT64 c_cbMaxTape = 1ull << 30;
    const DWORD c_cbMaxData = 64u << 20;    // a batch or block larger than this is cut (sanity)
    const DWORD c_cMaxBlocks = 100000;      // per header, and headers per frame list
    DWORD s_cbSurfaceUpdate = 264;          // 10240: 264, 19041: 200
    DWORD s_cbFrameInfo = 40;               // 10240: 40, 19041: 48
    bool s_fWalkDwmBatch = true;            // 10240's type 8 carries a LIST_ENTRY at +24; 19041's does not

    CRITICAL_SECTION s_cs;
    HANDLE s_hFile = INVALID_HANDLE_VALUE;
    UINT32 s_seq;
    UINT64 s_cbWritten;
    PFN_NtReplyWaitReceivePort s_pfnReceive;
    PFN_NtReplyPort s_pfnReply;
    const BYTE *s_pbSection;                // our view of the token section (510): the frame's surface updates
    SIZE_T s_cbSection;

    // -----------------------------------------------------------------------------------------------------------------
    // Writing. A record is Begin, Put..., End, under s_cs; End flushes, so a killed dwm.exe loses nothing written.

    BYTE s_rgbBuffer[1 << 16];
    DWORD s_cbBuffer;
    bool s_fRecord;                         // the record being written fits under the tape's cap
    DWORD s_cbPad;

    void Flush()
    {
        DWORD cbDone;
        if (s_cbBuffer)
            WriteFile(s_hFile, s_rgbBuffer, s_cbBuffer, &cbDone, nullptr);
        s_cbBuffer = 0;
    }

    void Put(const void *pv, DWORD cb)
    {
        if (!s_fRecord || !cb)
            return;
        if (s_cbBuffer + cb > sizeof(s_rgbBuffer))
            Flush();
        if (cb > sizeof(s_rgbBuffer))
        {
            DWORD cbDone;
            WriteFile(s_hFile, pv, cb, &cbDone, nullptr);
            return;
        }
        memcpy(s_rgbBuffer + s_cbBuffer, pv, cb);
        s_cbBuffer += cb;
    }

    // cbData: the payload's size (all the Put calls of the record); cbMessage: the field of the same name.
    void Begin(UINT16 type, NTSTATUS status, UINT64 portContext, DWORD cbData, UINT16 cbMessage)
    {
        EnterCriticalSection(&s_cs);
        DWORD cbRecord = (sizeof(Tape10Record) + cbData + 7) & ~7u;
        s_fRecord = s_hFile != INVALID_HANDLE_VALUE && s_cbWritten + cbRecord <= c_cbMaxTape;
        if (!s_fRecord)
            return;
        Tape10Record r = {};
        r.cbRecord = cbRecord;
        r.type = type;
        r.cbMessage = cbMessage;
        r.tid = GetCurrentThreadId();
        r.status = status;
        r.portContext = portContext;
        LARGE_INTEGER qpc;
        QueryPerformanceCounter(&qpc);
        r.qpc = qpc.QuadPart;
        r.seq = s_seq++;
        s_cbWritten += cbRecord;
        s_cbPad = cbRecord - sizeof(Tape10Record) - cbData;
        Put(&r, sizeof(r));
    }

    void End()
    {
        static const BYTE s_rgbZero[8] = {};
        Put(s_rgbZero, s_cbPad);
        if (s_fRecord)
            Flush();
        LeaveCriticalSection(&s_cs);
    }

    void Write(UINT16 type, NTSTATUS status, UINT64 portContext, const void *pv, DWORD cb)
    {
        if (cb > c_cbMaxMessage)
            cb = c_cbMaxMessage;
        Begin(type, status, portContext, pv ? cb : 0, (UINT16)(pv ? cb : 0));
        if (pv)
            Put(pv, cb);
        End();
    }

    void Note(const char *psz)
    {
        DWORD cb = 0;
        while (psz[cb])
            ++cb;
        Write(Tape10Note, 0, 0, psz, cb);
    }

    // -----------------------------------------------------------------------------------------------------------------
    // The port

    WORD MessageLength(const void *pMsg)
    {
        // PORT_MESSAGE.u1.s1.TotalLength at +2
        WORD cb = ((const WORD *)pMsg)[1];
        return cb > c_cbMaxMessage ? (WORD)c_cbMaxMessage : cb;
    }

    NTSTATUS NTAPI WrapReceive(HANDLE hPort, PVOID *ppContext, PVOID pReply, PVOID pReceive)
    {
        if (pReply)
            Write(Tape10Reply, 0, 0, pReply, MessageLength(pReply));
        NTSTATUS status = s_pfnReceive(hPort, ppContext, pReply, pReceive);
        if (status >= 0 && pReceive)
            Write(Tape10Receive, status, ppContext ? (UINT64)*ppContext : 0, pReceive, MessageLength(pReceive));
        else
            Write(Tape10ReceiveFail, status, 0, nullptr, 0);
        return status;
    }

    NTSTATUS NTAPI WrapReply(HANDLE hPort, PVOID pReply)
    {
        // The message is logged before the call: the reply buffer is the request's, and it is reused right after.
        BYTE rgb[c_cbMaxMessage];
        WORD cb = pReply ? MessageLength(pReply) : 0;
        if (cb)
            memcpy(rgb, pReply, cb);
        NTSTATUS status = s_pfnReply(hPort, pReply);
        Write(Tape10Reply, status, 0, rgb, cb);
        return status;
    }

    // -----------------------------------------------------------------------------------------------------------------
    // DirectComposition

    // A CDataStreamBlock of a DWM batch (10240 dwmcore CComposition::ProcessPartitionCommand, type 8): vtable slot 1
    // GetWrittenSize (a pointer to the size), slot 2 GetData; the blocks are linked through a LIST_ENTRY at +8.
    typedef UINT *(*PFN_GetWrittenSize)(const void *);
    typedef const void *(*PFN_GetData)(const void *);

    DWORD BlockSize(const BYTE *pBlock, const void **ppData)
    {
        void *const *vtbl = *(void *const *const *)pBlock;
        DWORD cb = *((PFN_GetWrittenSize)vtbl[1])(pBlock);
        *ppData = ((PFN_GetData)vtbl[2])(pBlock);
        return cb > c_cbMaxData ? c_cbMaxData : cb;
    }

    // Calls fn(data, cb) for each block of a header's commands; returns their count.
    template <typename F>
    DWORD ForEachBlock(const BYTE *pHeader, F fn)
    {
        DWORD type = *(const UINT32 *)pHeader;
        const BYTE *pData = *(const BYTE *const *)(pHeader + 24);
        if (type == 7)
        {
            DWORD cb = *(const UINT32 *)(pHeader + 32);
            if (!pData)
                return 0;
            fn(pData, cb > c_cbMaxData ? c_cbMaxData : cb);
            return 1;
        }
        if (type != 8 || !pData || !s_fWalkDwmBatch)
            return 0;
        // The batch: a LIST_ENTRY of blocks at +0 and a block not yet on the list at +16, which the DWM appends
        // before it processes the batch.
        DWORD c = 0;
        const LIST_ENTRY *pHead = (const LIST_ENTRY *)pData;
        for (const LIST_ENTRY *pe = pHead->Flink; pe && pe != pHead && c < c_cMaxBlocks; pe = pe->Flink, ++c)
        {
            const void *pv;
            DWORD cb = BlockSize((const BYTE *)pe - 8, &pv);
            fn(pv, cb);
        }
        const BYTE *pPending = *(const BYTE *const *)(pData + 16);
        if (pPending)
        {
            const void *pv;
            DWORD cb = BlockSize(pPending, &pv);
            fn(pv, cb);
            ++c;
        }
        return c;
    }

    void WriteHeader(UINT64 frameId, const BYTE *pHeader)
    {
        DWORD cbData = sizeof(Tape10DCompBatch);
        DWORD cBlocks = ForEachBlock(pHeader, [&](const void *, DWORD cb) { cbData += 4 + ((cb + 3) & ~3u); });
        Tape10DCompBatch b = {};
        b.frameId = frameId;
        memcpy(b.header, pHeader, sizeof(b.header));
        b.cBlocks = cBlocks;
        Begin(Tape10DCompHeader, 0, 0, cbData, 0);
        Put(&b, sizeof(b));
        ForEachBlock(pHeader, [&](const void *pv, DWORD cb) {
            static const BYTE s_rgbZero[4] = {};
            Put(&cb, 4);
            Put(pv, cb);
            Put(s_rgbZero, ((cb + 3) & ~3u) - cb);
        });
        End();
    }

    template <typename T>
    UINT64 Read(UINT64 p)
    {
        return p ? (UINT64) * (const T *)p : 0;
    }

    NTSTATUS Call(UINT32 ord, PFN_DComp pfn, UINT64 a, UINT64 b, UINT64 c, UINT64 d, UINT64 e)
    {
        Tape10DCompCall call = {};
        call.ordinal = ord;
        call.args[0] = a, call.args[1] = b, call.args[2] = c, call.args[3] = d, call.args[4] = e;
        BYTE rgbIn[48];
        const void *pBlob = rgbIn;
        if (ord == 1007 && b)
        {
            call.cbBlob = s_cbFrameInfo; // COMPOSITION_FRAME_INFO (40 on 10240, 48 on 19041)
            memcpy(rgbIn, (const void *)b, call.cbBlob);
        }
        if (ord == 1012 && c)
        {
            call.cbBlob = 32;           // the present statistics
            memcpy(rgbIn, (const void *)c, call.cbBlob);
        }

        NTSTATUS status = pfn(a, b, c, d, e);

        switch (ord)
        {
        case 510:
            call.outs[0] = Read<UINT64>(a), call.outs[1] = Read<UINT64>(b);
            call.outs[2] = Read<UINT64>(c), call.outs[3] = Read<UINT64>(d);
            if (status >= 0 && !s_pbSection && call.outs[0])
            {
                s_pbSection = (const BYTE *)MapViewOfFile((HANDLE)call.outs[0], FILE_MAP_READ, 0, 0, call.outs[1]);
                s_cbSection = s_pbSection ? (SIZE_T)call.outs[1] : 0;
            }
            break;
        case 1000: call.outs[0] = Read<UINT64>(b); break;
        case 1001: call.outs[0] = Read<UINT64>(b), call.outs[1] = Read<UINT64>(c); break;
        case 1003: call.outs[0] = Read<UINT32>(a); break;
        case 1007: call.outs[0] = Read<UINT64>(c); break;
        case 1008:
        case 1009:
            call.outs[0] = Read<UINT64>(a), call.outs[1] = Read<UINT32>(b), call.outs[2] = Read<UINT32>(c);
            if (ord == 1008 && status >= 0 && s_pbSection)
            {
                UINT64 cb = call.outs[1] * s_cbSurfaceUpdate;
                call.cbBlob = (UINT32)(cb > s_cbSection ? s_cbSection : cb);
                pBlob = s_pbSection;
            }
            break;
        case 1011:
        case 1012:
        case 1013: call.outs[0] = Read<UINT64>(b); break;
        case 1014: call.outs[0] = Read<UINT32>(d), call.outs[1] = Read<UINT32>(e); break;
        }

        // The batch list's headers follow their call's record: the lock (recursive) is held across all of them.
        EnterCriticalSection(&s_cs);
        Begin(Tape10DComp, status, 0, sizeof(call) + call.cbBlob, 0);
        Put(&call, sizeof(call));
        Put(pBlob, call.cbBlob);
        End();
        if (ord == 1001 && status >= 0)
        {
            const BYTE *ph = (const BYTE *)call.outs[1];
            for (DWORD i = 0; ph && i < c_cMaxBlocks; ++i, ph = *(const BYTE *const *)(ph + 8))
                WriteHeader(call.outs[0], ph);
        }
        LeaveCriticalSection(&s_cs);
        return status;
    }

    template <UINT32 ord>
    PFN_DComp s_pfnDComp;

    template <UINT32 ord>
    NTSTATUS NTAPI WrapDComp(UINT64 a, UINT64 b, UINT64 c, UINT64 d, UINT64 e)
    {
        return Call(ord, s_pfnDComp<ord>, a, b, c, d, e);
    }

    // -----------------------------------------------------------------------------------------------------------------
    // Import tables

    bool EqualI(const char *a, const char *b)
    {
        for (;; ++a, ++b)
        {
            char x = *a, y = *b;
            if (x >= 'A' && x <= 'Z') x += 32;
            if (y >= 'A' && y <= 'Z') y += 32;
            if (x != y)
                return false;
            if (!x)
                return true;
        }
    }

    // Swaps one import of hModule from pszDll, by name (pszName) or by ordinal. Returns the old target, or null.
    void *SwapImport(HMODULE hModule, const char *pszDll, const char *pszName, WORD ordinal, void *pvNew)
    {
        BYTE *pb = (BYTE *)hModule;
        IMAGE_NT_HEADERS64 *pnt = (IMAGE_NT_HEADERS64 *)(pb + ((IMAGE_DOS_HEADER *)pb)->e_lfanew);
        IMAGE_DATA_DIRECTORY dir = pnt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!dir.VirtualAddress)
            return nullptr;
        for (IMAGE_IMPORT_DESCRIPTOR *pd = (IMAGE_IMPORT_DESCRIPTOR *)(pb + dir.VirtualAddress); pd->Name; ++pd)
        {
            if (!EqualI((const char *)(pb + pd->Name), pszDll) || !pd->OriginalFirstThunk)
                continue;
            IMAGE_THUNK_DATA64 *pName = (IMAGE_THUNK_DATA64 *)(pb + pd->OriginalFirstThunk);
            IMAGE_THUNK_DATA64 *pIat = (IMAGE_THUNK_DATA64 *)(pb + pd->FirstThunk);
            for (; pName->u1.AddressOfData; ++pName, ++pIat)
            {
                if (IMAGE_SNAP_BY_ORDINAL64(pName->u1.Ordinal))
                {
                    if (pszName || IMAGE_ORDINAL64(pName->u1.Ordinal) != ordinal)
                        continue;
                }
                else if (!pszName || !EqualI((const char *)((IMAGE_IMPORT_BY_NAME *)(pb + pName->u1.AddressOfData))->Name,
                                             pszName))
                    continue;
                DWORD dwOld;
                if (!VirtualProtect(&pIat->u1.Function, 8, PAGE_READWRITE, &dwOld))
                    return nullptr;
                void *pvOld = (void *)InterlockedExchange64((LONG64 *)&pIat->u1.Function, (LONG64)pvNew);
                VirtualProtect(&pIat->u1.Function, 8, dwOld, &dwOld);
                return pvOld;
            }
        }
        return nullptr;
    }

    // Sets the real target before the swap: a DWM thread may call the wrapper at once.
    template <UINT32 ord>
    void WrapOrdinal(HMODULE hModule, HMODULE hDComp)
    {
        char sz[64] = "dcomp #0000 not imported";
        sz[7] = (char)('0' + ord / 1000), sz[8] = (char)('0' + ord / 100 % 10);
        sz[9] = (char)('0' + ord / 10 % 10), sz[10] = (char)('0' + ord % 10);
        s_pfnDComp<ord> = (PFN_DComp)GetProcAddress(hDComp, MAKEINTRESOURCEA(ord));
        if (s_pfnDComp<ord> && SwapImport(hModule, "dcomp.dll", nullptr, (WORD)ord, (void *)WrapDComp<ord>))
            memcpy(sz + 12, "wrapped\0", 8);
        Note(sz);
    }

    template <UINT32 ord>
    void WrapWin32uName(HMODULE hModule, HMODULE hWin32u, const char *pszName)
    {
        s_pfnDComp<ord> = (PFN_DComp)GetProcAddress(hWin32u, pszName);
        if (s_pfnDComp<ord> && SwapImport(hModule, "win32u.dll", pszName, 0, (void *)WrapDComp<ord>))
            Note(pszName);
        else
            Note("win32u import not wrapped");
    }

    void OpenTape()
    {
        wchar_t wsz[MAX_PATH];
        DWORD pid = GetCurrentProcessId();
        // C:\opendwm\tapes\dwm10-<pid>.tape
        const wchar_t *pszDir = L"C:\\opendwm\\tapes\\dwm10-";
        int i = 0;
        for (; pszDir[i]; ++i)
            wsz[i] = pszDir[i];
        wchar_t rgDigits[12];
        int c = 0;
        do { rgDigits[c++] = (wchar_t)(L'0' + pid % 10); pid /= 10; } while (pid);
        while (c)
            wsz[i++] = rgDigits[--c];
        const wchar_t *pszExt = L".tape";
        for (int j = 0; pszExt[j]; ++j)
            wsz[i++] = pszExt[j];
        wsz[i] = 0;
        s_hFile = CreateFileW(wsz, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
        if (s_hFile == INVALID_HANDLE_VALUE)
            return;
        Tape10Header h = {};
        h.magic = TAPE10_MAGIC;
        h.version = TAPE10_VERSION;
        h.osBuild = *(volatile UINT32 *)0x7FFE0260 & 0xFFFF;    // KUSER_SHARED_DATA.NtBuildNumber
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        h.qpcFrequency = f.QuadPart;
        h.pid = GetCurrentProcessId();
        DWORD dwSession = 0;
        ProcessIdToSessionId(h.pid, &dwSession);
        h.sessionId = dwSession;
        FILETIME ft;
        GetSystemTimeAsFileTime(&ft);
        h.startFileTime = ((UINT64)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
        DWORD cb;
        WriteFile(s_hFile, &h, sizeof(h), &cb, nullptr);
        s_cbWritten = sizeof(h);
    }

    void Attach()
    {
        InitializeCriticalSection(&s_cs);
        OpenTape();
        HMODULE hRedir = GetModuleHandleW(L"dwmredir.dll");
        HMODULE hCore = GetModuleHandleW(L"dwmcore.dll");
        HMODULE hDComp = GetModuleHandleW(L"dcomp.dll");
        if (!hRedir)
        {
            Note("dwmredir.dll is not loaded: nothing wrapped");
            return;
        }
        HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
        s_pfnReceive = (PFN_NtReplyWaitReceivePort)GetProcAddress(hNtdll, "NtReplyWaitReceivePort");
        s_pfnReply = (PFN_NtReplyPort)GetProcAddress(hNtdll, "NtReplyPort");
        if (!s_pfnReceive || !s_pfnReply)
        {
            Note("ntdll exports missing: port not wrapped");
        }
        else
        {
            Note(SwapImport(hRedir, "ntdll.dll", "NtReplyWaitReceivePort", 0, (void *)WrapReceive)
                     ? "wrapped NtReplyWaitReceivePort" : "NtReplyWaitReceivePort not imported");
            Note(SwapImport(hRedir, "ntdll.dll", "NtReplyPort", 0, (void *)WrapReply) ? "wrapped NtReplyPort"
                                                                                      : "NtReplyPort not imported");
        }
        const UINT32 build = *(volatile UINT32 *)0x7FFE0260 & 0xFFFF;
        if (build == 10240)
        {
            if (!hCore || !hDComp)
            {
                Note("dwmcore.dll or dcomp.dll is not loaded: DirectComposition not wrapped");
                return;
            }
            WrapOrdinal<510>(hCore, hDComp);
            WrapOrdinal<1000>(hCore, hDComp);
            WrapOrdinal<1001>(hCore, hDComp);
            WrapOrdinal<1002>(hCore, hDComp);
            WrapOrdinal<1003>(hCore, hDComp);
            WrapOrdinal<1004>(hCore, hDComp);
            WrapOrdinal<1006>(hCore, hDComp);
            WrapOrdinal<1007>(hCore, hDComp);
            WrapOrdinal<1008>(hCore, hDComp);
            WrapOrdinal<1009>(hCore, hDComp);
            WrapOrdinal<1011>(hCore, hDComp);
            WrapOrdinal<1012>(hCore, hDComp);
            WrapOrdinal<1013>(hCore, hDComp);
            WrapOrdinal<1014>(hRedir, hDComp);
            return;
        }
        if (build >= 19041 && build <= 19045)
        {
            HMODULE hWin32u = GetModuleHandleW(L"win32u.dll");
            if (!hCore || !hWin32u)
            {
                Note("dwmcore.dll or win32u.dll is not loaded: DirectComposition not wrapped");
                return;
            }
            s_cbSurfaceUpdate = 200;
            s_cbFrameInfo = 48;
            s_fWalkDwmBatch = false;
            WrapWin32uName<510>(hCore, hWin32u, "NtTokenManagerOpenSectionAndEvents");
            WrapWin32uName<1000>(hCore, hWin32u, "NtDCompositionCreateConnection");
            WrapWin32uName<1001>(hCore, hWin32u, "NtDCompositionGetConnectionBatch");
            WrapWin32uName<1002>(hCore, hWin32u, "NtDCompositionDestroyConnection");
            WrapWin32uName<1003>(hCore, hWin32u, "NtDCompositionCreateDwmChannel");
            WrapWin32uName<1004>(hCore, hWin32u, "NtDCompositionDestroyChannel");
            WrapWin32uName<1006>(hCore, hWin32u, "NtDCompositionSubmitDWMBatch");
            WrapWin32uName<1007>(hCore, hWin32u, "NtDCompositionBeginFrame");
            WrapWin32uName<1008>(hCore, hWin32u, "NtDCompositionGetFrameSurfaceUpdates");
            WrapWin32uName<1009>(hCore, hWin32u, "NtDCompositionGetFrameLegacyTokens");
            WrapWin32uName<1011>(hCore, hWin32u, "NtDCompositionConfirmFrame");
            WrapWin32uName<1012>(hCore, hWin32u, "NtDCompositionRetireFrame");
            WrapWin32uName<1013>(hCore, hWin32u, "NtDCompositionDiscardFrame");
            WrapWin32uName<1014>(hCore, hWin32u, "NtDCompositionReferenceSharedResourceOnDwmChannel");
            return;
        }
        Note("unsupported build: DirectComposition not wrapped");
    }
}

extern "C" BOOL WINAPI Tape10Entry(HINSTANCE hInstance, DWORD dwReason, LPVOID)
{
    if (dwReason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hInstance);
        Attach();
    }
    // Never unloaded: the wrappers stay in the import tables for the life of the process.
    return TRUE;
}
