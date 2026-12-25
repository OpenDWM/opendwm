#include "CWindowSnapshot.h"
#include "CResource.h"
#include "CTopLevelWindow.h"
#include "CWindowData.h"
#include "Globals.h"

// 0x7FF72FBF0E0 CWindowSnapshot::CWindowSnapshot
CWindowSnapshot::CWindowSnapshot()
{
}

// 0x7FF72FBF1BC CWindowSnapshot::Create
HRESULT CWindowSnapshot::Create(CTopLevelWindow *pWindow, CWindowSnapshot **ppSnapshot)
{
    CWindowSnapshot *pSnapshot = HeapNew<CWindowSnapshot>();
    if (!pSnapshot)
    {
        MilTrace(E_OUTOFMEMORY, 0x31);
        return E_OUTOFMEMORY;
    }
    HRESULT hr = pSnapshot->Initialize(pWindow);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x33);
        pSnapshot->Release();
        return hr;
    }
    *ppSnapshot = pSnapshot;
    return hr;
}

// 0x7FF72FBF240 CWindowSnapshot::Initialize
// The window is rendered as Flip3D shows it (WD0_FOREGROUND off, WD1_IN_FLIP3D on), unless it is closing, with the
// mouse away; then it is cloned, and its flags put back. The clone draws over a copy of the record's geometry, margins
// and surfaces.
HRESULT CWindowSnapshot::Initialize(CTopLevelWindow *pWindow)
{
    CWindowData *pSource = pWindow->m_pWindowData;
    CVisual *pClone = nullptr;
    BYTE flags0 = pSource->m_flags0;
    BYTE flags1 = pSource->m_flags1;
    bool fForeground = (flags0 & WD0_FOREGROUND) != 0;
    bool fInFlip3D = (flags1 & WD1_IN_FLIP3D) != 0;
    // BUG FIX (udwm.md §16.23): a closing window keeps the frame it has, for its close animation. The original gave
    // that snapshot the inactive Flip3D frame as well. 10240's (0x180006A30) leaves a closing window's flags alone.
    if (!(flags0 & WD0_SPRITE_DESTROY_PENDING))
    {
        pSource->m_flags0 = flags0 & ~WD0_FOREGROUND;
        pSource->m_flags1 = flags1 | WD1_IN_FLIP3D;
        pSource->OnWindowStyleUpdated();
    }
    pSource->m_pTopLevel->NotifyMouseLeave();

    HRESULT hr = pWindow->RenderRecursive();
    if (FAILED(hr))
    {
        MilTrace(hr, 101);
        goto Cleanup;
    }

    m_pData = HeapNew<CWindowData>();
    if (!m_pData)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0x6A);
        goto Cleanup;
    }
    m_pData->m_hwnd = pSource->m_hwnd;
    m_pData->m_hSprite = pSource->m_hSprite;
    m_pData->m_rcVisual = pSource->m_rcVisual;
    memcpy(m_pData->m_margClientScaled, pSource->m_margClientScaled, sizeof(m_pData->m_margClientScaled));
    memcpy(m_pData->m_margGlassScaled, pSource->m_margGlassScaled, sizeof(m_pData->m_margGlassScaled));
    m_pData->m_rcWindow = pSource->m_rcWindow;
    m_pData->m_dpi.dpiFrame = pSource->m_dpi.dpiFrame;     // PORT10: the copy's frame; its scale stays 1
    m_pData->m_margClientRaw = pSource->m_margClientRaw;
    m_pData->m_margGlassRaw = pSource->m_margGlassRaw;
    m_pData->m_sourceModifications = pSource->m_sourceModifications;
    m_pData->m_flags3 = (BYTE)((m_pData->m_flags3 & ~WD3_DEVICE_BITMAP) | (pSource->m_flags3 & WD3_DEVICE_BITMAP));
    m_pData->m_flags1 = (BYTE)((m_pData->m_flags1 & ~WD1_DXCONTENT)
                               | (!pSource->IsSimpleClientArea() ? WD1_DXCONTENT : 0));
    m_pData->m_pClipResource = pSource->m_pClipResource;
    if (pSource->m_pClipResource)
        pSource->m_pClipResource->AddRef();
    m_pData->m_pGdiSurface = pSource->m_pGdiSurface;
    if (pSource->m_pGdiSurface)
        pSource->m_pGdiSurface->AddRef();

    hr = pWindow->CloneVisualTree(&pClone);
    if (FAILED(hr))
    {
        MilTrace(hr, 127);
        goto Cleanup;
    }
    m_pWindow = (CTopLevelWindow *)pClone;
    pClone = nullptr;
    m_pData->m_pTopLevel = m_pWindow;
    m_pWindow->AddRef();
    m_pWindow->SetWindowData(m_pData);
    hr = m_pWindow->RenderRecursive();
    if (FAILED(hr))
        MilTrace(hr, 139);

Cleanup:
    pSource->m_flags0 &= ~WD0_FOREGROUND;
    pSource->m_flags1 &= ~WD1_IN_FLIP3D;
    pSource->m_flags0 |= fForeground ? WD0_FOREGROUND : 0;
    pSource->m_flags1 |= fInFlip3D ? WD1_IN_FLIP3D : 0;
    if (pClone)
        pClone->Release();
    return hr;
}

// 0x7FF72FBF538 CWindowSnapshot::~CWindowSnapshot
CWindowSnapshot::~CWindowSnapshot()
{
    if (m_pWindow)
        m_pWindow->Release();
    if (m_pData)
    {
        if (m_pData->m_pTopLevel)
            m_pData->m_pTopLevel->Release();
        if (m_pData->m_pClipResource)
            m_pData->m_pClipResource->Release();
        if (m_pData->m_pGdiSurface)
            m_pData->m_pGdiSurface->Release();
        FreeWindowData(m_pData);
        m_pData = nullptr;
    }
}
