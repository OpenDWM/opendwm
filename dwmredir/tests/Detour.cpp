#include "Detour.h"

#include <string.h>

namespace
{
    void WriteCode(BYTE *p, const BYTE *pb)
    {
        DWORD dwOld;
        VirtualProtect(p, Detour::c_cb, PAGE_EXECUTE_READWRITE, &dwOld);
        memcpy(p, pb, Detour::c_cb);
        VirtualProtect(p, Detour::c_cb, dwOld, &dwOld);
        FlushInstructionCache(GetCurrentProcess(), p, Detour::c_cb);
    }
}

void Detour::Set(void *pTarget, void *pfn, BYTE *pbSaved)
{
    BYTE *p = static_cast<BYTE *>(pTarget);
    memcpy(pbSaved, p, c_cb);
    BYTE rgb[c_cb] = {0x48, 0xB8};                      // mov rax, imm64
    memcpy(rgb + 2, &pfn, 8);
    rgb[10] = 0xFF;                                     // jmp rax
    rgb[11] = 0xE0;
    WriteCode(p, rgb);
}

void Detour::Remove(void *pTarget, const BYTE *pbSaved)
{
    WriteCode(static_cast<BYTE *>(pTarget), pbSaved);
}
