// Dwmcore resources, command layouts, render-data records, bitmaps and glyphs, checked against the
// command bytes recorded by FakeDwmcore.

#include "Test.h"
#include "TestEnv.h"
#include "FakeDwmcore.h"
#include "CBitmapSource.h"
#include "CBitmapSourceArray.h"
#include "CCachedVisualImageBrushResource.h"
#include "CDesktopManager.h"
#include "CDrawGeometryInstruction.h"
#include "CDrawGlassInstruction.h"
#include "CDrawImageInstruction.h"
#include "CDrawNineGridInstruction.h"
#include "CDrawOcclusionRectangleInstruction.h"
#include "CDrawVisualTreeInstruction.h"
#include "CGlassColorizationResources.h"
#include "CGlyphCache.h"
#include "CPopInstruction.h"
#include "CPushTransformInstruction.h"
#include "CRectangleInstruction.h"
#include "CTextInstruction.h"
#include "Globals.h"
#include "ResourceHelper.h"

// Writes an instruction into a buffer the way CVisual::UpdateRenderData sizes it and returns the bytes used.
static UINT WriteRecord(CRenderDataInstruction *pInstruction, const CVisual *pVisual, BYTE *pBuffer, UINT cbBuffer)
{
    int cb = 0;
    CHECK_EQ(pInstruction->GetInstructionSize(&cb), S_OK);
    memset(pBuffer, 0xCD, cbBuffer);
    CHECK_EQ(pInstruction->WriteInstruction(pBuffer, pVisual), S_OK);
    return cb + 4;
}

TEST(ResourceHelper_RectangleGeometry)
{
    CResource *pGeometry = nullptr;
    CHECK_EQ(ResourceHelper::CreateRectangleGeometry(1, 2, 30, 40, &pGeometry), S_OK);
    CHECK_EQ(FakeDwmcore::GetCall(0).type, TYPE_RECTANGLEGEOMETRY);
    const FakeCall &call = FakeDwmcore::GetCall(1);
    CHECK_EQ(call.cb, 0x2C);
    const MILCMD_RECTANGLEGEOMETRY *pCmd = FakeDwmcore::Command<MILCMD_RECTANGLEGEOMETRY>(1);
    CHECK_EQ(pCmd->Type, 136);
    CHECK_NEAR(pCmd->Rect.X, 1.0, 0);
    CHECK_NEAR(pCmd->Rect.Height, 40.0, 0);
    CHECK_EQ(pCmd->Reserved, 0);

    // Updating in place keeps the same object and handle, and the caller's single reference.
    CResource *pBefore = pGeometry;
    CHECK_EQ(ResourceHelper::CreateRectangleGeometry(0, 0, 5, 5, &pGeometry), S_OK);
    CHECK(pGeometry == pBefore);
    CHECK_EQ(FakeDwmcore::GetCallCount(), 3);
    CHECK_EQ(pGeometry->Release(), 0);
}

TEST(ResourceHelper_GeometryFromRegion)
{
    HRGN hrgn = CreateRectRgn(0, 0, 10, 10);
    HRGN hrgn2 = CreateRectRgn(20, 0, 30, 10);     // same band: two rectangles
    CombineRgn(hrgn, hrgn, hrgn2, RGN_OR);

    CResource *pGeometry = nullptr;
    CHECK_EQ(ResourceHelper::CreateGeometryFromHRGN(hrgn, &pGeometry), S_OK);
    const FakeCall &call = FakeDwmcore::GetCall(1);
    const MILCMD_PATHGEOMETRY *pCmd = FakeDwmcore::Command<MILCMD_PATHGEOMETRY>(1);
    CHECK_EQ(pCmd->Type, 138);
    CHECK_EQ(pCmd->cbFiguresData, 48 + 2 * 104);
    CHECK_EQ(call.cbDeclaredPayload, 48 + 2 * 104);
    CHECK_EQ(call.cb, 16 + 48 + 2 * 104);

    const BYTE *pPayload = call.data + 16;
    CHECK_EQ(*(const UINT *)(pPayload + 4), 0x12);              // MilPathGeometry flags
    CHECK_NEAR(*(const double *)(pPayload + 0x18), 30.0, 0);    // bounds right
    CHECK_EQ(*(const UINT *)(pPayload + 0x28), 2);              // figure count

    const BYTE *pFigure2 = pPayload + 48 + 104;
    CHECK_EQ(*(const UINT *)pFigure2, 104);                     // back size
    CHECK_NEAR(*(const double *)(pFigure2 + 0x10), 20.0, 0);    // start point (left, top)
    const MilPoint2D *pPoints = (const MilPoint2D *)(pFigure2 + 40 + 16);
    CHECK_NEAR(pPoints[1].X, 30.0, 0);                          // (right, bottom)
    CHECK_NEAR(pPoints[1].Y, 10.0, 0);

    // A NULL region gives an empty path geometry.
    CHECK_EQ(ResourceHelper::CreateGeometryFromHRGN(nullptr, &pGeometry), S_OK);
    CHECK_EQ(FakeDwmcore::GetCall(2).cb, 16 + 48);

    pGeometry->Release();
    DeleteObject(hrgn);
    DeleteObject(hrgn2);
}

TEST(ResourceHelper_CombinedAndDouble)
{
    CResource *pA = nullptr, *pB = nullptr, *pCombined = nullptr;
    ResourceHelper::CreateRectangleGeometry(0, 0, 1, 1, &pA);
    ResourceHelper::CreateRectangleGeometry(0, 0, 2, 2, &pB);
    CHECK_EQ(ResourceHelper::CreateCombinedGeometry(pA, pB, MilCombineMode::Intersect, &pCombined), S_OK);
    const MILCMD_COMBINEDGEOMETRY *pCmd = FakeDwmcore::Command<MILCMD_COMBINEDGEOMETRY>(5);
    CHECK_EQ(pCmd->Type, 137);
    CHECK_EQ(pCmd->CombineMode, 1);
    CHECK_EQ(pCmd->hGeometry1, pA->GetHandle());
    CHECK_EQ(pCmd->hGeometry2, pB->GetHandle());

    CResource *pDouble = nullptr;
    CHECK_EQ(ResourceHelper::CreateOrUpdateDouble(0.9999999, &pDouble), S_OK);
    CHECK_NEAR(FakeDwmcore::Command<MILCMD_DOUBLERESOURCE>(7)->Value, 1.0, 0);     // snapped
    CHECK_EQ(ResourceHelper::CreateOrUpdateDouble(1e-9, &pDouble), S_OK);
    CHECK_NEAR(FakeDwmcore::Command<MILCMD_DOUBLERESOURCE>(8)->Value, 0.0, 0);

    pA->Release();
    pB->Release();
    pCombined->Release();
    pDouble->Release();
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
}

TEST(CGlassColorizationResources_Update)
{
    CGlassColorizationResources *pResources = nullptr;
    CHECK_EQ(CGlassColorizationResources::Create(g_pFakeChannel, &pResources), S_OK);
    CHECK_EQ(FakeDwmcore::GetCall(0).type, TYPE_COLORRESOURCE);
    CHECK_EQ(FakeDwmcore::GetCall(4).type, TYPE_DOUBLERESOURCE);

    CGlassColorizationParameters params;    // defaults: 0xFF409EFE, 27 / 0 / 73
    CHECK_EQ(pResources->Update(&params), S_OK);
    const MILCMD_COLORRESOURCE *pColor = FakeDwmcore::Command<MILCMD_COLORRESOURCE>(5);
    CHECK_EQ(pColor->Type, 19);
    CHECK_EQ(pColor->Handle, pResources->m_pColor->GetHandle());
    CHECK_NEAR(pColor->Value.b, GammaLUT_sRGB_to_scRGB[0xFE] / 255.0f, 0);
    CHECK_NEAR(pColor->Value.a, 1.0, 0);
    const MILCMD_DOUBLERESOURCE *pBlur = FakeDwmcore::Command<MILCMD_DOUBLERESOURCE>(9);
    CHECK_EQ(pBlur->Handle, pResources->m_pBlurBalance->GetHandle());
    CHECK_NEAR(pBlur->Value, (double)0.73f, 0);

    pResources->Release();
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
}

TEST(CCachedVisualImageBrushResource_ClearsOnRelease)
{
    CCachedVisualImageBrushResource *pBrush = nullptr;
    CHECK_EQ(CCachedVisualImageBrushResource::Create(TYPE_IMAGEBRUSH, g_pFakeChannel, &pBrush), S_OK);
    UINT handle = pBrush->GetHandle();
    pBrush->Release();
    const FakeCall &clear = FakeDwmcore::GetCall(1);
    CHECK_EQ(clear.cb, 0x94);
    CHECK_EQ(FakeDwmcore::Command<MILCMD_IMAGEBRUSH>(1)->Type, 141);
    CHECK_EQ(FakeDwmcore::Command<MILCMD_IMAGEBRUSH>(1)->Handle, handle);
    CHECK_EQ(FakeDwmcore::GetCall(2).kind, FakeRelease);
}

TEST(Instructions_SimpleRecords)
{
    BYTE buffer[512];
    CResource *pA = nullptr, *pB = nullptr;
    CResource::Create(TYPE_SOLIDCOLORBRUSH, g_pFakeChannel, &pA);
    CResource::Create(TYPE_PATHGEOMETRY, g_pFakeChannel, &pB);

    CDrawGeometryInstruction *pGeometry = nullptr;
    CHECK_EQ(CDrawGeometryInstruction::Create(pA, pB, &pGeometry), S_OK);
    CHECK_EQ(WriteRecord(pGeometry, nullptr, buffer, sizeof(buffer)), 16);
    CHECK_EQ(((UINT *)buffer)[0], 16);
    CHECK_EQ(((UINT *)buffer)[1], 111);
    CHECK_EQ(((UINT *)buffer)[2], pA->GetHandle());
    CHECK_EQ(((UINT *)buffer)[3], pB->GetHandle());

    CPushTransformInstruction *pPush = nullptr;
    CHECK_EQ(CPushTransformInstruction::Create(pA, &pPush), S_OK);
    CHECK_EQ(WriteRecord(pPush, nullptr, buffer, sizeof(buffer)), 16);
    CHECK_EQ(((UINT *)buffer)[1], 119);
    CHECK_EQ(((UINT *)buffer)[3], 0);       // the pad is zeroed

    CPopInstruction *pPop = nullptr;
    CHECK_EQ(CPopInstruction::Create(&pPop), S_OK);
    CHECK_EQ(WriteRecord(pPop, nullptr, buffer, sizeof(buffer)), 8);
    CHECK_EQ(((UINT *)buffer)[1], 120);

    CTextInstruction *pText = HeapNew<CTextInstruction>(7u, 9u);
    CHECK_EQ(WriteRecord(pText, nullptr, buffer, sizeof(buffer)), 16);
    CHECK_EQ(((UINT *)buffer)[1], 114);
    CHECK_EQ(((UINT *)buffer)[3], 9);

    TestVisual *pChild = HeapNew<TestVisual>();
    CResource *pChildResource = nullptr;
    CResource::Create(TYPE_VISUAL, g_pFakeChannel, &pChildResource);
    pChild->SetResource(pChildResource);
    CDrawVisualTreeInstruction *pTree = nullptr;
    CHECK_EQ(CDrawVisualTreeInstruction::Create(pChild, &pTree), S_OK);
    CHECK_EQ(WriteRecord(pTree, nullptr, buffer, sizeof(buffer)), 12);
    CHECK_EQ(((UINT *)buffer)[1], 108);
    CHECK_EQ(((UINT *)buffer)[2], pChildResource->GetHandle());

    pGeometry->Release();
    pPush->Release();
    pPop->Release();
    pText->Release();
    pTree->Release();
    pA->Release();
    pB->Release();
}

TEST(Instructions_VisualSizedRecords)
{
    BYTE buffer[512];
    TestVisual *pVisual = HeapNew<TestVisual>();
    pVisual->SetSize(200, 100);

    MARGINS margins = { 10, 20, 30, 40 };
    CDrawOcclusionRectangleInstruction *pOcclusion = nullptr;
    CHECK_EQ(CDrawOcclusionRectangleInstruction::Create(margins, &pOcclusion), S_OK);
    CHECK_EQ(WriteRecord(pOcclusion, pVisual, buffer, sizeof(buffer)), 40);
    CHECK_EQ(((UINT *)buffer)[1], 107);
    const MilPointAndSizeD *pRect = (const MilPointAndSizeD *)(buffer + 8);
    CHECK_NEAR(pRect->X, 10.0, 0);
    CHECK_NEAR(pRect->Y, 30.0, 0);
    CHECK_NEAR(pRect->Width, 170.0, 0);
    CHECK_NEAR(pRect->Height, 30.0, 0);

    CRectangleInstruction *pRectangle = nullptr;
    CHECK_EQ(CRectangleInstruction::Create(g_pFakeChannel, &pRectangle), S_OK);
    MilPointAndSizeD rc = { 1.0, 2.0, 3.0, 4.0 };
    pRectangle->SetRect(&rc);
    D3DCOLORVALUE black = { 0.0f, 0.0f, 0.0f, 1.0f };
    CHECK_EQ(pRectangle->SetSolidFill(black, 0.5, nullptr), S_OK);
    const MILCMD_SOLIDCOLORBRUSH *pBrush = FakeDwmcore::Command<MILCMD_SOLIDCOLORBRUSH>(1);
    CHECK_EQ(FakeDwmcore::GetCall(1).cb, 48);
    CHECK_EQ(pBrush->Type, 139);
    CHECK_NEAR(pBrush->Opacity, 0.5, 0);
    CHECK_NEAR(pBrush->Color.a, 1.0, 0);
    CHECK_EQ(WriteRecord(pRectangle, pVisual, buffer, sizeof(buffer)), 48);
    CHECK_EQ(((UINT *)buffer)[1], 109);
    CHECK_NEAR(((const MilPointAndSizeD *)(buffer + 8))->Height, 4.0, 0);
    CHECK_EQ(((UINT *)buffer)[10], pRectangle->m_pFill->GetHandle());
    CHECK_EQ(((UINT *)buffer)[11], 0);

    CRectangleInstruction *pGradient = nullptr;
    CHECK_EQ(CRectangleInstruction::Create(g_pFakeChannel, &pGradient), S_OK);
    D3DCOLORVALUE white = { 1.0f, 1.0f, 1.0f, 1.0f }, grey = { 0.6f, 0.6f, 0.6f, 1.0f };
    UINT iCall = FakeDwmcore::GetCallCount();
    CHECK_EQ(pGradient->SetLinearGradientFill(false, white, grey, 1.0, nullptr), S_OK);
    const FakeCall &gradient = FakeDwmcore::GetCall(iCall + 1);
    CHECK_EQ(gradient.cbHeader, 0x54);
    CHECK_EQ(gradient.cbDeclaredPayload, 48);
    CHECK_EQ(gradient.cb, 0x54 + 48);
    const MILCMD_LINEARGRADIENTBRUSH *pGradientCmd = FakeDwmcore::Command<MILCMD_LINEARGRADIENTBRUSH>(iCall + 1);
    CHECK_EQ(pGradientCmd->Type, 140);
    CHECK_NEAR(pGradientCmd->EndPoint.Y, 1.0, 0);
    CHECK_EQ(pGradientCmd->MappingMode, 1);
    const MilGradientStop *pStops = (const MilGradientStop *)(gradient.data + 0x54);
    CHECK_NEAR(pStops[1].Position, 1.0, 0);
    CHECK_NEAR(pStops[1].Color.r, 0.6f, 0);

    pOcclusion->Release();
    pRectangle->Release();
    pGradient->Release();
    pVisual->Release();
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
}

TEST(Instructions_Glass)
{
    BYTE buffer[64];
    CGlassColorizationResources *pColorization = nullptr;
    CGlassColorizationResources::Create(g_pFakeChannel, &pColorization);
    CResource *pTop = nullptr;
    CResource::Create(TYPE_PATHGEOMETRY, g_pFakeChannel, &pTop);

    CDrawGlassInstruction *pGlass = nullptr;
    CHECK_EQ(CDrawGlassInstruction::Create(pTop, nullptr, nullptr, nullptr, pColorization, &pGlass), S_OK);
    CHECK_EQ(WriteRecord(pGlass, nullptr, buffer, sizeof(buffer)), 44);
    const UINT *p = (const UINT *)buffer;
    CHECK_EQ(p[0], 44);
    CHECK_EQ(p[1], 105);
    CHECK_EQ(p[2], pTop->GetHandle());
    CHECK_EQ(p[3], 0);
    CHECK_EQ(p[6], pColorization->m_pColor->GetHandle());
    CHECK_EQ(p[10], pColorization->m_pBlurBalance->GetHandle());

    pGlass->Release();
    pTop->Release();
    pColorization->Release();
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
}

TEST(Instructions_NineGridAndImage)
{
    BYTE pixels[16 * 16 * 4] = {};
    CBitmapSource *pAtlas = nullptr;
    CHECK_EQ(CBitmapSource::Create(16, 16, 16, 16, pixels, g_pFakeChannel, &pAtlas), S_OK);
    const FakeCall &bitmap = FakeDwmcore::GetCall(1);
    CHECK_EQ(bitmap.kind, FakeBitmapSource);
    CHECK_EQ(bitmap.bitmapWidth, 16);
    CHECK_EQ(pAtlas->m_cx, 16);

    // A 10x10 sub-image at (2,2) with 3-pixel margins: the centre cell and all edges are visible.
    RECT rcPart = { 2, 2, 12, 12 };
    MARGINS nineGrid = { 3, 3, 3, 3 };
    CBitmapSource *pPart = nullptr;
    CHECK_EQ(CBitmapSource::Create(pAtlas, rcPart, &nineGrid, &pPart), S_OK);
    CHECK(pPart->HasSourceClip());
    CHECK(pPart->GetResource() == pAtlas->GetResource());

    UINT iCall = FakeDwmcore::GetCallCount();
    CDrawNineGridInstruction *pNineGrid = nullptr;
    CHECK_EQ(pPart->GetDrawNineGridInstruction(&pNineGrid), S_OK);
    CHECK_EQ(pNineGrid->m_cVisibleCells, 9);
    CHECK_EQ(FakeDwmcore::GetCallCount(), iCall + 18);  // a brush and its command per cell

    // The centre cell (index 4): viewbox (5,5) 4x4 in source pixels.
    const MILCMD_IMAGEBRUSH *pCell = FakeDwmcore::Command<MILCMD_IMAGEBRUSH>(iCall + 9);
    CHECK_EQ(FakeDwmcore::GetCall(iCall + 9).cb, 0x94);
    CHECK_EQ(pCell->Type, 141);
    CHECK_NEAR(pCell->Viewbox.X, 5.0, 0);
    CHECK_NEAR(pCell->Viewbox.Width, 4.0, 0);
    CHECK_EQ(pCell->ViewportUnits, 1);
    CHECK_EQ(pCell->ViewboxUnits, 0);
    CHECK_EQ(pCell->Stretch, 1);
    CHECK_EQ(pCell->hImageSource, pAtlas->GetResource()->GetHandle());

    TestVisual *pVisual = HeapNew<TestVisual>();
    pVisual->SetSize(100, 50);
    BYTE buffer[9 * 48];
    CHECK_EQ(WriteRecord(pNineGrid, pVisual, buffer, sizeof(buffer)), 9 * 48);
    const MILRENDERDATA_RECTANGLE *pRecords = (const MILRENDERDATA_RECTANGLE *)buffer;
    CHECK_EQ(pRecords[8].Header.Type, 109);
    CHECK_NEAR(pRecords[8].Rect.X, 97.0, 0);       // bottom-right cell
    CHECK_NEAR(pRecords[8].Rect.Height, 3.0, 0);
    CHECK_NEAR(pRecords[4].Rect.Width, 94.0, 0);   // the centre stretches

    CDrawImageInstruction *pImage = nullptr;
    CHECK_EQ(CDrawImageInstruction::Create(pAtlas, nullptr, &pImage), S_OK);
    CHECK_EQ(WriteRecord(pImage, pVisual, buffer, sizeof(buffer)), 48);
    CHECK_EQ(pRecords[0].Header.Type, 112);
    CHECK_NEAR(pRecords[0].Rect.Width, 100.0, 0);  // empty rect: the visual's size
    CHECK_EQ(pRecords[0].hResource, pAtlas->GetResource()->GetHandle());

    CResource *pBrush = nullptr, *pOpacity = nullptr;
    iCall = FakeDwmcore::GetCallCount();
    CHECK_EQ(pPart->CreateOrUpdateImageBrush(&pBrush, nullptr, &pOpacity, MilStretch::Fill), S_OK);
    const MILCMD_IMAGEBRUSH *pImageBrush = FakeDwmcore::Command<MILCMD_IMAGEBRUSH>(iCall + 2);
    CHECK_NEAR(pImageBrush->Viewbox.Width, 10.0, 0);
    CHECK_EQ(pImageBrush->hOpacityAnimations, pOpacity->GetHandle());
    CHECK_NEAR(pImageBrush->Viewport.Width, 1.0, 0);

    CBitmapSourceArray images;
    images.Add(pAtlas);
    pAtlas->AddRef();
    CBitmapSourceArray copy;
    CHECK_EQ(copy.CopyAndAddRef(images), S_OK);
    CHECK(copy == images);
    copy.ReleaseContents(true);
    images.ReleaseContents(true);

    pBrush->Release();
    pOpacity->Release();
    pImage->Release();
    pNineGrid->Release();
    pVisual->Release();
    pPart->Release();
    pAtlas->Release();
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
}

TEST(CBitmapSource_Scaled)
{
    BYTE pixels[8 * 4 * 4] = {};
    CBitmapSource *pBitmap = nullptr;
    CHECK_EQ(CBitmapSource::Create(8, 4, 4, 2, pixels, g_pFakeChannel, &pBitmap), S_OK);
    CHECK_EQ(FakeDwmcore::GetCall(1).bitmapWidth, 4);
    CHECK_EQ(pBitmap->m_cy, 2);
    pBitmap->Release();
}

TEST(CGlyphCache_Realization)
{
    CGlyphCache *pCache = HeapNew<CGlyphCache>(g_pFakeChannel);
    CHECK_EQ(pCache->Init(), S_OK);
    CHECK_EQ(FakeDwmcore::GetCall(0).type, TYPE_GLYPHCACHE);

    LOGFONTW lf = {};
    lf.lfHeight = -12;
    wcscpy_s(lf.lfFaceName, L"Segoe UI");
    SIZE size = { 200, 20 };
    UINT face = 0;
    CHECK_EQ(pCache->CreateRealization(L"Hello", lf, &size, &face, false), S_OK);
    CHECK_EQ(face, 0);
    CHECK(size.cx > 0 && size.cx < 200);

    const FakeCall &call = FakeDwmcore::GetCall(1);
    const MILCMD_GLYPHCACHE_BITMAPS *pCmd = FakeDwmcore::Command<MILCMD_GLYPHCACHE_BITMAPS>(1);
    CHECK_EQ(pCmd->Type, 82);
    CHECK_EQ(pCmd->Handle, pCache->GetHandle());
    const UINT *pMetrics = (const UINT *)(call.data + 16);
    UINT inkWidth = pMetrics[7], inkHeight = pMetrics[8], stride = pMetrics[9];
    CHECK(inkWidth > 0 && inkWidth <= 6 * 200u);
    CHECK_EQ(stride, ((inkWidth + 31) & ~31u) / 8);
    CHECK_EQ(call.cbDeclaredPayload, 40 + stride * inkHeight + 2);
    CHECK_EQ(call.cb, 16 + call.cbDeclaredPayload);

    UINT face2 = 0;
    CHECK_EQ(pCache->CreateRealization(L"x", lf, &size, &face2, false), S_OK);
    CHECK_EQ(face2, 1);
    CHECK_EQ(pCache->DestroyRealization(face), S_OK);
    CHECK_EQ(FakeDwmcore::Command<MILCMD_GLYPHCACHE_BITMAPS>(3)->Type, 83);
    CHECK_EQ(pCache->CreateRealization(L"y", lf, &size, &face2, false), S_OK);
    CHECK_EQ(face2, 0);     // the freed slot is reused

    pCache->~CGlyphCache();
    WPF::g_pProcessHeap->Free(pCache);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
}
