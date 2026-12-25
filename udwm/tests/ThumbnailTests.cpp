// Windows drawn elsewhere: secondary window representations, thumbnails, snapshots, iconic
// representations and their bitmaps, and the 3D window transitions.

#include "Test.h"
#include "TestEnv.h"
#include "FakeDwmcore.h"
#include "FakeUser32.h"
#include "FakeWindow.h"
#include "WindowTestHelpers.h"
#include "CBitmapSource.h"
#include "CCanvas.h"
#include "CIconicBitmapRegistry.h"
#include "CImage.h"
#include "CSecondaryWindowRepresentation.h"
#include "CThumbnailData.h"
#include "CThumbnailVisual.h"
#include "CVirtualDesktopThumbnail.h"
#include "CTimeline.h"
#include "CTopLevelWindow3D.h"
#include "CWindowIconic.h"
#include "CWindowSnapshot.h"
#include "D2DMath.h"
#include "Globals.h"
#include "platform/Platform.h"

// The last command with this opcode (and target handle, unless 0) recorded at or after `first`, or NULL.
static const FakeCall *LastCommand(UINT opcode, UINT handle = 0, UINT first = 0)
{
    const FakeCall *pFound = nullptr;
    for (UINT i = first; i < FakeDwmcore::GetCallCount(); i++)
    {
        const FakeCall &call = FakeDwmcore::GetCall(i);
        const UINT *pData = (const UINT *)call.data;
        if (call.kind == FakeCommand && pData[0] == opcode && (!handle || pData[1] == handle))
            pFound = &call;
    }
    return pFound;
}

static UINT CountCommands(UINT opcode, UINT first = 0)
{
    UINT c = 0;
    for (UINT i = first; i < FakeDwmcore::GetCallCount(); i++)
    {
        const FakeCall &call = FakeDwmcore::GetCall(i);
        if (call.kind == FakeCommand && *(const UINT *)call.data == opcode)
            c++;
    }
    return c;
}

// Whether the last render data of a visual has a record of this type.
static bool RenderDataHasRecord(const CVisual *pVisual, UINT type)
{
    if (!pVisual->m_pRenderDataRes)
        return false;
    const FakeCall *pCall = LastCommand(MilCmdRenderData, pVisual->m_pRenderDataRes->GetHandle());
    if (!pCall)
        return false;
    UINT cbData = ((const UINT *)pCall->data)[2];
    const BYTE *p = pCall->data + 12;
    const BYTE *pEnd = p + cbData;
    while (p + 8 <= pEnd)
    {
        UINT cb = ((const UINT *)p)[0];
        if (((const UINT *)p)[1] == type)
            return true;
        if (!cb)
            break;
        p += cb;
    }
    return false;
}

static DWORD RefCount(CBaseObject *pObject)
{
    pObject->AddRef();
    return pObject->Release();
}

// Counts the listener calls of an SWR.
struct TestListener : public ISecondaryWindowRepresentationChangedListener
{
    void OnSWRInvalidated(const CSecondaryWindowRepresentation *) override { cInvalidated++; }
    void OnSizeChanged(const CSecondaryWindowRepresentation *) override { cSizeChanged++; }
    void OnRootVisualChanged(const CSecondaryWindowRepresentation *) override { cRootVisualChanged++; }

    UINT cInvalidated = 0;
    UINT cSizeChanged = 0;
    UINT cRootVisualChanged = 0;
};

#pragma pack(push, 4)
struct TestCachedVisualImage
{
    UINT Type, Handle;
    MilPointAndSizeD ViewBox;
    MilSizeD RenderSize;
    UINT hViewBoxAnimations, hRenderSizeAnimations, hVisual, ViewBoxUnits;
    UINT Reserved[3];
};
struct TestMeshHeader
{
    UINT Type, Handle, cbPositions, cbTextureCoordinates, cbTriangleIndices, cbBlendColors;
};
struct TestModel3DGroup
{
    UINT Type, Handle, hTransform, cbChildren;
    UINT rgChildren[8];
};
struct TestGeometryModel3D
{
    UINT Type, Handle, hTransform, hGeometry, hBrush;
};
struct TestScene3D
{
    UINT Type, Handle;
    MilPointAndSizeD Viewport;
    UINT hModel, hCamera, hReserved;
};
struct TestMatrixCamera
{
    UINT Type, Handle;
    D2DMatrix ViewMatrix, ProjectionMatrix;
    UINT hTransform;
};
#pragma pack(pop)

// A point through a camera's view and projection matrices (D3DX row vectors), before the divide by w.
static void ProjectThroughCamera(const TestMatrixCamera *pCamera, float x, float y, float z, float clip[4])
{
    const float p[4] = { x, y, z, 1.0f };
    float v[4];
    const float *m = pCamera->ViewMatrix.m;
    for (int c = 0; c < 4; c++)
        v[c] = p[0] * m[c] + p[1] * m[4 + c] + p[2] * m[8 + c] + p[3] * m[12 + c];
    m = pCamera->ProjectionMatrix.m;
    for (int c = 0; c < 4; c++)
        clip[c] = v[0] * m[c] + v[1] * m[4 + c] + v[2] * m[8 + c] + v[3] * m[12 + c];
}

// A window that has content of its own (DX content stands in for a GDI surface), so its ideal representation
// is the live one.
static CWindowData *CreateLiveRecord()
{
    CWindowData *pwd = CreateRecord();
    pwd->m_flags1 |= WD1_DXCONTENT;
    return pwd;
}

// A thumbnail of one window shown in another: the SWR brush on a rectangle, clipped to the destination's client
// area, re-laid out when properties change.
TEST(CThumbnailVisual_DrawsSourceWindow)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    CWindowData *pSource = CreateLiveRecord();
    CTopLevelWindow *pSourceWindow = CreateWindowVisual(pSource);
    const UINT cAfterSource = FakeDwmcore::CountLiveHandles();
    CWindowData *pDest = CreateLiveRecord();
    pDest->m_hwnd = (HWND)0x5678;
    CTopLevelWindow *pDestWindow = CreateWindowVisual(pDest);
    const UINT cBase = FakeDwmcore::CountLiveHandles();

    CDesktopManager *pDesk = Desk();
    CResource *pSavedTarget = pDesk->m_pDesktopRenderTarget;
    pDesk->m_pDesktopRenderTarget = (CResource *)(ULONG_PTR)1;    // only tested for NULL
    pDesk->m_cxMaxTexture = 100;
    pDesk->m_cyMaxTexture = 4096;

    CThumbnailData *pData = (CThumbnailData *)WPF::g_pProcessHeap->AllocClear(sizeof(CThumbnailData));
    pData->m_id.LowPart = 7;
    pData->m_pDestWindow = pDest;
    pData->m_pSourceWindow = pSource;
    DWM_THUMBNAIL_PROPERTIES properties = {};
    properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY;
    RECT rcDest = { 300, 200, 500, 350 };   // 200 x 150, partly outside the 384 x 262 client area
    properties.rcDestination = rcDest;
    properties.opacity = 128;
    properties.fVisible = TRUE;
    CHECK_EQ(pData->UpdateProperties(&properties), S_OK);
    CHECK(!pData->m_pVisual);

    UINT first = FakeDwmcore::GetCallCount();
    CHECK_EQ(pData->EnsureThumbnailVisual(), S_OK);
    CThumbnailVisual *pVisual = pData->m_pVisual;
    CHECK(pVisual != nullptr);
    CHECK_EQ(pVisual->m_offset.x, 300);
    CHECK_EQ(pVisual->m_size.cx, 200);
    CHECK_NEAR(pVisual->m_opacity, 128 / 255.0, 1e-12);
    CHECK_EQ(pVisual->RenderRecursive(), S_OK);

    // The SWR mirrors the live source, with no frame (its outside margins are 0).
    CSecondaryWindowRepresentation *pSWR = pVisual->m_pSWR;
    CHECK(pSWR != nullptr);
    CHECK_EQ(pSWR->m_flags, (UINT)SWRUsage::NotifyRootVisual);
    CHECK(pSWR->GetSourceWindowData() == pSource);
    CHECK_EQ(pSWR->GetRepresentationType(), WindowRepresentationLive);
    CHECK_EQ(pSWR->GetThumbnailType(), THUMBNAIL_TYPE_LIVE);
    CHECK_EQ(pSource->m_swrs.GetCount(), 1);
    CHECK_EQ(pSWR->m_size.cx, 400);
    CHECK_EQ(pSWR->m_size.cy, 300);

    // A cached image of the source's content visual, and a Uniform image brush over it.
    const FakeCall *pImage = LastCommand(MilCmdCachedVisualImage, 0, first);
    CHECK(pImage != nullptr);
    if (pImage)
    {
        const TestCachedVisualImage *pCmd = (const TestCachedVisualImage *)pImage->data;
        CHECK_EQ(pImage->cb, 0x54);
        CHECK_EQ(pCmd->hVisual, pSourceWindow->m_pContentVisual->GetVisualResource()->GetHandle());
        CHECK_EQ(pCmd->hViewBoxAnimations, pVisual->m_pSourceRect->GetHandle());
        CHECK_EQ(pCmd->hRenderSizeAnimations, pVisual->m_pRenderSize->GetHandle());
        CHECK_EQ(pCmd->ViewBoxUnits, 0);
    }
    const FakeCall *pBrush = LastCommand(MilCmdImageBrush, pVisual->m_pBrush->GetHandle(), first);
    CHECK(pBrush != nullptr);
    if (pBrush)
    {
        const MILCMD_IMAGEBRUSH *pCmd = (const MILCMD_IMAGEBRUSH *)pBrush->data;
        CHECK_EQ(pCmd->Stretch, MilStretch::Uniform);
        CHECK_EQ(pCmd->hViewportAnimations, pVisual->m_pDestRect->GetHandle());
        CHECK_EQ(pCmd->ViewportUnits, 0);
        CHECK_EQ(pCmd->ViewboxUnits, 1);
        CHECK_EQ(pCmd->hOpacityAnimations, 0);
        CHECK_EQ(pCmd->hImageSource, ((const UINT *)pImage->data)[1]);
    }

    // The source rect is the whole window; the brush fills the visual; the render size is clamped to 100 wide;
    // the geometry is the visual clipped to the client area: (0, 0, 384 - 300, 262 - 200).
    const FakeCall *pRect = LastCommand(MilCmdRectResource, pVisual->m_pSourceRect->GetHandle(), first);
    CHECK(pRect != nullptr);
    if (pRect)
    {
        const MILCMD_RECTRESOURCE *pCmd = (const MILCMD_RECTRESOURCE *)pRect->data;
        CHECK_EQ(pCmd->Value.X, 0);
        CHECK_EQ(pCmd->Value.Width, 400);
        CHECK_EQ(pCmd->Value.Height, 300);
    }
    pRect = LastCommand(MilCmdRectResource, pVisual->m_pDestRect->GetHandle(), first);
    CHECK(pRect && ((const MILCMD_RECTRESOURCE *)pRect->data)->Value.Width == 200);
    const FakeCall *pSize = LastCommand(MilCmdSizeResource, pVisual->m_pRenderSize->GetHandle(), first);
    CHECK(pSize != nullptr);
    if (pSize)
    {
        CHECK_EQ(((const MILCMD_SIZERESOURCE *)pSize->data)->Value.Width, 100);
        CHECK_EQ(((const MILCMD_SIZERESOURCE *)pSize->data)->Value.Height, 150);
    }
    const FakeCall *pGeometry = LastCommand(MilCmdRectangleGeometry, pVisual->m_pGeometry->GetHandle(), first);
    CHECK(pGeometry != nullptr);
    if (pGeometry)
    {
        const MILCMD_RECTANGLEGEOMETRY *pCmd = (const MILCMD_RECTANGLEGEOMETRY *)pGeometry->data;
        CHECK_EQ(pCmd->Rect.X, 0);
        CHECK_EQ(pCmd->Rect.Width, 84);
        CHECK_EQ(pCmd->Rect.Height, 62);
    }
    CHECK(RenderDataHasRecord(pVisual, MilDrawGeometry));
    CHECK_EQ(pVisual->GetDirtyFlags(), 0);

    // A source rect of its own; client-area-only drops the SWR and makes another.
    first = FakeDwmcore::GetCallCount();
    properties.dwFlags = DWM_TNP_RECTSOURCE;
    RECT rcSource = { 10, 20, 110, 70 };
    properties.rcSource = rcSource;
    CHECK_EQ(pData->UpdateProperties(&properties), S_OK);
    CHECK_EQ(pVisual->RenderRecursive(), S_OK);
    pRect = LastCommand(MilCmdRectResource, pVisual->m_pSourceRect->GetHandle(), first);
    CHECK(pRect && ((const MILCMD_RECTRESOURCE *)pRect->data)->Value.X == 10
          && ((const MILCMD_RECTRESOURCE *)pRect->data)->Value.Width == 100);
    properties.dwFlags = DWM_TNP_SOURCECLIENTAREAONLY;
    properties.fSourceClientAreaOnly = TRUE;
    CHECK_EQ(pData->UpdateProperties(&properties), S_OK);
    CHECK(!pVisual->m_pSWR);
    CHECK_EQ(pVisual->RenderRecursive(), S_OK);
    CHECK(pVisual->m_pSWR != nullptr);
    CHECK_EQ(pVisual->m_pSWR->m_flags, (UINT)(SWRUsage::NotifyRootVisual | SWRUsage::ClientAreaOnly));
    CHECK_EQ(pSource->m_swrs.GetCount(), 1);

    // Hidden: no instruction and no SWR.
    properties.dwFlags = DWM_TNP_VISIBLE;
    properties.fVisible = FALSE;
    CHECK_EQ(pData->UpdateProperties(&properties), S_OK);
    CHECK_EQ(pVisual->RenderRecursive(), S_OK);
    CHECK(!pVisual->m_pSWR);
    CHECK_EQ(pVisual->m_instructions.GetCount(), 0);
    CHECK_EQ(pSource->m_swrs.GetCount(), 0);

    ReleaseInterface(pData->m_pVisual);
    WPF::g_pProcessHeap->Free(pData);
    pDesk->m_pDesktopRenderTarget = pSavedTarget;
    pDesk->m_cxMaxTexture = 0;
    pDesk->m_cyMaxTexture = 0;
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), cBase);
    DestroyWindowVisual(pDestWindow, pDest, cAfterSource);
    DestroyWindowVisual(pSourceWindow, pSource, theme.m_cBaseHandles);
}

// A 3D model SWR (Flip3D's flags): five feathered meshes around a GDI client part, the model group, the
// transform and the opacity.
TEST(CSecondaryWindowRepresentation_Model3D)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    CWindowData *pwd = CreateRecord();
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);
    CHECK_EQ(CResource::Create(TYPE_BITMAPSOURCE, g_pFakeChannel, &pwd->m_pGdiSurface), S_OK);
    const UINT cBase = FakeDwmcore::CountLiveHandles();

    TestListener listener;
    CSecondaryWindowRepresentation *pSWR = nullptr;
    CHECK_EQ(CSecondaryWindowRepresentation::Create(SWRUsage::Model3D | SWRUsage::Mesh3D, &listener, pwd, &pSWR),
             S_OK);
    CHECK_EQ(pSWR->GetRepresentationType(), WindowRepresentationLive);
    CHECK(pSWR->m_fGdiClientBrush);
    CHECK_EQ(listener.cSizeChanged, 1);
    CHECK_EQ(listener.cRootVisualChanged, 0);
    CHECK(!pSWR->m_pRootVisual);

    CResource *pModel = nullptr;
    CHECK_EQ(pSWR->GetModel3D(&pModel), S_OK);
    CHECK(pModel == pSWR->m_pModel3DGroup);
    CHECK_EQ(pSWR->SetOpacity(0.5), S_OK);
    UINT first = FakeDwmcore::GetCallCount();
    CHECK_EQ(pSWR->Validate(), S_OK);
    CHECK_EQ(pSWR->m_dirty, 0);

    // Five parts: the frame band between the zero outside margins and the glass margins (8, 8, 30, 8), and the
    // client part inside.
    for (int i = 0; i < CSecondaryWindowRepresentation::PartCount; i++)
        CHECK(pSWR->m_parts[i].fValid && pSWR->m_parts[i].pModel && pSWR->m_parts[i].pMesh);
    CHECK_EQ(CountCommands(MilCmdMeshGeometry3D, first), 5);
    const FakeCall *pMesh = LastCommand(MilCmdMeshGeometry3D, pSWR->m_parts[CSecondaryWindowRepresentation::PartLeft].pMesh->GetHandle(), first);
    CHECK(pMesh != nullptr);
    if (pMesh)
    {
        const TestMeshHeader *pHeader = (const TestMeshHeader *)pMesh->data;
        CHECK_EQ(pHeader->cbPositions, 216);
        CHECK_EQ(pHeader->cbTextureCoordinates, 288);
        CHECK_EQ(pHeader->cbTriangleIndices, 168);
        CHECK_EQ(pHeader->cbBlendColors, 72);
        CHECK_EQ(pMesh->cb, 0x18 + 0x2E8);
        // The left strip (0, 30, 8, 262) of the 400 x 300 window, feathered on its left only.
        const MilPoint3F *pPositions = (const MilPoint3F *)(pMesh->data + 0x18);
        CHECK_NEAR(pPositions[0].X, -2.0 / 400, 1e-6);
        CHECK_NEAR(pPositions[0].Y, 0.1, 1e-6);
        CHECK_NEAR(pPositions[5].X, 0.0, 1e-6);
        CHECK_NEAR(pPositions[6].X, 0.02, 1e-6);
        CHECK_NEAR(pPositions[7].X, 0.02, 1e-6);
        CHECK_NEAR(pPositions[10].Y, 292.0 / 300, 1e-6);
        CHECK_NEAR(pPositions[16].X, pPositions[0].X, 0);
        const MilPoint2D *pTexture = (const MilPoint2D *)(pMesh->data + 0x18 + 216);
        CHECK_EQ(pTexture[0].X, 0.5);
        CHECK_EQ(pTexture[15].X, 7.5);
        CHECK_EQ(pTexture[15].Y, 261.5);
        CHECK_EQ(pTexture[17].X, 8.0);
        const UINT *pIndices = (const UINT *)(pMesh->data + 0x18 + 216 + 288);
        CHECK_EQ(pIndices[0], 1);
        CHECK_EQ(pIndices[41], 14);
        const DWORD *pColors = (const DWORD *)(pMesh->data + 0x18 + 216 + 288 + 168);
        CHECK_EQ(pColors[0], 0);
        CHECK_EQ(pColors[5], 0xFFFFFFFF);
        CHECK_EQ(pColors[10], 0xFFFFFFFF);
        CHECK_EQ(pColors[12], 0);
    }

    // The client part's model uses the GDI surface brush; the others a cached image of the window.
    const CSecondaryWindowRepresentation::WindowFramePart client = CSecondaryWindowRepresentation::PartClient;
    const FakeCall *pGeometryModel = LastCommand(MilCmdGeometryModel3D, pSWR->m_parts[client].pModel->GetHandle(), first);
    CHECK(pGeometryModel != nullptr);
    if (pGeometryModel)
    {
        const TestGeometryModel3D *pCmd = (const TestGeometryModel3D *)pGeometryModel->data;
        CHECK_EQ(pCmd->hGeometry, pSWR->m_parts[client].pMesh->GetHandle());
        CHECK_EQ(pCmd->hBrush, pSWR->m_parts[client].pBrush->GetHandle());
    }
    CHECK(!pSWR->m_parts[client].pSourceRect);
    CHECK(pSWR->m_parts[CSecondaryWindowRepresentation::PartTop].pSourceRect != nullptr);
    CHECK_EQ(CountCommands(MilCmdCachedVisualImage, first), 4);

    const FakeCall *pGroup = LastCommand(MilCmdModel3DGroup, pModel->GetHandle(), first);
    CHECK(pGroup != nullptr);
    if (pGroup)
    {
        const TestModel3DGroup *pCmd = (const TestModel3DGroup *)pGroup->data;
        CHECK_EQ(pCmd->hTransform, pSWR->m_pTransform3D->GetHandle());
        CHECK_EQ(pCmd->cbChildren, 5 * 4);
        CHECK_EQ(pCmd->rgChildren[0], pSWR->m_parts[0].pModel->GetHandle());
        CHECK_EQ(pCmd->rgChildren[4], pSWR->m_parts[4].pModel->GetHandle());
    }
    const FakeCall *pOpacity = LastCommand(MilCmdDoubleResource, pSWR->m_pOpacity->GetHandle(), first);
    CHECK(pOpacity && ((const MILCMD_DOUBLERESOURCE *)pOpacity->data)->Value == 0.5);

    // The transform; a change in the window's alpha changes the opacity.
    D2DMatrix matrix;
    D2DMatrixIdentity(&matrix);
    CHECK_EQ(pSWR->SetTransform3D(matrix), S_OK);
    const FakeCall *pTransform = LastCommand(MilCmdMatrixTransform3D, pSWR->m_pTransform3D->GetHandle());
    CHECK(pTransform && pTransform->cb == 0x48 && ((const float *)(pTransform->data + 8))[15] == 1.0f);
    pwd->m_bSourceAlpha = 51;
    CHECK_EQ(pSWR->OnSourceConstantAlphaUpdated(), S_OK);
    CHECK(pSWR->m_dirty & SWR_DIRTY_ALPHA);
    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(pSWR->Validate(), S_OK);
    pOpacity = LastCommand(MilCmdDoubleResource, pSWR->m_pOpacity->GetHandle(), first);
    CHECK(pOpacity && ((const MILCMD_DOUBLERESOURCE *)pOpacity->data)->Value == 0.5 * 0.2);

    pModel->Release();
    pSWR->Release();
    CHECK_EQ(pwd->m_swrs.GetCount(), 0);
    CHECK_EQ(pwd->m_cPrimaryRefs, 0);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), cBase);
    ReleaseInterface(pwd->m_pGdiSurface);
    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
}

// An owned window's SWR is a child of its owner's: its root visual draws the owned window's tree, at its offset
// from the owner.
TEST(CSecondaryWindowRepresentation_OwnedWindows)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    CWindowData *pOwner = CreateLiveRecord();
    CTopLevelWindow *pOwnerWindow = CreateWindowVisual(pOwner);
    const UINT cAfterOwner = FakeDwmcore::CountLiveHandles();
    CWindowData *pOwned = CreateLiveRecord();
    pOwned->m_hwnd = (HWND)0x5678;
    OffsetRect(&pOwned->m_rcVisual, 30, 40);
    CTopLevelWindow *pOwnedWindow = CreateWindowVisual(pOwned);
    pOwned->m_pOwner = pOwner;
    const UINT cBase = FakeDwmcore::CountLiveHandles();

    TestListener listener;
    CSecondaryWindowRepresentation *pSWR = nullptr;
    CHECK_EQ(CSecondaryWindowRepresentation::Create(0, &listener, pOwner, &pSWR), S_OK);
    CHECK_EQ(pSWR->OnEligibleOwnedWindowAddedOrRemoved(pOwned, true), S_OK);
    CHECK_EQ(pSWR->m_owned.GetCount(), 1);
    CSecondaryWindowRepresentation *pChild = pSWR->m_owned[0];
    CHECK(pSWR->m_pRootVisual && pChild->m_pRootVisual);
    CHECK_EQ(pSWR->m_pRootVisual->m_children.GetCount(), 1);
    CHECK(pSWR->m_pRootVisual->m_children.GetAt(0) == pChild->m_pRootVisual);
    CHECK_EQ(pChild->m_flags, (UINT)SWRUsage::OwnedWindow);
    CHECK_EQ(pChild->m_pRootVisual->m_offset.x, 30);
    CHECK_EQ(pChild->m_pRootVisual->m_offset.y, 40);
    CHECK(listener.cInvalidated > 0);

    CHECK_EQ(pSWR->Validate(), S_OK);
    CHECK_EQ(pSWR->m_dirty, 0);
    CHECK_EQ(pChild->m_dirty, 0);
    CHECK(RenderDataHasRecord(pChild->m_pRootVisual, MilDrawVisualTree));
    CHECK(RenderDataHasRecord(pSWR->m_pRootVisual, MilDrawVisualTree));
    CHECK_EQ(pOwned->m_swrs.GetCount(), 1);

    // The owned window moves.
    OffsetRect(&pOwned->m_rcVisual, 5, 0);
    pSWR->OnWindowOffsetUpdated();
    CHECK_EQ(pChild->m_pRootVisual->m_offset.x, 35);

    // Removing the last owned window drops the root visual.
    CHECK_EQ(pSWR->OnEligibleOwnedWindowAddedOrRemoved(pOwned, false), S_OK);
    CHECK_EQ(pSWR->m_owned.GetCount(), 0);
    CHECK(!pSWR->m_pRootVisual);
    CHECK_EQ(pOwned->m_swrs.GetCount(), 0);
    pSWR->Release();
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), cBase);

    pOwned->m_pOwner = nullptr;
    DestroyWindowVisual(pOwnedWindow, pOwned, cAfterOwner);
    DestroyWindowVisual(pOwnerWindow, pOwner, theme.m_cBaseHandles);
}

// A snapshot: a clone of the window over a copy of its record; the window becomes its snapshot's representation.
TEST(CWindowSnapshot_FreezesWindow)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    CWindowData *pwd = CreateLiveRecord();
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);
    const UINT cBase = FakeDwmcore::CountLiveHandles();

    CHECK_EQ(pwd->SnapshotWindow(), S_OK);
    CWindowSnapshot *pSnapshot = pwd->m_pSnapshot;
    CHECK(pSnapshot != nullptr);
    CHECK_EQ(pwd->GetIdealWindowRepresentationType(), WindowRepresentationSnapshot);
    CWindowData *pCopy = pSnapshot->m_pData;
    CHECK(pCopy->m_pTopLevel == pSnapshot->m_pWindow);
    CHECK(pSnapshot->m_pWindow != pWindow);
    CHECK(pSnapshot->m_pWindow->m_pWindowData == pCopy);
    CHECK(memcmp(&pCopy->m_rcVisual, &pwd->m_rcVisual, sizeof(RECT)) == 0);
    CHECK(memcmp(&pCopy->m_margClientRaw, &pwd->m_margClientRaw, sizeof(MARGINS)) == 0);
    CHECK_EQ(pCopy->m_hwnd, pwd->m_hwnd);
    CHECK(!pCopy->IsSimpleClientArea());
    CHECK(pwd->m_flags0 & WD0_FOREGROUND);      // restored
    CHECK(!(pwd->m_flags1 & WD1_IN_FLIP3D));

    // A thumbnail-style SWR now shows the snapshot.
    TestListener listener;
    CSecondaryWindowRepresentation *pSWR = nullptr;
    CHECK_EQ(CSecondaryWindowRepresentation::Create(0, &listener, pwd, &pSWR), S_OK);
    CHECK_EQ(pSWR->GetRepresentationType(), WindowRepresentationSnapshot);
    CHECK(pSWR->GetSourceWindowData() == pwd);
    CHECK_EQ(pSWR->GetThumbnailType(), THUMBNAIL_TYPE_SNAPSHOT);
    CHECK_EQ(pwd->m_swrs.GetCount(), 1);
    pSWR->Release();
    CHECK_EQ(pwd->m_swrs.GetCount(), 0);

    // The clone took the source's mesh resources (docs/CTopLevelWindow.md, open question 12), so the handles only
    // balance once the window is gone.
    pwd->ClearSnapshot(false, false);
    CHECK(!pwd->m_pSnapshot);
    CHECK(FakeDwmcore::CountLiveHandles() <= cBase);
    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
}

// BUG FIX (udwm.md §16.23): a snapshot is rendered as Flip3D shows the window (inactive, Flip3D frame), except a
// closing window's, which keeps the window's own frame for its close animation.
TEST(CWindowSnapshot_ClosingWindowKeepsFrame)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    CWindowData *pwd = CreateLiveRecord();
    CTopLevelWindow *pWindow = CreateWindowVisual(pwd);
    const UINT c_look = CTLW_STYLE_ACTIVE | CTLW_STYLE_FLIP3D;
    CHECK_EQ(pWindow->m_dwStyle & c_look, (UINT)CTLW_STYLE_ACTIVE);

    // A minimizing window's snapshot: as Flip3D shows it.
    CHECK_EQ(pwd->SnapshotWindow(), S_OK);
    CHECK_EQ(pWindow->m_dwStyle & c_look, (UINT)CTLW_STYLE_FLIP3D);
    pwd->ClearSnapshot(false, false);
    pwd->OnWindowStyleUpdated();
    CHECK_EQ(pWindow->RenderRecursive(), S_OK);
    CHECK_EQ(pWindow->m_dwStyle & c_look, (UINT)CTLW_STYLE_ACTIVE);

    // A closing window's: its own frame, its flags untouched.
    pwd->m_flags0 |= WD0_SPRITE_DESTROY_PENDING;
    CHECK_EQ(pwd->SnapshotWindow(), S_OK);
    CHECK(pwd->m_pSnapshot != nullptr);
    CHECK_EQ(pWindow->m_dwStyle & c_look, (UINT)CTLW_STYLE_ACTIVE);
    CHECK(pwd->m_flags0 & WD0_FOREGROUND);
    CHECK(!(pwd->m_flags1 & WD1_IN_FLIP3D));
    pwd->m_flags0 &= ~WD0_SPRITE_DESTROY_PENDING;

    pwd->ClearSnapshot(false, false);
    DestroyWindowVisual(pWindow, pwd, theme.m_cBaseHandles);
}

// Synthetic spinner frames (the Windows 10 theme lacks the DWMWindow strip).
static void MakeSpinnerFrames()
{
    for (UINT i = 0; i < 18; i++)
    {
        CBitmapSource *pBitmap = nullptr;
        MakeBitmap(16, 16, &pBitmap);
        CHECK_EQ(CWindowIconic::s_rgpBitmapPendingImages.Add(pBitmap), S_OK);
    }
}

// The iconic thumbnail protocol: request (spinner), the app's bitmap (scaled into the ideal size), and the
// timeout.
TEST(CIconicBitmapRegistry_ThumbnailBitmaps)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    MakeSpinnerFrames();
    CDesktopManager *pDesk = Desk();
    CIconicBitmapRegistry *pRegistry = pDesk->m_pIconicRegistry;
    CHECK_EQ(pRegistry->Init(), S_OK);
    MEMORYSTATUSEX memory = { sizeof(memory) };
    GlobalMemoryStatusEx(&memory);
    if (memory.ullTotalPhys > 0x100000000ull)
        CHECK(pRegistry->m_cMaxBitmaps > 13);     // the 64-bit budget (udwm.md §16.2)
    pDesk->m_fIconicRequestsPending = true;        // there is no event thread to wake
    const UINT cBase = FakeDwmcore::CountLiveHandles();

    // A window of this process that supplies iconic bitmaps.
    HWND hwnd = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    CWindowData *pwd = CreateRecord();
    pwd->m_hwnd = hwnd;
    pwd->m_flags2 |= WD2_HAS_ICONIC_BITMAP;

    CHECK_EQ(CWindowIconic::Create(pwd, &pwd->m_pIconic, false), S_OK);
    CWindowIconic *pIconic = pwd->m_pIconic;
    CHECK_EQ(pIconic->m_representationType, IconicRepresentationWaiting);
    CHECK(pwd->m_flags2 & WD2_ICONIC_REQUEST_PENDING);
    CHECK_EQ(pRegistry->m_cPending, 1);
    CHECK_EQ(pRegistry->m_requests.GetCount(), 1);
    CHECK_EQ(pIconic->m_rgpFrames.GetCount(), 18);
    CHECK(pIconic->m_pFrameTimeline != nullptr);
    SIZE asked;
    DwmGetIdealIconicThumbnailSize(&asked);
    MSG msg;
    CHECK(PeekMessageW(&msg, hwnd, WM_DWMSENDICONICTHUMBNAIL, WM_DWMSENDICONICTHUMBNAIL, PM_REMOVE));
    CHECK_EQ((UINT)msg.lParam, (UINT)MAKELPARAM(asked.cy, asked.cx));
    CHECK(pIconic->m_pTopLevel->m_flags & CTLW_ICONIC);
    CHECK(pIconic->m_pTopLevel->m_flags & CTLW_ICONICANIMATION);
    CHECK(pIconic->m_pIconicData->m_pIconic == pIconic);
    CHECK(pIconic->m_pCentralImage->m_pBitmap == pIconic->m_rgpFrames[0]);

    // The copy: the ideal thumbnail size plus the frame of a captioned window, at the window's position.
    SIZE ideal;
    DwmGetIdealIconicThumbnailSize(&ideal);
    RECT rcFrame = {};
    AdjustWindowRectEx(&rcFrame, pIconic->m_pIconicData->m_dwStyle, FALSE, 0);
    const RECT &rcCopy = pIconic->m_pIconicData->m_rcVisual;
    CHECK_EQ(rcCopy.left, 100);
    CHECK_EQ(rcCopy.right - rcCopy.left, ideal.cx + rcFrame.right - rcFrame.left);
    CHECK_EQ(rcCopy.bottom - rcCopy.top, ideal.cy + rcFrame.bottom - rcFrame.top);
    CHECK(pIconic->m_pIconicData->m_dwStyle & WS_CAPTION);
    CHECK(!(pIconic->m_pIconicData->m_dwStyle & WS_MINIMIZE));

    // The spinner advances with the clock (18 frames in 0.54 s).
    SetGlobalTime(0.1);
    CHECK_EQ(pIconic->OnGlobalTimeUpdated(), S_OK);
    CHECK(pIconic->m_pCentralImage->m_pBitmap == pIconic->m_rgpFrames[3]);

    // The wrong process or a short buffer is refused; a bitmap twice the ideal size is scaled down to it.
    const UINT cxBitmap = 2 * ideal.cx, cyBitmap = 2 * ideal.cy;
    const SIZE_T cbPixels = 4 * (SIZE_T)cxBitmap * cyBitmap;
    void *pvPixels = WPF::g_pProcessHeap->AllocClear(cbPixels);
    DWORD pid = GetCurrentProcessId();
    CHECK_EQ(pRegistry->BitmapReceived(pwd, pid + 1, cxBitmap, cyBitmap, pvPixels, cbPixels, DWM_SIT_DISPLAYFRAME),
             E_INVALIDARG);
    CHECK_EQ(pRegistry->BitmapReceived(pwd, pid, cxBitmap, cyBitmap, pvPixels, cbPixels - 1, 0), E_INVALIDARG);
    CHECK_EQ(pRegistry->BitmapReceived(pwd, pid, 0x10000, 0x10000, pvPixels, cbPixels, 0), E_INVALIDARG);
    CHECK_EQ(pRegistry->BitmapReceived(pwd, pid, cxBitmap, cyBitmap, pvPixels, cbPixels, DWM_SIT_DISPLAYFRAME), S_OK);
    WPF::g_pProcessHeap->Free(pvPixels);
    CBitmapSource *pBitmap = pwd->m_pIconicBitmap;
    CHECK(pBitmap != nullptr);
    if (pBitmap)
    {
        CHECK_EQ(pBitmap->m_cx, ideal.cx);
        CHECK_EQ(pBitmap->m_cy, ideal.cy);
    }
    CHECK(pwd->m_flags2 & WD2_ICONIC_DISPLAYFRAME);
    CHECK(!(pwd->m_flags2 & WD2_ICONIC_REQUEST_PENDING));
    CHECK_EQ(pRegistry->m_cPending, 0);
    CHECK_EQ(pRegistry->m_cInUse, 1);
    CHECK_EQ(pRegistry->m_idleBitmaps.GetCount(), 0);
    CHECK_EQ(pRegistry->m_requests.GetCount(), 0);
    CHECK_EQ(pIconic->m_representationType, IconicRepresentationBitmap);
    CHECK(pIconic->m_pBitmap == pBitmap);
    CHECK(pIconic->m_pCentralImage->m_pBitmap == pBitmap);
    CHECK(!pIconic->m_pFrameTimeline);
    CHECK(!(pIconic->m_pTopLevel->m_flags & CTLW_ICONICANIMATION));
    CHECK_EQ(rcCopy.right - rcCopy.left, ideal.cx + rcFrame.right - rcFrame.left);

    // An SWR of the window shows the iconic representation.
    TestListener listener;
    CSecondaryWindowRepresentation *pSWR = nullptr;
    CHECK_EQ(CSecondaryWindowRepresentation::Create(0, &listener, pwd, &pSWR), S_OK);
    CHECK_EQ(pSWR->GetRepresentationType(), WindowRepresentationIconic);
    CHECK_EQ(pSWR->GetThumbnailType(), THUMBNAIL_TYPE_ICONIC_BITMAP);
    CHECK_EQ(RefCount(pIconic), 2);
    pSWR->Release();
    CHECK_EQ(RefCount(pIconic), 1);

    // Invalidated: asked again (the bitmap stays until the answer). PORT10: an application that is not DPI aware is asked
    // in its own pixels, whatever the session's DPI (here, twice 96).
    const DWORD dpiOld = pDesk->m_dpiX;
    pDesk->m_dpiX = 192;
    pwd->m_dpi.dpiWindow = 96;
    pDesk->m_fIconicRequestsPending = true;
    CHECK_EQ(pRegistry->InvalidateBitmaps(pwd, pid), S_OK);
    CHECK(PeekMessageW(&msg, hwnd, WM_DWMSENDICONICTHUMBNAIL, WM_DWMSENDICONICTHUMBNAIL, PM_REMOVE));
    CHECK_EQ((UINT)msg.lParam, (UINT)MAKELPARAM(MulDiv(ideal.cy, 1, 2), MulDiv(ideal.cx, 1, 2)));
    pDesk->m_dpiX = dpiOld;
    pwd->m_dpi = {};
    CHECK_EQ(pRegistry->m_requests.GetCount(), 1);
    CHECK(pwd->m_pIconicBitmap == pBitmap);

    // No answer within 10 s: the window shows its icon.
    SetGlobalTime(20.0);
    CHECK_EQ(pRegistry->ProcessTick(), S_OK);
    CHECK_EQ(pRegistry->m_requests.GetCount(), 0);
    CHECK(!pDesk->m_fIconicRequestsPending);
    CHECK(pwd->m_flags2 & WD2_ICONIC_REQUEST_EXPIRED);
    CHECK(!pwd->m_pIconicBitmap);
    CHECK_EQ(pRegistry->m_cInUse, 0);
    CHECK_EQ(pIconic->m_representationType, IconicRepresentationIcon);
    CHECK(pIconic->m_pCentralImage->m_pBitmap != nullptr);

    // What CWindowData::RemoveSecondaryWindowRepresentation and CWindowList::ImmediateDestroyWindow do.
    if (!pIconic->Release())
    {
        pRegistry->IconicRepresentationDestroyed(pwd);
        pwd->m_pIconic = nullptr;
    }
    pRegistry->WindowDestroyed(pwd);
    CHECK_EQ(pRegistry->m_cPending, 0);
    CHECK_EQ(pRegistry->m_idleBitmaps.GetCount(), 0);
    FreeWindowData(pwd);
    DestroyWindow(hwnd);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), cBase);
    CWindowIconic::CleanupThemeStatics();
    pDesk->m_fIconicRequestsPending = false;
}

// PORT10, OpenDWM 1.5: an immersive window's iconic is the logo the shell draws on the window's colour. The shell names
// the window it is asked through; the request carries the window and the plate's size; the plate's first pixel is the
// colour, which the shell can also set alone; the logo is centred at the ideal size. Windows 7 knows no immersive window.
TEST(CIconicBitmapRegistry_ImmersiveLogo)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    MakeSpinnerFrames();
    Platform::SetOsBuildForTests(Platform::c_build10240);
    CDesktopManager *pDesk = Desk();
    CIconicBitmapRegistry *pRegistry = pDesk->m_pIconicRegistry;
    CHECK_EQ(pRegistry->Init(), S_OK);
    pDesk->m_fIconicRequestsPending = true;
    DWORD dpiOld = pDesk->m_dpiX;
    pDesk->m_dpiX = 144;
    const DWORD pid = GetCurrentProcessId();

    HWND hwnd = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    HWND hwndShell = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    HWND hwndNotify = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    FakeWindow window(hwnd);
    window.m_exStyle2 = c_dwExStyle2Immersive;
    fixture.Create(window);
    CWindowData *pwd = window.Data();
    CHECK(pwd->IsImmersiveWindow());
    Platform::SetOsBuildForTests(Platform::c_buildWin7Sp1);
    CHECK(!pwd->IsImmersiveWindow());
    Platform::SetOsBuildForTests(Platform::c_build10240);

    // The notify window counts only while it is the shell's process's.
    MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICNOTIFYWINDOW notify = { DWMCMD_OPENDWM_SETIMMERSIVEICONICNOTIFYWINDOW, hwndNotify };
    CHECK_EQ(fixture.m_pList->ProcessAsyncDwmMessage(notify.Type, &notify, sizeof(notify), false), S_OK);
    CHECK(!pRegistry->m_hwndImmersiveNotify);
    fixture.m_pList->m_hwndShell = hwndShell;
    CHECK(fixture.m_pList->ProcessAsyncDwmMessage(notify.Type, &notify, sizeof(notify) - 1, false) != S_OK);
    CHECK(!pRegistry->m_hwndImmersiveNotify);
    CHECK_EQ(fixture.m_pList->ProcessAsyncDwmMessage(notify.Type, &notify, sizeof(notify), false), S_OK);
    CHECK(pRegistry->m_hwndImmersiveNotify == hwndNotify);

    // The request goes to the shell's window: the window, the plate 30 pixels at 96 DPI plus 2, both ways.
    CHECK_EQ(CWindowIconic::Create(pwd, &pwd->m_pIconic, false), S_OK);
    CWindowIconic *pIconic = pwd->m_pIconic;
    CHECK_EQ(pIconic->m_representationType, IconicRepresentationWaiting);
    MSG msg;
    CHECK(!PeekMessageW(&msg, hwnd, WM_DWMSENDICONICTHUMBNAIL, WM_DWMSENDICONICTHUMBNAIL, PM_REMOVE));
    CHECK(PeekMessageW(&msg, hwndNotify, WM_DWMSENDICONICTHUMBNAIL, WM_DWMSENDICONICTHUMBNAIL, PM_REMOVE));
    CHECK(msg.wParam == (WPARAM)hwnd);
    CHECK_EQ((UINT)msg.lParam, (UINT)MAKELPARAM(47, 47));

    // The logo on its plate: another process is refused; the first pixel is the colour; the logo is centred on it at
    // the ideal size.
    const UINT cxLogo = 47;
    const SIZE_T cbLogo = 4 * (SIZE_T)cxLogo * cxLogo;
    BYTE *pbLogo = (BYTE *)WPF::g_pProcessHeap->AllocClear(cbLogo);
    pbLogo[0] = 0x33;
    pbLogo[1] = 0x22;
    pbLogo[2] = 0x11;
    pbLogo[3] = 0xFF;
    CHECK_EQ(pRegistry->BitmapReceived(pwd, pid + 1, cxLogo, cxLogo, pbLogo, cbLogo, 0), E_INVALIDARG);
    CHECK(!(pwd->m_flags4 & WD4_IMMERSIVE_ICONIC_COLOR));
    UINT first = FakeDwmcore::GetCallCount();
    CHECK_EQ(pRegistry->BitmapReceived(pwd, pid, cxLogo, cxLogo, pbLogo, cbLogo, 0), S_OK);
    WPF::g_pProcessHeap->Free(pbLogo);
    CHECK(pwd->m_flags4 & WD4_IMMERSIVE_ICONIC_COLOR);
    CHECK_EQ(pwd->m_crImmersiveIconic, RGB(0x11, 0x22, 0x33));
    CHECK_EQ(pIconic->m_representationType, IconicRepresentationBitmap);
    CHECK(pIconic->m_pCentralImage->m_pBitmap == pwd->m_pIconicBitmap);
    SIZE ideal;
    DwmGetIdealIconicThumbnailSize(&ideal);
    RECT rcFrame = {};
    AdjustWindowRectEx(&rcFrame, pIconic->m_pIconicData->m_dwStyle, FALSE, 0);
    const RECT &rcCopy = pIconic->m_pIconicData->m_rcVisual;
    CHECK_EQ(rcCopy.right - rcCopy.left, ideal.cx + rcFrame.right - rcFrame.left);
    CHECK_EQ(pIconic->m_pCentralImage->m_insetFromParent.cxLeftWidth, (ideal.cx - (int)cxLogo) / 2);
    CHECK_EQ(pIconic->m_pCentralImage->m_insetFromParent.cyTopHeight, (ideal.cy - (int)cxLogo) / 2);
    const FakeCall *pBrush = LastCommand(MilCmdSolidColorBrush, 0, first);
    CHECK(pBrush != nullptr);
    if (pBrush)
    {
        const MILCMD_SOLIDCOLORBRUSH *pCmd = (const MILCMD_SOLIDCOLORBRUSH *)pBrush->data;
        CHECK(fabsf(pCmd->Color.r - 0x11 / 255.0f) < 1e-6f && fabsf(pCmd->Color.b - 0x33 / 255.0f) < 1e-6f);
    }

    // The shell's colour alone: kept and drawn for an immersive window, not for another; an unknown window is no
    // error, as 10240's.
    MILCMD_DWM_REDIRECTION_SETIMMERSIVEICONICDEFAULTCOLOR color = { DWMCMD_OPENDWM_SETIMMERSIVEICONICCOLOR, hwnd,
                                                                    RGB(0x44, 0x55, 0x66) };
    LONG hrReply = E_FAIL;
    UINT cbReply = 0;
    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(color.Type, &color, sizeof(color), false, pid, nullptr, &hrReply,
                                                    &cbReply), S_OK);
    CHECK_EQ(hrReply, S_OK);
    CHECK_EQ(pwd->m_crImmersiveIconic, RGB(0x44, 0x55, 0x66));
    pBrush = LastCommand(MilCmdSolidColorBrush, 0, first);
    CHECK(pBrush && fabsf(((const MILCMD_SOLIDCOLORBRUSH *)pBrush->data)->Color.g - 0x55 / 255.0f) < 1e-6f);
    window.m_exStyle2 = 0;
    color.crColor = RGB(1, 2, 3);
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(color.Type, &color, sizeof(color), false, pid, nullptr, &hrReply,
                                                    &cbReply), S_OK);
    CHECK_EQ(hrReply, S_OK);
    CHECK_EQ(pwd->m_crImmersiveIconic, RGB(0x44, 0x55, 0x66));
    color.hwnd = hwndNotify;
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(color.Type, &color, sizeof(color), false, pid, nullptr, &hrReply,
                                                    &cbReply), S_OK);
    CHECK_EQ(hrReply, S_OK);

    if (!pIconic->Release())
    {
        pRegistry->IconicRepresentationDestroyed(pwd);
        pwd->m_pIconic = nullptr;
    }
    fixture.Destroy(window);
    fixture.m_pList->m_hwndShell = nullptr;
    DestroyWindow(hwnd);
    DestroyWindow(hwndShell);
    DestroyWindow(hwndNotify);
    CWindowIconic::CleanupThemeStatics();
    pDesk->m_fIconicRequestsPending = false;
    pDesk->m_dpiX = dpiOld;
    Platform::SetOsBuildForTests(Platform::GetRealOsBuild());
}

// The budget: over it, a window that has no bitmap and no request cannot take one and shows its icon.
TEST(CIconicBitmapRegistry_Budget)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    MakeSpinnerFrames();
    CDesktopManager *pDesk = Desk();
    CIconicBitmapRegistry *pRegistry = pDesk->m_pIconicRegistry;
    pRegistry->m_cMaxBitmaps = 1;
    pDesk->m_fIconicRequestsPending = true;

    CWindowData *pFirst = CreateRecord();
    pFirst->m_flags2 |= WD2_HAS_ICONIC_BITMAP;
    CWindowData *pSecond = CreateRecord();
    pSecond->m_hwnd = (HWND)0x5678;
    pSecond->m_flags2 |= WD2_HAS_ICONIC_BITMAP;
    CHECK_EQ(CWindowIconic::Create(pFirst, &pFirst->m_pIconic, false), S_OK);
    CHECK_EQ(CWindowIconic::Create(pSecond, &pSecond->m_pIconic, false), S_OK);
    CHECK_EQ(pFirst->m_pIconic->m_representationType, IconicRepresentationWaiting);
    CHECK_EQ(pSecond->m_pIconic->m_representationType, IconicRepresentationIcon);
    CHECK_EQ(pRegistry->m_cPending, 1);

    CWindowData *rgpWindows[2] = { pFirst, pSecond };
    for (CWindowData *pwd : rgpWindows)
    {
        if (!pwd->m_pIconic->Release())
            pRegistry->IconicRepresentationDestroyed(pwd);
        pwd->m_pIconic = nullptr;
        pRegistry->WindowDestroyed(pwd);
        FreeWindowData(pwd);
    }
    CHECK_EQ(pRegistry->m_cPending, 0);
    CHECK_EQ(pRegistry->m_requests.GetCount(), 0);
    CWindowIconic::CleanupThemeStatics();
    pDesk->m_fIconicRequestsPending = false;
}

// The window transitions: show (fade and tilt in), minimize to the taskbar button and restore, and the
// fallbacks without a button.
TEST(CTopLevelWindow3D_Transitions)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    CDesktopManager *pDesk = Desk();
    pDesk->m_bMinAnimateEnabled = 1;
    pDesk->m_maxConcurrentTransitions = 10;
    pDesk->m_animTuning[0] = 0.0f;  // the CDesktopManager constructor's values
    pDesk->m_animTuning[1] = 1.0f;
    pDesk->m_animTuning[2] = 0.0f;
    pDesk->m_animTuning[3] = 0.85f;
    pDesk->m_animTuning[4] = 5.0f;
    pDesk->m_animTuning[5] = 8.0f;
    pDesk->m_animTuning[6] = -4.0f;
    pDesk->m_animTuning[7] = 0.6f;
    pDesk->m_animTuning[8] = 0.3f;
    CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureAnimatedTransitions, true);
    bool fDirty;

    FakeWindow window((HWND)0x100, { 100, 50, 500, 350 });
    window.m_style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    UINT first = FakeDwmcore::GetCallCount();
    fixture.Create(window);
    CWindowData *pwd = window.Data();
    CTopLevelWindow3D *p3D = pwd->m_p3D;
    CTopLevelWindow *pWindow = pwd->m_pTopLevel;

    // Shown with a transition: the window's own visual waits, the 3D visual sits right above it.
    CHECK_EQ(p3D->m_animation, CTopLevelWindow3D::AnimationShow);
    CHECK(p3D->m_pTimeline != nullptr);
    CHECK_EQ(pDesk->m_cWindowTransitions, 1);
    CHECK(!(pWindow->m_pContentVisual->m_stateFlags & VISUAL_STATE_CONNECTED));
    CHECK_EQ(p3D->m_offset3D.x, 100);
    CHECK(p3D->GetParent() == pDesk->m_pSceneRootVisual);
    const FakeCall *pPriority = LastCommand(MilCmdPartitionSetTuningScheme, 0, first);
    CHECK(pPriority && ((const UINT *)pPriority->data)[1] == 1 && ((const UINT *)pPriority->data)[2] == 1);

    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    CSecondaryWindowRepresentation *pSWR = p3D->m_pSWR;
    CHECK(pSWR != nullptr);
    CHECK_EQ(pSWR->m_flags, (UINT)(SWRUsage::Model3D | SWRUsage::AmbientLight | SWRUsage::ForceLive |
                                   SWRUsage::WithoutShadow));
    CHECK_EQ(pSWR->GetRepresentationType(), WindowRepresentationLive);
    CHECK(RenderDataHasRecord(p3D, MilDrawScene3D));
    CHECK(LastCommand(MilCmdMatrixCamera, p3D->m_pCamera->GetHandle(), first) != nullptr);
    // The frame lays itself out in the same pass (after the SWR read its margins); the next frame has the final
    // ones.
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.0, &fDirty), S_OK);
    CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    const FakeCall *pScene = LastCommand(MilCmdScene3D, p3D->m_pScene->GetHandle(), first);
    CHECK(pScene != nullptr);
    if (pScene)
    {
        const TestScene3D *pCmd = (const TestScene3D *)pScene->data;
        RECT rc = pSWR->GetRelativeWindowRect();
        CHECK_EQ(pCmd->Viewport.X, 100 + rc.left);
        CHECK_EQ(pCmd->Viewport.Width, rc.right - rc.left);
        CHECK_EQ(pCmd->hCamera, p3D->m_pCamera->GetHandle());
        CHECK_EQ(pCmd->hModel, pSWR->m_pModel3DGroup->GetHandle());
    }
    // At rest (z = 0: the end of a show, the start of a close) the window fills its viewport exactly, so handing over
    // to the window's own visual does not jump, and it lies well inside the view volume, away from the near plane
    // (depth 0). BUG FIX: the original's camera drew it at 1/1.01 of its size, 0.01 behind the near plane.
    const FakeCall *pCamera = LastCommand(MilCmdMatrixCamera, p3D->m_pCamera->GetHandle(), first);
    CHECK(pCamera != nullptr);
    if (pScene && pCamera)
    {
        const TestScene3D *pCmd = (const TestScene3D *)pScene->data;
        const TestMatrixCamera *pCam = (const TestMatrixCamera *)pCamera->data;
        for (int corner = 0; corner < 4; corner++)
        {
            bool fRight = (corner & 1) != 0, fBottom = (corner & 2) != 0;
            float clip[4];
            ProjectThroughCamera(pCam, (float)(pCmd->Viewport.X + (fRight ? pCmd->Viewport.Width : 0.0)),
                                 (float)(pCmd->Viewport.Y + (fBottom ? pCmd->Viewport.Height : 0.0)), 0.0f, clip);
            CHECK_NEAR(clip[0] / clip[3], fRight ? 1.0 : -1.0, 1e-5);
            CHECK_NEAR(clip[1] / clip[3], fBottom ? -1.0 : 1.0, 1e-5);
            CHECK(clip[2] / clip[3] > 0.25f && clip[2] / clip[3] < 1.0f);
        }
    }
    // The model group starts with the shared ambient light; at t = 0 the window is transparent.
    const FakeCall *pGroup = LastCommand(MilCmdModel3DGroup, pSWR->m_pModel3DGroup->GetHandle(), first);
    CHECK(pGroup && ((const TestModel3DGroup *)pGroup->data)->rgChildren[0] == pDesk->m_pSharedAmbientLight->GetHandle());
    CHECK_EQ(pSWR->m_opacity, 0.0);

    // Halfway (easing 1 = sqrt) and at the end, which brings the window's own visual back.
    SetGlobalTime(0.0625);
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.0, &fDirty), S_OK);
    CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    CHECK_NEAR(pSWR->m_opacity, 0.5, 1e-6);
    SetGlobalTime(0.3);
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.0, &fDirty), S_OK);
    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    CHECK(!p3D->m_pTimeline);
    CHECK_EQ(p3D->m_animation, CTopLevelWindow3D::AnimationNone);
    CHECK(!p3D->m_pSWR && !p3D->m_pScene && !p3D->m_pCamera);
    CHECK_EQ(pDesk->m_cWindowTransitions, 0);
    CHECK(pWindow->m_pContentVisual->m_stateFlags & VISUAL_STATE_CONNECTED);
    pPriority = LastCommand(MilCmdPartitionSetTuningScheme, 0, first);
    CHECK(pPriority && ((const UINT *)pPriority->data)[2] == 0);

    // Minimized toward the taskbar button: halfway the rectangle has moved half way to 0.6 of the button's width,
    // standing on its top edge.
    RECT rcButton = { 500, 1040, 560, 1080 };
    FakeUser32::s_rcMinimize = rcButton;
    pwd->m_dwStyle |= WS_MINIMIZE;
    SetGlobalTime(1.0);
    CHECK_EQ(p3D->OnWindowStyleUpdated(), S_OK);
    CHECK_EQ(p3D->m_animation, CTopLevelWindow3D::AnimationMinimize);
    CHECK(memcmp(&p3D->m_rcMinimize, &rcButton, sizeof(RECT)) == 0);
    SetGlobalTime(1.125);
    CHECK_EQ(CDesktopManagerTestAccess::UpdateGlobalTime(0.0, &fDirty), S_OK);
    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    pScene = p3D->m_pScene ? LastCommand(MilCmdScene3D, p3D->m_pScene->GetHandle(), first) : nullptr;
    CHECK(pScene != nullptr);
    if (pScene)
    {
        RECT rc = p3D->m_pSWR->GetRelativeWindowRect();
        float x = (float)(rc.left + 100), y = (float)(rc.top + 50);
        float cx = (float)(rc.right - rc.left), cy = (float)(rc.bottom - rc.top);
        float finalCx = 60 * 0.6f;
        float finalCy = finalCx * (cy / cx);
        float finalX = finalCx * 0.3f + 500.0f;
        float finalY = 1040.0f - finalCy;
        const TestScene3D *pCmd = (const TestScene3D *)pScene->data;
        CHECK_NEAR(pCmd->Viewport.X, (double)x + (double)(x * 0.5f + finalX * 0.5f - x), 1e-3);
        CHECK_NEAR(pCmd->Viewport.Y, (double)y + (double)(y * 0.5f + finalY * 0.5f - y), 1e-3);
    }
    CHECK_NEAR(p3D->m_pSWR->m_opacity, 0.5 * 0.85, 1e-6);

    // Restoring takes the restore path; without a button it is not animated.
    FakeUser32::s_rcMinimize = RECT();
    pwd->m_dwStyle &= ~WS_MINIMIZE;
    CHECK_EQ(p3D->OnWindowStyleUpdated(), S_OK);
    CHECK(!p3D->m_pTimeline);
    CHECK(pWindow->m_pContentVisual->m_stateFlags & VISUAL_STATE_CONNECTED);
    // ... and a minimize without a button fades out like a close.
    pwd->m_dwStyle |= WS_MINIMIZE;
    CHECK_EQ(p3D->OnWindowStyleUpdated(), S_OK);
    CHECK_EQ(p3D->m_animation, CTopLevelWindow3D::AnimationDestroy);
    pwd->m_dwStyle &= ~WS_MINIMIZE;
    CHECK_EQ(p3D->ShowWindow(false, false), S_OK);
    CHECK(!p3D->m_pTimeline);

    // Closing: the window fades out first, so the sprite is not destroyed at once.
    CHECK_EQ(p3D->ShowWindow(true, false), S_OK);
    bool fImmediate = true;
    CHECK_EQ(p3D->BeginDestroySprite(&fImmediate), S_OK);
    CHECK(!fImmediate);
    CHECK_EQ(p3D->m_animation, CTopLevelWindow3D::AnimationDestroy);
    CHECK_EQ(p3D->ShowWindow(false, false), S_OK);

    pDesk->m_bMinAnimateEnabled = 0;
    fixture.Destroy(window);
    ReleaseInterface(pDesk->m_pSharedAmbientLight);
    CHECK_EQ(pDesk->m_cWindowTransitions, 0);
    CHECK_EQ(pDesk->m_globalTimeVisuals.GetCount(), 0);
    CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureAnimatedTransitions, false);
}

// BUG FIX (udwm.md §16.23): a closing window with DX content gets a snapshot for its close animation. The record is
// marked as closing first, so the snapshot keeps the window's frame instead of Flip3D's.
TEST(CWindowList_CloseSnapshotKeepsFrame)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    CDesktopManager *pDesk = Desk();
    pDesk->m_bMinAnimateEnabled = 1;
    pDesk->m_maxConcurrentTransitions = 10;
    CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureAnimatedTransitions, true);

    FakeWindow window((HWND)0x100, { 100, 50, 500, 350 });
    window.m_style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    fixture.Create(window);
    CWindowData *pwd = window.Data();
    CTopLevelWindow *pWindow = pwd->m_pTopLevel;
    pwd->m_flags1 |= WD1_DXCONTENT;
    CHECK_EQ(pDesk->m_pSceneRootVisual->RenderRecursive(), S_OK);
    CHECK(!(pWindow->m_dwStyle & CTLW_STYLE_FLIP3D));

    CHECK_EQ(fixture.m_pList->DestroySprite(&window), S_OK);
    CHECK(pwd->m_flags0 & WD0_SPRITE_DESTROY_PENDING);
    CHECK_EQ(pwd->m_p3D->m_animation, CTopLevelWindow3D::AnimationDestroy);
    CHECK(pwd->m_pSnapshot != nullptr);
    CHECK(!(pWindow->m_dwStyle & CTLW_STYLE_FLIP3D));
    CHECK(!(pwd->m_flags1 & WD1_IN_FLIP3D));

    // The animation's end (here cut short) destroys the sprite, then the window goes.
    CHECK_EQ(pwd->m_p3D->ShowWindow(false, false), S_OK);
    fixture.m_pList->DestroyPendingSprites();
    CHECK_EQ(fixture.m_pList->DestroyWindow(&window), S_OK);
    CHECK_EQ(pDesk->m_cWindowTransitions, 0);

    pDesk->m_bMinAnimateEnabled = 0;
    ReleaseInterface(pDesk->m_pSharedAmbientLight);
    CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureAnimatedTransitions, false);
}

// PORT10 (docs/dcomp-plan.md D5a): a thumbnail shown in an application's DirectComposition tree (10240's
// RegisterSharedThumbnailVisual). Its visual goes under the shared visual (dwmcore's VISUAL_ATTACHTOSHAREDVISUAL, with the
// handle), not into the destination window; it fills its whole rectangle, the application's tree clipping it; the scene
// renders it as a root of its own. The application updates and unregisters it as any thumbnail, by its id, and its
// destruction or the window's takes it out of the shared visual. A registration that fails closes the handle.
TEST(CWindowList_SharedThumbnails)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    FakeWindow source((HWND)0x100);
    FakeWindow destination((HWND)0x200);
    HWND hwndReal = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    CHECK(hwndReal != nullptr);
    destination.m_hwnd = hwndReal;      // GetWindowThreadProcessId names this process
    fixture.Create(source);
    fixture.Create(destination);

    const DWORD pid = GetCurrentProcessId();
    LARGE_INTEGER id;
    id.HighPart = (LONG)pid;
    id.LowPart = 2;
    DWM_THUMBNAIL_PROPERTIES properties = {};
    properties.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE;
    properties.rcDestination = { 0, 0, 482, 192 };
    properties.fVisible = TRUE;
    auto isOpen = [](HANDLE h) { DWORD dwFlags; return GetHandleInformation(h, &dwFlags) != FALSE; };

    // Refused, each with its handle closed: a desktop thumbnail (not kept), an unknown source, another process's id.
    HANDLE hRefused = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK_EQ(fixture.m_pList->RegisterSharedThumbnailVisual(hwndReal, (HWND)0x100, TRUE, FALSE, properties, id, hRefused),
             E_NOTIMPL);
    CHECK(!isOpen(hRefused));
    hRefused = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK(FAILED(fixture.m_pList->RegisterSharedThumbnailVisual(hwndReal, (HWND)0x300, FALSE, FALSE, properties, id,
                                                                 hRefused)));
    CHECK(!isOpen(hRefused));
    LARGE_INTEGER other = id;
    other.HighPart = (LONG)(pid + 1);
    hRefused = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK_EQ(fixture.m_pList->RegisterSharedThumbnailVisual(hwndReal, (HWND)0x100, FALSE, FALSE, properties, other,
                                                            hRefused), E_INVALIDARG);
    CHECK(!isOpen(hRefused));
    CHECK_EQ(fixture.m_pList->m_sharedThumbnails.GetCount(), 0);

    // Registered: the record of a thumbnail, flagged shared, and its visual sent to the shared visual with the handle,
    // which is dwmcore's now.
    HANDLE hVisual = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    UINT first = FakeDwmcore::GetCallCount();
    CHECK_EQ(fixture.m_pList->RegisterSharedThumbnailVisual(hwndReal, (HWND)0x100, FALSE, TRUE, properties, id, hVisual),
             S_OK);
    CHECK(isOpen(hVisual));
    CHECK_EQ(fixture.m_pList->m_sharedThumbnails.GetCount(), 1);
    CHECK_EQ(destination.Data()->m_thumbsOut.GetCount(), 1);
    CHECK_EQ(source.Data()->m_thumbsIn.GetCount(), 1);
    CThumbnailData *pThumbnail = source.Data()->m_thumbsIn[0];
    CHECK(pThumbnail->m_fShared && pThumbnail->m_fNotify);
    CHECK_EQ(pThumbnail->m_id.QuadPart, id.QuadPart);
    CThumbnailVisual *pVisual = pThumbnail->m_pVisual;
    CHECK(pVisual != nullptr);
    if (!pVisual)
        return;
    CHECK(!pVisual->GetParent());
    const FakeCall *pAttach = LastCommand(MilCmdVisualAttachToSharedVisual, pVisual->GetVisualResource()->GetHandle(), first);
    CHECK(pAttach != nullptr);
    if (pAttach)
    {
        CHECK_EQ(pAttach->cb, sizeof(MILCMD_VISUAL_ATTACHTOSHAREDVISUAL));
        CHECK_EQ(((const MILCMD_VISUAL_ATTACHTOSHAREDVISUAL *)pAttach->data)->hShared, (UINT64)hVisual);
    }
    CloseHandle(hVisual);      // dwmcore's, which the fake is not

    // The same id again is refused, and its handle closed.
    hRefused = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK_EQ(fixture.m_pList->RegisterSharedThumbnailVisual(hwndReal, (HWND)0x100, FALSE, FALSE, properties, id, hRefused),
             E_INVALIDARG);
    CHECK(!isOpen(hRefused));
    CHECK_EQ(fixture.m_pList->m_sharedThumbnails.GetCount(), 1);

    // The scene renders it: the source's brush over the whole visual, which the destination window does not clip.
    CDesktopManager *pDesk = Desk();
    CResource *pSavedTarget = pDesk->m_pDesktopRenderTarget;
    pDesk->m_pDesktopRenderTarget = (CResource *)(ULONG_PTR)1;    // only tested for NULL
    pDesk->m_cxMaxTexture = 4096;
    pDesk->m_cyMaxTexture = 4096;
    first = FakeDwmcore::GetCallCount();
    MSG msgDrop;
    while (PeekMessageW(&msgDrop, hwndReal, WM_DWMTHUMBNAILSIZECHANGED, WM_DWMTHUMBNAILSIZECHANGED, PM_REMOVE))
        ;
    CHECK_EQ(fixture.m_pList->RenderSharedThumbnails(), S_OK);
    CHECK_EQ(pVisual->GetDirtyFlags(), 0);
    CHECK(RenderDataHasRecord(pVisual, MilDrawGeometry));
    // Made, with the source's size: no size-changed message, though it asked for them (10240's rule; its shell would
    // make the thumbnail anew).
    CHECK(pVisual->m_pSWR != nullptr);
    CHECK(!PeekMessageW(&msgDrop, hwndReal, WM_DWMTHUMBNAILSIZECHANGED, WM_DWMTHUMBNAILSIZECHANGED, PM_REMOVE));
    const FakeCall *pGeometry = pVisual->m_pGeometry
        ? LastCommand(MilCmdRectangleGeometry, pVisual->m_pGeometry->GetHandle(), first) : nullptr;
    CHECK(pGeometry != nullptr);
    if (pGeometry)
    {
        const MILCMD_RECTANGLEGEOMETRY *pCmd = (const MILCMD_RECTANGLEGEOMETRY *)pGeometry->data;
        CHECK_EQ(pCmd->Rect.X, 0);
        CHECK_EQ(pCmd->Rect.Y, 0);
        CHECK_EQ(pCmd->Rect.Width, 482);
        CHECK_EQ(pCmd->Rect.Height, 192);
    }

    // Updated by its id, as any thumbnail; then rendered again with the new size.
    MILCMD_DWM_REDIRECTION_UPDATETHUMBNAILPROPERTIES update = {};
    update.Type = DWMCMD_UPDATETHUMBNAILPROPERTIES;
    update.id = id;
    update.properties.dwFlags = DWM_TNP_RECTDESTINATION;
    update.properties.rcDestination = { 0, 0, 542, 370 };
    CHECK_EQ(fixture.m_pList->UpdateThumbnailProperties(pid, &update), S_OK);
    CHECK_EQ(pVisual->m_size.cx, 542);
    CHECK_EQ(fixture.m_pList->RenderSharedThumbnails(), S_OK);
    CHECK_EQ(pVisual->GetDirtyFlags(), 0);

    // Unregistered by its id: out of the shared visual.
    const UINT hThumbnailVisual = pVisual->GetVisualResource()->GetHandle();
    MILCMD_DWM_REDIRECTION_UNREGISTERTHUMBNAIL unregister = { DWMCMD_UNREGISTERTHUMBNAIL, id };
    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(fixture.m_pList->UnregisterThumbnail(pid, &unregister), S_OK);
    CHECK(LastCommand(MilCmdVisualDetachFromSharedVisual, hThumbnailVisual, first) != nullptr);
    CHECK_EQ(fixture.m_pList->m_sharedThumbnails.GetCount(), 0);
    CHECK_EQ(destination.Data()->m_thumbsOut.GetCount(), 0);
    CHECK_EQ(source.Data()->m_thumbsIn.GetCount(), 0);

    // The source window's destruction takes another one out too.
    hVisual = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    id.LowPart = 3;
    CHECK_EQ(fixture.m_pList->RegisterSharedThumbnailVisual(hwndReal, (HWND)0x100, FALSE, FALSE, properties, id, hVisual),
             S_OK);
    CloseHandle(hVisual);
    first = FakeDwmcore::GetCallCount();
    fixture.Destroy(source);
    CHECK_EQ(CountCommands(MilCmdVisualDetachFromSharedVisual, first), 1u);
    CHECK_EQ(fixture.m_pList->m_sharedThumbnails.GetCount(), 0);
    CHECK_EQ(destination.Data()->m_thumbsOut.GetCount(), 0);

    pDesk->m_pDesktopRenderTarget = pSavedTarget;
    fixture.Destroy(destination);
    DestroyWindow(hwndReal);
}

// PROTOCOL 1.1 (docs/dcomp-plan.md D5a): a window's thumbnail size before there is a thumbnail (10240's
// QueryWindowThumbnailSourceSize, OpenDWM's 0x4F000014): what DwmQueryThumbnailSourceSize answers once a thumbnail of
// the window exists, with its frame or its client area only. An unknown window is refused; a wrong size too.
TEST(CWindowList_QueryWindowThumbnailSourceSize)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    FakeWindow source((HWND)0x100);
    FakeWindow destination((HWND)0x200);
    HWND hwndReal = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    CHECK(hwndReal != nullptr);
    destination.m_hwnd = hwndReal;
    fixture.Create(source);
    fixture.Create(destination);
    const bool fThumbnails = CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails);
    CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureThumbnails, true);
    const DWORD pid = GetCurrentProcessId();

    // The size before: through the dispatcher, as dwmredir hands it over.
    MILCMD_DWM_REDIRECTION_QUERYWINDOWTHUMBNAILSOURCESIZE query = {};
    query.Type = DWMCMD_OPENDWM_QUERYWINDOWTHUMBNAILSOURCESIZE;
    query.hwnd = (HWND)0x100;
    LONG hrResult = E_FAIL;
    UINT cbReply = 0;
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(DWMCMD_OPENDWM_QUERYWINDOWTHUMBNAILSOURCESIZE, &query, sizeof(query),
                                                    false, pid, nullptr, &hrResult, &cbReply), S_OK);
    CHECK_EQ(hrResult, S_OK);
    CHECK_EQ(cbReply, sizeof(query));
    const SIZE sizeWindow = query.size;
    CHECK(sizeWindow.cx > 0 && sizeWindow.cy > 0);
    query.fSourceClientAreaOnly = TRUE;
    CHECK_EQ(fixture.m_pList->QueryWindowThumbnailSourceSize(&query), S_OK);
    const SIZE sizeClient = query.size;
    CHECK(sizeClient.cx > 0 && sizeClient.cx < sizeWindow.cx && sizeClient.cy < sizeWindow.cy);

    // The size after: a thumbnail of the window says the same, frame and client area.
    MILCMD_DWM_REDIRECTION_REGISTERTHUMBNAIL registration = {};
    registration.Type = DWMCMD_REGISTERTHUMBNAIL;
    registration.id.LowPart = 7;
    registration.id.HighPart = (LONG)pid;
    registration.hwndDestination = hwndReal;
    registration.hwndSource = (HWND)0x100;
    // Its visual cannot be made: nothing stays registered, and the id is free (udwm.md §16.8).
    FakeDwmcore::SetCreateResult(E_OUTOFMEMORY);
    CHECK_EQ(fixture.m_pList->RegisterThumbnail(pid, &registration), E_OUTOFMEMORY);
    FakeDwmcore::SetCreateResult(S_OK);
    CHECK_EQ(source.Data()->m_thumbsIn.GetCount(), 0);
    CHECK_EQ(destination.Data()->m_thumbsOut.GetCount(), 0);
    CHECK_EQ(fixture.m_pList->RegisterThumbnail(pid, &registration), S_OK);
    MILCMD_DWM_REDIRECTION_QUERYTHUMBNAILSOURCESIZE byId = { DWMCMD_QUERYTHUMBNAILSOURCESIZE, registration.id };
    CHECK_EQ(fixture.m_pList->QueryThumbnailSourceSize(pid, &byId), S_OK);
    CHECK_EQ(byId.size.cx, sizeWindow.cx);
    CHECK_EQ(byId.size.cy, sizeWindow.cy);
    MILCMD_DWM_REDIRECTION_UPDATETHUMBNAILPROPERTIES update = {};
    update.Type = DWMCMD_UPDATETHUMBNAILPROPERTIES;
    update.id = registration.id;
    update.properties.dwFlags = DWM_TNP_SOURCECLIENTAREAONLY;
    update.properties.fSourceClientAreaOnly = TRUE;
    CHECK_EQ(fixture.m_pList->UpdateThumbnailProperties(pid, &update), S_OK);
    CHECK_EQ(fixture.m_pList->QueryThumbnailSourceSize(pid, &byId), S_OK);
    CHECK_EQ(byId.size.cx, sizeClient.cx);
    CHECK_EQ(byId.size.cy, sizeClient.cy);

    // Refused: a window udwm does not know, a message of the wrong size.
    query.hwnd = (HWND)0x300;
    CHECK_EQ(fixture.m_pList->QueryWindowThumbnailSourceSize(&query), E_INVALIDARG);
    hrResult = S_OK;
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(DWMCMD_OPENDWM_QUERYWINDOWTHUMBNAILSOURCESIZE, &query, 20, false,
                                                    pid, nullptr, &hrResult, &cbReply), S_OK);
    CHECK_EQ(hrResult, HRESULT_FROM_WIN32(ERROR_BAD_LENGTH));

    MILCMD_DWM_REDIRECTION_UNREGISTERTHUMBNAIL unregister = { DWMCMD_UNREGISTERTHUMBNAIL, registration.id };
    CHECK_EQ(fixture.m_pList->UnregisterThumbnail(pid, &unregister), S_OK);
    fixture.Destroy(source);
    fixture.Destroy(destination);
    DestroyWindow(hwndReal);
    CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureThumbnails, fThumbnails);
}

// PORT10 (docs/dcomp-plan.md D5b): a virtual desktop shown in an application's DirectComposition tree (10240's
// RegisterSharedVirtualDesktopVisual and UpdateSharedVirtualDesktopVisual). Its root goes under the shared visual with the
// handle; an update takes the windows again: the shown ones that are not cloaked and not excluded, and the included ones
// though cloaked, never the destination, bottom to top, each a thumbnail at its place under the root, which is scaled from
// the screen's part to the size and clipped to it. The destination must be excluded from peek (10240's rule for its
// shell's windows). A window's destruction takes it out; unregistering by the id, or the destination's destruction, takes
// the whole out of the shared visual.
TEST(CWindowList_SharedVirtualDesktops)
{
    WindowListFixture fixture;
    SyntheticTheme theme;
    FakeWindow plain((HWND)0x100, { 100, 100, 500, 400 });
    FakeWindow cloaked((HWND)0x110, { 200, 150, 600, 450 });
    FakeWindow excluded((HWND)0x120, { 0, 0, 300, 200 });
    FakeWindow other((HWND)0x130, { 50, 50, 250, 250 });     // cloaked, on no list: another virtual desktop's
    FakeWindow destination((HWND)0x200, { 0, 0, 1000, 800 });
    HWND hwndReal = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 10, 10, nullptr, nullptr, nullptr, nullptr);
    CHECK(hwndReal != nullptr);
    destination.m_hwnd = hwndReal;
    cloaked.m_fCloaked = true;
    other.m_fCloaked = true;
    fixture.Create(plain);
    fixture.Create(cloaked);
    fixture.Create(excluded);
    fixture.Create(other);
    fixture.Create(destination);
    const bool fThumbnails = CDesktopManager::IsFeatureEnabled(DwmFeatureThumbnails);
    CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureThumbnails, true);
    const DWORD pid = GetCurrentProcessId();
    LARGE_INTEGER id;
    id.HighPart = (LONG)pid;
    id.LowPart = 9;
    auto isOpen = [](HANDLE h) { DWORD dwFlags; return GetHandleInformation(h, &dwFlags) != FALSE; };

    // Refused, its handle closed: another process's id.
    LARGE_INTEGER otherId = id;
    otherId.HighPart = (LONG)(pid + 1);
    HANDLE hRefused = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK_EQ(fixture.m_pList->RegisterSharedVirtualDesktopVisual(hwndReal, otherId, hRefused), E_INVALIDARG);
    CHECK(!isOpen(hRefused));

    // Registered: the root under the shared visual, with the handle (dwmcore's now).
    HANDLE hVisual = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    UINT first = FakeDwmcore::GetCallCount();
    CHECK_EQ(fixture.m_pList->RegisterSharedVirtualDesktopVisual(hwndReal, id, hVisual), S_OK);
    CHECK(isOpen(hVisual));
    CHECK_EQ(fixture.m_pList->m_virtualDesktops.GetCount(), 1);
    CVirtualDesktopThumbnail *pDesktop = fixture.m_pList->m_virtualDesktops.GetCount()
                                             ? fixture.m_pList->m_virtualDesktops[0] : nullptr;
    CHECK(pDesktop != nullptr);
    if (!pDesktop)
        return;
    CVisual *pRoot = pDesktop->GetRoot();
    const UINT hRoot = pRoot->GetVisualResource()->GetHandle();
    const FakeCall *pAttach = LastCommand(MilCmdVisualAttachToSharedVisual, hRoot, first);
    CHECK(pAttach != nullptr);
    if (pAttach)
        CHECK_EQ(((const MILCMD_VISUAL_ATTACHTOSHAREDVISUAL *)pAttach->data)->hShared, (UINT64)hVisual);
    CloseHandle(hVisual);
    CHECK_EQ(pDesktop->GetWindowCount(), 0u);

    // Its id is taken: another registration of it is refused.
    hRefused = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    CHECK_EQ(fixture.m_pList->RegisterSharedVirtualDesktopVisual(hwndReal, id, hRefused), E_INVALIDARG);
    CHECK(!isOpen(hRefused));

    // An update, through the dispatcher with the windows in the section: the cloaked window included, one excluded.
    MILCMD_DWM_REDIRECTION_UPDATESHAREDVIRTUALDESKTOPVISUAL update = {};
    update.Type = DWMCMD_OPENDWM_UPDATESHAREDVIRTUALDESKTOPVISUAL;
    update.id = id;
    update.cIncluded = 1;
    update.cExcluded = 1;
    update.rcSource = { 0, 0, 1000, 800 };
    update.cx = 250.0;
    update.cy = 200.0;
    ULONGLONG rgWindows[2] = { 0x110, 0x120 };
    _REMOTE_PORT_VIEW view = { sizeof(view), sizeof(rgWindows), rgWindows };
    LONG hrResult = E_FAIL;
    UINT cbReply = 0;

    // Not yet: the destination is not excluded from peek.
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(DWMCMD_OPENDWM_UPDATESHAREDVIRTUALDESKTOPVISUAL, &update,
                                                    sizeof(update), false, pid, &view, &hrResult, &cbReply), S_OK);
    CHECK_EQ(hrResult, E_INVALIDARG);
    destination.Data()->m_flags2 |= WD2_EXCLUDED_FROM_PEEK;

    // Refused: another process, a section too small, a size of 0.
    CHECK_EQ(fixture.m_pList->UpdateSharedVirtualDesktopVisual(pid + 1, &update, &view), E_INVALIDARG);
    _REMOTE_PORT_VIEW tooSmall = { sizeof(tooSmall), 8, rgWindows };
    CHECK_EQ(fixture.m_pList->UpdateSharedVirtualDesktopVisual(pid, &update, &tooSmall), E_INVALIDARG);
    MILCMD_DWM_REDIRECTION_UPDATESHAREDVIRTUALDESKTOPVISUAL empty = update;
    empty.cx = 0.0;
    CHECK_EQ(fixture.m_pList->UpdateSharedVirtualDesktopVisual(pid, &empty, &view), E_INVALIDARG);

    first = FakeDwmcore::GetCallCount();
    hrResult = E_FAIL;
    CHECK_EQ(fixture.m_pList->ProcessSyncDwmMessage(DWMCMD_OPENDWM_UPDATESHAREDVIRTUALDESKTOPVISUAL, &update,
                                                    sizeof(update), false, pid, &view, &hrResult, &cbReply), S_OK);
    CHECK_EQ(hrResult, S_OK);
    CHECK_EQ(pDesktop->GetWindowCount(), 2u);
    CWindowData *rgExpected[2] = { nullptr, nullptr };
    UINT cExpected = 0;
    for (LIST_ENTRY *p = fixture.m_pList->m_listHead.Flink; p != &fixture.m_pList->m_listHead; p = p->Flink)
    {
        CWindowData *pWindowData = CONTAINING_RECORD(p, CWindowData, m_link);
        if ((pWindowData == plain.Data() || pWindowData == cloaked.Data()) && cExpected < 2)
            rgExpected[cExpected++] = pWindowData;
    }
    CHECK_EQ(cExpected, 2u);
    if (pDesktop->GetWindowCount() == 2 && cExpected == 2)
    {
        CHECK(pDesktop->GetWindow(0) == rgExpected[0]);     // bottom to top, as the list
        CHECK(pDesktop->GetWindow(1) == rgExpected[1]);
    }
    CHECK_NEAR(pRoot->m_scaleX, 0.25, 1e-9);
    CHECK_NEAR(pRoot->m_scaleY, 0.25, 1e-9);
    CHECK_EQ(pRoot->m_children.GetCount(), 2u);
    CHECK(LastCommand(30 /* VISUAL_SETCLIP */, hRoot, first) != nullptr);
    if (pRoot->m_children.GetCount() == 2)
    {
        // Each window's thumbnail at its place in the screen's part (the plain window's at 100, 100, 400x300).
        CThumbnailVisual *pPlain = nullptr;
        for (UINT i = 0; i < 2; i++)
        {
            CThumbnailVisual *pVisual = static_cast<CThumbnailVisual *>(pRoot->m_children.GetAt(i));
            if (pVisual->m_pData->m_pSourceWindow == plain.Data())
                pPlain = pVisual;
        }
        CHECK(pPlain != nullptr);
        if (pPlain)
        {
            CHECK_EQ(pPlain->GetOffset().x, 100);
            CHECK_EQ(pPlain->GetOffset().y, 100);
            CHECK_EQ(pPlain->m_size.cx, 400);
            CHECK_EQ(pPlain->m_size.cy, 300);
        }
    }

    // The scene renders it, a root of its own.
    CDesktopManager *pDesk = Desk();
    CResource *pSavedTarget = pDesk->m_pDesktopRenderTarget;
    pDesk->m_pDesktopRenderTarget = (CResource *)(ULONG_PTR)1;    // only tested for NULL
    pDesk->m_cxMaxTexture = 4096;
    pDesk->m_cyMaxTexture = 4096;
    CHECK_EQ(fixture.m_pList->RenderSharedThumbnails(), S_OK);
    CHECK_EQ(pRoot->GetDirtyFlags(), 0);
    pDesk->m_pDesktopRenderTarget = pSavedTarget;

    // A window of it destroyed: out at once.
    fixture.Destroy(cloaked);
    CHECK_EQ(pDesktop->GetWindowCount(), 1u);
    if (pDesktop->GetWindowCount() == 1)
        CHECK(pDesktop->GetWindow(0) == plain.Data());
    CHECK_EQ(pRoot->m_children.GetCount(), 1u);

    // Unregistered by its id, as a thumbnail: out of the shared visual, and gone.
    MILCMD_DWM_REDIRECTION_UNREGISTERTHUMBNAIL unregister = { DWMCMD_UNREGISTERTHUMBNAIL, id };
    first = FakeDwmcore::GetCallCount();
    CHECK_EQ(fixture.m_pList->UnregisterThumbnail(pid + 1, &unregister), E_INVALIDARG);
    CHECK_EQ(fixture.m_pList->UnregisterThumbnail(pid, &unregister), S_OK);
    CHECK(LastCommand(MilCmdVisualDetachFromSharedVisual, hRoot, first) != nullptr);
    CHECK_EQ(fixture.m_pList->m_virtualDesktops.GetCount(), 0);

    // Another, gone with its destination window.
    hVisual = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    id.LowPart = 10;
    CHECK_EQ(fixture.m_pList->RegisterSharedVirtualDesktopVisual(hwndReal, id, hVisual), S_OK);
    CloseHandle(hVisual);
    first = FakeDwmcore::GetCallCount();
    fixture.Destroy(destination);
    CHECK_EQ(CountCommands(MilCmdVisualDetachFromSharedVisual, first), 1u);
    CHECK_EQ(fixture.m_pList->m_virtualDesktops.GetCount(), 0);

    fixture.Destroy(plain);
    fixture.Destroy(excluded);
    fixture.Destroy(other);
    DestroyWindow(hwndReal);
    CDesktopManagerTestAccess::SetFeatureEnabled(DwmFeatureThumbnails, fThumbnails);
}
