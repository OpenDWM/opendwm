// Leak tracer for the real DWM on the Windows 7 VM. heapinject loads this DLL into a running dwm.exe. From then on every heap block and
// committed VirtualAlloc region is recorded with its call stack, by patching the import tables of the loaded modules, so anything live before
// the injection (the warm-up) is left out and the same tool works on the original dwmcore.dll and on ours.
//
// Every 120 s it writes C:\dwmcore_test\leak\hw_<n>.txt: process counters, the module list, and each stack with its live bytes, live blocks and
// allocation count. tools/vmprobe/heapdiff.py compares two dumps. Restart the DWM to remove it.

#include <windows.h>
#include <psapi.h>
#include <stdio.h>

#pragma comment(lib, "psapi.lib")

typedef PVOID(NTAPI *RtlAllocateHeapFn)(PVOID, ULONG, SIZE_T);
typedef BOOLEAN(NTAPI *RtlFreeHeapFn)(PVOID, ULONG, PVOID);
typedef PVOID(NTAPI *RtlReAllocateHeapFn)(PVOID, ULONG, PVOID, SIZE_T);
typedef LPVOID(WINAPI *VirtualAllocFn)(LPVOID, SIZE_T, DWORD, DWORD);
typedef BOOL(WINAPI *VirtualFreeFn)(LPVOID, SIZE_T, DWORD);

static RtlAllocateHeapFn g_realAlloc;
static RtlFreeHeapFn g_realFree;
static RtlReAllocateHeapFn g_realReAlloc;
static VirtualAllocFn g_realVirtualAlloc;
static VirtualFreeFn g_realVirtualFree;

static const int c_cFrames = 14;

struct Stack
{
    Stack *pNext;
    ULONG hash;
    USHORT cFrames;
    USHORT kind; // 0 heap, 1 virtual
    __int64 liveBytes;
    __int64 liveCount;
    __int64 totalCount;
    PVOID rgFrames[c_cFrames];
};

struct Block
{
    Block *pNext;
    void *p;
    SIZE_T cb;
    Stack *pStack;
};

static const ULONG c_cStackBuckets = 1 << 16;
static const ULONG c_cBlockBuckets = 1 << 20;

static SRWLOCK g_lock = SRWLOCK_INIT;
static Stack **g_rgStacks;
static Block **g_rgBlocks;
static Block *g_pFreeBlocks;
static BYTE *g_pArena;
static SIZE_T g_cbArena;
static __int64 g_cUntrackedFrees;
static const SIZE_T g_cbWatched = 336;   // sizeof(CMilPathGeometryDuce)

static void *ArenaAlloc(SIZE_T cb)
{
    if (g_cbArena < cb)
    {
        g_cbArena = 16 * 1024 * 1024;
        g_pArena = (BYTE *)g_realVirtualAlloc(nullptr, g_cbArena, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    }
    void *p = g_pArena;
    g_pArena += cb;
    g_cbArena -= cb;
    return p;
}

static ULONG HashPointer(void *p)
{
    ULONG_PTR v = (ULONG_PTR)p;
    return (ULONG)(((v >> 4) * 0x9E3779B97F4A7C15ull) >> 44) & (c_cBlockBuckets - 1);
}

// The lock is held. The stack is captured before taking it.
static void Record(void *p, SIZE_T cb, PVOID *rgFrames, USHORT cFrames, ULONG hash, USHORT kind)
{
    ULONG bucket = (hash ^ kind) & (c_cStackBuckets - 1);
    Stack *pStack = g_rgStacks[bucket];
    for (; pStack; pStack = pStack->pNext)
    {
        if (pStack->hash == hash && pStack->cFrames == cFrames && pStack->kind == kind &&
            RtlCompareMemory(pStack->rgFrames, rgFrames, cFrames * sizeof(PVOID)) == cFrames * sizeof(PVOID))
        {
            break;
        }
    }
    if (!pStack)
    {
        pStack = (Stack *)ArenaAlloc(sizeof(Stack));
        ZeroMemory(pStack, sizeof(Stack));
        pStack->hash = hash;
        pStack->cFrames = cFrames;
        pStack->kind = kind;
        CopyMemory(pStack->rgFrames, rgFrames, cFrames * sizeof(PVOID));
        pStack->pNext = g_rgStacks[bucket];
        g_rgStacks[bucket] = pStack;
    }
    pStack->liveBytes += cb;
    pStack->liveCount++;
    pStack->totalCount++;

    Block *pBlock = g_pFreeBlocks;
    if (pBlock)
        g_pFreeBlocks = pBlock->pNext;
    else
        pBlock = (Block *)ArenaAlloc(sizeof(Block));
    ULONG index = HashPointer(p);
    pBlock->p = p;
    pBlock->cb = cb;
    pBlock->pStack = pStack;
    pBlock->pNext = g_rgBlocks[index];
    g_rgBlocks[index] = pBlock;
}

// The lock is held.
static void Forget(void *p)
{
    ULONG index = HashPointer(p);
    for (Block **ppBlock = &g_rgBlocks[index]; *ppBlock; ppBlock = &(*ppBlock)->pNext)
    {
        Block *pBlock = *ppBlock;
        if (pBlock->p == p)
        {
            pBlock->pStack->liveBytes -= pBlock->cb;
            pBlock->pStack->liveCount--;
            *ppBlock = pBlock->pNext;
            pBlock->pNext = g_pFreeBlocks;
            g_pFreeBlocks = pBlock;
            return;
        }
    }
    g_cUntrackedFrees++;
}

static PVOID NTAPI HookAlloc(PVOID hHeap, ULONG flags, SIZE_T cb)
{
    PVOID p = g_realAlloc(hHeap, flags, cb);
    if (p)
    {
        PVOID rgFrames[c_cFrames];
        ULONG hash = 0;
        USHORT cFrames = RtlCaptureStackBackTrace(1, c_cFrames, rgFrames, &hash);
        AcquireSRWLockExclusive(&g_lock);
        Record(p, cb, rgFrames, cFrames, hash, 0);
        ReleaseSRWLockExclusive(&g_lock);
    }
    return p;
}

static BOOLEAN NTAPI HookFree(PVOID hHeap, ULONG flags, PVOID p)
{
    if (p)
    {
        // Before the real free, or another thread could get the same address and record it first.
        AcquireSRWLockExclusive(&g_lock);
        Forget(p);
        ReleaseSRWLockExclusive(&g_lock);
    }
    return g_realFree(hHeap, flags, p);
}

static PVOID NTAPI HookReAlloc(PVOID hHeap, ULONG flags, PVOID p, SIZE_T cb)
{
    PVOID rgFrames[c_cFrames];
    ULONG hash = 0;
    USHORT cFrames = RtlCaptureStackBackTrace(1, c_cFrames, rgFrames, &hash);
    AcquireSRWLockExclusive(&g_lock);
    PVOID pNew = g_realReAlloc(hHeap, flags, p, cb);
    if (pNew)
    {
        if (p)
            Forget(p);
        Record(pNew, cb, rgFrames, cFrames, hash, 0);
    }
    ReleaseSRWLockExclusive(&g_lock);
    return pNew;
}

static LPVOID WINAPI HookVirtualAlloc(LPVOID pAddress, SIZE_T cb, DWORD type, DWORD protect)
{
    LPVOID p = g_realVirtualAlloc(pAddress, cb, type, protect);
    if (p && (type & MEM_COMMIT))
    {
        PVOID rgFrames[c_cFrames];
        ULONG hash = 0;
        USHORT cFrames = RtlCaptureStackBackTrace(1, c_cFrames, rgFrames, &hash);
        AcquireSRWLockExclusive(&g_lock);
        Record(p, cb, rgFrames, cFrames, hash, 1);
        ReleaseSRWLockExclusive(&g_lock);
    }
    return p;
}

static BOOL WINAPI HookVirtualFree(LPVOID p, SIZE_T cb, DWORD type)
{
    AcquireSRWLockExclusive(&g_lock);
    Forget(p);
    ReleaseSRWLockExclusive(&g_lock);
    return g_realVirtualFree(p, cb, type);
}

static void PatchEntry(ULONG_PTR *pEntry, void *pHook)
{
    DWORD old;
    if (VirtualProtect(pEntry, sizeof(*pEntry), PAGE_READWRITE, &old))
    {
        *pEntry = (ULONG_PTR)pHook;
        VirtualProtect(pEntry, sizeof(*pEntry), old, &old);
    }
}

static void PatchModule(HMODULE hModule, void **rgReal, void **rgHooks, int cHooks)
{
    BYTE *pBase = (BYTE *)hModule;
    IMAGE_NT_HEADERS *pNt = (IMAGE_NT_HEADERS *)(pBase + ((IMAGE_DOS_HEADER *)pBase)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress)
        return;
    for (IMAGE_IMPORT_DESCRIPTOR *pImport = (IMAGE_IMPORT_DESCRIPTOR *)(pBase + dir.VirtualAddress); pImport->Name; pImport++)
    {
        for (ULONG_PTR *pEntry = (ULONG_PTR *)(pBase + pImport->FirstThunk); *pEntry; pEntry++)
        {
            for (int i = 0; i < cHooks; i++)
            {
                if (*pEntry == (ULONG_PTR)rgReal[i])
                    PatchEntry(pEntry, rgHooks[i]);
            }
        }
    }
}

static void Dump(int index)
{
    char szPath[MAX_PATH];
    sprintf_s(szPath, "C:\\dwmcore_test\\leak\\hw_%d.txt", index);
    HANDLE hFile = CreateFileA(szPath, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
        return;

    static char s_rgBuffer[1 << 16];
    int cch = 0;
    auto flush = [&]() {
        DWORD cbWritten;
        WriteFile(hFile, s_rgBuffer, cch, &cbWritten, nullptr);
        cch = 0;
    };

    PROCESS_MEMORY_COUNTERS_EX counters = {};
    GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&counters, sizeof(counters));

    // Committed memory by type, from the address space itself.
    SIZE_T cbPrivate = 0, cbMappedWritable = 0;
    MEMORY_BASIC_INFORMATION info;
    for (BYTE *p = nullptr; VirtualQuery(p, &info, sizeof(info)); p = (BYTE *)info.BaseAddress + info.RegionSize)
    {
        if (info.State == MEM_COMMIT && info.Type == MEM_PRIVATE)
            cbPrivate += info.RegionSize;
        else if (info.State == MEM_COMMIT && (info.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)))
            cbMappedWritable += info.RegionSize;
    }
    cch += sprintf_s(s_rgBuffer + cch, sizeof(s_rgBuffer) - cch, "tick %lu private %llu privateRegions %llu mappedWritable %llu handles %lu\n",
                     GetTickCount(), (unsigned __int64)counters.PrivateUsage, (unsigned __int64)cbPrivate, (unsigned __int64)cbMappedWritable,
                     [] { DWORD c = 0; GetProcessHandleCount(GetCurrentProcess(), &c); return c; }());

    HMODULE rgModules[512];
    DWORD cbNeeded = 0;
    EnumProcessModules(GetCurrentProcess(), rgModules, sizeof(rgModules), &cbNeeded);
    for (DWORD i = 0; i < cbNeeded / sizeof(HMODULE); i++)
    {
        char szName[MAX_PATH];
        MODULEINFO module = {};
        GetModuleBaseNameA(GetCurrentProcess(), rgModules[i], szName, sizeof(szName));
        GetModuleInformation(GetCurrentProcess(), rgModules[i], &module, sizeof(module));
        cch += sprintf_s(s_rgBuffer + cch, sizeof(s_rgBuffer) - cch, "module %p %lu %s\n", module.lpBaseOfDll, module.SizeOfImage, szName);
        flush();
    }

    AcquireSRWLockShared(&g_lock);
    cch += sprintf_s(s_rgBuffer + cch, sizeof(s_rgBuffer) - cch, "untrackedfrees %lld\n", g_cUntrackedFrees);
    for (ULONG i = 0; i < c_cStackBuckets; i++)
    {
        for (Stack *pStack = g_rgStacks[i]; pStack; pStack = pStack->pNext)
        {
            if (cch > (int)sizeof(s_rgBuffer) - 512)
                flush();
            cch += sprintf_s(s_rgBuffer + cch, sizeof(s_rgBuffer) - cch, "stack %u %lld %lld %lld", pStack->kind, pStack->liveBytes, pStack->liveCount,
                             pStack->totalCount);
            for (int j = 0; j < pStack->cFrames; j++)
                cch += sprintf_s(s_rgBuffer + cch, sizeof(s_rgBuffer) - cch, " %p", pStack->rgFrames[j]);
            s_rgBuffer[cch++] = '\n';
        }
    }
    // The objects of one size class, for chasing who holds a leaked object: the first bytes, and what the block at +0x10 points to.
    int cObjects = 0;
    for (ULONG i = 0; i < c_cBlockBuckets && cObjects < 300; i++)
    {
        for (Block *pBlock = g_rgBlocks[i]; pBlock && cObjects < 300; pBlock = pBlock->pNext)
        {
            if (pBlock->cb == g_cbWatched)
            {
                ULONG_PTR *pq = static_cast<ULONG_PTR *>(pBlock->p);
                ULONG_PTR dependents = pq[2];
                ULONG_PTR rgInner[3] = {};
                SIZE_T cbRead = 0;
                ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void *>(dependents & ~(ULONG_PTR)3), rgInner, sizeof(rgInner), &cbRead);
                if (cch > (int)sizeof(s_rgBuffer) - 512)
                    flush();
                cch += sprintf_s(s_rgBuffer + cch, sizeof(s_rgBuffer) - cch, "object %p vt %p ref %p dep %p flags %p inner %p %p %p\n", pq, (void *)pq[0], (void *)pq[1],
                                 (void *)dependents, (void *)pq[3], (void *)rgInner[0], (void *)rgInner[1], (void *)rgInner[2]);
                cObjects++;
            }
        }
    }
    ReleaseSRWLockShared(&g_lock);
    flush();
    CloseHandle(hFile);
}

static DWORD WINAPI DumpThread(void *)
{
    for (int i = 0;; i++)
    {
        Dump(i);
        Sleep(120 * 1000);
    }
}

static DWORD WINAPI Start(void *pSelf)
{
    HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
    HMODULE hKernel32 = GetModuleHandleW(L"kernel32.dll");
    HMODULE hKernelBase = GetModuleHandleW(L"kernelbase.dll");
    g_realAlloc = (RtlAllocateHeapFn)GetProcAddress(hNtdll, "RtlAllocateHeap");
    g_realFree = (RtlFreeHeapFn)GetProcAddress(hNtdll, "RtlFreeHeap");
    g_realReAlloc = (RtlReAllocateHeapFn)GetProcAddress(hNtdll, "RtlReAllocateHeap");
    void *pKernel32VirtualAlloc = GetProcAddress(hKernel32, "VirtualAlloc");
    void *pKernel32VirtualFree = GetProcAddress(hKernel32, "VirtualFree");
    void *pBaseVirtualAlloc = hKernelBase ? GetProcAddress(hKernelBase, "VirtualAlloc") : nullptr;
    void *pBaseVirtualFree = hKernelBase ? GetProcAddress(hKernelBase, "VirtualFree") : nullptr;
    // kernelbase's, so that going through kernel32 is not counted twice.
    g_realVirtualAlloc = (VirtualAllocFn)(pBaseVirtualAlloc ? pBaseVirtualAlloc : pKernel32VirtualAlloc);
    g_realVirtualFree = (VirtualFreeFn)(pBaseVirtualFree ? pBaseVirtualFree : pKernel32VirtualFree);

    g_rgStacks = (Stack **)g_realVirtualAlloc(nullptr, c_cStackBuckets * sizeof(Stack *), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    g_rgBlocks = (Block **)g_realVirtualAlloc(nullptr, c_cBlockBuckets * sizeof(Block *), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);

    void *rgReal[] = {g_realAlloc, g_realFree, g_realReAlloc, pKernel32VirtualAlloc, pKernel32VirtualFree, pBaseVirtualAlloc, pBaseVirtualFree};
    void *rgHooks[] = {HookAlloc, HookFree, HookReAlloc, HookVirtualAlloc, HookVirtualFree, HookVirtualAlloc, HookVirtualFree};
    int cHooks = pBaseVirtualAlloc ? 7 : 5;

    HMODULE rgModules[512];
    DWORD cbNeeded = 0;
    EnumProcessModules(GetCurrentProcess(), rgModules, sizeof(rgModules), &cbNeeded);
    for (DWORD i = 0; i < cbNeeded / sizeof(HMODULE); i++)
    {
        if (rgModules[i] != (HMODULE)pSelf && rgModules[i] != hNtdll)
            PatchModule(rgModules[i], rgReal, rgHooks, cHooks);
    }
    return DumpThread(nullptr);
}

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD reason, void *)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hInstance);
        CloseHandle(CreateThread(nullptr, 0, Start, hInstance, 0, nullptr));
    }
    return TRUE;
}
