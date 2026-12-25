// PORT10: the token adapter (Tokens10240.h, docs/win10-plan.md §6, Phase 4).
//
// Everything runs on the composition thread: KernelFrame::Begin hands the tokens in, CMilSurfaceManager's present-history
// calls take them out.

#include "platform/Tokens10240.h"

#include <string.h>
#include <winternl.h>
#include <d3dkmthk.h>

#include "platform/KernelFrame.h"
#include "platform/Log.h"
#include "platform/Platform.h"

namespace
{
const UINT c_modelGdi = 1;              // D3DKMT_PM_REDIRECTED_GDI
const UINT c_modelBlt = 3;              // D3DKMT_PM_REDIRECTED_BLT
const UINT c_modelVistaBlt = 4;         // D3DKMT_PM_REDIRECTED_VISTABLT
const UINT c_modelCaptureFence = 5;     // D3DKMT_PM_SCREENCAPTUREFENCE
const UINT c_modelGdiSysmem = 6;        // D3DKMT_PM_REDIRECTED_GDI_SYSMEM
const UINT c_cbHeader10240 = 16;        // Model, TokenSize, CompositionBindingId
const UINT c_cbHeaderWin7 = 8;          // Model, TokenSize
const UINT c_cbSysmem10240 = 40;        // win32kbase SfmTokenArray::AddNotificationToken
const UINT c_cbSysmemWin7 = 32;         // CMilSurfaceManager's c_cbNotificationToken
const UINT c_ibGdiScroll10240 = 32;     // REDIRECTED_GDI: ScrollRect (10240 only)
const UINT c_ibGdiRects10240 = 56;      // REDIRECTED_GDI: DirtyRegions.NumRects
const UINT c_ibGdiRectsWin7 = 24;
const UINT c_cMaxGdiRects = 16;         // D3DKMT_MAX_PRESENT_HISTORY_RECTS
const UINT c_ibBltRects10240 = 40;      // REDIRECTED_BLT: DirtyRegions.NumRects
const UINT c_ibBltRectsWin7 = 32;
const NTSTATUS c_statusBufferTooSmall = (NTSTATUS)0xC0000023;

// Pending tokens in Windows 7's form: GDI_SYSMEM (32 bytes each) for gdi32 #1011, and the others (REDIRECTED_GDI and
// REDIRECTED_BLT, by TokenSize) for D3DKMTGetPresentHistory. Each is a queue read from the front; written ones are
// compacted to the start.
const UINT c_cMaxSysmem = 4096;
BYTE s_rgSysmem[c_cMaxSysmem * c_cbSysmemWin7];
UINT s_iSysmem, s_cSysmem;
const UINT c_cbMaxOther = 64 * 1024;
BYTE s_rgOther[c_cbMaxOther];
UINT s_ibOther, s_cbOther, s_cOther;

UINT64 s_cSysmemIn, s_cOtherIn, s_cBltIn, s_cVistaBltIn, s_cFenceIn, s_cLost, s_cScrolls;
const UINT c_cModels = 16;              // D3DKMT_PRESENT_MODEL values; a larger one is counted with the last
UINT64 s_rgDropped[c_cModels];

UINT U32(const BYTE *p)
{
    UINT u;
    memcpy(&u, p, sizeof(u));
    return u;
}

void PutU32(BYTE *p, UINT u)
{
    memcpy(p, &u, sizeof(u));
}

// Moves the pending queue's tokens to the front of its buffer, so that a new one fits at the end.
void CompactSysmem()
{
    if (s_iSysmem)
    {
        memmove(s_rgSysmem, s_rgSysmem + s_iSysmem * c_cbSysmemWin7, s_cSysmem * c_cbSysmemWin7);
        s_iSysmem = 0;
    }
}

void CompactOther()
{
    if (s_ibOther)
    {
        memmove(s_rgOther, s_rgOther + s_ibOther, s_cbOther);
        s_ibOther = 0;
    }
}

// A zeroed token of cbOut bytes (a multiple of 8) at the end of the D3DKMTGetPresentHistory queue, its Windows 7 header
// written; nullptr, counted lost, when the queue is full.
BYTE *AppendOther(UINT model, UINT cbOut)
{
    if (s_ibOther + s_cbOther + cbOut > c_cbMaxOther)
        CompactOther();
    if (s_cbOther + cbOut > c_cbMaxOther)
    {
        ++s_cLost;
        return nullptr;
    }
    BYTE *pOut = s_rgOther + s_ibOther + s_cbOther;
    memset(pOut, 0, cbOut);
    PutU32(pOut, model);
    PutU32(pOut + 4, cbOut);
    s_cbOther += cbOut;
    ++s_cOther;
    return pOut;
}
}

// A 10240 token (16-byte header) in Windows 7's form (8-byte header): the union moves back 8 bytes.
void Tokens10240::TakeToken(const BYTE *pToken, UINT cb)
{
    UINT model = U32(pToken);
    if (model == c_modelGdiSysmem && cb >= c_cbSysmem10240)
    {
        if (s_iSysmem + s_cSysmem == c_cMaxSysmem)
            CompactSysmem();
        if (s_cSysmem == c_cMaxSysmem)
        {
            ++s_cLost;
            return;
        }
        BYTE *pOut = s_rgSysmem + (s_iSysmem + s_cSysmem) * c_cbSysmemWin7;
        PutU32(pOut, model);
        PutU32(pOut + 4, c_cbSysmemWin7);
        memcpy(pOut + c_cbHeaderWin7, pToken + c_cbHeader10240, c_cbSysmemWin7 - c_cbHeaderWin7);
        ++s_cSysmem;
        ++s_cSysmemIn;
    }
    else if (model == c_modelGdi && cb >= c_ibGdiRects10240)
    {
        // D3DKMT_GDIMODEL_PRESENTHISTORYTOKEN. 10240 (from its header): hLogicalSurface +16, hPhysicalSurface +24,
        // ScrollRect +32, ScrollOffset +48, DirtyRegions +56 (NumRects, then up to 16 RECTs). Windows 7 has no scroll:
        // hLogicalSurface +8, hPhysicalSurface +16, DirtyRegions +24 (CMilGdiSpriteBitmap::ProcessPresentHistoryToken
        // reads the count at +24 and the shared handle at +16). A scroll moved pixels within the surface, which
        // already holds the result; Windows 7's dwmcore re-copies dirty rectangles from that surface, so the scrolled
        // rectangle becomes one more dirty rectangle (or widens the last one when all 16 are used).
        if (s_cOtherIn < 3)
        {
            const UINT *pu = reinterpret_cast<const UINT *>(pToken);
            PlatformLog::Write(L"tokens: GDI token, %u bytes: surfaces %08X`%08X %08X`%08X, scroll (%d,%d,%d,%d) by (%d,%d), "
                               L"%u rects, first (%d,%d,%d,%d)",
                               cb, pu[5], pu[4], pu[7], pu[6], pu[8], pu[9], pu[10], pu[11], pu[12], pu[13], pu[14],
                               cb >= c_ibGdiRects10240 + 4 + sizeof(RECT) ? pu[15] : 0, cb >= 76 ? pu[16] : 0,
                               cb >= 76 ? pu[17] : 0, cb >= 76 ? pu[18] : 0);
        }
        RECT rgRects[c_cMaxGdiRects + 1];
        UINT cRects = U32(pToken + c_ibGdiRects10240);
        if (cRects > c_cMaxGdiRects)
            cRects = c_cMaxGdiRects;
        if (c_ibGdiRects10240 + 4 + cRects * sizeof(RECT) > cb)
            cRects = (cb - c_ibGdiRects10240 - 4) / sizeof(RECT);
        memcpy(rgRects, pToken + c_ibGdiRects10240 + 4, cRects * sizeof(RECT));
        RECT rcScroll;
        memcpy(&rcScroll, pToken + c_ibGdiScroll10240, sizeof(rcScroll));
        if (rcScroll.right > rcScroll.left && rcScroll.bottom > rcScroll.top)
        {
            if (cRects < c_cMaxGdiRects)
            {
                *(rgRects + cRects) = rcScroll;
                ++cRects;
            }
            else
            {
                RECT *prcLast = rgRects + cRects - 1;
                prcLast->left = rcScroll.left < prcLast->left ? rcScroll.left : prcLast->left;
                prcLast->top = rcScroll.top < prcLast->top ? rcScroll.top : prcLast->top;
                prcLast->right = rcScroll.right > prcLast->right ? rcScroll.right : prcLast->right;
                prcLast->bottom = rcScroll.bottom > prcLast->bottom ? rcScroll.bottom : prcLast->bottom;
            }
            ++s_cScrolls;
        }
        BYTE *pOut = AppendOther(model, (c_ibGdiRectsWin7 + 4 + cRects * sizeof(RECT) + 7) & ~7u);
        if (!pOut)
            return;
        memcpy(pOut + c_cbHeaderWin7, pToken + c_cbHeader10240, 16);       // hLogicalSurface, hPhysicalSurface
        PutU32(pOut + c_ibGdiRectsWin7, cRects);
        memcpy(pOut + c_ibGdiRectsWin7 + 4, rgRects, cRects * sizeof(RECT));
        ++s_cOtherIn;
    }
    else if (model == c_modelBlt && cb >= c_ibBltRects10240 + 4)
    {
        // D3DKMT_BLTMODEL_PRESENTHISTORYTOKEN: a windowed DX swap chain's blt into its window's redirection surface
        // (OBS's preview). The same union on both builds: hLogicalSurface, hPhysicalSurface, EventId, DirtyRegions
        // (10240 dwmcore CLegacySurfaceManager::ProcessToken 0x180089068 finds the window's sprite by hPhysicalSurface
        // at +24 and reads NumRects at +40). Windows 7's dwmcore handles it as 10240's does (CSurfaceManager's model
        // 3): the sprite whose shared surface it is re-copies the dirty rectangles. No more rectangles than the token
        // holds.
        UINT cbUnion = cb - c_cbHeader10240;
        BYTE *pOut = AppendOther(model, (c_cbHeaderWin7 + cbUnion + 7) & ~7u);
        if (!pOut)
            return;
        memcpy(pOut + c_cbHeaderWin7, pToken + c_cbHeader10240, cbUnion);
        UINT cFit = (cb - c_ibBltRects10240 - 4) / sizeof(RECT);
        if (U32(pToken + c_ibBltRects10240) > cFit)
            PutU32(pOut + c_ibBltRectsWin7, cFit);
        ++s_cBltIn;
    }
    else if (model == c_modelVistaBlt && cb >= c_cbHeader10240 + 8)
    {
        // D3DKMT_VISTABLTMODEL_PRESENTHISTORYTOKEN, one ULONGLONG: a present to a window's shared surface ring (our
        // dwmapi's #100 and #101; docs/win10-plan.md §4 B). Its HighPart names the window node, its LowPart the update
        // (10240 dwmcore CLegacySurfaceManager::ProcessToken 0x180089068 reads it at +16 and hands it to
        // CWindowNode::ProcessVistaBltToken 0x180106464, Windows 7's CPresentHistory window token at +8).
        BYTE *pOut = AppendOther(model, c_cbHeaderWin7 + 8);
        if (!pOut)
            return;
        memcpy(pOut + c_cbHeaderWin7, pToken + c_cbHeader10240, 8);
        ++s_cVistaBltIn;
    }
    else if (model == c_modelCaptureFence && cb >= c_cbHeader10240 + 8)
    {
        // D3DKMT_FENCE_PRESENTHISTORYTOKEN, one ULONGLONG Key: a GDI read of the screen names the key in its capture
        // request (win32kfull bSpDwmUpdateSurface 0x1C00B6CBC), and the capture waits for this token (10240 dwmcore
        // CLegacySurfaceManager::ProcessToken 0x180089068 reads it at +16, Windows 7's CSurfaceManager at +8). Dropped,
        // each capture waited out its 8 frames: BitBlt and GetPixel of the screen took about 130 ms.
        BYTE *pOut = AppendOther(model, c_cbHeaderWin7 + 8);
        if (!pOut)
            return;
        memcpy(pOut + c_cbHeaderWin7, pToken + c_cbHeader10240, 8);
        ++s_cFenceIn;
    }
    else
    {
        // Flip, ...: the DX-client path is off on 10240.
        ++s_rgDropped[model < c_cModels ? model : c_cModels - 1];
    }
}

bool Tokens10240::GetNotificationTokens(UINT cbBuffer, UINT *pcTokens, BYTE *pBuffer, BOOL *pfResult)
{
    if (!KernelFrame::Start())
        return false;
    UINT cTokens = cbBuffer / c_cbSysmemWin7;
    if (cTokens > s_cSysmem)
        cTokens = s_cSysmem;
    memcpy(pBuffer, s_rgSysmem + s_iSysmem * c_cbSysmemWin7, cTokens * c_cbSysmemWin7);
    s_iSysmem += cTokens;
    s_cSysmem -= cTokens;
    if (!s_cSysmem)
        s_iSysmem = 0;
    *pcTokens = cTokens;
    if (s_cSysmem)
    {
        SetLastError(ERROR_INSUFFICIENT_BUFFER);
        *pfResult = FALSE;
    }
    else
    {
        *pfResult = TRUE;
    }
    return true;
}

bool Tokens10240::GetPresentHistory(void *pvHistory, LONG *pStatus)
{
    if (!KernelFrame::Start())
        return false;
    D3DKMT_GETPRESENTHISTORY *pHistory = static_cast<D3DKMT_GETPRESENTHISTORY *>(pvHistory);
    BYTE *pOut = reinterpret_cast<BYTE *>(pHistory->pTokens);
    UINT cbLeft = pHistory->ProvidedSize;
    UINT cbWritten = 0, cWritten = 0;
    while (s_cOther)
    {
        const BYTE *pToken = s_rgOther + s_ibOther;
        UINT cb = U32(pToken + 4);
        if (cb > cbLeft)
            break;
        memcpy(pOut + cbWritten, pToken, cb);
        cbWritten += cb;
        cbLeft -= cb;
        ++cWritten;
        s_ibOther += cb;
        s_cbOther -= cb;
        --s_cOther;
    }
    if (!s_cOther)
        s_ibOther = 0;
    pHistory->WrittenSize = cbWritten;
    pHistory->NumTokens = cWritten;
    *pStatus = s_cOther ? c_statusBufferTooSmall : 0;
    return true;
}

bool Tokens10240::GetPresentQueueEvent(HANDLE *phEvent)
{
    HANDLE hReady = KernelFrame::TokensReadyEvent();
    if (!hReady)
        return false;
    *phEvent = nullptr;
    HANDLE hProcess = GetCurrentProcess();
    if (!DuplicateHandle(hProcess, hReady, hProcess, phEvent, 0, FALSE, DUPLICATE_SAME_ACCESS))
        return false;
    return true;
}

bool Tokens10240::SurfaceIsShownWhenNamed()
{
    return Platform::GetOsBuild() >= Platform::c_build19041;
}

void Tokens10240::LogCounts()
{
    PlatformLog::Write(L"tokens: in %llu GDI sysmem, %llu GDI (%llu scrolled), %llu DX blt, %llu Vista blt, "
                       L"%llu capture fences; %llu lost",
                       s_cSysmemIn, s_cOtherIn, s_cScrolls, s_cBltIn, s_cVistaBltIn, s_cFenceIn, s_cLost);
    for (UINT i = 0; i < c_cModels; i++)
    {
        if (s_rgDropped[i])
            PlatformLog::Write(L"tokens: model %u dropped %llu", i, s_rgDropped[i]);
    }
}

void Tokens10240::ResetForTests()
{
    s_iSysmem = s_cSysmem = 0;
    s_ibOther = s_cbOther = s_cOther = 0;
    s_cSysmemIn = s_cOtherIn = s_cBltIn = s_cVistaBltIn = s_cFenceIn = s_cLost = s_cScrolls = 0;
    memset(s_rgDropped, 0, sizeof(s_rgDropped));
}
