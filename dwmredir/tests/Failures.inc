// What a failed step leaves behind (docs/dwmredir.md section 11, items 10 and 11; docs/CDxSharedHandleManager.md).

#include "CDxSharedHandleManager.h"

namespace
{
    // The flip chain's row as dwmcore hands it out, without a row to read.
    struct EmptyRow : IMrowRowReader<SharedBufferDataFlipChain>
    {
        HRESULT GetReadPointer(int, const SharedBufferDataFlipChain **ppData) override
        {
            *ppData = nullptr;
            return E_FAIL;
        }
        HRESULT ReleaseReadPointer(const SharedBufferDataFlipChain *) override
        {
            Fakes::Add("ReleaseReadPointer");
            return S_OK;
        }
    };

    HRESULT FakeSendWithEmptyRow(void *pv, UINT cb, MIL_CHANNEL__ *p)
    {
        const auto *pCommand = static_cast<const MILCMD_FLIPCHAIN_INITIALIZESHAREDDATAOBJECTS *>(pv);
        if (pCommand->type == MilCmdFlipChainInitializeSharedDataObjects)
            *pCommand->ppSharedReader = HeapNew<EmptyRow>();
        return FakeSendCommand(pv, cb, p);
    }

    HRESULT FailFlush(MIL_CHANNEL__ *)
    {
        return E_FAIL;
    }

    HRESULT FailCreateOrAddRef(MIL_CHANNEL__ *, MIL_RESOURCE_TYPE, HMIL_RESOURCE *)
    {
        return E_FAIL;
    }

    HRESULT FailCommit(MIL_CHANNEL__ *p)
    {
        Fakes::Add("Commit failed %p", p);
        return E_FAIL;
    }

    ULONG References(IDwmWindow *pWindow)
    {
        CMilWindowContext *pContext = static_cast<CMilWindowContext *>(pWindow);
        pContext->AddRef();
        return pContext->Release();
    }

    UINT CountOf(const char *pszText)
    {
        UINT c = 0;
        for (const char *psz = Fakes::Text(); (psz = strstr(psz, pszText)) != nullptr; psz += strlen(pszText))
            ++c;
        return c;
    }

    const HMIL_RESOURCE c_hFlipChain = 0x51, c_hRingNode = 0x52;
}

TEST(Failures_RingGivesItsReferencesBack)
{
    Fixture fixture;
    ResetForTest();
    Scoped flush("dwmcore.dll", "MilComposition_SyncFlush", (void *)FailFlush);
    RECT rc = {0, 0, 10, 10};
    CDxSharedHandleManager *pRing = nullptr;
    CHECK_EQ(CDxSharedHandleManager::Create(c_pOwnChannel, SharedDisplaySurfaceFlags(), &rc, c_hFlipChain, c_hRingNode, &pRing), E_FAIL);
    CHECK(pRing == nullptr);
    CHECK_EQ(CountOf("Release 0000000022220000 0x51"), 1u);
    CHECK_EQ(CountOf("Release 0000000022220000 0x52"), 1u);
}

// A ring whose flip chain has published no row yet has no buffers: an update still counts.
TEST(Failures_RingWithoutARow)
{
    Fixture fixture;
    ResetForTest();
    Scoped send("dwmcore.dll", "MilResource_SendCommand", (void *)FakeSendWithEmptyRow);
    RECT rc = {0, 0, 10, 10};
    CDxSharedHandleManager *pRing = nullptr;
    CHECK_EQ(CDxSharedHandleManager::Create(c_pOwnChannel, SharedDisplaySurfaceFlags(), &rc, c_hFlipChain, c_hRingNode, &pRing), S_OK);
    if (!pRing)
        return;
    const unsigned __int64 uUpdate = pRing->GetUpdateCount();
    CHECK_EQ(pRing->MarkSharedHandleBltPending(c_pOwnChannel, 0, 7, SharedDisplaySurfaceFlags(), &rc, 1, 1), S_OK);
    CHECK_EQ(pRing->UpdateRedirBltSurfaceValid(c_pOwnChannel, c_hFlipChain, LUID(), nullptr, 8, SharedDisplaySurfaceFlags(), &rc, 1, 1), S_OK);
    CHECK_EQ(pRing->GetUpdateCount(), uUpdate + 2);
    CHECK_EQ(CountOf("ReleaseReadPointer"), 0u);
    CHECK_EQ(pRing->Destroy(c_pOwnChannel), S_OK);
}

// A sprite without a window is the table's alone, also when a step of its creation failed.
TEST(Failures_CreateSpriteWithoutAWindow)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    IDwmRedirectionManager *pManager = nullptr;
    if (!StartWithWindow(api, &pManager))
        return;
    {
        Scoped create("dwmcore.dll", "MilResource_CreateOrAddRefOnChannel", (void *)FailCreateOrAddRef);
        Send(api, Ev(KindCreateSprite, c_hS2, 0, 0, 0, 0, 200, 200, 3));
    }
    IDwmWindow *pSprite = pManager->LookupSprite(S(c_hS2));
    CHECK(pSprite != nullptr);
    if (pSprite)
        CHECK_EQ(References(pSprite), 1u);
    api.Shutdown();
}

// A window whose handle the table still has, as after a failed ChildDestroy, is found under it.
TEST(Failures_HandleStillInTheTable)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    IDwmRedirectionManager *pManager = nullptr;
    if (!StartWithWindow(api, &pManager))
        return;
    Send(api, EvCreate(c_hW2));
    IDwmWindow *pStale = pManager->LookupWindow(H(c_hW2));
    CHECK(pStale != nullptr);
    Send(api, EvCreate(c_hW2));
    IDwmWindow *pNew = pManager->LookupWindow(H(c_hW2));
    CHECK(pNew != nullptr && pNew != pStale);
    if (pNew)
        CHECK_EQ(References(pNew), 1u);
    api.Shutdown();
}

// A commit that keeps failing is tried once.
TEST(Failures_CommitIsNotRepeated)
{
    Fixture fixture;
    ResetForTest();
    Api api = GetApi();
    IDwmWindow *pWindow = StartWithWindow(api);
    if (!pWindow)
        return;
    Send(api, EvSurface(c_hS, 0));
    Fakes::Reset();
    {
        Scoped commit("dwmcore.dll", "MilChannel_CommitChannel", (void *)FailCommit);
        CHECK_EQ(CMilWindowContextTestAccess::UpdateSurfaceOffsets(pWindow), E_FAIL);
    }
    CHECK_EQ(CountOf("Commit failed"), 1u);
    api.Shutdown();
}
