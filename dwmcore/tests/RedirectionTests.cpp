// Redirected windows: the bookkeeping that runs without dwmredir and the Windows 7 kernel. The rest is checked on the
// VM.

#include "ServerHarness.h"
#include "CLogicalSurfaceHandleMap.h"
#include "CMilCachedVisualImageDuce.h"
#include "CMilGdiSpriteBitmap.h"
#include "CMilMatrixTransformDuce.h"
#include "CMilPathGeometryDuce.h"
#include "CSlaveHWndRenderTarget.h"
#include "CSlaveOffScreenRenderTarget.h"
#include "CWindowNode.h"
#include "platform/Platform.h"

using namespace TestServer;

// MAGN_UPDATE_TEXTURES_PARAM holds a scale and an offset, not the first four matrix values: mapped in order, S_22 is the
// offset, which is 0 in a magnifier at the origin, and the bitmap brushes fail with MILERR_NONINVERTIBLEMATRIX.
TEST(Redirection_OffscreenUpdateParams)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_OFFSCREENRENDERTARGET);
    batch.Create(2, TYPE_MATRIXTRANSFORM);
    MILCMD_METABITMAPRENDERTARGET_SETTRANSFORM cmd = {};
    cmd.type = MilCmdMetaBitmapRenderTargetSetTransform;
    cmd.handle = 1;
    cmd.hTransform = 2;
    batch.Add(&cmd, sizeof(cmd));
    CHECK_EQ(batch.Submit(server), S_OK);

    auto *pTarget = static_cast<CSlaveOffScreenRenderTarget *>(server.Table()->GetResource(1, TYPE_OFFSCREENRENDERTARGET));
    auto *pTransform = static_cast<CMilMatrixTransformDuce *>(server.Table()->GetResource(2, TYPE_MATRIXTRANSFORM));
    CHECK(pTarget != nullptr);
    CHECK(pTransform != nullptr);
    if (!pTarget || !pTransform)
        return;

    MAGN_UPDATE_TEXTURES_PARAM params = {};
    params.x = 3;
    params.y = 4;
    params.rScaleX = 2.0;
    params.rScaleY = 5.0;
    params.rDX = 7.0;
    params.rDY = 0.0;
    CHECK_EQ(pTarget->ProcessUpdateParams(server.Table(), &params), S_OK);
    CHECK(pTransform->m_matrix3x2.S_11 == 2.0);
    CHECK(pTransform->m_matrix3x2.S_12 == 0.0);
    CHECK(pTransform->m_matrix3x2.S_21 == 0.0);
    CHECK(pTransform->m_matrix3x2.S_22 == 5.0);
    CHECK(pTransform->m_matrix3x2.DX == 7.0);
    CHECK(pTransform->m_matrix3x2.DY == 0.0);
}

// PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8). The command keeps its parameters and starts it; the frames
// between are let pass; a slice that cannot be taken (no textures here, so no cell fits) stops it with its failure; the
// capture command's bit 1 answers at once with the slicer's result and the slices taken, and renders nothing.
TEST(Redirection_OffscreenSlicer)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_OFFSCREENRENDERTARGET);
    MILCMD_METABITMAPRENDERTARGET_SETSLICER slicer = {};
    slicer.type = MilCmdMetaBitmapRenderTargetSetSlicer;
    slicer.handle = 1;
    slicer.rcSource = { 100, 200, 164, 232 };
    slicer.cSlices = 3;
    slicer.cFramesBetween = 2;
    batch.Add(&slicer, sizeof(slicer));
    CHECK_EQ(batch.Submit(server), S_OK);
    auto *pTarget = static_cast<CSlaveOffScreenRenderTarget *>(server.Table()->GetResource(1, TYPE_OFFSCREENRENDERTARGET));
    CHECK(pTarget != nullptr);
    if (!pTarget)
        return;
    CHECK(pTarget->m_slicer.fRunning);
    CHECK_EQ(pTarget->m_slicer.rcSource.left, 100);
    CHECK_EQ(pTarget->m_slicer.rcSource.bottom, 232);
    CHECK_EQ(pTarget->m_slicer.cSlices, 3u);
    CHECK_EQ(pTarget->m_slicer.cFramesBetween, 2u);

    CHECK_EQ(pTarget->Present(), S_OK);
    CHECK_EQ(pTarget->Present(), S_OK);
    CHECK(pTarget->m_slicer.fRunning);
    CHECK_EQ(pTarget->m_slicer.cFramesWaited, 2u);
    CHECK_EQ(pTarget->Present(), S_OK);     // the frame's present does not fail for the slicer
    CHECK(!pTarget->m_slicer.fRunning);
    CHECK_EQ(pTarget->m_slicer.hr, E_INVALIDARG);
    CHECK_EQ(pTarget->m_slicer.iSlice, 0u);

    UINT cMessages = server.channel.m_cMessages;
    MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS capture = {};
    capture.type = MilCmdMetaBitmapRenderTargetCaptureBits;
    capture.handle = 1;
    capture.uWidth = 64;
    capture.uHeight = 32;
    capture.flags = 3;
    Batch query;
    query.Add(&capture, sizeof(capture));
    CHECK_EQ(query.Submit(server), S_OK);
    CHECK_EQ(server.channel.m_cMessages, cMessages + 1);
    if (server.channel.m_cMessages == cMessages + 1)
    {
        const MIL_MESSAGE &reply = server.channel.m_rgMessages[cMessages];
        CHECK_EQ(static_cast<UINT>(reply.type), 17u);
        CHECK_EQ(reply.magnifierReply.hr, E_INVALIDARG);
        CHECK_EQ(reply.magnifierReply.cSlices, 0u);
    }
    CHECK(!pTarget->m_fInvalid);            // nothing to render

    // A slicer that has taken its slices stops at the next frame without another; StopSlicer reports them.
    pTarget->m_slicer.hr = S_OK;
    pTarget->m_slicer.iSlice = 3;
    pTarget->m_slicer.fRunning = true;
    CHECK_EQ(pTarget->Present(), S_OK);
    CHECK(!pTarget->m_slicer.fRunning);
    UINT cSlices = 0;
    CHECK_EQ(pTarget->StopSlicer(&cSlices), S_OK);
    CHECK_EQ(cSlices, 3u);
    // A display change fails a running slicer only.
    CHECK_EQ(pTarget->NotifyInvalidDisplaySet(), S_OK);
    CHECK_EQ(pTarget->m_slicer.hr, S_OK);
    pTarget->m_slicer.fRunning = true;
    CHECK_EQ(pTarget->NotifyInvalidDisplaySet(), S_OK);
    CHECK_EQ(pTarget->m_slicer.hr, MILERR_DISPLAYSTATEINVALID);
}

// PORT10: OpenDWM's cached image snapshot (0x4F4F, 10240's 0x9A). The command freezes the image and marks it a snapshot:
// a later change of its visual does not make it render again. Rendering it at once needs a render target, which these
// tests have none of (no textures), so here it waits for its first draw and the batch still succeeds.
TEST(Redirection_CachedVisualImageSnapshot)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_VISUAL);
    batch.Create(2, TYPE_CACHEDVISUALIMAGE);
    MILCMD_CACHEDVISUALIMAGE image = {};
    image.type = MilCmdCachedVisualImage;
    image.handle = 2;
    image.viewBox.Width = 64.0;
    image.viewBox.Height = 32.0;
    image.renderSize.Width = 64.0;
    image.renderSize.Height = 32.0;
    image.hVisual = 1;
    batch.Add(&image, sizeof(image));
    MILCMD_CACHEDVISUALIMAGE_SNAPSHOT snapshot = {};
    snapshot.type = MilCmdCachedVisualImageSnapshot;
    snapshot.handle = 2;
    batch.Add(&snapshot, sizeof(snapshot));
    CHECK_EQ(batch.Submit(server), S_OK);

    auto *pImage = static_cast<CMilCachedVisualImageDuce *>(server.Table()->GetResource(2, TYPE_CACHEDVISUALIMAGE));
    CHECK(pImage != nullptr);
    if (!pImage)
        return;
    CHECK(pImage->m_fFrozen);
    CHECK(pImage->m_fSnapshot);
    CHECK(pImage->m_pImage == nullptr);     // no render target: not rendered yet
    CHECK(pImage->m_fDirty);                // so its first draw renders it
    CHECK(!pImage->OnChanged(NotificationEventArgs::None));

    // Only a cached image takes it.
    Batch wrong;
    MILCMD_CACHEDVISUALIMAGE_SNAPSHOT onVisual = { MilCmdCachedVisualImageSnapshot, 1 };
    wrong.Add(&onVisual, sizeof(onVisual));
    CHECK(FAILED(wrong.Submit(server)));
}

// PORT10: OpenDWM's PARTITION_FORCERENDER (0x4F50), which dwmredir sends for our dwmapi's #143 (protocol 1.5): the
// desktop target renders all of its next frame. Before there is a desktop it does nothing, and the batch still succeeds.
TEST(Redirection_PartitionForceRender)
{
    Server server;
    if (!server.fReady)
        return;
    MILCMD_PARTITION_FORCERENDER forceRender = {MilCmdPartitionForceRender};
    Batch early;
    early.Add(&forceRender, sizeof(forceRender));
    CHECK_EQ(early.Submit(server), S_OK);

    Batch batch;
    batch.Create(1, TYPE_DESKTOPRENDERTARGET);
    MILCMD_HWNDTARGET_CREATE create = {};
    create.type = MilCmdHwndTargetCreate;
    create.handle = 1;
    create.clearColor.a = 1.0f;
    create.flags = 0x10;
    batch.Add(&create, sizeof(create));
    CHECK_EQ(batch.Submit(server), S_OK);
    CSlaveHWndRenderTarget *pDesktop = server.pComposition->GetDesktopTargetNoAddRef();
    CHECK(pDesktop != nullptr);
    if (!pDesktop)
        return;
    pDesktop->m_fNeedsFullRender = false;
    Batch again;
    again.Add(&forceRender, sizeof(forceRender));
    CHECK_EQ(again.Submit(server), S_OK);
    CHECK(pDesktop->m_fNeedsFullRender);
}

// PORT10: OpenDWM's COMPOSITION_SETBACKDROPGLASS (0x4F79, docs/accent-plan.md section 9): the composition keeps udwm's
// last glass for DirectComposition's backdrops. A command of another size is refused, and the glass stays.
TEST(Redirection_CompositionSetBackdropGlass)
{
    Server server;
    if (!server.fReady)
        return;
    CHECK(server.pComposition->GetBackdropGlass() == nullptr);

    MILCMD_COMPOSITION_SETBACKDROPGLASS glass = {};
    glass.type = MilCmdCompositionSetBackdropGlass;
    glass.glassColor = D3DCOLORVALUE{0.0f, 0.0f, 1.0f, 0.5f};
    glass.colorBalance = 0.5f;
    glass.blurBalance = 0.5f;
    Batch batch;
    batch.Add(&glass, sizeof(glass));
    CHECK_EQ(batch.Submit(server), S_OK);
    const MILCMD_COMPOSITION_SETBACKDROPGLASS *pKept = server.pComposition->GetBackdropGlass();
    CHECK(pKept != nullptr);
    if (!pKept)
        return;
    CHECK(memcmp(pKept, &glass, sizeof(glass)) == 0);

    // The old form (with a map, 92 bytes) is refused, and the glass stays.
    BYTE old[92] = {};
    MILCMD_COMPOSITION_SETBACKDROPGLASS wrong = glass;
    wrong.colorBalance = 1.0f;
    memcpy(old, &wrong, sizeof(wrong));
    Batch refused;
    refused.Add(old, sizeof(old));
    CHECK(FAILED(refused.Submit(server)));
    CHECK(server.pComposition->GetBackdropGlass()->colorBalance == 0.5f);

    // The next replaces it.
    MILCMD_COMPOSITION_SETBACKDROPGLASS opaque = glass;
    opaque.fOpaqueBlend = 1;
    Batch next;
    next.Add(&opaque, sizeof(opaque));
    CHECK_EQ(next.Submit(server), S_OK);
    CHECK(server.pComposition->GetBackdropGlass() == pKept);
    CHECK(memcmp(pKept, &opaque, sizeof(opaque)) == 0);
}

// The slicer's cells (10240 CMagnifierRenderTarget::Slice 0x1800EE130): row by row, as many as fit across.
TEST(Redirection_SliceCells)
{
    POINT pt = { -1, -1 };
    CHECK(CSlaveOffScreenRenderTarget::GetSliceCell(0, 64, 32, 640, &pt));
    CHECK(pt.x == 0 && pt.y == 0);
    CHECK(CSlaveOffScreenRenderTarget::GetSliceCell(9, 64, 32, 640, &pt));
    CHECK(pt.x == 576 && pt.y == 0);
    CHECK(CSlaveOffScreenRenderTarget::GetSliceCell(10, 64, 32, 640, &pt));
    CHECK(pt.x == 0 && pt.y == 32);
    CHECK(CSlaveOffScreenRenderTarget::GetSliceCell(23, 64, 32, 650, &pt));   // 10 across; the 10 spare pixels unused
    CHECK(pt.x == 192 && pt.y == 64);
    CHECK(!CSlaveOffScreenRenderTarget::GetSliceCell(0, 641, 32, 640, &pt));
    CHECK(!CSlaveOffScreenRenderTarget::GetSliceCell(0, 0, 32, 640, &pt));
    CHECK(!CSlaveOffScreenRenderTarget::GetSliceCell(0, 64, 0, 640, &pt));
}

TEST(Redirection_LogicalSurfaceTable)
{
    CLogicalSurfaceHandleMap map;
    auto *pFirst = reinterpret_cast<CMilGdiSpriteBitmap *>(0x10);
    auto *pSecond = reinterpret_cast<CMilGdiSpriteBitmap *>(0x20);
    CMilGdiSpriteBitmap *pFound = pFirst;

    map.FindGdiSpriteBitmap(1, &pFound);
    CHECK(pFound == nullptr);

    CHECK_EQ(map.CreateLogicalSurfaceEntry(1, pFirst), S_OK);
    CHECK_EQ(map.CreateLogicalSurfaceEntry(2, pSecond), S_OK);
    map.FindGdiSpriteBitmap(1, &pFound);
    CHECK(pFound == pFirst);
    map.FindGdiSpriteBitmap(2, &pFound);
    CHECK(pFound == pSecond);

    // The same handle again: the record stays and takes the new sprite.
    CHECK_EQ(map.CreateLogicalSurfaceEntry(1, pSecond), S_OK);
    map.FindGdiSpriteBitmap(1, &pFound);
    CHECK(pFound == pSecond);

    // Only the sprite that holds the entry removes it.
    map.RemoveLogicalSurfaceEntry(pFirst, 1);
    map.FindGdiSpriteBitmap(1, &pFound);
    CHECK(pFound == pSecond);
    map.RemoveLogicalSurfaceEntry(pSecond, 1);
    map.FindGdiSpriteBitmap(1, &pFound);
    CHECK(pFound == nullptr);
    map.RemoveLogicalSurfaceEntry(pSecond, 2);
}

TEST(Redirection_RegionToPathGeometry)
{
    struct
    {
        RGNDATAHEADER header;
        RECT rgrc[2];
    } region = {};
    region.header.dwSize = sizeof(region.header);
    region.header.iType = RDH_RECTANGLES;
    region.header.nCount = 2;
    region.header.rcBound = {1, 2, 30, 40};
    region.rgrc[0] = {1, 2, 10, 20};
    region.rgrc[1] = {5, 20, 30, 40};

    void *pvData = nullptr;
    UINT cbData = 0;
    CHECK_EQ(CWindowNode::PathGeometryDataFromRegionData(reinterpret_cast<const RGNDATA *>(&region), &pvData, &cbData), S_OK);
    CHECK_EQ(cbData, 48u + 2u * 104u);
    if (pvData)
    {
        const auto *pHeader = static_cast<const MilPathGeometry *>(pvData);
        CHECK_EQ(pHeader->Size, cbData);
        CHECK_EQ(pHeader->Flags, 18u);
        CHECK_EQ(pHeader->FigureCount, 2u);
        CHECK(pHeader->Bounds[0] == 1.0 && pHeader->Bounds[1] == 2.0);
        CHECK(pHeader->Bounds[2] == 30.0 && pHeader->Bounds[3] == 40.0);
        GpFree(pvData);
    }
}

namespace
{
    // A redirected surface with a dirty rectangle and an L-shaped visible region.
    class FakeRedirectedSurface : public IMilRedirectedGDISurface
    {
    public:
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void **ppv) override
        {
            *ppv = nullptr;
            return E_NOINTERFACE;
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return ++m_cRef; }
        ULONG STDMETHODCALLTYPE Release() override { return --m_cRef; }
        HRESULT GetInformation(RedirectGDISurfaceInformationClass cls, ULONG *, void *pvBuffer) override
        {
            if (cls != RedirectGDISurfaceDirtyRegion)
                return E_NOTIMPL;
            auto *pInfo = static_cast<REDIRECT_SURFACE_DIRTYREGION *>(pvBuffer);
            if (pInfo->phrgnDirty && m_fDirty)
                *pInfo->phrgnDirty = CreateRectRgn(0, 0, 100, 80);
            if (pInfo->phrgnVisible && !m_fDrawn)
            {
                *pInfo->phrgnVisible = CreateRectRgn(0, 0, 0, 0);
                m_cVisibleAsked++;
            }
            else if (pInfo->phrgnVisible)
            {
                HRGN hrgn = CreateRectRgn(0, 0, 100, 40);
                HRGN hrgnLower = CreateRectRgn(0, 40, 60, 80);
                CombineRgn(hrgn, hrgn, hrgnLower, RGN_OR);
                DeleteObject(hrgnLower);
                *pInfo->phrgnVisible = hrgn;
                m_cVisibleAsked++;
            }
            return S_OK;
        }
        HRESULT SetInformation(RedirectGDISurfaceInformationClass, ULONG, void *) override { return S_OK; }

        ULONG m_cRef = 1;
        UINT m_cVisibleAsked = 0;
        bool m_fDirty = true;
        bool m_fDrawn = true;
    };
}

// dwmcore.md §16, item 42: a new window's first token can come before its sprite clip, while its image waits for the next
// frame. The clip must still get the window's visible region, or the window stays invisible until its region changes.
TEST(Redirection_FirstSpriteClipAfterTheToken)
{
    const bool c_rgfToken[] = {true, false};
    for (bool fToken : c_rgfToken)
    {
        FakeRedirectedSurface surface;
        {
            Server server;
            if (!server.fReady)
                return;
            Batch create;
            create.Create(1, TYPE_WINDOWNODE);
            create.Create(2, TYPE_GDISPRITEBITMAP);
            create.Create(3, TYPE_PATHGEOMETRY);
            CHECK_EQ(create.Submit(server), S_OK);
            auto *pNode = static_cast<CWindowNode *>(server.Table()->GetResource(1, TYPE_WINDOWNODE));
            auto *pSprite = static_cast<CMilGdiSpriteBitmap *>(server.Table()->GetResource(2, TYPE_GDISPRITEBITMAP));
            auto *pClip = static_cast<CMilPathGeometryDuce *>(server.Table()->GetResource(3, TYPE_PATHGEOMETRY));
            CHECK(pNode && pSprite && pClip);
            if (!pNode || !pSprite || !pClip)
                return;
            surface.AddRef();
            pSprite->m_pSurface = &surface;

            Batch batch;
            MILCMD_WINDOWNODE_SETSPRITEIMAGE image = {MilCmdWindowNodeSetSpriteImage, 1, 2};
            batch.Add(&image, sizeof(image));
            if (fToken)
            {
                MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY dirty = {MilCmdGdiSpriteBitmapNotifyDirty, 2, 3, 0};
                batch.Add(&dirty, sizeof(dirty));
            }
            MILCMD_WINDOWNODE_SETSPRITECLIP clip = {MilCmdWindowNodeSetSpriteClip, 1, TRUE, 3};
            batch.Add(&clip, sizeof(clip));
            CHECK_EQ(batch.Submit(server), S_OK);

            CHECK(pNode->m_pSpriteImage == nullptr);        // pending still
            CHECK_EQ(pNode->m_spriteImages.GetCount(), 1u);
            CHECK(pNode->m_pSpriteClip == pClip);
            const MilPathGeometry *pPath = pClip->m_pPathData;
            CHECK_EQ(pPath ? pPath->FigureCount : 0, fToken ? 2u : 0u);
            if (pPath && fToken)
                CHECK(pPath->Bounds[2] == 100.0 && pPath->Bounds[3] == 80.0);
            // Without a token there is nothing to show yet: the token brings the region.
            CHECK_EQ(surface.m_cVisibleAsked, fToken ? 2u : 0u);
        }
        CHECK_EQ(surface.m_cRef, 1u);
    }
}

// dwmcore.md §16, item 43: win32k fills the pointer's surface before the DWM opens it, and its first token brings no dirty
// region. What was drawn so far must show, or the pointer is invisible while a window is moved or resized. Later tokens
// without a region change nothing.
TEST(Redirection_FirstTokenWithoutDirtyRegion)
{
    FakeRedirectedSurface surface;
    surface.m_fDirty = false;
    {
        Server server;
        if (!server.fReady)
            return;
        Batch create;
        create.Create(1, TYPE_WINDOWNODE);
        create.Create(2, TYPE_GDISPRITEBITMAP);
        CHECK_EQ(create.Submit(server), S_OK);
        auto *pNode = static_cast<CWindowNode *>(server.Table()->GetResource(1, TYPE_WINDOWNODE));
        auto *pSprite = static_cast<CMilGdiSpriteBitmap *>(server.Table()->GetResource(2, TYPE_GDISPRITEBITMAP));
        CHECK(pNode && pSprite);
        if (!pNode || !pSprite)
            return;
        surface.AddRef();
        pSprite->m_pSurface = &surface;
        Batch batch;
        MILCMD_WINDOWNODE_SETSPRITEIMAGE image = {MilCmdWindowNodeSetSpriteImage, 1, 2};
        batch.Add(&image, sizeof(image));
        CHECK_EQ(batch.Submit(server), S_OK);
        pNode->m_dirtyFlags = 0;

        CHECK_EQ(pSprite->NotifyDirty(nullptr, 1, 7), S_OK);
        CHECK_EQ(surface.m_cVisibleAsked, 1u);
        CHECK(pSprite->m_spriteFlags & CMilGdiSpriteBitmap::FlagHasToken);
        CHECK(pNode->m_dirtyFlags & MilVisualDirtyFlags::SubtreeDirty);     // the next frame takes the image

        pNode->m_dirtyFlags = 0;
        CHECK_EQ(pSprite->NotifyDirty(nullptr, 1, 7), S_OK);
        CHECK_EQ(surface.m_cVisibleAsked, 1u);
        CHECK_EQ(pNode->m_dirtyFlags, 0u);
    }
    CHECK_EQ(surface.m_cRef, 1u);
}

// After Windows 7, a system-memory surface shows what it already holds as soon as a window node gets it: its token comes a
// frame later, and the pointer would be gone for that frame when a drag begins. An undrawn surface still waits.
TEST(Redirection_DrawnSurfaceShowsWhenBound)
{
    struct Case
    {
        DWORD build;
        UINT surfaceType;
        bool fDrawn;
        bool fShows;
    };
    const Case c_rgCases[] = {{Platform::c_build19041, 1, true, true},
                              {Platform::c_build10240, 1, true, true},
                              {Platform::c_build19041, 1, false, false},
                              {Platform::c_build19041, 3, true, false},
                              {Platform::c_buildWin7Sp1, 1, true, false}};
    for (const Case &test : c_rgCases)
    {
        FakeRedirectedSurface surface;
        surface.m_fDirty = false;
        surface.m_fDrawn = test.fDrawn;
        {
            Server server;
            if (!server.fReady)
                return;
            Batch create;
            create.Create(1, TYPE_WINDOWNODE);
            create.Create(2, TYPE_GDISPRITEBITMAP);
            CHECK_EQ(create.Submit(server), S_OK);
            auto *pSprite = static_cast<CMilGdiSpriteBitmap *>(server.Table()->GetResource(2, TYPE_GDISPRITEBITMAP));
            CHECK(pSprite);
            if (!pSprite)
                return;
            surface.AddRef();
            pSprite->m_pSurface = &surface;
            pSprite->m_surfaceType = test.surfaceType;

            Platform::SetOsBuildForTests(test.build);
            Batch batch;
            MILCMD_WINDOWNODE_SETSPRITEIMAGE image = {MilCmdWindowNodeSetSpriteImage, 1, 2};
            batch.Add(&image, sizeof(image));
            HRESULT hr = batch.Submit(server);
            Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
            CHECK_EQ(hr, S_OK);
            CHECK_EQ(pSprite->HasContent2(), test.fShows);
        }
        CHECK_EQ(surface.m_cRef, 1u);
    }
}
