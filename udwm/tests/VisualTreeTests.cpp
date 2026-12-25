// The visual tree. Builds small trees, renders them with RenderRecursive and checks the command
// sequence recorded by FakeDwmcore.

#include "Test.h"
#include "TestEnv.h"
#include "FakeDwmcore.h"
#include "CButton.h"
#include "CCanvas.h"
#include "CDesktopManager.h"
#include "CGlyphCache.h"
#include "CImage.h"
#include "CMeshButton.h"
#include "CResource.h"
#include "CText.h"
#include "CTopLevelMesh2DVisual.h"

// The calls recorded since index `first`, as a string: commands by opcode, "newT" for a created resource of type
// T, "addref"/"rel" for handle references, "bmp" for a bitmap upload.
static void DumpCommands(UINT first, char *psz, UINT cch)
{
    psz[0] = 0;
    UINT used = 0;
    for (UINT i = first; i < FakeDwmcore::GetCallCount(); i++)
    {
        const FakeCall &call = FakeDwmcore::GetCall(i);
        int n;
        switch (call.kind)
        {
        case FakeCreate: n = sprintf_s(psz + used, cch - used, "new%u ", call.type); break;
        case FakeAddRef: n = sprintf_s(psz + used, cch - used, "addref "); break;
        case FakeRelease: n = sprintf_s(psz + used, cch - used, "rel "); break;
        case FakeBitmapSource: n = sprintf_s(psz + used, cch - used, "bmp "); break;
        default: n = sprintf_s(psz + used, cch - used, "%u ", *(const UINT *)call.data); break;
        }
        if (n < 0)
            break;
        used += n;
    }
    if (used)
        psz[used - 1] = 0;
}

#define CHECK_COMMANDS(first, expected)                                                 \
    do                                                                                  \
    {                                                                                   \
        char _sz[2048];                                                                 \
        DumpCommands(first, _sz, ARRAYSIZE(_sz));                                       \
        if (strcmp(_sz, expected) != 0)                                                 \
        {                                                                               \
            printf("  FAILED %s(%d): commands \"%s\", expected \"%s\"\n",               \
                   __FILE__, __LINE__, _sz, expected);                                  \
            ++g_cFailures;                                                              \
        }                                                                               \
    } while (0)

// Exposes the protected initialization of a frame mesh visual.
class TestMeshVisual : public CTopLevelMesh2DVisual
{
public:
    using CMesh2DVisual::Initialize;
};

static UINT HandleOf(CVisual *pVisual)
{
    return pVisual->GetVisualResource()->GetHandle();
}

static BYTE MeshAlpha(const CMeshImage *pImage)
{
    return (BYTE)(pImage->m_color >> 24);
}

TEST(CVisual_TreeRenderSequence)
{
    CCanvas *pRoot = nullptr;
    CHECK_EQ(CCanvas::Create(g_pFakeChannel, &pRoot), S_OK);
    TestMeshVisual *pMesh = HeapNew<TestMeshVisual>();
    CHECK_EQ(pMesh->Initialize(g_pFakeChannel), S_OK);
    CImage *pImage = nullptr;
    CHECK_EQ(CImage::Create(g_pFakeChannel, &pImage), S_OK);

    UINT mark = FakeDwmcore::GetCallCount();
    CHECK_EQ(pRoot->AddChild(pMesh, true), S_OK);
    CHECK_EQ(pMesh->AddChild(pImage, true), S_OK);
    CHECK_COMMANDS(mark, "36 36");
    const UINT *pInsert = (const UINT *)FakeDwmcore::GetCall(mark).data;
    CHECK_EQ(pInsert[1], HandleOf(pRoot));
    CHECK_EQ(pInsert[2], HandleOf(pMesh));
    CHECK_EQ(pInsert[3], 0);                 // index 0: the first child

    SIZE size = { 200, 100 };
    pRoot->SetSize(&size);
    MARGINS fill = {};
    pMesh->SetInsetFromParent(fill);
    pImage->SetInsetFromParent(fill);
    POINT pt = { 10, 20 };
    pRoot->SetOffset(&pt);
    pRoot->SetOpacity(0.5);
    CHECK(pRoot->GetDirtyFlags() & VISUAL_DIRTY_DESCENDANT);

    mark = FakeDwmcore::GetCallCount();
    CHECK_EQ(pRoot->RenderRecursive(), S_OK);
    // Each visual validates itself before its children: the root's render data (21 = TYPE_RENDERDATA, attached
    // with SETCONTENT), offset and alpha, then the mesh's and the image's render data.
    CHECK_COMMANDS(mark, "new21 33 25 28 31 new21 33 25 new21 33 25");

    // The layout reached the leaves, and everything is clean afterwards.
    CHECK_EQ(pMesh->GetSize().cx, 200);
    CHECK_EQ(pImage->GetSize().cy, 100);
    CHECK_EQ(pRoot->GetDirtyFlags(), 0);
    CHECK_EQ(pMesh->GetDirtyFlags(), 0);
    CHECK_EQ(pImage->GetDirtyFlags(), 0);

    // A clean tree sends nothing.
    mark = FakeDwmcore::GetCallCount();
    CHECK_EQ(pRoot->RenderRecursive(), S_OK);
    CHECK_EQ(FakeDwmcore::GetCallCount(), mark);

    // Each dirty bit re-sends only its own command.
    pt.x = 11;
    pRoot->SetOffset(&pt);
    CHECK_EQ(pRoot->RenderRecursive(), S_OK);
    CHECK_COMMANDS(mark, "28");
    const UINT *pOffset = (const UINT *)FakeDwmcore::GetCall(mark).data;
    CHECK_EQ(pOffset[1], HandleOf(pRoot));
    CHECK_NEAR(*(const double *)(pOffset + 2), 11.0, 0);

    mark = FakeDwmcore::GetCallCount();
    pRoot->SetOpacity(0.75);
    CHECK_EQ(pRoot->RenderRecursive(), S_OK);
    CHECK_COMMANDS(mark, "31");
    CHECK_NEAR(FakeDwmcore::Command<MILCMD_DOUBLERESOURCE>(mark)->Value, 0.75, 0);

    mark = FakeDwmcore::GetCallCount();
    pRoot->SetScale(2.0, 2.0);
    CHECK_EQ(pRoot->RenderRecursive(), S_OK);
    CHECK_COMMANDS(mark, "new42 29 135");    // first transform: create (TYPE_MATRIXTRANSFORM), attach, set
    mark = FakeDwmcore::GetCallCount();
    pRoot->SetScale(3.0, 3.0);
    CHECK_EQ(pRoot->RenderRecursive(), S_OK);
    CHECK_COMMANDS(mark, "135");

    mark = FakeDwmcore::GetCallCount();
    pRoot->SetDirtyFlags(VISUAL_DIRTY_RENDERDATA);
    CHECK_EQ(pRoot->RenderRecursive(), S_OK);
    CHECK_COMMANDS(mark, "25");

    mark = FakeDwmcore::GetCallCount();
    pRoot->DisableZBuffer();
    CHECK_EQ(pRoot->RenderRecursive(), S_OK);
    CHECK_COMMANDS(mark, "32");

    // Removing a subtree disconnects it from the parent node.
    mark = FakeDwmcore::GetCallCount();
    CHECK_EQ(pRoot->RemoveChild(pMesh), S_OK);
    CHECK_COMMANDS(mark, "35");

    pImage->Release();
    pMesh->Release();
    pRoot->Release();
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
}

TEST(CText_Render)
{
    CGlyphCache *pCache = HeapNew<CGlyphCache>(g_pFakeChannel);
    CHECK_EQ(pCache->Init(), S_OK);
    CDesktopManager::s_pDesktopManagerInstance->m_pGlyphCache = pCache;

    CCanvas *pRoot = nullptr;
    CHECK_EQ(CCanvas::Create(g_pFakeChannel, &pRoot), S_OK);
    CText *pText = HeapNew<CText>();
    CHECK_EQ(pText->Initialize(g_pFakeChannel, true), S_OK);
    CHECK_EQ(pRoot->AddChild(pText, true), S_OK);

    LOGFONTW lf = {};
    lf.lfHeight = -12;
    wcscpy_s(lf.lfFaceName, L"Segoe UI");
    pText->SetFont(lf);
    CHECK_EQ(pText->SetText(L"Caption"), S_OK);
    pText->SetColor(RGB(0x10, 0x20, 0x30));
    SIZE size = { 300, 30 };
    pRoot->SetSize(&size);
    MARGINS fill = {};
    pText->SetInsetFromParent(fill);

    UINT mark = FakeDwmcore::GetCallCount();
    CHECK_EQ(pRoot->RenderRecursive(), S_OK);
    // The canvas's render data, then the text's brush (48) and glyph run (20, opcode 84), the glyph bitmaps (82),
    // the realization (85), the brush colour (139) and the render data with the text record.
    CHECK_COMMANDS(mark, "new21 33 25 new48 new20 84 82 85 139 new21 33 25");
    CHECK_EQ(pText->GetDirtyFlags(), 0);
    CHECK(pText->m_face != CText::c_faceNone);
    CHECK(pText->m_sizeGlyphs.cx > 0 && pText->m_sizeGlyphs.cx <= 300);

    // A colour change only updates the brush.
    mark = FakeDwmcore::GetCallCount();
    pText->SetColor(RGB(0xFF, 0, 0));
    CHECK_EQ(pRoot->RenderRecursive(), S_OK);
    CHECK_COMMANDS(mark, "139");

    pText->Release();
    pRoot->Release();
    CDesktopManager::s_pDesktopManagerInstance->m_pGlyphCache = nullptr;
    pCache->~CGlyphCache();
    WPF::g_pProcessHeap->Free(pCache);
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
}

// Hover changes cross-fade over 0.16 s; mesh A moves into the button while it is not in the normal state.
TEST(CButton_Crossfade)
{
    TestMeshVisual *pFrame = HeapNew<TestMeshVisual>();
    CHECK_EQ(pFrame->Initialize(g_pFakeChannel), S_OK);
    CButton *pButton = HeapNew<CButton>();
    CHECK_EQ(pButton->Initialize(g_pFakeChannel), S_OK);
    CHECK_EQ(pFrame->AddChild(pButton, true), S_OK);
    CHECK(pButton->m_stateBits & CBUTTON_ENABLED);
    CHECK_EQ(pButton->GetMeshImageCount(), 2);
    CHECK(pButton->m_pMeshA->m_pOwner == pButton);

    SIZE size = { 100, 30 };
    pFrame->SetSize(&size);
    SIZE sizeButton = { 40, 20 };
    pButton->SetSize(&sizeButton);
    POINT pt = { 50, 5 };
    pButton->SetOffset(&pt);
    pButton->SetDirtyFlags(CBUTTON_DIRTY_REDRAW);
    CHECK_EQ(pFrame->RenderRecursive(), S_OK);

    // Normal state: mesh A is drawn by the frame's mesh, at the button's offset.
    CHECK_EQ(pButton->m_state, CButton::Normal);
    CHECK(pButton->m_pMeshA->m_pOwner == pFrame);
    CHECK_EQ(pButton->m_pMeshA->m_offset.x, 50);
    CHECK(!pButton->m_pCrossfade);

    DynArray<CVisual *> &timeVisuals = CDesktopManager::s_pDesktopManagerInstance->m_globalTimeVisuals;
    UINT cTimeVisuals = timeVisuals.GetCount();

    // Hover: mesh A moves into the button, mesh B shows the normal image and the fade starts.
    pButton->OnMouseEnter();
    CHECK_EQ(pFrame->RenderRecursive(), S_OK);
    CHECK_EQ(pButton->m_state, CButton::Hover);
    CHECK(pButton->m_pMeshA->m_pOwner == pButton);
    CHECK_EQ(pButton->m_pMeshA->m_offset.x, 0);
    CHECK(pButton->m_pCrossfade != nullptr);
    CHECK_NEAR(pButton->m_pCrossfade->m_duration, 0.16, 1e-7);
    CHECK_EQ(timeVisuals.GetCount(), cTimeVisuals + 1);
    CHECK_NEAR(pButton->m_opacityB, 1.0, 0);
    CHECK_EQ(MeshAlpha(pButton->m_pMeshA), 0);
    CHECK_EQ(MeshAlpha(pButton->m_pMeshB), 255);

    // Half way, the incoming image is opaque and the outgoing one at half opacity.
    SetGlobalTime(0.08);
    CHECK_EQ(pButton->OnGlobalTimeUpdated(), S_OK);
    CHECK_EQ(pFrame->RenderRecursive(), S_OK);
    CHECK_EQ(MeshAlpha(pButton->m_pMeshA), 255);
    CHECK_EQ(MeshAlpha(pButton->m_pMeshB), 128);

    // At the end the timeline goes away and the button settles on the hover image.
    SetGlobalTime(0.5);
    CHECK_EQ(pButton->OnGlobalTimeUpdated(), S_OK);
    CHECK_EQ(pFrame->RenderRecursive(), S_OK);
    CHECK(!pButton->m_pCrossfade);
    CHECK_EQ(timeVisuals.GetCount(), cTimeVisuals);
    CHECK_EQ(MeshAlpha(pButton->m_pMeshA), 255);
    CHECK_EQ(MeshAlpha(pButton->m_pMeshB), 0);

    // Pressed and disabled are not animated.
    pButton->OnMouseLeftButton(true);
    CHECK_EQ(pFrame->RenderRecursive(), S_OK);
    CHECK_EQ(pButton->m_state, CButton::Pressed);
    CHECK(!pButton->m_pCrossfade);
    pButton->OnMouseLeave();
    pButton->SetEnabled(false);
    CHECK_EQ(pFrame->RenderRecursive(), S_OK);
    CHECK_EQ(pButton->m_state, CButton::Disabled);
    CHECK(pButton->m_pMeshA->m_pOwner == pFrame);
    CHECK_EQ(pButton->m_stateBits & (CBUTTON_HOVER | CBUTTON_PRESSED), 0);

    // Leaving half way through a fade hands the values over (mesh B now shows the hover image at its incoming
    // opacity), and the zero-length restart snaps to the final state on the next tick.
    pButton->SetEnabled(true);
    CHECK_EQ(pFrame->RenderRecursive(), S_OK);
    CHECK_EQ(pButton->m_state, CButton::Normal);
    pButton->OnMouseEnter();
    SetGlobalTime(1.0);
    CHECK_EQ(pFrame->RenderRecursive(), S_OK);
    SetGlobalTime(1.08);
    pButton->OnMouseLeave();
    CHECK_EQ(pFrame->RenderRecursive(), S_OK);
    CHECK_EQ(pButton->m_state, CButton::Normal);
    CHECK_EQ(MeshAlpha(pButton->m_pMeshA), 128);
    CHECK_EQ(MeshAlpha(pButton->m_pMeshB), 255);
    CHECK(pButton->m_pCrossfade != nullptr);
    CHECK_NEAR(pButton->m_pCrossfade->m_duration, 0.0, 0);
    SetGlobalTime(1.1);
    CHECK_EQ(pButton->OnGlobalTimeUpdated(), S_OK);
    CHECK_EQ(pFrame->RenderRecursive(), S_OK);
    CHECK(!pButton->m_pCrossfade);
    CHECK_EQ(MeshAlpha(pButton->m_pMeshA), 255);
    CHECK_EQ(MeshAlpha(pButton->m_pMeshB), 0);

    pButton->Release();
    pFrame->Release();
    CHECK_EQ(FakeDwmcore::CountLiveHandles(), 0);
}
