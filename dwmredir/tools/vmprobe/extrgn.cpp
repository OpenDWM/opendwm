// Layer 9: does ExtCreateRegion fault in user mode when its size runs past readable memory? dwmredir.md section 11, item 8. Prints the
// result. Build: cl /O2 /MT extrgn.cpp gdi32.lib user32.lib, and run it on the host and in the guest.
#include <windows.h>
#include <stdio.h>

int main()
{
    BYTE *p = static_cast<BYTE *>(VirtualAlloc(nullptr, 0x2000, MEM_RESERVE, PAGE_NOACCESS));
    VirtualAlloc(p, 0x1000, MEM_COMMIT, PAGE_READWRITE);
    // A region whose header and two rectangles fit in the page, and whose count says 1000.
    RGNDATA *pData = reinterpret_cast<RGNDATA *>(p + 0x1000 - sizeof(RGNDATAHEADER) - 2 * sizeof(RECT));
    pData->rdh.dwSize = sizeof(RGNDATAHEADER);
    pData->rdh.iType = RDH_RECTANGLES;
    pData->rdh.nCount = 1000;
    pData->rdh.nRgnSize = 0;
    SetRect(&pData->rdh.rcBound, 0, 0, 100, 100);
    RECT *prc = reinterpret_cast<RECT *>(pData->Buffer);
    SetRect(&prc[0], 0, 0, 10, 10);
    SetRect(&prc[1], 20, 20, 30, 30);
    __try
    {
        SetLastError(0);
        HRGN h = ExtCreateRegion(nullptr, sizeof(RECT) * (1000 + 2), pData);
        printf("ExtCreateRegion past the page: %p, last error %lu\n", h, GetLastError());
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        printf("ExtCreateRegion faulted in user mode: 0x%08lX\n", GetExceptionCode());
    }
    return 0;
}
