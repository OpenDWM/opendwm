// PORT10: Desktop Duplication (Duplication.h).

#include "platform/Duplication.h"

#include <dxgi1_2.h>

#include "CD3DDeviceLevel1.h"
#include "CD3DSurface.h"
#include "CDWMSwapChain.h"
#include "CDXGIEnumeration.h"
#include "platform/Log.h"
#include "platform/Platform.h"

// dxgi's private interfaces, as 10240's dxgi has them: the vtables 0x18005F838 (IDXGIFactoryDWM2), 0x18005F598
// (IDXGIOutputDWM) and 0x18005F0A8 (IDXGISwapChainDWM1); the IIDs from its interface maps (CDXGIFactory +0x58,
// CDXGIOutput +0x38), as 10240's dwmcore asks for them (CDXGIEnumeration, CDisplay). Only the slots called are
// declared, with those before them.
MIDL_INTERFACE("1ddd77aa-9a4a-4cc8-9e55-98c196bafc8f")
IDXGIFactoryDWM2 : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE CreateSwapChainDWM(IUnknown *pDevice, DXGI_SWAP_CHAIN_DESC1 *pDesc,
                                                         DXGI_SWAP_CHAIN_FULLSCREEN_DESC *pFullscreenDesc,
                                                         IDXGIOutput *pOutput, IDXGISwapChainDWM **ppSwapChain) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateSwapChainDDA(IUnknown *pDevice, DXGI_SWAP_CHAIN_DESC1 *pDesc,
                                                         IDXGIOutput *pOutput, IDXGISwapChainDWM1 **ppSwapChain) = 0;
};

MIDL_INTERFACE("6f66a9a0-bece-4ee8-b11b-990eb38ed976")
IDXGIOutputDWM : public IUnknown
{
    // Whether the kernel has a duplication of the output (KMTQAITYPE_OUTPUTDUPLCONTEXTSCOUNT > 0).
    virtual BOOL STDMETHODCALLTYPE HasDDAClient() = 0;
};

// IDXGISwapChainDWM's slots (CDWMSwapChain.h), then PresentDWM at +0x80. The scroll rectangles are DXGI_SCROLL_RECTs,
// which the SDK does not have; none are passed.
struct IDXGISwapChainDWM1 : public IDXGISwapChainDWM
{
    virtual HRESULT STDMETHODCALLTYPE PresentDWM(UINT uSyncInterval, UINT uFlags, UINT cDirtyRects,
                                                 const RECT *prgDirtyRects, UINT cScrollRects,
                                                 const void *prgScrollRects, IDXGIResource *pResource,
                                                 UINT uSubresource) = 0;
};

// Enabled from build 8102 (Windows 8 Developer Preview) and up; the private DXGI IIDs and slots above match 10240
// and 19041-19045 (dxgi HasDDAClient 0x180057350, CreateSwapChainDDA 0x180060590, PresentDWM 0x180015D20).
DesktopDuplication *DesktopDuplication::Create(IDXGIOutput *pOutput)
{
    if (Platform::GetOsBuild() < Platform::c_build8102)
        return nullptr;
    IDXGIOutputDWM *pOutputDWM = nullptr;
    if (FAILED(pOutput->QueryInterface(__uuidof(IDXGIOutputDWM), reinterpret_cast<void **>(&pOutputDWM))))
        return nullptr;
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(DesktopDuplication));
    DesktopDuplication *pDuplication = pv ? new (pv) DesktopDuplication(pOutput, pOutputDWM) : nullptr;
    pOutputDWM->Release();
    return pDuplication;
}

DesktopDuplication::DesktopDuplication(IDXGIOutput *pOutput, IDXGIOutputDWM *pOutputDWM)
    : m_pOutput(pOutput), m_pOutputDWM(pOutputDWM), m_pChain(nullptr), m_pBuffer(nullptr), m_fChainFailed(false)
{
    m_pOutput->AddRef();
    m_pOutputDWM->AddRef();
}

DesktopDuplication::~DesktopDuplication()
{
    ReleaseChain();
    m_pOutputDWM->Release();
    m_pOutput->Release();
}

// The kernel is asked on every present, as 10240's dwmcore asks every frame (CDisplaySet::IsUpToDate 0x180076F3C). A
// new chain gets the whole frame; a frame that changed nothing sends nothing.
void DesktopDuplication::Present(CD3DDeviceLevel1 *pDevice, CD3DSurface *pBackBuffer, const RECT *prgDirty, UINT cDirty)
{
    if (!m_pOutputDWM->HasDDAClient())
    {
        if (m_pChain)
            PlatformLog::Write(L"duplication: the client left");
        ReleaseChain();
        m_fChainFailed = false;
        return;
    }
    if (m_fChainFailed)
        return;

    ID3D10Texture2D *pFrame = pBackBuffer->GetTextureNoRef();
    HRESULT hr = S_OK;
    RECT rcFrame;
    if (!m_pChain)
    {
        D3D10_TEXTURE2D_DESC desc;
        pFrame->GetDesc(&desc);
        hr = CreateChain(pDevice, desc);
        SetRect(&rcFrame, 0, 0, desc.Width, desc.Height);
        prgDirty = &rcFrame;
        cDirty = 1;
    }
    if (SUCCEEDED(hr) && cDirty)
    {
        ID3D10Device1 *pD3DDevice = pDevice->GetD3DDeviceNoRef();
        for (UINT i = 0; i < cDirty; i++)
        {
            const RECT &rc = prgDirty[i];
            D3D10_BOX box = {(UINT)rc.left, (UINT)rc.top, 0, (UINT)rc.right, (UINT)rc.bottom, 1};
            pD3DDevice->CopySubresourceRegion(m_pBuffer, 0, box.left, box.top, 0, pFrame,
                                              pBackBuffer->GetSubresource(), &box);
        }
        // Not to a display: there is no vblank to wait for.
        hr = m_pChain->PresentDWM(0, 0, cDirty, prgDirty, 0, nullptr, nullptr, 0);
    }
    if (FAILED(hr))
    {
        PlatformLog::Write(L"duplication: 0x%08X; none until the client leaves", hr);
        ReleaseChain();
        m_fChainFailed = true;
    }
}

// 10240's chain (CD3DDeviceLevel1::CreateSwapChain 0x18008FFF8, with CDisplay::CalcSwapChainParameters 0x180091284's
// flag 0x4000): the display's size and format, one buffer that keeps its pixels between presents (sequential), the
// alpha ignored. The output's factory is the device's (CDXGIEnumeration).
HRESULT DesktopDuplication::CreateChain(CD3DDeviceLevel1 *pDevice, const D3D10_TEXTURE2D_DESC &frame)
{
    DXGI_SWAP_CHAIN_DESC1 desc = {};
    desc.Width = frame.Width;
    desc.Height = frame.Height;
    desc.Format = frame.Format;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT | DXGI_USAGE_BACK_BUFFER;
    desc.BufferCount = 1;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    IDXGIFactoryDWM2 *pFactory = nullptr;
    HRESULT hr = pDevice->GetEnumerationNoRef()->GetFactoryNoRef()->QueryInterface(
        __uuidof(IDXGIFactoryDWM2), reinterpret_cast<void **>(&pFactory));
    if (SUCCEEDED(hr))
    {
        hr = pFactory->CreateSwapChainDDA(pDevice->GetD3DDeviceNoRef(), &desc, m_pOutput, &m_pChain);
        pFactory->Release();
    }
    if (SUCCEEDED(hr))
        hr = m_pChain->GetBuffer(0, __uuidof(ID3D10Texture2D), reinterpret_cast<void **>(&m_pBuffer));
    if (SUCCEEDED(hr))
        PlatformLog::Write(L"duplication: a client; a %ux%u chain", desc.Width, desc.Height);
    return hr;
}

void DesktopDuplication::ReleaseChain()
{
    if (m_pBuffer)
    {
        m_pBuffer->Release();
        m_pBuffer = nullptr;
    }
    if (m_pChain)
    {
        m_pChain->Release();
        m_pChain = nullptr;
    }
}
