// ApiDiff.h.

#include "ApiDiff.h"

#include <stdio.h>
#include <string.h>


namespace
{
    ApiDiff::Side MakeOrig()
    {
        ApiDiff::Side side;
        side.fOrig = true;
        side.pFrames = static_cast<StackCaptureFrame *>(OrigDwmapi::Address(0x7FF70F6E880));
        side.pCaptureIndex = static_cast<volatile LONG *>(OrigDwmapi::Address(0x7FF70F6E140));
        side.pDwmApiContext = static_cast<MCGEN_TRACE_CONTEXT *>(OrigDwmapi::Address(0x7FF70F6E780));
        side.pShellCoreContext = static_cast<MCGEN_TRACE_CONTEXT *>(OrigDwmapi::Address(0x7FF70F6E828));
        return side;
    }

    ApiDiff::Side MakeOurs()
    {
        ApiDiff::Side side;
        side.fOrig = false;
        side.pFrames = g_StackCaptureFrames;
        side.pCaptureIndex = &g_nCurrentStackCaptureIndex;
        side.pDwmApiContext = &Microsoft_Windows_Dwm_Api_Provider_Context;
        side.pShellCoreContext = &Microsoft_Windows_Shell_Core_Provider_Context;
        return side;
    }

}

const ApiDiff::Side &ApiDiff::Orig()
{
    static Side s_side = MakeOrig();
    return s_side;
}

const ApiDiff::Side &ApiDiff::Ours()
{
    static Side s_side = MakeOurs();
    return s_side;
}

void ApiDiff::Side::AddCaptures(LONG mark) const
{
    for (LONG i = mark; i != *pCaptureIndex;)
    {
        i = (BYTE)(i + 1);
        Fakes::Add("capture hr=0x%08X line=0x%X", pFrames[i].hr, pFrames[i].line);
    }
}

void ApiDiff::Side::EnableEtw(bool fEnable) const
{
    MCGEN_TRACE_CONTEXT *rgpContexts[] = {pDwmApiContext, pShellCoreContext};
    for (MCGEN_TRACE_CONTEXT *pContext : rgpContexts)
    {
        pContext->IsEnabled = fEnable;
        pContext->Level = 0;
        pContext->MatchAnyKeyword = fEnable ? ~0ull : 0;
        pContext->MatchAllKeyword = 0;
    }
}

bool ApiDiff::Load()
{
    if (!OrigDwmapi::AttachForTests())
        return false;
    Microsoft_Windows_Dwm_ApiHandle = *static_cast<REGHANDLE *>(OrigDwmapi::Address(0x7FF70F6E818));
    Microsoft_Windows_Shell_CoreHandle = *static_cast<REGHANDLE *>(OrigDwmapi::Address(0x7FF70F6E810));
    Orig().EnableEtw(false);
    Ours().EnableEtw(false);
    return true;
}

ULONG NTAPI ApiDiff::FakeEtwEventWrite(REGHANDLE hProvider, PCEVENT_DESCRIPTOR pDescriptor, ULONG cData,
                                       PEVENT_DATA_DESCRIPTOR pData)
{
    char sz[512];
    const char *pszProvider = hProvider == Microsoft_Windows_Dwm_ApiHandle      ? "Dwm-Api"
                              : hProvider == Microsoft_Windows_Shell_CoreHandle ? "Shell-Core"
                                                                                : "?";
    int cch = sprintf_s(sz, "event %s id=%u op=%u task=%u kw=0x%llX n=%lu", pszProvider, pDescriptor->Id,
                        pDescriptor->Opcode, pDescriptor->Task, pDescriptor->Keyword, cData);
    for (ULONG i = 0; i < cData && cch > 0 && cch < 400; ++i)
    {
        cch += sprintf_s(sz + cch, sizeof(sz) - cch, " [");
        const BYTE *pb = reinterpret_cast<const BYTE *>(pData[i].Ptr);
        for (ULONG j = 0; j < pData[i].Size && cch < 480; ++j)
            cch += sprintf_s(sz + cch, sizeof(sz) - cch, "%02X", pb[j]);
        cch += sprintf_s(sz + cch, sizeof(sz) - cch, "]");
    }
    Fakes::Add("%s", sz);
    return ERROR_SUCCESS;
}

void ApiDiff::AddBytes(const char *pszLabel, const void *pv, size_t cb)
{
    char sz[2 * 400 + 1];
    if (cb > 400)
        cb = 400;
    const BYTE *pb = static_cast<const BYTE *>(pv);
    for (size_t i = 0; i < cb; ++i)
        sprintf_s(sz + 2 * i, 3, "%02X", pb[i]);
    sz[2 * cb] = 0;
    Fakes::Add("%s %s", pszLabel, sz);
}
